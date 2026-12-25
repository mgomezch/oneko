#define _GNU_SOURCE
#include "wayland_backend.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include <wayland-client.h>
#include "wlr-layer-shell-unstable-v1-client-protocol.h"
#include "xdg-output-unstable-v1-client-protocol.h"

#define WL_MAX_OUTPUTS 32
#define SPRITE_BASE_W  32
#define SPRITE_BASE_H  32
#define SHM_SLOTS      2

typedef struct WlOutputEntry {
    uint32_t global_name;
    struct wl_output *output;
    struct zxdg_output_v1 *xdg_output;
    char name[128];
    int x;
    int y;
    int width;
    int height;
    int scale;
    int have_logical_pos;
    int have_logical_size;
    int mode_w;
    int mode_h;
} WlOutputEntry;

typedef struct ShmSlot {
    struct wl_buffer *buffer;
    uint32_t *pixels;
    size_t size;
    int width;
    int height;
    int busy;
} ShmSlot;

static struct wl_display *g_display = NULL;
static struct wl_registry *g_registry = NULL;
static struct wl_compositor *g_compositor = NULL;
static struct wl_shm *g_shm = NULL;
static struct zwlr_layer_shell_v1 *g_layer_shell = NULL;
static struct zxdg_output_manager_v1 *g_xdg_output_mgr = NULL;

static WlOutputEntry g_outputs[WL_MAX_OUTPUTS];
static int g_num_outputs = 0;
static int g_outputs_dirty = 1;

static struct wl_surface *g_surface = NULL;
static struct zwlr_layer_surface_v1 *g_layer_surface = NULL;
static WlOutputEntry *g_current_output = NULL;
static int g_configured = 0;
static int g_mapped = 0;
static int g_last_local_x = -999999;
static int g_last_local_y = -999999;
static const char *g_last_pixel_bits = NULL;
static const char *g_last_mask_bits = NULL;
static uint8_t g_last_alpha = 255;
static int g_pending_x = 0;
static int g_pending_y = 0;
static const char *g_pending_pixel_bits = NULL;
static const char *g_pending_mask_bits = NULL;
static uint8_t g_pending_alpha = 255;
static int g_has_pending_frame = 0;

static ShmSlot g_slots[SHM_SLOTS];

/* Secondary layer surface for interactive pixel-art toys */
static struct wl_surface *g_toy_surface = NULL;
static struct zwlr_layer_surface_v1 *g_toy_layer_surface = NULL;
static WlOutputEntry *g_toy_output = NULL;
static int g_toy_configured = 0;
static int g_toy_mapped = 0;
static int g_toy_last_local_x = -999999;
static int g_toy_last_local_y = -999999;
static int g_toy_logical_w = 0;
static int g_toy_logical_h = 0;
static uint32_t g_toy_last_version = 0xFFFFFFFFu;
static uint8_t g_toy_last_alpha = 255;
static int g_toy_pending_x = 0;
static int g_toy_pending_y = 0;
static const uint32_t *g_toy_pending_pixels = NULL;
static int g_toy_pending_w = 0;
static int g_toy_pending_h = 0;
static uint8_t g_toy_pending_alpha = 255;
static uint32_t g_toy_pending_version = 0;
static int g_toy_has_pending = 0;
static ShmSlot g_toy_slots[SHM_SLOTS];

static uint32_t g_fg_argb = 0xFF000000u;
static uint32_t g_bg_argb = 0xFFFFFFFFu;
static int g_no_shape = 0;
static int g_clickthrough = 1;
static int g_scale_factor = 1;
static int g_prepare_read_active = 0;

/* --- Color parsing --- */

static int
HexVal(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

static uint32_t
ParseColorARGB(const char *name, uint32_t fallback)
{
    if (name == NULL || name[0] == '\0') {
        return fallback;
    }

    if (name[0] == '#') {
        size_t len = strlen(name + 1);
        if (len == 6) {
            int r1 = HexVal(name[1]), r2 = HexVal(name[2]);
            int g1 = HexVal(name[3]), g2 = HexVal(name[4]);
            int b1 = HexVal(name[5]), b2 = HexVal(name[6]);
            if (r1 >= 0 && r2 >= 0 && g1 >= 0 && g2 >= 0 && b1 >= 0 && b2 >= 0) {
                uint32_t r = (uint32_t)((r1 << 4) | r2);
                uint32_t g = (uint32_t)((g1 << 4) | g2);
                uint32_t b = (uint32_t)((b1 << 4) | b2);
                return 0xFF000000u | (r << 16) | (g << 8) | b;
            }
        } else if (len == 3) {
            int r = HexVal(name[1]), g = HexVal(name[2]), b = HexVal(name[3]);
            if (r >= 0 && g >= 0 && b >= 0) {
                return 0xFF000000u
                    | ((uint32_t)(r * 17) << 16)
                    | ((uint32_t)(g * 17) << 8)
                    | (uint32_t)(b * 17);
            }
        }
    }

    static const struct {
        const char *name;
        uint32_t rgb;
    } named[] = {
        {"black",   0x000000u},
        {"white",   0xFFFFFFu},
        {"red",     0xFF0000u},
        {"green",   0x00FF00u},
        {"blue",    0x0000FFu},
        {"yellow",  0xFFFF00u},
        {"cyan",    0x00FFFFu},
        {"magenta", 0xFF00FFu},
        {"gray",    0x808080u},
        {"grey",    0x808080u},
        {"orange",  0xFFA500u},
        {"pink",    0xFFC0CBu},
        {"purple",  0x800080u},
        {"brown",   0xA52A2Au},
        {NULL,      0}
    };

    for (int i = 0; named[i].name != NULL; i++) {
        if (strcasecmp(name, named[i].name) == 0) {
            return 0xFF000000u | named[i].rgb;
        }
    }
    return fallback;
}

/* --- SHM buffer pool helpers --- */

static void
DestroyShmSlot(ShmSlot *slot)
{
    if (slot->buffer != NULL) {
        wl_buffer_destroy(slot->buffer);
        slot->buffer = NULL;
    }
    if (slot->pixels != NULL && slot->pixels != MAP_FAILED) {
        munmap(slot->pixels, slot->size);
        slot->pixels = NULL;
    }
    slot->size = 0;
    slot->width = 0;
    slot->height = 0;
    slot->busy = 0;
}

static void
BufferRelease(void *data, struct wl_buffer *buffer)
{
    (void)buffer;
    ShmSlot *slot = (ShmSlot *)data;
    slot->busy = 0;
}

static const struct wl_buffer_listener g_buffer_listener = {
    .release = BufferRelease,
};

static int
EnsureShmSlot(ShmSlot *slot, int width, int height)
{
    if (slot->buffer != NULL && slot->width == width && slot->height == height) {
        return 1;
    }

    DestroyShmSlot(slot);

    int stride = width * 4;
    size_t size = (size_t)stride * (size_t)height;
    int fd = memfd_create("oneko-shm", MFD_CLOEXEC);
    if (fd < 0) {
        return 0;
    }
    if (ftruncate(fd, (off_t)size) < 0) {
        close(fd);
        return 0;
    }

    void *map = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (map == MAP_FAILED) {
        close(fd);
        return 0;
    }

    struct wl_shm_pool *pool = wl_shm_create_pool(g_shm, fd, (int)size);
    close(fd);
    if (pool == NULL) {
        munmap(map, size);
        return 0;
    }

    struct wl_buffer *buf = wl_shm_pool_create_buffer(
        pool, 0, width, height, stride, WL_SHM_FORMAT_ARGB8888);
    wl_shm_pool_destroy(pool);
    if (buf == NULL) {
        munmap(map, size);
        return 0;
    }

    wl_buffer_add_listener(buf, &g_buffer_listener, slot);
    slot->buffer = buf;
    slot->pixels = (uint32_t *)map;
    slot->size = size;
    slot->width = width;
    slot->height = height;
    slot->busy = 0;
    return 1;
}

static uint32_t
PremultiplyARGB(uint32_t opaqueRgb, uint8_t alpha)
{
    if (alpha == 0) {
        return 0x00000000u;
    }
    if (alpha == 255) {
        return 0xFF000000u | (opaqueRgb & 0x00FFFFFFu);
    }
    uint32_t r = (opaqueRgb >> 16) & 0xFFu;
    uint32_t g = (opaqueRgb >> 8) & 0xFFu;
    uint32_t b = opaqueRgb & 0xFFu;
    uint32_t pr = (r * alpha + 127u) / 255u;
    uint32_t pg = (g * alpha + 127u) / 255u;
    uint32_t pb = (b * alpha + 127u) / 255u;
    return ((uint32_t)alpha << 24) | (pr << 16) | (pg << 8) | pb;
}

static void
RenderSpriteToBuffer(uint32_t *dst, int pxScale,
                     const char *pixelBits, const char *maskBits,
                     uint8_t alpha)
{
    int dstW = SPRITE_BASE_W * pxScale;
    int srcRowBytes = SPRITE_BASE_W / 8;
    uint32_t fgPremul = PremultiplyARGB(g_fg_argb, alpha);
    uint32_t bgPremul = PremultiplyARGB(g_bg_argb, alpha);

    for (int sy = 0; sy < SPRITE_BASE_H; sy++) {
        for (int sx = 0; sx < SPRITE_BASE_W; sx++) {
            int byteOff = (sx / 8) + sy * srcRowBytes;
            int bitMask = 1 << (sx % 8);

            uint32_t color;
            if (!g_no_shape && maskBits != NULL && !(((unsigned char)maskBits[byteOff]) & bitMask)) {
                color = 0x00000000u;
            } else if ((((unsigned char)pixelBits[byteOff]) & bitMask) != 0) {
                color = fgPremul;
            } else {
                color = bgPremul;
            }

            int y0 = sy * pxScale;
            int x0 = sx * pxScale;
            for (int dy = 0; dy < pxScale; dy++) {
                uint32_t *row = dst + (size_t)(y0 + dy) * (size_t)dstW + x0;
                for (int dx = 0; dx < pxScale; dx++) {
                    row[dx] = color;
                }
            }
        }
    }
}

static void
RenderARGBSpriteToBuffer(uint32_t *dst, int pxScale,
                         const uint32_t *srcPixels, int baseW, int baseH,
                         uint8_t globalAlpha)
{
    int dstW = baseW * pxScale;
    for (int sy = 0; sy < baseH; sy++) {
        for (int sx = 0; sx < baseW; sx++) {
            uint32_t px = srcPixels[sy * baseW + sx];
            uint32_t srcA = (px >> 24) & 0xFFu;
            uint32_t effA = (srcA * (uint32_t)globalAlpha + 127u) / 255u;
            uint32_t color = PremultiplyARGB(px, (uint8_t)effA);

            int y0 = sy * pxScale;
            int x0 = sx * pxScale;
            for (int dy = 0; dy < pxScale; dy++) {
                uint32_t *row = dst + (size_t)(y0 + dy) * (size_t)dstW + x0;
                for (int dx = 0; dx < pxScale; dx++) {
                    row[dx] = color;
                }
            }
        }
    }
}

/* --- Output & xdg-output listeners --- */

static void
OutputGeometry(void *data, struct wl_output *output,
               int32_t x, int32_t y, int32_t phys_w, int32_t phys_h,
               int32_t subpixel, const char *make, const char *model,
               int32_t transform)
{
    (void)output; (void)phys_w; (void)phys_h; (void)subpixel;
    (void)make; (void)model; (void)transform;
    WlOutputEntry *ent = (WlOutputEntry *)data;
    if (!ent->have_logical_pos) {
        ent->x = x;
        ent->y = y;
    }
}

static void
OutputMode(void *data, struct wl_output *output,
           uint32_t flags, int32_t width, int32_t height, int32_t refresh)
{
    (void)output; (void)refresh;
    WlOutputEntry *ent = (WlOutputEntry *)data;
    if (flags & WL_OUTPUT_MODE_CURRENT) {
        ent->mode_w = width;
        ent->mode_h = height;
        if (!ent->have_logical_size) {
            ent->width = width / (ent->scale > 0 ? ent->scale : 1);
            ent->height = height / (ent->scale > 0 ? ent->scale : 1);
        }
    }
}

static void
OutputDone(void *data, struct wl_output *output)
{
    (void)data; (void)output;
    g_outputs_dirty = 1;
}

static void
OutputScale(void *data, struct wl_output *output, int32_t factor)
{
    (void)output;
    WlOutputEntry *ent = (WlOutputEntry *)data;
    ent->scale = factor > 0 ? factor : 1;
    if (!ent->have_logical_size && ent->mode_w > 0 && ent->mode_h > 0) {
        ent->width = ent->mode_w / ent->scale;
        ent->height = ent->mode_h / ent->scale;
    }
    g_outputs_dirty = 1;
}

static void
OutputName(void *data, struct wl_output *output, const char *name)
{
    (void)output;
    WlOutputEntry *ent = (WlOutputEntry *)data;
    if (name != NULL && name[0] != '\0') {
        snprintf(ent->name, sizeof(ent->name), "%s", name);
        g_outputs_dirty = 1;
    }
}

static void
OutputDescription(void *data, struct wl_output *output, const char *desc)
{
    (void)data; (void)output; (void)desc;
}

static const struct wl_output_listener g_output_listener = {
    .geometry = OutputGeometry,
    .mode = OutputMode,
    .done = OutputDone,
    .scale = OutputScale,
    .name = OutputName,
    .description = OutputDescription,
};

static void
XdgOutputLogicalPos(void *data, struct zxdg_output_v1 *xdg_out, int32_t x, int32_t y)
{
    (void)xdg_out;
    WlOutputEntry *ent = (WlOutputEntry *)data;
    ent->x = x;
    ent->y = y;
    ent->have_logical_pos = 1;
}

static void
XdgOutputLogicalSize(void *data, struct zxdg_output_v1 *xdg_out, int32_t w, int32_t h)
{
    (void)xdg_out;
    WlOutputEntry *ent = (WlOutputEntry *)data;
    ent->width = w;
    ent->height = h;
    ent->have_logical_size = 1;
}

static void
XdgOutputDone(void *data, struct zxdg_output_v1 *xdg_out)
{
    (void)data; (void)xdg_out;
    g_outputs_dirty = 1;
}

static void
XdgOutputName(void *data, struct zxdg_output_v1 *xdg_out, const char *name)
{
    (void)xdg_out;
    WlOutputEntry *ent = (WlOutputEntry *)data;
    if (name != NULL && name[0] != '\0') {
        snprintf(ent->name, sizeof(ent->name), "%s", name);
    }
}

static void
XdgOutputDescription(void *data, struct zxdg_output_v1 *xdg_out, const char *desc)
{
    (void)data; (void)xdg_out; (void)desc;
}

static const struct zxdg_output_v1_listener g_xdg_output_listener = {
    .logical_position = XdgOutputLogicalPos,
    .logical_size = XdgOutputLogicalSize,
    .done = XdgOutputDone,
    .name = XdgOutputName,
    .description = XdgOutputDescription,
};

static void
AttachXdgOutput(WlOutputEntry *ent)
{
    if (g_xdg_output_mgr != NULL && ent->output != NULL && ent->xdg_output == NULL) {
        ent->xdg_output = zxdg_output_manager_v1_get_xdg_output(g_xdg_output_mgr, ent->output);
        if (ent->xdg_output != NULL) {
            zxdg_output_v1_add_listener(ent->xdg_output, &g_xdg_output_listener, ent);
        }
    }
}

/* --- Registry listeners --- */

static void
RegistryGlobal(void *data, struct wl_registry *registry,
               uint32_t name, const char *interface, uint32_t version)
{
    (void)data;
    if (strcmp(interface, wl_compositor_interface.name) == 0) {
        uint32_t v = version < 4 ? version : 4;
        g_compositor = wl_registry_bind(registry, name, &wl_compositor_interface, v);
    } else if (strcmp(interface, wl_shm_interface.name) == 0) {
        g_shm = wl_registry_bind(registry, name, &wl_shm_interface, 1);
    } else if (strcmp(interface, zwlr_layer_shell_v1_interface.name) == 0) {
        uint32_t v = version < 4 ? version : 4;
        g_layer_shell = wl_registry_bind(registry, name, &zwlr_layer_shell_v1_interface, v);
    } else if (strcmp(interface, zxdg_output_manager_v1_interface.name) == 0) {
        uint32_t v = version < 3 ? version : 3;
        g_xdg_output_mgr = wl_registry_bind(registry, name, &zxdg_output_manager_v1_interface, v);
        for (int i = 0; i < g_num_outputs; i++) {
            AttachXdgOutput(&g_outputs[i]);
        }
    } else if (strcmp(interface, wl_output_interface.name) == 0) {
        if (g_num_outputs < WL_MAX_OUTPUTS) {
            uint32_t v = version < 4 ? version : 4;
            WlOutputEntry *ent = &g_outputs[g_num_outputs++];
            memset(ent, 0, sizeof(*ent));
            ent->global_name = name;
            ent->scale = 1;
            snprintf(ent->name, sizeof(ent->name), "output-%u", name);
            ent->output = wl_registry_bind(registry, name, &wl_output_interface, v);
            wl_output_add_listener(ent->output, &g_output_listener, ent);
            AttachXdgOutput(ent);
            g_outputs_dirty = 1;
        }
    }
}

static void
DestroyLayerSurface(void)
{
    if (g_layer_surface != NULL) {
        zwlr_layer_surface_v1_destroy(g_layer_surface);
        g_layer_surface = NULL;
    }
    if (g_surface != NULL) {
        wl_surface_destroy(g_surface);
        g_surface = NULL;
    }
    g_current_output = NULL;
    g_configured = 0;
    g_mapped = 0;
    g_last_local_x = -999999;
    g_last_local_y = -999999;
    g_last_pixel_bits = NULL;
    g_last_mask_bits = NULL;
}

static void
DestroyToySurface(void)
{
    if (g_toy_layer_surface != NULL) {
        zwlr_layer_surface_v1_destroy(g_toy_layer_surface);
        g_toy_layer_surface = NULL;
    }
    if (g_toy_surface != NULL) {
        wl_surface_destroy(g_toy_surface);
        g_toy_surface = NULL;
    }
    g_toy_output = NULL;
    g_toy_configured = 0;
    g_toy_mapped = 0;
    g_toy_last_local_x = -999999;
    g_toy_last_local_y = -999999;
    g_toy_logical_w = 0;
    g_toy_logical_h = 0;
    g_toy_last_version = 0xFFFFFFFFu;
}

static void
RegistryGlobalRemove(void *data, struct wl_registry *registry, uint32_t name)
{
    (void)data; (void)registry;
    for (int i = 0; i < g_num_outputs; i++) {
        if (g_outputs[i].global_name == name) {
            if (g_current_output == &g_outputs[i]) {
                DestroyLayerSurface();
            }
            if (g_toy_output == &g_outputs[i]) {
                DestroyToySurface();
            }
            if (g_outputs[i].xdg_output != NULL) {
                zxdg_output_v1_destroy(g_outputs[i].xdg_output);
            }
            if (g_outputs[i].output != NULL) {
                wl_output_destroy(g_outputs[i].output);
            }
            for (int j = i + 1; j < g_num_outputs; j++) {
                g_outputs[j - 1] = g_outputs[j];
                if (g_current_output == &g_outputs[j]) {
                    g_current_output = &g_outputs[j - 1];
                }
                if (g_toy_output == &g_outputs[j]) {
                    g_toy_output = &g_outputs[j - 1];
                }
            }
            g_num_outputs--;
            g_outputs_dirty = 1;
            break;
        }
    }
}

static const struct wl_registry_listener g_registry_listener = {
    .global = RegistryGlobal,
    .global_remove = RegistryGlobalRemove,
};

/* --- Layer surface lifecycle --- */

static void CommitCurrentFrame(int x, int y, const char *pixelBits, const char *maskBits, uint8_t alpha);

static void
LayerSurfaceConfigure(void *data, struct zwlr_layer_surface_v1 *ls,
                      uint32_t serial, uint32_t width, uint32_t height)
{
    (void)data; (void)width; (void)height;
    zwlr_layer_surface_v1_ack_configure(ls, serial);
    g_configured = 1;
    if (g_has_pending_frame && g_pending_pixel_bits != NULL) {
        CommitCurrentFrame(g_pending_x, g_pending_y,
                           g_pending_pixel_bits, g_pending_mask_bits,
                           g_pending_alpha);
    }
}

static void
LayerSurfaceClosed(void *data, struct zwlr_layer_surface_v1 *ls)
{
    (void)data; (void)ls;
    DestroyLayerSurface();
}

static const struct zwlr_layer_surface_v1_listener g_layer_surface_listener = {
    .configure = LayerSurfaceConfigure,
    .closed = LayerSurfaceClosed,
};

static WlOutputEntry *
PickOutputForPoint(int cx, int cy)
{
    for (int i = 0; i < g_num_outputs; i++) {
        WlOutputEntry *o = &g_outputs[i];
        if (o->width > 0 && o->height > 0
            && cx >= o->x && cx < o->x + o->width
            && cy >= o->y && cy < o->y + o->height) {
            return o;
        }
    }
    return g_num_outputs > 0 ? &g_outputs[0] : NULL;
}

static int
EnsureLayerSurfaceOnOutput(WlOutputEntry *target, int localX, int localY)
{
    if (target == NULL) {
        return 0;
    }
    if (g_layer_surface != NULL && g_current_output == target) {
        return 1;
    }

    DestroyLayerSurface();

    g_surface = wl_compositor_create_surface(g_compositor);
    if (g_surface == NULL) {
        return 0;
    }

    if (g_clickthrough) {
        struct wl_region *empty = wl_compositor_create_region(g_compositor);
        if (empty != NULL) {
            wl_surface_set_input_region(g_surface, empty);
            wl_region_destroy(empty);
        }
    }

    g_layer_surface = zwlr_layer_shell_v1_get_layer_surface(
        g_layer_shell,
        g_surface,
        target->output,
        ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY,
        "oneko");
    if (g_layer_surface == NULL) {
        DestroyLayerSurface();
        return 0;
    }

    uint32_t logicalW = (uint32_t)(SPRITE_BASE_W * g_scale_factor);
    uint32_t logicalH = (uint32_t)(SPRITE_BASE_H * g_scale_factor);

    zwlr_layer_surface_v1_set_size(g_layer_surface, logicalW, logicalH);
    zwlr_layer_surface_v1_set_anchor(
        g_layer_surface,
        ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT);
    zwlr_layer_surface_v1_set_exclusive_zone(g_layer_surface, -1);
    zwlr_layer_surface_v1_set_keyboard_interactivity(
        g_layer_surface,
        ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE);
    zwlr_layer_surface_v1_set_margin(g_layer_surface, localY, 0, 0, localX);
    zwlr_layer_surface_v1_add_listener(g_layer_surface, &g_layer_surface_listener, NULL);

    g_current_output = target;
    g_configured = 0;
    g_last_local_x = localX;
    g_last_local_y = localY;

    /* Initial commit with no buffer triggers configure from compositor. */
    wl_surface_commit(g_surface);
    wl_display_flush(g_display);
    return 1;
}

static void
CommitCurrentFrame(int x, int y, const char *pixelBits, const char *maskBits, uint8_t alpha)
{
    if (g_layer_surface == NULL || g_surface == NULL || g_current_output == NULL || !g_configured) {
        return;
    }

    int localX = x - g_current_output->x;
    int localY = y - g_current_output->y;
    int logicalW = SPRITE_BASE_W * g_scale_factor;
    int logicalH = SPRITE_BASE_H * g_scale_factor;

    if (localX < 0) localX = 0;
    if (localY < 0) localY = 0;
    if (g_current_output->width > logicalW && localX > g_current_output->width - logicalW) {
        localX = g_current_output->width - logicalW;
    }
    if (g_current_output->height > logicalH && localY > g_current_output->height - logicalH) {
        localY = g_current_output->height - logicalH;
    }

    int posChanged = (localX != g_last_local_x) || (localY != g_last_local_y);
    int frameChanged = (pixelBits != g_last_pixel_bits) || (maskBits != g_last_mask_bits)
        || (alpha != g_last_alpha) || !g_mapped;

    if (!posChanged && !frameChanged) {
        return;
    }

    if (posChanged) {
        zwlr_layer_surface_v1_set_margin(g_layer_surface, localY, 0, 0, localX);
        g_last_local_x = localX;
        g_last_local_y = localY;
    }

    if (frameChanged) {
        int bufScale = g_current_output->scale > 0 ? g_current_output->scale : 1;
        int pxScale = g_scale_factor * bufScale;
        int bufW = SPRITE_BASE_W * pxScale;
        int bufH = SPRITE_BASE_H * pxScale;

        ShmSlot *slot = NULL;
        for (int i = 0; i < SHM_SLOTS; i++) {
            if (!g_slots[i].busy) {
                slot = &g_slots[i];
                break;
            }
        }
        if (slot == NULL) {
            slot = &g_slots[0];
        }
        if (!EnsureShmSlot(slot, bufW, bufH)) {
            return;
        }

        RenderSpriteToBuffer(slot->pixels, pxScale, pixelBits, maskBits, alpha);
        wl_surface_set_buffer_scale(g_surface, bufScale);
        wl_surface_attach(g_surface, slot->buffer, 0, 0);
        wl_surface_damage_buffer(g_surface, 0, 0, bufW, bufH);
        slot->busy = 1;
        g_last_pixel_bits = pixelBits;
        g_last_mask_bits = maskBits;
        g_last_alpha = alpha;
        g_mapped = 1;
    }

    wl_surface_commit(g_surface);
    wl_display_flush(g_display);
}

/* --- Toy layer surface lifecycle --- */

static void CommitToyFrame(int x, int y, const uint32_t *argbPixels,
                           int baseW, int baseH, uint8_t globalAlpha, uint32_t frameVersion);

static void
ToyLayerSurfaceConfigure(void *data, struct zwlr_layer_surface_v1 *ls,
                         uint32_t serial, uint32_t width, uint32_t height)
{
    (void)data; (void)width; (void)height;
    zwlr_layer_surface_v1_ack_configure(ls, serial);
    g_toy_configured = 1;
    if (g_toy_has_pending && g_toy_pending_pixels != NULL) {
        CommitToyFrame(g_toy_pending_x, g_toy_pending_y,
                       g_toy_pending_pixels, g_toy_pending_w, g_toy_pending_h,
                       g_toy_pending_alpha, g_toy_pending_version);
    }
}

static void
ToyLayerSurfaceClosed(void *data, struct zwlr_layer_surface_v1 *ls)
{
    (void)data; (void)ls;
    DestroyToySurface();
}

static const struct zwlr_layer_surface_v1_listener g_toy_layer_surface_listener = {
    .configure = ToyLayerSurfaceConfigure,
    .closed = ToyLayerSurfaceClosed,
};

static int
EnsureToySurfaceOnOutput(WlOutputEntry *target, int localX, int localY,
                         int logicalW, int logicalH)
{
    if (target == NULL) {
        return 0;
    }
    if (g_toy_layer_surface != NULL && g_toy_output == target
        && g_toy_logical_w == logicalW && g_toy_logical_h == logicalH) {
        return 1;
    }

    DestroyToySurface();

    g_toy_surface = wl_compositor_create_surface(g_compositor);
    if (g_toy_surface == NULL) {
        return 0;
    }

    /* Toys are always click-through so users can click windows underneath cleanly. */
    struct wl_region *empty = wl_compositor_create_region(g_compositor);
    if (empty != NULL) {
        wl_surface_set_input_region(g_toy_surface, empty);
        wl_region_destroy(empty);
    }

    g_toy_layer_surface = zwlr_layer_shell_v1_get_layer_surface(
        g_layer_shell,
        g_toy_surface,
        target->output,
        ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY,
        "oneko-toy");
    if (g_toy_layer_surface == NULL) {
        DestroyToySurface();
        return 0;
    }

    zwlr_layer_surface_v1_set_size(g_toy_layer_surface, (uint32_t)logicalW, (uint32_t)logicalH);
    zwlr_layer_surface_v1_set_anchor(
        g_toy_layer_surface,
        ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT);
    zwlr_layer_surface_v1_set_exclusive_zone(g_toy_layer_surface, -1);
    zwlr_layer_surface_v1_set_keyboard_interactivity(
        g_toy_layer_surface,
        ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE);
    zwlr_layer_surface_v1_set_margin(g_toy_layer_surface, localY, 0, 0, localX);
    zwlr_layer_surface_v1_add_listener(g_toy_layer_surface, &g_toy_layer_surface_listener, NULL);

    g_toy_output = target;
    g_toy_logical_w = logicalW;
    g_toy_logical_h = logicalH;
    g_toy_configured = 0;
    g_toy_last_local_x = localX;
    g_toy_last_local_y = localY;

    wl_surface_commit(g_toy_surface);
    wl_display_flush(g_display);
    return 1;
}

static void
CommitToyFrame(int x, int y, const uint32_t *argbPixels,
               int baseW, int baseH, uint8_t globalAlpha, uint32_t frameVersion)
{
    if (g_toy_layer_surface == NULL || g_toy_surface == NULL || g_toy_output == NULL || !g_toy_configured) {
        return;
    }

    int logicalW = baseW * g_scale_factor;
    int logicalH = baseH * g_scale_factor;
    int localX = x - g_toy_output->x;
    int localY = y - g_toy_output->y;

    if (localX < 0) localX = 0;
    if (localY < 0) localY = 0;
    if (g_toy_output->width > logicalW && localX > g_toy_output->width - logicalW) {
        localX = g_toy_output->width - logicalW;
    }
    if (g_toy_output->height > logicalH && localY > g_toy_output->height - logicalH) {
        localY = g_toy_output->height - logicalH;
    }

    int posChanged = (localX != g_toy_last_local_x) || (localY != g_toy_last_local_y);
    int frameChanged = (frameVersion != g_toy_last_version)
        || (globalAlpha != g_toy_last_alpha) || !g_toy_mapped;

    if (!posChanged && !frameChanged) {
        return;
    }

    if (posChanged) {
        zwlr_layer_surface_v1_set_margin(g_toy_layer_surface, localY, 0, 0, localX);
        g_toy_last_local_x = localX;
        g_toy_last_local_y = localY;
    }

    if (frameChanged) {
        int bufScale = g_toy_output->scale > 0 ? g_toy_output->scale : 1;
        int pxScale = g_scale_factor * bufScale;
        int bufW = baseW * pxScale;
        int bufH = baseH * pxScale;

        ShmSlot *slot = NULL;
        for (int i = 0; i < SHM_SLOTS; i++) {
            if (!g_toy_slots[i].busy) {
                slot = &g_toy_slots[i];
                break;
            }
        }
        if (slot == NULL) {
            slot = &g_toy_slots[0];
        }
        if (!EnsureShmSlot(slot, bufW, bufH)) {
            return;
        }

        RenderARGBSpriteToBuffer(slot->pixels, pxScale, argbPixels, baseW, baseH, globalAlpha);
        wl_surface_set_buffer_scale(g_toy_surface, bufScale);
        wl_surface_attach(g_toy_surface, slot->buffer, 0, 0);
        wl_surface_damage_buffer(g_toy_surface, 0, 0, bufW, bufH);
        slot->busy = 1;
        g_toy_last_version = frameVersion;
        g_toy_last_alpha = globalAlpha;
        g_toy_mapped = 1;
    }

    wl_surface_commit(g_toy_surface);
    wl_display_flush(g_display);
}

/* --- Public API --- */

int
WaylandInit(const char *fgColor, const char *bgColor,
            int reverseVideo, int noShape, int clickThrough,
            int scaleFactor)
{
    g_scale_factor = scaleFactor > 0 ? scaleFactor : 1;
    g_no_shape = noShape ? 1 : 0;
    g_clickthrough = clickThrough ? 1 : 0;

    g_fg_argb = ParseColorARGB(fgColor, 0xFF000000u);
    g_bg_argb = ParseColorARGB(bgColor, 0xFFFFFFFFu);
    if (reverseVideo) {
        uint32_t tmp = g_fg_argb;
        g_fg_argb = g_bg_argb;
        g_bg_argb = tmp;
    }

    g_display = wl_display_connect(NULL);
    if (g_display == NULL) {
        return 0;
    }

    g_registry = wl_display_get_registry(g_display);
    wl_registry_add_listener(g_registry, &g_registry_listener, NULL);

    /* Two roundtrips: first discovers globals + outputs, second collects xdg_output info. */
    wl_display_roundtrip(g_display);
    wl_display_roundtrip(g_display);

    if (g_compositor == NULL || g_shm == NULL || g_layer_shell == NULL || g_num_outputs == 0) {
        WaylandCleanup();
        return 0;
    }

    return 1;
}

void
WaylandCleanup(void)
{
    DestroyToySurface();
    DestroyLayerSurface();

    for (int i = 0; i < SHM_SLOTS; i++) {
        DestroyShmSlot(&g_slots[i]);
        DestroyShmSlot(&g_toy_slots[i]);
    }

    for (int i = 0; i < g_num_outputs; i++) {
        if (g_outputs[i].xdg_output != NULL) {
            zxdg_output_v1_destroy(g_outputs[i].xdg_output);
        }
        if (g_outputs[i].output != NULL) {
            wl_output_destroy(g_outputs[i].output);
        }
    }
    g_num_outputs = 0;

    if (g_xdg_output_mgr != NULL) {
        zxdg_output_manager_v1_destroy(g_xdg_output_mgr);
        g_xdg_output_mgr = NULL;
    }
    if (g_layer_shell != NULL) {
        zwlr_layer_shell_v1_destroy(g_layer_shell);
        g_layer_shell = NULL;
    }
    if (g_shm != NULL) {
        wl_shm_destroy(g_shm);
        g_shm = NULL;
    }
    if (g_compositor != NULL) {
        wl_compositor_destroy(g_compositor);
        g_compositor = NULL;
    }
    if (g_registry != NULL) {
        wl_registry_destroy(g_registry);
        g_registry = NULL;
    }
    if (g_display != NULL) {
        wl_display_disconnect(g_display);
        g_display = NULL;
    }
}

int
WaylandGetFd(void)
{
    return g_display != NULL ? wl_display_get_fd(g_display) : -1;
}

int
WaylandPreparePoll(void)
{
    if (g_display == NULL) {
        return 0;
    }
    while (wl_display_prepare_read(g_display) != 0) {
        if (wl_display_dispatch_pending(g_display) < 0) {
            return 0;
        }
    }
    g_prepare_read_active = 1;
    wl_display_flush(g_display);
    return 1;
}

int
WaylandFinishPoll(short revents)
{
    if (g_display == NULL) {
        return 0;
    }
    if (g_prepare_read_active) {
        g_prepare_read_active = 0;
        if (revents & POLLIN) {
            if (wl_display_read_events(g_display) < 0) {
                return 0;
            }
        } else {
            wl_display_cancel_read(g_display);
        }
    }
    if (revents & (POLLERR | POLLHUP)) {
        return 0;
    }
    if (wl_display_dispatch_pending(g_display) < 0) {
        return 0;
    }
    return wl_display_get_error(g_display) == 0 ? 1 : 0;
}

int
WaylandGetMonitors(WaylandMonitorInfo *out, int maxOut,
                   int *minX, int *minY, int *maxX, int *maxY)
{
    int count = 0;
    int lx0 = 0, ly0 = 0, lx1 = 0, ly1 = 0;
    int first = 1;

    for (int i = 0; i < g_num_outputs && count < maxOut; i++) {
        WlOutputEntry *o = &g_outputs[i];
        if (o->width <= 0 || o->height <= 0) {
            continue;
        }
        snprintf(out[count].name, sizeof(out[count].name), "%s", o->name);
        out[count].x = o->x;
        out[count].y = o->y;
        out[count].width = o->width;
        out[count].height = o->height;
        out[count].scale = o->scale;
        count++;

        if (first) {
            lx0 = o->x;
            ly0 = o->y;
            lx1 = o->x + o->width;
            ly1 = o->y + o->height;
            first = 0;
        } else {
            if (o->x < lx0) lx0 = o->x;
            if (o->y < ly0) ly0 = o->y;
            if (o->x + o->width > lx1) lx1 = o->x + o->width;
            if (o->y + o->height > ly1) ly1 = o->y + o->height;
        }
    }

    if (minX) *minX = lx0;
    if (minY) *minY = ly0;
    if (maxX) *maxX = lx1;
    if (maxY) *maxY = ly1;

    g_outputs_dirty = 0;
    return count;
}

int
WaylandMonitorsDirty(void)
{
    return g_outputs_dirty;
}

void
WaylandDrawFrame(int x, int y, const char *pixelBits, const char *maskBits, uint8_t alpha)
{
    int logicalW = SPRITE_BASE_W * g_scale_factor;
    int logicalH = SPRITE_BASE_H * g_scale_factor;
    WlOutputEntry *target = PickOutputForPoint(x + logicalW / 2, y + logicalH / 2);
    if (target == NULL) {
        return;
    }

    g_pending_x = x;
    g_pending_y = y;
    g_pending_pixel_bits = pixelBits;
    g_pending_mask_bits = maskBits;
    g_pending_alpha = alpha;
    g_has_pending_frame = 1;

    int localX = x - target->x;
    int localY = y - target->y;
    if (localX < 0) localX = 0;
    if (localY < 0) localY = 0;

    if (!EnsureLayerSurfaceOnOutput(target, localX, localY)) {
        return;
    }
    if (g_configured) {
        CommitCurrentFrame(x, y, pixelBits, maskBits, alpha);
    }
}

void
WaylandHide(void)
{
    WaylandHideToy();
    g_has_pending_frame = 0;
    if (g_layer_surface != NULL || g_surface != NULL) {
        DestroyLayerSurface();
        if (g_display != NULL) {
            wl_display_flush(g_display);
        }
    }
}

void
WaylandDrawToy(int x, int y, const uint32_t *argbPixels,
               int baseW, int baseH, uint8_t globalAlpha, uint32_t frameVersion)
{
    if (argbPixels == NULL || baseW <= 0 || baseH <= 0 || g_display == NULL) {
        return;
    }
    int logicalW = baseW * g_scale_factor;
    int logicalH = baseH * g_scale_factor;
    WlOutputEntry *target = PickOutputForPoint(x + logicalW / 2, y + logicalH / 2);
    if (target == NULL) {
        return;
    }

    g_toy_pending_x = x;
    g_toy_pending_y = y;
    g_toy_pending_pixels = argbPixels;
    g_toy_pending_w = baseW;
    g_toy_pending_h = baseH;
    g_toy_pending_alpha = globalAlpha;
    g_toy_pending_version = frameVersion;
    g_toy_has_pending = 1;

    int localX = x - target->x;
    int localY = y - target->y;
    if (localX < 0) localX = 0;
    if (localY < 0) localY = 0;

    if (!EnsureToySurfaceOnOutput(target, localX, localY, logicalW, logicalH)) {
        return;
    }
    if (g_toy_configured) {
        CommitToyFrame(x, y, argbPixels, baseW, baseH, globalAlpha, frameVersion);
    }
}

void
WaylandHideToy(void)
{
    g_toy_has_pending = 0;
    if (g_toy_layer_surface != NULL || g_toy_surface != NULL) {
        DestroyToySurface();
        if (g_display != NULL) {
            wl_display_flush(g_display);
        }
    }
}
