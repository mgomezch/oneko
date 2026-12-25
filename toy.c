#include "toy.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static double
ClampD(double v, double lo, double hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static double
RandUnit(void)
{
    return (double)rand() / ((double)RAND_MAX + 1.0);
}

/* --- 16x16 pixel-art sprite tables (built lazily once into straight ARGB) --- */

static uint32_t g_sprites[TOY_TYPE_COUNT][4][TOY_BASE_SIZE * TOY_BASE_SIZE];
static int g_sprites_built = 0;

static void
BuildSpriteFromAscii(uint32_t *dst, const char *rows[16],
                     const uint32_t *palette, int flipX)
{
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            int sx = flipX ? (15 - x) : x;
            unsigned char ch = (unsigned char)rows[y][sx];
            dst[y * 16 + x] = palette[ch];
        }
    }
}

static void
EnsureToySprites(void)
{
    if (g_sprites_built) {
        return;
    }

    uint32_t pal[128];
    memset(pal, 0, sizeof(pal));
    pal['.'] = 0x00000000u; /* transparent */
    pal['K'] = 0xFF1A1A24u; /* crisp dark outline */

    /* Bouncy rubber ball palette */
    pal['R'] = 0xFFE63946u; /* coral red */
    pal['D'] = 0xFFB5172Cu; /* deep red shadow */
    pal['W'] = 0xFFFFF8E8u; /* cream stripe */
    pal['H'] = 0xFFFFFFFFu; /* bright specular highlight */
    pal['Y'] = 0xFFFFD166u; /* warm gold accent */

    /* Ball frames: 4 stripe orientations so it visibly rolls */
    static const char *ball0[16] = {
        "................",
        ".....KKKKKK.....",
        "...KKRRRRRRKK...",
        "..KRRHHRWWWRRK..",
        ".KRRHHWRRWWWRRK.",
        ".KRRRWRRRRWWDRK.",
        "KRRRRWRRRRRWDDRK",
        "KRRRRWRRRRRWDDRK",
        "KRRRWWRRRRRDDDRK",
        "KRRWWWRRRRDDDDDK",
        ".KWWWRRRRRDDDDK.",
        ".KRWWRRRRDDDDDK.",
        "..KRRRRRDDDDDK..",
        "...KKDDDDDDKK...",
        ".....KKKKKK.....",
        "................",
    };
    static const char *ball1[16] = {
        "................",
        ".....KKKKKK.....",
        "...KKRRWWWRKK...",
        "..KRRHHWWWWWRK..",
        ".KRRHHWRRRRWWKK.",
        ".KRRRRRRRRRRWDK.",
        "KRRRRRRRRRRRRDDK",
        "KRRRRRRRRRRRRDDK",
        "KRRRRRRRRRRDDDDK",
        "KWRRRRRRRRDDDDDK",
        ".KWWWRRRRDDDDDK.",
        ".KWWWWWWDDDDDDK.",
        "..KRRWWWWDDDDK..",
        "...KKDDDDDDKK...",
        ".....KKKKKK.....",
        "................",
    };
    static const char *ball2[16] = {
        "................",
        ".....KKKKKK.....",
        "...KKRRRRRRKK...",
        "..KRRHHRRRRRRK..",
        ".KRRHHRRRRRRRRK.",
        ".KWWWRRRRRRRDDK.",
        "KWWWWWWWRRRDDDDK",
        "KRRRRWWWWWWDDDDK",
        "KRRRRRRRWWWWDDDK",
        "KRRRRRRRRRWWDDDK",
        ".KRRRRRRRRDDDDK.",
        ".KRRRRRRRDDDDDK.",
        "..KRRRRRDDDDDK..",
        "...KKDDDDDDKK...",
        ".....KKKKKK.....",
        "................",
    };
    static const char *ball3[16] = {
        "................",
        ".....KKKKKK.....",
        "...KKWWRRRRKK...",
        "..KWWWHRRRRRRK..",
        ".KRRWWWRRRRRRRK.",
        ".KRRRWWWRRRRDDK.",
        "KRRRRRWWWRRDDDDK",
        "KRRRRRRWWWRDDDDK",
        "KRRRRRRRWWDDDDDK",
        "KRRRRRRRRWWDDDDK",
        ".KRRRRRRRRWDDDK.",
        ".KRRRRRRRRDDDDK.",
        "..KRRRRRDDDDDK..",
        "...KKDDDDDDKK...",
        ".....KKKKKK.....",
        "................",
    };

    BuildSpriteFromAscii(g_sprites[TOY_BALL][0], ball0, pal, 0);
    BuildSpriteFromAscii(g_sprites[TOY_BALL][1], ball1, pal, 0);
    BuildSpriteFromAscii(g_sprites[TOY_BALL][2], ball2, pal, 0);
    BuildSpriteFromAscii(g_sprites[TOY_BALL][3], ball3, pal, 0);

    /* Yarn ball palette (vibrant teal/turquoise with lighter wrap threads & little tail) */
    pal['T'] = 0xFF2EC4B6u; /* bright teal yarn */
    pal['L'] = 0xFF80EDDFu; /* light yarn highlight */
    pal['S'] = 0xFF15847Au; /* deep teal thread groove */
    pal['M'] = 0xFF0E5E57u; /* darkest yarn shadow */

    static const char *yarn0[16] = {
        "................",
        ".....KKKKKK.....",
        "...KKTTLLTTKK...",
        "..KTTLLSSTTLLK..",
        ".KTLSSSTTTLLSSK.",
        ".KLSTTTLLLSSSTK.",
        "KTTSTLLTTTSTTSMK",
        "KTTLLTTSTTTSSMMK",
        "KLSSTTTSTLLSSMMK",
        "KTTSSTLLTTSSMMMK",
        ".KTTLLTSSSMMMMK.",
        ".KSTTTSMMMSMMMK.",
        "..KSSMMMMMMKKK..",
        "...KKMMMMKK.KTLK",
        ".....KKKK....KK.",
        "................",
    };
    static const char *yarn1[16] = {
        "................",
        ".....KKKKKK.....",
        "...KKLLTTTTKK...",
        "..KLLTTSSLLTTK..",
        ".KTTSSLLTTSSLLK.",
        ".KSSLLTTSSLLTSK.",
        "KLLTTSSLLTTSSTSK",
        "KTTSSTLLTTSSTMMK",
        "KSSTLLTTSSMMTMMK",
        "KTTLLSSMMTTMMMMK",
        ".KSSMMTTSSMMMMK.",
        ".KTTSSMMMMMMMK..",
        "..KSSMMMMMMKK...",
        "...KKMMMMKK.KLK.",
        ".....KKKK..KTK..",
        "............K...",
    };
    static const char *yarn2[16] = {
        "................",
        ".....KKKKKK.....",
        "...KKTTSSLLKK...",
        "..KTTLLTTSSLLK..",
        ".KLLTTSSLLTTSSK.",
        ".KTTSSLLTTSSMMK.",
        "KSSLLTTSSLLTSMMK",
        "KLLTTSSLLTTSSMMK",
        "KTTSSLLTTSSMMMMK",
        "KSSLLTTSSMMMMMMK",
        ".KLLTTSSMMMMMMK.",
        ".KTTSSMMMMMMMMK.",
        "..KSSMMMMMMKK...",
        "...KKMMMMKK.....",
        "....KKKKKKLK....",
        "..........KK....",
    };
    static const char *yarn3[16] = {
        "................",
        ".....KKKKKK.....",
        "...KKSSLLTTKK...",
        "..KSSLLTTSSLLK..",
        ".KTTLLSSLLTTSSK.",
        ".KLLTTSSLLTTSMK.",
        "KTTSSLLTTSSLTMMK",
        "KSSLLTTSSLLTMMMK",
        "KLLTTSSLLTTMMMMK",
        "KTTSSLLTTSSMMMMK",
        ".KSSLLTTSSMMMMK.",
        ".KTTSSMMMMMMMK..",
        "..KSSMMMMMMKKK..",
        "...KKMMMMKK.KTK.",
        ".....KKKK....KLK",
        "..............K.",
    };

    BuildSpriteFromAscii(g_sprites[TOY_YARN][0], yarn0, pal, 0);
    BuildSpriteFromAscii(g_sprites[TOY_YARN][1], yarn1, pal, 0);
    BuildSpriteFromAscii(g_sprites[TOY_YARN][2], yarn2, pal, 0);
    BuildSpriteFromAscii(g_sprites[TOY_YARN][3], yarn3, pal, 0);

    /* Wind-up toy mouse palette (faces right in base art; frames 2,3 are flipped left!) */
    pal['G'] = 0xFFB8C0CCu; /* soft gray fur */
    pal['g'] = 0xFF838C9Bu; /* shaded gray */
    pal['P'] = 0xFFFF8FABu; /* pink ears/nose/tail */
    pal['E'] = 0xFF111118u; /* dark button eye */
    pal['h'] = 0xFFF1F5F9u; /* light fur highlight */

    static const char *mouseR0[16] = {
        "................",
        "................",
        "................",
        "........KK......",
        ".......KPPK.....",
        "......KGPGGK....",
        "..KKKKGhhGGGK...",
        ".KGGGGhhhGEGGK..",
        "KKPGGGGGGGGGGPK.",
        "K.KggggggggggKK.",
        "...KKggggggKK...",
        "....KPPKKPPK....",
        "....KK..KK......",
        "................",
        "................",
        "................",
    };
    static const char *mouseR1[16] = {
        "................",
        "................",
        "................",
        "........KK......",
        ".......KPPK.....",
        "......KGPGGK....",
        "..KKKKGhhGGGK...",
        "KKGGGGhhhGEGGK..",
        "K.PGGGGGGGGGGPK.",
        "..KggggggggggKK.",
        "...KKggggggKK...",
        ".....KPPKPPK....",
        ".....KK..KK.....",
        "................",
        "................",
        "................",
    };

    BuildSpriteFromAscii(g_sprites[TOY_MOUSE][0], mouseR0, pal, 0);
    BuildSpriteFromAscii(g_sprites[TOY_MOUSE][1], mouseR1, pal, 0);
    BuildSpriteFromAscii(g_sprites[TOY_MOUSE][2], mouseR0, pal, 1);
    BuildSpriteFromAscii(g_sprites[TOY_MOUSE][3], mouseR1, pal, 1);

    g_sprites_built = 1;
}

static double
ScheduleSpawnInterval(const ToyConfig *cfg, int initial)
{
    int lo = cfg->minIntervalSec > 10 ? cfg->minIntervalSec : 10;
    int hi = cfg->maxIntervalSec >= lo ? cfg->maxIntervalSec : lo;
    double span = (double)(hi - lo);
    double sec = (double)lo + RandUnit() * span;
    if (initial) {
        sec *= (0.45 + 0.25 * RandUnit());
        if (sec < 15.0) sec = 15.0;
    }
    return sec;
}

static void
ToyPhysicsParams(ToyType type, double *restitution, double *drag)
{
    switch (type) {
    case TOY_BALL:
        *restitution = 0.86;
        *drag = 0.58;
        break;
    case TOY_YARN:
        *restitution = 0.72;
        *drag = 0.90;
        break;
    case TOY_MOUSE:
        *restitution = 0.68;
        *drag = 1.15;
        break;
    default:
        *restitution = 0.80;
        *drag = 0.75;
        break;
    }
}

void
ToyInit(ToyState *t)
{
    EnsureToySprites();
    memset(t, 0, sizeof(*t));
    t->cfg.enabled = 1;
    t->cfg.minIntervalSec = 240;  /* 4 min */
    t->cfg.maxIntervalSec = 720;  /* 12 min */
    t->cfg.lifetimeSec = 90;
    t->facingRight = 1;
    t->spawnCountdownSec = ScheduleSpawnInterval(&t->cfg, 1);
}

void
ToySetConfig(ToyState *t, int enabled, int minSec, int maxSec, int lifetimeSec)
{
    if (minSec < 10) minSec = 10;
    if (minSec > 86400) minSec = 86400;
    if (maxSec < minSec) maxSec = minSec;
    if (maxSec > 86400) maxSec = 86400;
    if (lifetimeSec < 10) lifetimeSec = 10;
    if (lifetimeSec > 3600) lifetimeSec = 3600;

    int wasEnabled = t->cfg.enabled;
    t->cfg.enabled = enabled ? 1 : 0;
    t->cfg.minIntervalSec = minSec;
    t->cfg.maxIntervalSec = maxSec;
    t->cfg.lifetimeSec = lifetimeSec;

    if (!t->cfg.enabled) {
        ToyClear(t);
    } else if (!wasEnabled || t->spawnCountdownSec > (double)maxSec) {
        t->spawnCountdownSec = ScheduleSpawnInterval(&t->cfg, 0);
    }
}

const char *
ToyTypeName(ToyType type)
{
    switch (type) {
    case TOY_BALL:  return "ball";
    case TOY_YARN:  return "yarn";
    case TOY_MOUSE: return "mouse";
    default:        return "ball";
    }
}

int
ToyParseType(const char *name, ToyType *outType)
{
    if (name == NULL || name[0] == '\0') return 0;
    if (strcasecmp(name, "ball") == 0) {
        *outType = TOY_BALL;
        return 1;
    }
    if (strcasecmp(name, "yarn") == 0) {
        *outType = TOY_YARN;
        return 1;
    }
    if (strcasecmp(name, "mouse") == 0) {
        *outType = TOY_MOUSE;
        return 1;
    }
    return 0;
}

void
ToyClear(ToyState *t)
{
    t->active = 0;
    t->vx = 0.0;
    t->vy = 0.0;
    t->ageSec = 0.0;
    t->idleSec = 0.0;
    t->justHitByCursor = 0;
    t->justHitByCat = 0;
    t->justSpawned = 0;
    t->spawnCountdownSec = ScheduleSpawnInterval(&t->cfg, 0);
}

void
ToySpawn(ToyState *t, int typeOrRandom,
         int catX, int catY, int catW, int catH,
         int cursorX, int cursorY, int fromCursor,
         int scaleFactor, int deskMinX, int deskMinY, int deskMaxX, int deskMaxY)
{
    EnsureToySprites();
    int size = TOY_BASE_SIZE * (scaleFactor > 0 ? scaleFactor : 1);
    double maxX = (double)(deskMaxX - size);
    double maxY = (double)(deskMaxY - size);
    if (maxX < (double)deskMinX) maxX = (double)deskMinX;
    if (maxY < (double)deskMinY) maxY = (double)deskMinY;

    ToyType chosen;
    if (typeOrRandom >= 0 && typeOrRandom < TOY_TYPE_COUNT) {
        chosen = (ToyType)typeOrRandom;
    } else {
        chosen = (ToyType)(rand() % TOY_TYPE_COUNT);
    }

    double sx, sy, vx, vy;
    double catCx = (double)catX + (double)catW * 0.5;
    double catCy = (double)catY + (double)catH * 0.5;

    if (fromCursor) {
        /* Toss playfully from near the cursor toward the cat's general side of the screen */
        double dx = catCx - (double)cursorX;
        double dy = catCy - (double)cursorY;
        double len = hypot(dx, dy);
        double ang;
        if (len > 20.0) {
            ang = atan2(dy, dx) + (RandUnit() - 0.5) * 0.65;
        } else {
            ang = RandUnit() * 2.0 * M_PI;
        }
        double offset = (double)size * 1.1;
        sx = (double)cursorX + cos(ang) * offset - (double)size * 0.5;
        sy = (double)cursorY + sin(ang) * offset - (double)size * 0.5;
        double speed = 360.0 + RandUnit() * 220.0;
        vx = cos(ang) * speed;
        vy = sin(ang) * speed;
    } else {
        /* Cat "discovers" a toy nearby and nudges it out into view */
        double deskCx = 0.5 * (double)(deskMinX + deskMaxX);
        double deskCy = 0.5 * (double)(deskMinY + deskMaxY);
        double toCenterAng = atan2(deskCy - catCy, deskCx - catCx);
        double ang = toCenterAng + (RandUnit() - 0.5) * 1.4;
        double dist = (double)(catW > size ? catW : size) * 0.85;
        sx = catCx + cos(ang) * dist - (double)size * 0.5;
        sy = catCy + sin(ang) * dist - (double)size * 0.5;
        double speed = 170.0 + RandUnit() * 140.0;
        vx = cos(ang) * speed;
        vy = sin(ang) * speed;
    }

    t->active = 1;
    t->type = chosen;
    t->x = ClampD(sx, (double)deskMinX, maxX);
    t->y = ClampD(sy, (double)deskMinY, maxY);
    t->vx = vx;
    t->vy = vy;
    t->facingRight = (vx >= 0.0) ? 1 : 0;
    t->spinPhase = 0.0;
    t->frameIdx = (chosen == TOY_MOUSE && !t->facingRight) ? 2 : 0;
    t->frameVersion++;
    t->ageSec = 0.0;
    t->idleSec = 0.0;
    t->cursorHitCooldown = fromCursor ? 0.28 : 0.12;
    t->catHitCooldown = fromCursor ? 0.15 : 0.45;
    t->cursorHits = 0;
    t->catHits = 0;
    t->justHitByCursor = 0;
    t->justHitByCat = 0;
    t->justSpawned = 1;
}

static double
PointToSegmentDistSq(double px, double py,
                     double ax, double ay, double bx, double by,
                     double *outClosestX, double *outClosestY)
{
    double abx = bx - ax;
    double aby = by - ay;
    double abLenSq = abx * abx + aby * aby;
    double u = 0.0;
    if (abLenSq > 1e-6) {
        u = ((px - ax) * abx + (py - ay) * aby) / abLenSq;
        u = ClampD(u, 0.0, 1.0);
    }
    double cx = ax + u * abx;
    double cy = ay + u * aby;
    if (outClosestX) *outClosestX = cx;
    if (outClosestY) *outClosestY = cy;
    double dx = px - cx;
    double dy = py - cy;
    return dx * dx + dy * dy;
}

int
ToyProcessCursor(ToyState *t,
                 int prevX, int prevY, int curX, int curY,
                 double dtSec, int scaleFactor,
                 int deskMinX, int deskMinY, int deskMaxX, int deskMaxY)
{
    double dt = ClampD(dtSec, 0.004, 0.25);
    double dx = (double)(curX - prevX);
    double dy = (double)(curY - prevY);
    double segLen = hypot(dx, dy);

    if (t->haveCursor && segLen > 0.5) {
        double instVx = dx / dt;
        double instVy = dy / dt;
        /* Exponential smoothing so brief 1-sample bursts stay accurate and responsive */
        t->smoothCursorVx = t->smoothCursorVx * 0.45 + instVx * 0.55;
        t->smoothCursorVy = t->smoothCursorVy * 0.45 + instVy * 0.55;
    } else if (!t->haveCursor) {
        t->smoothCursorVx = 0.0;
        t->smoothCursorVy = 0.0;
    }
    t->haveCursor = 1;
    t->lastCursorX = (double)curX;
    t->lastCursorY = (double)curY;

    if (!t->active || t->cursorHitCooldown > 0.0 || segLen < 1.0) {
        return 0;
    }

    int size = TOY_BASE_SIZE * (scaleFactor > 0 ? scaleFactor : 1);
    double radius = (double)size * 0.5;
    double cx = t->x + radius;
    double cy = t->y + radius;
    double hitR = radius + 8.0;

    double closestX = 0.0, closestY = 0.0;
    double distSq = PointToSegmentDistSq(cx, cy,
                                         (double)prevX, (double)prevY,
                                         (double)curX, (double)curY,
                                         &closestX, &closestY);
    if (distSq > hitR * hitR) {
        return 0;
    }

    /* Compute launch direction: mostly cursor travel direction blended with impact normal */
    double dirX = dx / segLen;
    double dirY = dy / segLen;
    double normX = cx - closestX;
    double normY = cy - closestY;
    double normLen = hypot(normX, normY);
    if (normLen > 1e-4) {
        normX /= normLen;
        normY /= normLen;
    } else {
        normX = dirX;
        normY = dirY;
    }

    double ux = 0.78 * dirX + 0.22 * normX;
    double uy = 0.78 * dirY + 0.22 * normY;
    double uLen = hypot(ux, uy);
    if (uLen > 1e-4) {
        ux /= uLen;
        uy /= uLen;
    } else {
        ux = dirX;
        uy = dirY;
    }

    double instSpeed = segLen / dt;
    double smoothSpeed = hypot(t->smoothCursorVx, t->smoothCursorVy);
    double effCursorSpeed = instSpeed > smoothSpeed ? instSpeed : smoothSpeed;
    double launchSpeed = ClampD(effCursorSpeed * 0.88, 260.0, 1750.0);

    t->vx = ux * launchSpeed;
    t->vy = uy * launchSpeed;

    /* Nudge slightly out of deep overlap so it doesn't visually stick under cursor */
    double dist = sqrt(distSq);
    if (dist < radius * 0.75) {
        double push = (radius * 0.85 - dist);
        double maxX = (double)(deskMaxX - size);
        double maxY = (double)(deskMaxY - size);
        if (maxX < (double)deskMinX) maxX = (double)deskMinX;
        if (maxY < (double)deskMinY) maxY = (double)deskMinY;
        t->x = ClampD(t->x + ux * push, (double)deskMinX, maxX);
        t->y = ClampD(t->y + uy * push, (double)deskMinY, maxY);
    }

    if (fabs(t->vx) > 5.0) {
        t->facingRight = (t->vx >= 0.0) ? 1 : 0;
    }
    t->cursorHitCooldown = 0.11;
    t->idleSec = 0.0;
    t->cursorHits++;
    t->justHitByCursor = 1;
    return 1;
}

int
ToyProcessCatContact(ToyState *t,
                     int catX, int catY, int catW, int catH,
                     double catVx, double catVy,
                     int cursorX, int cursorY,
                     int aimTowardCursor, int playStrength,
                     int scaleFactor)
{
    if (!t->active || t->catHitCooldown > 0.0) {
        return 0;
    }

    int size = TOY_BASE_SIZE * (scaleFactor > 0 ? scaleFactor : 1);
    double toyR = (double)size * 0.5;
    double toyCx = t->x + toyR;
    double toyCy = t->y + toyR;

    double catCx = (double)catX + (double)catW * 0.5;
    double catCy = (double)catY + (double)catH * 0.58;
    double catR = (double)(catW < catH ? catW : catH) * 0.36;

    double dx = toyCx - catCx;
    double dy = toyCy - catCy;
    double dist = hypot(dx, dy);
    if (dist > catR + toyR + 4.0) {
        return 0;
    }

    double baseAng;
    double catSpd = hypot(catVx, catVy);
    if (aimTowardCursor) {
        baseAng = atan2((double)cursorY - toyCy, (double)cursorX - toyCx)
                + (RandUnit() - 0.5) * 0.45;
    } else if (catSpd > 20.0) {
        baseAng = atan2(catVy, catVx) + (RandUnit() - 0.5) * 0.95;
    } else if (dist > 1e-4) {
        baseAng = atan2(dy, dx) + (RandUnit() - 0.5) * 0.85;
    } else {
        baseAng = RandUnit() * 2.0 * M_PI;
    }

    double batSpeed;
    if (playStrength >= 2) {
        batSpeed = 520.0 + RandUnit() * 340.0;
    } else if (playStrength == 1) {
        batSpeed = 250.0 + RandUnit() * 190.0;
    } else {
        batSpeed = 200.0 + RandUnit() * 150.0;
    }

    t->vx = cos(baseAng) * batSpeed;
    t->vy = sin(baseAng) * batSpeed;
    if (fabs(t->vx) > 5.0) {
        t->facingRight = (t->vx >= 0.0) ? 1 : 0;
    }
    t->catHitCooldown = (playStrength >= 2) ? 0.34 : 0.48;
    t->idleSec = 0.0;
    t->catHits++;
    t->justHitByCat = 1;
    return 1;
}

int
ToyUpdate(ToyState *t, double dtSec, int scaleFactor,
          int deskMinX, int deskMinY, int deskMaxX, int deskMaxY)
{
    double dt = ClampD(dtSec, 0.002, 0.25);

    /* Gently decay smoothed cursor velocity when idle */
    double cDecay = exp(-10.0 * dt);
    t->smoothCursorVx *= cDecay;
    t->smoothCursorVy *= cDecay;

    if (!t->active) {
        return 0;
    }

    if (t->cursorHitCooldown > 0.0) {
        t->cursorHitCooldown -= dt;
        if (t->cursorHitCooldown < 0.0) t->cursorHitCooldown = 0.0;
    }
    if (t->catHitCooldown > 0.0) {
        t->catHitCooldown -= dt;
        if (t->catHitCooldown < 0.0) t->catHitCooldown = 0.0;
    }

    int size = TOY_BASE_SIZE * (scaleFactor > 0 ? scaleFactor : 1);
    double minX = (double)deskMinX;
    double minY = (double)deskMinY;
    double maxX = (double)(deskMaxX - size);
    double maxY = (double)(deskMaxY - size);
    if (maxX < minX) maxX = minX;
    if (maxY < minY) maxY = minY;

    double restitution, drag;
    ToyPhysicsParams(t->type, &restitution, &drag);

    t->x += t->vx * dt;
    t->y += t->vy * dt;

    /* Elastic wall bounces */
    if (t->x < minX) {
        t->x = minX;
        t->vx = fabs(t->vx) * restitution;
    } else if (t->x > maxX) {
        t->x = maxX;
        t->vx = -fabs(t->vx) * restitution;
    }
    if (t->y < minY) {
        t->y = minY;
        t->vy = fabs(t->vy) * restitution;
    } else if (t->y > maxY) {
        t->y = maxY;
        t->vy = -fabs(t->vy) * restitution;
    }

    /* Smooth rolling drag */
    double vDecay = exp(-drag * dt);
    t->vx *= vDecay;
    t->vy *= vDecay;

    double speed = hypot(t->vx, t->vy);
    if (speed < 14.0) {
        t->vx = 0.0;
        t->vy = 0.0;
        speed = 0.0;
    }

    if (fabs(t->vx) > 5.0) {
        t->facingRight = (t->vx >= 0.0) ? 1 : 0;
    }

    /* Advance rolling / scuttling sprite frame */
    int newFrame = t->frameIdx;
    if (speed > 0.0) {
        double stride = (double)size * 0.42;
        if (stride < 8.0) stride = 8.0;
        double dirSign = (t->vx >= 0.0) ? 1.0 : -1.0;
        t->spinPhase += (speed * dt / stride) * dirSign;
        if (t->type == TOY_MOUSE) {
            int step = ((int)floor(fabs(t->spinPhase))) & 1;
            newFrame = (t->facingRight ? 0 : 2) + step;
        } else {
            int idx = ((int)floor(t->spinPhase)) % 4;
            if (idx < 0) idx += 4;
            newFrame = idx;
        }
    } else if (t->type == TOY_MOUSE) {
        newFrame = t->facingRight ? 0 : 2;
    }

    if (newFrame != t->frameIdx) {
        t->frameIdx = newFrame;
        t->frameVersion++;
    }

    /* Age & linger expiry */
    t->ageSec += dt;
    if (speed > 28.0) {
        /* Active rolling slows idle expiration dramatically */
        t->idleSec += dt * 0.2;
    } else {
        t->idleSec += dt;
    }

    double maxTotal = (double)t->cfg.lifetimeSec * 2.5;
    if (maxTotal < (double)t->cfg.lifetimeSec + 60.0) {
        maxTotal = (double)t->cfg.lifetimeSec + 60.0;
    }
    if (t->idleSec >= (double)t->cfg.lifetimeSec || t->ageSec >= maxTotal) {
        ToyClear(t);
        return 0;
    }

    return 1;
}

int
ToyTickSpawnTimer(ToyState *t, double dtSec, int allowSpawn)
{
    if (!t->cfg.enabled || t->active || !allowSpawn) {
        return 0;
    }
    t->spawnCountdownSec -= ClampD(dtSec, 0.002, 0.5);
    if (t->spawnCountdownSec <= 0.0) {
        t->spawnCountdownSec = ScheduleSpawnInterval(&t->cfg, 0);
        return 1;
    }
    return 0;
}

void
ToyGetCenter(const ToyState *t, int scaleFactor, double *cx, double *cy)
{
    int size = TOY_BASE_SIZE * (scaleFactor > 0 ? scaleFactor : 1);
    if (cx) *cx = t->x + (double)size * 0.5;
    if (cy) *cy = t->y + (double)size * 0.5;
}

double
ToyGetSpeed(const ToyState *t)
{
    return hypot(t->vx, t->vy);
}

int
ToyIsMoving(const ToyState *t)
{
    return t->active && (t->vx != 0.0 || t->vy != 0.0);
}

double
ToyGetRemainingSec(const ToyState *t)
{
    if (!t->active) return 0.0;
    double idleRem = (double)t->cfg.lifetimeSec - t->idleSec;
    double maxTotal = (double)t->cfg.lifetimeSec * 2.5;
    if (maxTotal < (double)t->cfg.lifetimeSec + 60.0) {
        maxTotal = (double)t->cfg.lifetimeSec + 60.0;
    }
    double ageRem = maxTotal - t->ageSec;
    double rem = idleRem < ageRem ? idleRem : ageRem;
    return rem > 0.0 ? rem : 0.0;
}

uint8_t
ToyComputeAlpha(const ToyState *t, uint8_t baseAlpha)
{
    if (!t->active) return 0;
    double rem = ToyGetRemainingSec(t);
    double fade = 1.0;
    if (rem < 2.5) {
        fade = ClampD(rem / 2.5, 0.0, 1.0);
    }
    int a = (int)round((double)baseAlpha * fade);
    if (a < 0) a = 0;
    if (a > 255) a = 255;
    return (uint8_t)a;
}

const uint32_t *
ToyGetSpriteARGB(const ToyState *t)
{
    EnsureToySprites();
    int ti = (int)t->type;
    if (ti < 0 || ti >= TOY_TYPE_COUNT) ti = 0;
    int fi = t->frameIdx;
    if (fi < 0 || fi >= 4) fi = 0;
    return g_sprites[ti][fi];
}

void
ToyFormatStatus(const ToyState *t, int scaleFactor, char *buf, unsigned long bufSize)
{
    if (!t->active) {
        snprintf(buf, bufSize,
                 "enabled=%d active=0 type=none x=0 y=0 vx=0.0 vy=0.0 speed=0.0 ttl=0.0 hits_cat=0 hits_cursor=0\n",
                 t->cfg.enabled);
        return;
    }
    double cx, cy;
    ToyGetCenter(t, scaleFactor, &cx, &cy);
    snprintf(buf, bufSize,
             "enabled=%d active=1 type=%s x=%d y=%d vx=%.1f vy=%.1f speed=%.1f ttl=%.1f hits_cat=%d hits_cursor=%d\n",
             t->cfg.enabled,
             ToyTypeName(t->type),
             (int)round(cx),
             (int)round(cy),
             t->vx,
             t->vy,
             ToyGetSpeed(t),
             ToyGetRemainingSec(t),
             t->catHits,
             t->cursorHits);
}
