#ifndef ONEKO_TOY_H
#define ONEKO_TOY_H

#include <stdint.h>

#define TOY_BASE_SIZE 16

typedef enum {
    TOY_BALL = 0,
    TOY_YARN = 1,
    TOY_MOUSE = 2,
    TOY_TYPE_COUNT = 3
} ToyType;

typedef struct {
    int enabled;
    int minIntervalSec;
    int maxIntervalSec;
    int lifetimeSec;
} ToyConfig;

typedef struct {
    ToyConfig cfg;

    int active;
    ToyType type;
    double x;          /* top-left logical X */
    double y;          /* top-left logical Y */
    double vx;         /* logical px / sec */
    double vy;         /* logical px / sec */
    int facingRight;

    double spinPhase;
    int frameIdx;
    uint32_t frameVersion;

    double ageSec;
    double idleSec;
    double cursorHitCooldown;
    double catHitCooldown;

    int cursorHits;
    int catHits;
    int justHitByCursor;
    int justHitByCat;
    int justSpawned;

    /* Next autonomous spawn countdown (seconds) */
    double spawnCountdownSec;

    /* Smoothed cursor velocity for natural flick launches */
    int haveCursor;
    double lastCursorX;
    double lastCursorY;
    double smoothCursorVx;
    double smoothCursorVy;
} ToyState;

void ToyInit(ToyState *t);
void ToySetConfig(ToyState *t, int enabled, int minSec, int maxSec, int lifetimeSec);
const char *ToyTypeName(ToyType type);
int ToyParseType(const char *name, ToyType *outType);

/* Spawn a toy (type < 0 picks randomly). If fromCursor is nonzero, tosses from cursor toward cat. */
void ToySpawn(ToyState *t, int typeOrRandom,
              int catX, int catY, int catW, int catH,
              int cursorX, int cursorY, int fromCursor,
              int scaleFactor, int deskMinX, int deskMinY, int deskMaxX, int deskMaxY);

void ToyClear(ToyState *t);

/* Feed cursor movement segment; returns 1 if cursor collided and launched the toy. */
int ToyProcessCursor(ToyState *t,
                     int prevX, int prevY, int curX, int curY,
                     double dtSec, int scaleFactor,
                     int deskMinX, int deskMinY, int deskMaxX, int deskMaxY);

/* Check/apply cat paw batting collision. playStrength: 0=accidental, 1=curious tap, 2=vigorous swat.
 * Returns 1 if cat batted the toy. */
int ToyProcessCatContact(ToyState *t,
                         int catX, int catY, int catW, int catH,
                         double catVx, double catVy,
                         int cursorX, int cursorY,
                         int aimTowardCursor, int playStrength,
                         int scaleFactor);

/* Advance toy physics & timers by dtSec. Returns 1 if toy is still active. */
int ToyUpdate(ToyState *t, double dtSec, int scaleFactor,
              int deskMinX, int deskMinY, int deskMaxX, int deskMaxY);

/* Tick autonomous spawn countdown when inactive. Returns 1 when ready to spawn. */
int ToyTickSpawnTimer(ToyState *t, double dtSec, int allowSpawn);

/* Center coordinates & motion helpers */
void ToyGetCenter(const ToyState *t, int scaleFactor, double *cx, double *cy);
double ToyGetSpeed(const ToyState *t);
int ToyIsMoving(const ToyState *t);
double ToyGetRemainingSec(const ToyState *t);
uint8_t ToyComputeAlpha(const ToyState *t, uint8_t baseAlpha);

/* Return pointer to static 16x16 straight-ARGB (0xAARRGGBB) sprite for current frame. */
const uint32_t *ToyGetSpriteARGB(const ToyState *t);

void ToyFormatStatus(const ToyState *t, int scaleFactor, char *buf, unsigned long bufSize);

#endif /* ONEKO_TOY_H */
