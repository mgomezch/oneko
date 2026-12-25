#ifndef ONEKO_MIND_H
#define ONEKO_MIND_H

typedef enum {
    MIND_NAPPING = 0,
    MIND_CONTENT = 1,
    MIND_CURIOUS = 2,
    MIND_PLAYFUL = 3,
    MIND_ATTENTION = 4,
    MIND_NERVOUS = 5,
    MIND_EXPLORING = 6,
    MIND_ZOOMIES = 7
} MindMood;

typedef enum {
    MIND_STIM_PET = 0,
    MIND_STIM_PLAY = 1,
    MIND_STIM_STARTLE = 2,
    MIND_STIM_ZOOMIES = 3
} MindStimulus;

typedef struct {
    int enabled;
    double playfulness;   /* 0.0 .. 1.0 */
    double boldness;      /* 0.0 .. 1.0 */
    double sociability;   /* 0.0 .. 1.0 */
    double energetic;     /* 0.0 .. 1.0: slows drain, speeds nap recovery, raises awake ratio */
} MindConfig;

typedef struct {
    int cursorX;
    int cursorY;
    int catX;
    int catY;
    int catW;
    int catH;
    double cursorDist;
    int minDistance;
    int maxDistance;
    int maxDistanceMode;  /* 0=off, 1=comfort, 2=attention, 3=leash */
    int isMoving;
    int isSleeping;
    int isGrooming;
    int isHidden;
    int touchedCat;
    int activeWindowChanged;
    int nearWall;
    int zoomiesAllowed;
    int zoomiesMinSec;
    int zoomiesMaxSec;
    int zoomiesDurationSec;
    int wanderAllowed;
    int toyActive;
    double toyDist;
    double toySpeed;
    int toyHitByCursor;
    int toyHitByCat;
    int toyJustSpawned;
    const char *toyName;
} MindPercept;

typedef struct {
    MindMood mood;
    double speedMult;
    double tempoMult;
    int extraMinDist;
    int stalkPause;
    int playOrbitDir;      /* -1, 0, +1 */
    int wantAttention;
    int wantExplore;
    int wantZoomies;
    int wantSleep;
    int wakeFromSleep;
    int wantGroom;         /* 1=grooming drive wants wash/scratch; 0=sit calmly */
    int alertTrigger;      /* 1=genuine startle/novelty transition worthy of Alert pose */
    int wantPlayToy;       /* 0=ignore, 1=curious stalk/tap, 2=enthusiastic chase & bat */
    int toyAimCursor;      /* 1=nudge toy toward cursor to invite play */
} MindDirective;

typedef struct {
    MindConfig cfg;

    /* Continuous internal drives in [0.0, 1.0] */
    double energy;
    double arousal;
    double curiosity;
    double nervousness;
    double attentionNeed;
    double boredom;
    double trust;
    double grooming;

    /* Current mood & timers */
    MindMood mood;
    int groomingActive;
    int wasSleeping;
    double moodElapsedSec;
    double timeSinceZoomiesSec;
    double timeSinceInteractionSec;

    /* Short-term sensory history */
    int havePrevCursor;
    int prevCursorX;
    int prevCursorY;
    double prevCursorDist;
    double prevVx;
    double prevVy;
    double wiggleScore;
    double stalkPhaseSec;
    int playOrbitSign;
    double playOrbitSwitchSec;
    double petCooldownSec;
    double toyInterestSec;
    int playingWithToy;
    char lastToyName[16];
    char thought[128];
} MindState;

void MindInit(MindState *m);
void MindSetConfig(MindState *m, int enabled, int playfulnessPct, int boldnessPct, int sociabilityPct, int energeticPct);
void MindApplyStimulus(MindState *m, MindStimulus stim);
MindDirective MindUpdate(MindState *m, const MindPercept *p, double dtSec);
const char *MindMoodName(MindMood mood);
void MindFormatStatus(const MindState *m, char *buf, unsigned long bufSize);

#endif /* ONEKO_MIND_H */
