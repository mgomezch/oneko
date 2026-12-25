#ifndef ONEKO_WAYLAND_BACKEND_H
#define ONEKO_WAYLAND_BACKEND_H

#include <stdint.h>

typedef struct {
    char name[128];
    int x;
    int y;
    int width;
    int height;
    int scale;
} WaylandMonitorInfo;

/* Initialize Wayland display, registry, outputs, and layer-shell.
 * Returns 1 on success, 0 if Wayland/layer-shell is unavailable. */
int WaylandInit(const char *fgColor, const char *bgColor,
                int reverseVideo, int noShape, int clickThrough,
                int scaleFactor);

/* Clean up all Wayland resources. */
void WaylandCleanup(void);

/* Return the Wayland display file descriptor for poll(). */
int WaylandGetFd(void);

/* Prepare for poll(), flush outgoing requests. Returns 1 if caller may poll,
 * 0 if events were already queued and dispatched. */
int WaylandPreparePoll(void);

/* Complete read after poll() (pass revents from pollfd). Returns 0 if display disconnected. */
int WaylandFinishPoll(short revents);

/* Copy current logical monitors into out[]; returns count and updates desktop bounds. */
int WaylandGetMonitors(WaylandMonitorInfo *out, int maxOut,
                       int *minX, int *minY, int *maxX, int *maxY);

/* Returns 1 if outputs changed since last WaylandGetMonitors() call. */
int WaylandMonitorsDirty(void);

/* Show/move/render a 32x32 1-bit XBM sprite + mask at global logical (x, y) with opacity alpha (0..255). */
void WaylandDrawFrame(int x, int y, const char *pixelBits, const char *maskBits, uint8_t alpha);

/* Hide (unmap) the Wayland layer surface (and toy surface). */
void WaylandHide(void);

/* Show/move/render a baseW x baseH straight-ARGB pixel-art toy at global logical (x, y).
 * Each entry in argbPixels is 0xAARRGGBB (alpha 0 = transparent, 255 = opaque); globalAlpha
 * scales overall opacity (0..255). frameVersion changes whenever pixels should be re-uploaded. */
void WaylandDrawToy(int x, int y, const uint32_t *argbPixels,
                    int baseW, int baseH, uint8_t globalAlpha, uint32_t frameVersion);

/* Hide (unmap) only the toy overlay surface. */
void WaylandHideToy(void);

#endif /* ONEKO_WAYLAND_BACKEND_H */
