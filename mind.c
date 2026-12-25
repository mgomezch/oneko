#include "mind.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static double
Clamp01(double v)
{
    if (v < 0.0) return 0.0;
    if (v > 1.0) return 1.0;
    return v;
}

static double
ClampD(double v, double lo, double hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

const char *
MindMoodName(MindMood mood)
{
    switch (mood) {
    case MIND_NAPPING:   return "napping";
    case MIND_CONTENT:   return "content";
    case MIND_CURIOUS:   return "curious";
    case MIND_PLAYFUL:   return "playful";
    case MIND_ATTENTION: return "attention";
    case MIND_NERVOUS:   return "nervous";
    case MIND_EXPLORING: return "exploring";
    case MIND_ZOOMIES:   return "zoomies";
    default:             return "content";
    }
}

static void
UpdateThoughtText(MindState *m)
{
    const char *toyLabel = m->lastToyName[0] ? m->lastToyName : "toy";
    if (m->playingWithToy >= 2) {
        if (m->mood == MIND_ZOOMIES) {
            snprintf(m->thought, sizeof(m->thought),
                     "ZOOMIES! Batting the %s everywhere!", toyLabel);
            return;
        }
        snprintf(m->thought, sizeof(m->thought),
                 "Playful! Chasing and swatting the %s!", toyLabel);
        return;
    }
    if (m->playingWithToy == 1) {
        if (m->mood == MIND_ATTENTION) {
            snprintf(m->thought, sizeof(m->thought),
                     "Nudging the %s toward you — play with me!", toyLabel);
            return;
        }
        snprintf(m->thought, sizeof(m->thought),
                 "Curious about the %s — stalking it softly", toyLabel);
        return;
    }

    const char *msg = "Relaxing";
    switch (m->mood) {
    case MIND_NAPPING:
        if (m->energy < 0.35) {
            msg = "Fast asleep, recharging energy";
        } else if (m->energy > 0.78) {
            msg = "Well rested — stirring from nap";
        } else {
            msg = "Curled up for a cozy nap";
        }
        break;
    case MIND_CONTENT:
        if (m->groomingActive) {
            msg = "Tidying up fur — grooming calmly";
        } else if (m->trust > 0.75) {
            msg = "Purring happily — sitting right at home";
        } else {
            msg = "Sitting calmly and watching the screen";
        }
        break;
    case MIND_CURIOUS:
        if (m->curiosity > 0.7) {
            msg = "Intrigued — stalking your cursor cautiously";
        } else {
            msg = "Curious — watching from a polite distance";
        }
        break;
    case MIND_PLAYFUL:
        if (m->wiggleScore > 0.45) {
            msg = "Playful! Pouncing after cursor wiggles";
        } else {
            msg = "Excited and ready to play";
        }
        break;
    case MIND_ATTENTION:
        if (m->attentionNeed > 0.75) {
            msg = "Demanding attention — pawing nearby!";
        } else {
            msg = "Hanging around hoping for interaction";
        }
        break;
    case MIND_NERVOUS:
        if (m->nervousness > 0.7) {
            msg = "Startled! Bolting to a safe distance";
        } else {
            msg = "Skittish — keeping a watchful eye out";
        }
        break;
    case MIND_EXPLORING:
        msg = "Restless — patrolling the desktop";
        break;
    case MIND_ZOOMIES:
        msg = "ZOOMIES! Burning off pent-up energy!";
        break;
    }
    snprintf(m->thought, sizeof(m->thought), "%s", msg);
}

void
MindInit(MindState *m)
{
    memset(m, 0, sizeof(*m));
    m->cfg.enabled = 1;
    m->cfg.playfulness = 0.55;
    m->cfg.boldness = 0.55;
    m->cfg.sociability = 0.55;
    m->cfg.energetic = 0.55;

    m->energy = 0.65;
    m->arousal = 0.30;
    m->curiosity = 0.45;
    m->nervousness = 0.08;
    m->attentionNeed = 0.25;
    m->boredom = 0.20;
    m->trust = 0.55;
    m->grooming = 0.22;

    m->mood = MIND_CURIOUS;
    m->playOrbitSign = 1;
    m->timeSinceZoomiesSec = 120.0;
    UpdateThoughtText(m);
}

void
MindSetConfig(MindState *m, int enabled, int playfulnessPct, int boldnessPct, int sociabilityPct, int energeticPct)
{
    m->cfg.enabled = enabled ? 1 : 0;
    m->cfg.playfulness = Clamp01((double)playfulnessPct / 100.0);
    m->cfg.boldness = Clamp01((double)boldnessPct / 100.0);
    m->cfg.sociability = Clamp01((double)sociabilityPct / 100.0);
    m->cfg.energetic = Clamp01((double)energeticPct / 100.0);
}

void
MindApplyStimulus(MindState *m, MindStimulus stim)
{
    switch (stim) {
    case MIND_STIM_PET:
        m->trust = Clamp01(m->trust + 0.12);
        m->nervousness = Clamp01(m->nervousness * 0.45 - 0.15);
        m->attentionNeed = Clamp01(m->attentionNeed - 0.40);
        m->boredom = Clamp01(m->boredom - 0.25);
        m->arousal = Clamp01(m->arousal * 0.75 + 0.10);
        m->grooming = Clamp01(m->grooming + 0.10);
        m->timeSinceInteractionSec = 0.0;
        if (m->mood != MIND_ZOOMIES) {
            m->mood = MIND_CONTENT;
            m->moodElapsedSec = 0.0;
        }
        break;
    case MIND_STIM_PLAY:
        m->wiggleScore = 1.0;
        m->curiosity = Clamp01(m->curiosity + 0.35);
        m->arousal = Clamp01(m->arousal + 0.35);
        m->energy = Clamp01(m->energy + 0.15);
        m->boredom = Clamp01(m->boredom - 0.35);
        m->nervousness = Clamp01(m->nervousness * 0.65 - 0.10);
        m->trust = Clamp01(m->trust + 0.05);
        m->timeSinceInteractionSec = 0.0;
        if (m->mood != MIND_ZOOMIES) {
            m->mood = MIND_PLAYFUL;
            m->moodElapsedSec = 0.0;
        }
        break;
    case MIND_STIM_STARTLE:
        m->nervousness = Clamp01(m->nervousness + 0.75 * (1.25 - 0.65 * m->cfg.boldness));
        m->arousal = Clamp01(m->arousal + 0.45);
        m->curiosity = Clamp01(m->curiosity * 0.35);
        m->trust = Clamp01(m->trust - 0.05);
        m->mood = MIND_NERVOUS;
        m->moodElapsedSec = 0.0;
        break;
    case MIND_STIM_ZOOMIES:
        m->energy = ClampD(m->energy, 0.85, 1.0);
        m->arousal = ClampD(m->arousal, 0.85, 1.0);
        m->nervousness = Clamp01(m->nervousness * 0.3);
        m->boredom = Clamp01(m->boredom * 0.5);
        m->mood = MIND_ZOOMIES;
        m->moodElapsedSec = 0.0;
        m->timeSinceZoomiesSec = 0.0;
        break;
    }
    UpdateThoughtText(m);
}

static MindDirective
DefaultDirective(MindMood mood)
{
    MindDirective d;
    memset(&d, 0, sizeof(d));
    d.mood = mood;
    d.speedMult = 1.0;
    d.tempoMult = 1.0;
    return d;
}

MindDirective
MindUpdate(MindState *m, const MindPercept *p, double dtSec)
{
    MindDirective dir = DefaultDirective(m->mood);
    if (!m->cfg.enabled || p->isHidden) {
        return dir;
    }

    double dt = ClampD(dtSec, 0.01, 0.5);
    m->moodElapsedSec += dt;
    m->timeSinceZoomiesSec += dt;
    m->timeSinceInteractionSec += dt;
    if (m->petCooldownSec > 0.0) {
        m->petCooldownSec -= dt;
        if (m->petCooldownSec < 0.0) m->petCooldownSec = 0.0;
    }

    double playF = 0.55 + 0.90 * m->cfg.playfulness;
    double boldF = 0.55 + 0.90 * m->cfg.boldness;
    double socF  = 0.55 + 0.90 * m->cfg.sociability;
    double ener  = Clamp01(m->cfg.energetic);
    double drainMult    = 2.25 - 1.75 * ener;  /* 2.25x at 0%, 1.29x at 55%, 0.50x at 100% */
    double rechargeMult = 0.25 + 2.00 * ener;  /* 0.25x at 0%, 1.35x at 55%, 2.25x at 100% */
    double wakeEnergyThresh = 0.92 - 0.32 * ener; /* 0.92 at 0%, 0.74 at 55%, 0.60 at 100% */
    double sleepBias = (0.60 - ener) * 0.42;

    /* --- 1. Sensory perception --- */
    double speed = 0.0;
    double approachRate = 0.0;
    double vx = 0.0, vy = 0.0;
    if (m->havePrevCursor) {
        vx = (double)(p->cursorX - m->prevCursorX) / dt;
        vy = (double)(p->cursorY - m->prevCursorY) / dt;
        speed = hypot(vx, vy);
        approachRate = (m->prevCursorDist - p->cursorDist) / dt;

        /* Play-wiggle detection: brisk direction reversals near the cat (dangling a toy!). */
        double prevSpeed = hypot(m->prevVx, m->prevVy);
        double playRange = p->maxDistance > 550 ? (double)p->maxDistance : 550.0;
        if (p->cursorDist <= playRange
            && speed >= 140.0 && speed <= 2200.0
            && prevSpeed >= 120.0) {
            double dot = vx * m->prevVx + vy * m->prevVy;
            if (dot < -0.25 * speed * prevSpeed) {
                m->wiggleScore = Clamp01(m->wiggleScore + 0.34);
                m->timeSinceInteractionSec = 0.0;
            }
        }
    }
    m->prevCursorX = p->cursorX;
    m->prevCursorY = p->cursorY;
    m->prevCursorDist = p->cursorDist;
    m->prevVx = vx;
    m->prevVy = vy;
    m->havePrevCursor = 1;

    /* Decay wiggle score */
    m->wiggleScore = Clamp01(m->wiggleScore - 0.55 * dt);

    /* Threat / startle appraisal */
    double threatRange = (double)(p->minDistance > 0 ? p->minDistance + 220 : 320);
    if (approachRate > 680.0 && p->cursorDist < threatRange) {
        double intensity = Clamp01((approachRate - 680.0) / 1400.0);
        double vuln = (1.30 - 0.75 * m->cfg.boldness) * (1.15 - 0.45 * m->trust);
        if (p->nearWall) vuln *= 1.35;
        m->nervousness = Clamp01(m->nervousness + intensity * vuln * 0.55);
        m->arousal = Clamp01(m->arousal + intensity * 0.35);
        m->curiosity = Clamp01(m->curiosity - intensity * 0.30);
        if (intensity * vuln > 0.30) {
            m->trust = Clamp01(m->trust - 0.015);
        }
        m->timeSinceInteractionSec = 0.0;
    }

    /* Direct touch / petting appraisal */
    if (p->touchedCat && m->petCooldownSec <= 0.0) {
        m->timeSinceInteractionSec = 0.0;
        m->petCooldownSec = 0.22;
        if (speed > 1100.0) {
            /* Fast whip across cat -> mild playful startle */
            double vuln = 1.2 - 0.7 * m->cfg.boldness;
            m->nervousness = Clamp01(m->nervousness + 0.35 * vuln);
            m->arousal = Clamp01(m->arousal + 0.35);
        } else {
            /* Gentle petting -> soothing & affectionate, unless overstimulated! */
            m->trust = Clamp01(m->trust + 0.045);
            m->nervousness = Clamp01(m->nervousness - 0.28);
            m->attentionNeed = Clamp01(m->attentionNeed - 0.32);
            m->boredom = Clamp01(m->boredom - 0.20);
            m->grooming = Clamp01(m->grooming + 0.06);
            if (m->arousal > 0.72 && m->energy > 0.60) {
                /* Overstimulated cat bursts into playful energy! */
                m->arousal = Clamp01(m->arousal + 0.18);
            } else {
                m->arousal = Clamp01(m->arousal - 0.12);
            }
        }
    }

    /* Gentle cursor movement in viewing range sparks curiosity */
    if (speed >= 30.0 && speed <= 650.0 && p->cursorDist < 950.0 && m->nervousness < 0.45) {
        m->curiosity = Clamp01(m->curiosity + 0.045 * dt);
        m->arousal = Clamp01(m->arousal + 0.025 * dt);
        m->boredom = Clamp01(m->boredom - 0.020 * dt);
    }

    /* Play wiggle boosts arousal, curiosity, trust */
    if (m->wiggleScore > 0.35 && m->nervousness < 0.45) {
        m->arousal = Clamp01(m->arousal + 0.18 * m->wiggleScore * dt);
        m->curiosity = Clamp01(m->curiosity + 0.14 * m->wiggleScore * dt);
        m->boredom = Clamp01(m->boredom - 0.20 * m->wiggleScore * dt);
        m->attentionNeed = Clamp01(m->attentionNeed - 0.12 * m->wiggleScore * dt);
        m->trust = Clamp01(m->trust + 0.015 * m->wiggleScore * dt);
    }

    /* Window change = novelty! */
    if (p->activeWindowChanged && !p->isSleeping) {
        m->curiosity = Clamp01(m->curiosity + 0.18);
        m->arousal = Clamp01(m->arousal + 0.06);
        m->boredom = Clamp01(m->boredom - 0.05);
    }

    /* Interactive toy appraisal */
    if (m->toyInterestSec > 0.0) {
        m->toyInterestSec -= dt;
        if (m->toyInterestSec < 0.0) m->toyInterestSec = 0.0;
    }
    if (p->toyActive) {
        if (p->toyName != NULL && p->toyName[0] != '\0') {
            snprintf(m->lastToyName, sizeof(m->lastToyName), "%s", p->toyName);
        }
        if (p->toyJustSpawned) {
            m->toyInterestSec = 6.0;
            m->curiosity = Clamp01(m->curiosity + 0.28);
            m->arousal = Clamp01(m->arousal + 0.14 * playF);
            m->boredom = Clamp01(m->boredom - 0.15);
        }
        if (p->toyHitByCursor) {
            m->toyInterestSec = 8.0;
            m->timeSinceInteractionSec = 0.0;
            m->curiosity = Clamp01(m->curiosity + 0.30);
            m->arousal = Clamp01(m->arousal + 0.24 * playF);
            m->boredom = Clamp01(m->boredom - 0.25);
            m->attentionNeed = Clamp01(m->attentionNeed - 0.15);
            m->trust = Clamp01(m->trust + 0.03);
            if (m->nervousness > 0.60 && p->toyDist < 170.0 && p->toySpeed > 750.0) {
                double vuln = 1.2 - 0.65 * m->cfg.boldness;
                m->nervousness = Clamp01(m->nervousness + 0.14 * vuln);
            } else {
                m->nervousness = Clamp01(m->nervousness - 0.07);
            }
        }
        if (p->toyHitByCat) {
            m->toyInterestSec = 5.0;
            m->boredom = Clamp01(m->boredom - 0.16);
            m->arousal = Clamp01(m->arousal + 0.07);
            m->energy = Clamp01(m->energy - 0.025 * drainMult);
        }
        if (p->toySpeed > 45.0 && m->nervousness < 0.50) {
            m->curiosity = Clamp01(m->curiosity + 0.09 * dt);
            m->arousal = Clamp01(m->arousal + 0.06 * playF * dt);
            m->boredom = Clamp01(m->boredom - 0.05 * dt);
        }
    } else {
        m->toyInterestSec = 0.0;
        m->playingWithToy = 0;
    }

    /* --- 2. Homeostatic drive dynamics --- */
    if (m->mood == MIND_ZOOMIES) {
        double dur = p->zoomiesDurationSec > 3 ? (double)p->zoomiesDurationSec : 15.0;
        double zoomDrain = (0.68 / dur) * (0.65 + 0.35 * drainMult);
        m->energy = Clamp01(m->energy - zoomDrain * dt);
        m->boredom = Clamp01(m->boredom - 0.16 * dt);
        m->arousal = Clamp01(m->arousal - 0.02 * dt);
    } else if (p->isSleeping || m->mood == MIND_NAPPING) {
        m->energy = Clamp01(m->energy + 0.014 * rechargeMult * dt);
        m->arousal = Clamp01(m->arousal - 0.06 * dt);
        m->curiosity = Clamp01(m->curiosity - 0.02 * dt);
        if (m->energy > wakeEnergyThresh) {
            m->boredom = Clamp01(m->boredom + 0.010 * (0.40 + 1.20 * ener) * playF * dt);
        }
    } else if (p->isMoving) {
        double drain = (m->mood == MIND_PLAYFUL || m->mood == MIND_NERVOUS) ? 0.014 : 0.007;
        m->energy = Clamp01(m->energy - drain * drainMult * dt);
        m->boredom = Clamp01(m->boredom - 0.05 * dt);
    } else {
        /* Awake resting: gradually grows drowsy below high activity; top-activity cats hold stamina */
        double restDelta = (ener - 0.78) * 0.007;
        m->energy = Clamp01(m->energy + restDelta * dt);
        if (m->timeSinceInteractionSec > 6.0) {
            m->boredom = Clamp01(m->boredom + 0.013 * (0.55 + 0.90 * ener) * playF * dt);
        }
    }

    /* Arousal relaxes gently toward calm baseline when unstimulated */
    double arousalTarget = (m->mood == MIND_NAPPING) ? 0.10 : 0.24;
    if (m->arousal > arousalTarget && m->mood != MIND_ZOOMIES) {
        double decay = (m->mood == MIND_CONTENT) ? 0.08 : 0.035;
        m->arousal = Clamp01(m->arousal - decay * dt);
    }

    /* Curiosity settles down once close or when nervous */
    if (m->nervousness > 0.45) {
        m->curiosity = Clamp01(m->curiosity - 0.18 * dt);
    } else if (m->mood == MIND_CURIOUS && !p->isMoving) {
        m->curiosity = Clamp01(m->curiosity - 0.04 * dt);
    } else {
        m->curiosity = Clamp01(m->curiosity - 0.012 * dt);
    }

    /* Nervousness decays smoothly when safe */
    double safeFactor = (p->cursorDist >= threatRange * 0.7 || speed < 150.0) ? 1.0 : 0.35;
    m->nervousness = Clamp01(m->nervousness - 0.065 * boldF * (0.6 + 0.6 * m->trust) * safeFactor * dt);

    /* Attention need builds slowly while awake and ignored */
    if (!p->isSleeping && m->timeSinceInteractionSec > 10.0) {
        m->attentionNeed = Clamp01(m->attentionNeed + 0.0065 * socF * dt);
    } else if (m->mood == MIND_CONTENT || m->mood == MIND_PLAYFUL) {
        m->attentionNeed = Clamp01(m->attentionNeed - 0.04 * dt);
    }

    /* Trust slowly drifts toward a gentle baseline over long stretches */
    double trustBaseline = 0.45 + 0.25 * m->cfg.boldness;
    m->trust = Clamp01(m->trust + (trustBaseline - m->trust) * 0.002 * dt);

    /* Grooming need: builds slowly while awake (faster when running/playing or after a nap),
     * and drains cleanly when actually washing/scratching so the cat mostly sits calmly when idle. */
    if (m->wasSleeping && !p->isSleeping) {
        m->grooming = Clamp01(m->grooming + 0.18);
    }
    m->wasSleeping = p->isSleeping ? 1 : 0;

    if (p->isGrooming) {
        m->grooming = Clamp01(m->grooming - 0.12 * dt);
    } else if (!p->isSleeping) {
        double groomRate = 0.0055;
        if (m->mood == MIND_ZOOMIES) {
            groomRate = 0.020;
        } else if (p->isMoving || p->toyHitByCat) {
            groomRate = 0.013;
        }
        m->grooming = Clamp01(m->grooming + groomRate * dt);
    }

    if (m->groomingActive) {
        if (m->grooming <= 0.14 || m->nervousness >= 0.40
            || m->mood == MIND_ZOOMIES || m->mood == MIND_PLAYFUL) {
            m->groomingActive = 0;
        }
    } else {
        if (m->grooming >= 0.62 && m->nervousness < 0.35
            && m->mood != MIND_ZOOMIES && m->mood != MIND_NAPPING
            && m->mood != MIND_PLAYFUL && !p->isMoving) {
            m->groomingActive = 1;
        }
    }

    /* --- 3. Mood appraisal & selection with hysteresis --- */
    MindMood prevMood = m->mood;
    MindMood nextMood = m->mood;

    /* High-priority overrides */
    if (m->mood == MIND_ZOOMIES) {
        double maxDur = p->zoomiesDurationSec > 2 ? (double)p->zoomiesDurationSec : 15.0;
        if (m->energy <= 0.16 || m->moodElapsedSec >= maxDur) {
            nextMood = MIND_NAPPING;
            m->timeSinceZoomiesSec = 0.0;
        }
    } else if (m->nervousness >= 0.58) {
        nextMood = MIND_NERVOUS;
    } else {
        /* Emergent hydraulic zoomies check */
        double minCooldown = p->zoomiesMinSec > 10 ? (double)p->zoomiesMinSec * 0.55 : (double)p->zoomiesMinSec;
        double zoomPressure = m->energy * (0.55 * m->boredom + 0.45 * m->arousal) * playF * (0.60 + 0.80 * ener);
        if (p->zoomiesAllowed
            && m->timeSinceZoomiesSec >= minCooldown
            && m->energy >= 0.72
            && m->nervousness < 0.40
            && zoomPressure >= 0.52) {
            nextMood = MIND_ZOOMIES;
            m->timeSinceZoomiesSec = 0.0;
        } else if (m->moodElapsedSec >= 2.6
                   || (m->mood == MIND_NERVOUS && m->nervousness < 0.22)
                   || (m->mood == MIND_NAPPING && m->wiggleScore > 0.55)
                   || (p->toyActive && p->toyHitByCursor && m->mood == MIND_NAPPING && m->energy > 0.45)) {
            /* Score candidate moods */
            double scores[8];
            double toyPlayBoost = (p->toyActive && (m->toyInterestSec > 0.0 || p->toySpeed > 75.0)) ? 1.0 : 0.0;
            scores[MIND_NAPPING]   = (1.0 - m->energy) * 0.90 + (1.0 - m->arousal) * 0.35 + sleepBias - m->wiggleScore * 0.6 - toyPlayBoost * 0.35;
            scores[MIND_CONTENT]   = m->trust * 0.45 + (1.0 - m->arousal) * 0.35 + (1.0 - m->boredom) * 0.25 - m->nervousness * 0.6;
            scores[MIND_CURIOUS]   = m->curiosity * 0.90 + m->energy * 0.20 + toyPlayBoost * 0.18 - m->nervousness * 0.55;
            scores[MIND_PLAYFUL]   = (m->wiggleScore * 0.70 + m->arousal * 0.45 + m->energy * 0.35 + toyPlayBoost * 0.36) * playF - m->nervousness * 0.65;
            scores[MIND_ATTENTION] = m->attentionNeed * 0.85 * socF + m->trust * 0.25 - m->nervousness * 0.60 - (1.0 - m->energy) * 0.35;
            scores[MIND_NERVOUS]   = m->nervousness * 1.25;
            scores[MIND_EXPLORING] = p->wanderAllowed
                ? (m->boredom * 0.75 + m->energy * 0.35 + (ener - 0.50) * 0.18 - m->nervousness * 0.45)
                : -1.0;
            scores[MIND_ZOOMIES]   = -1.0; /* handled by hydraulic gate above */

            /* Hysteresis bonus so moods feel cohesive rather than jittery */
            if (m->mood >= 0 && m->mood < 8) {
                scores[m->mood] += 0.14;
            }

            MindMood best = m->mood;
            double bestScore = -999.0;
            for (int i = 0; i < 8; i++) {
                if (scores[i] > bestScore) {
                    bestScore = scores[i];
                    best = (MindMood)i;
                }
            }
            nextMood = best;
        }
    }

    if (nextMood != m->mood) {
        m->mood = nextMood;
        m->moodElapsedSec = 0.0;
        m->stalkPhaseSec = 0.0;
    }

    /* --- 4. Translate mood into motion & animation directives --- */
    dir = DefaultDirective(m->mood);
    dir.wantGroom = m->groomingActive ? 1 : 0;
    if ((nextMood != prevMood && (nextMood == MIND_NERVOUS || nextMood == MIND_ZOOMIES
                                  || (prevMood == MIND_NAPPING && nextMood != MIND_NAPPING)))
        || (p->toyActive && (p->toyJustSpawned || p->toyHitByCursor)
            && (prevMood == MIND_NAPPING || prevMood == MIND_CONTENT))) {
        dir.alertTrigger = 1;
    }
    switch (m->mood) {
    case MIND_NAPPING:
        dir.speedMult = 0.80;
        dir.tempoMult = 1.15;
        dir.wantSleep = 1;
        dir.wantGroom = 0;
        break;
    case MIND_CONTENT:
        dir.speedMult = 0.85;
        dir.tempoMult = 1.10;
        if (p->toyActive && m->toyInterestSec > 0.0 && m->energy > 0.42) {
            dir.wantPlayToy = 1;
        }
        break;
    case MIND_CURIOUS:
        /* Smooth stalk-and-pause cadence: creep ~2.1s, sit watchfully ~0.75s.
         * Do not pause right in pouncing range of a toy so batting stays crisp. */
        m->stalkPhaseSec += dt;
        if (m->stalkPhaseSec > 2.85) {
            m->stalkPhaseSec -= 2.85;
        }
        dir.speedMult = 0.65;
        dir.tempoMult = 1.05;
        if (p->toyActive && p->toyDist < 160.0) {
            dir.stalkPause = 0;
        } else {
            dir.stalkPause = (m->stalkPhaseSec > 2.10) ? 1 : 0;
        }
        if (p->toyActive && (p->toySpeed > 30.0 || m->toyInterestSec > 0.0 || m->curiosity > 0.48)) {
            dir.wantPlayToy = 1;
        }
        break;
    case MIND_PLAYFUL:
        m->playOrbitSwitchSec += dt;
        if (m->playOrbitSwitchSec > 1.4) {
            m->playOrbitSwitchSec = 0.0;
            m->playOrbitSign = -m->playOrbitSign;
        }
        dir.speedMult = 1.25;
        dir.tempoMult = 0.84;
        if (m->wiggleScore > 0.35) {
            dir.playOrbitDir = m->playOrbitSign;
        }
        if (p->toyActive) {
            dir.wantPlayToy = 2;
        }
        dir.wakeFromSleep = (m->wiggleScore > 0.55 || (p->toyActive && m->toyInterestSec > 0.0)) ? 1 : 0;
        break;
    case MIND_ATTENTION:
        dir.speedMult = 0.95;
        dir.tempoMult = 0.95;
        dir.wantAttention = 1;
        if (p->toyActive && p->toyDist < 600.0 && m->energy > 0.35) {
            dir.wantPlayToy = 1;
            dir.toyAimCursor = 1;
        }
        break;
    case MIND_NERVOUS:
        dir.speedMult = 1.48;
        dir.tempoMult = 0.76;
        dir.extraMinDist = (int)round(120.0 + 180.0 * m->nervousness);
        dir.wakeFromSleep = (m->nervousness > 0.65) ? 1 : 0;
        break;
    case MIND_EXPLORING:
        dir.speedMult = 0.78;
        dir.tempoMult = 1.0;
        dir.wantExplore = 1;
        if (p->toyActive && m->energy > 0.38 && (p->toySpeed > 35.0 || m->toyInterestSec > 0.0 || m->cfg.playfulness > 0.45)) {
            dir.wantPlayToy = 1;
        }
        dir.wakeFromSleep = (m->energy > wakeEnergyThresh && m->boredom > (0.55 - 0.25 * ener)) ? 1 : 0;
        break;
    case MIND_ZOOMIES:
        dir.speedMult = 1.65;
        dir.tempoMult = 0.66;
        dir.wantZoomies = 1;
        if (p->toyActive) {
            dir.wantPlayToy = 2;
        }
        dir.wakeFromSleep = 1;
        break;
    }

    m->playingWithToy = dir.wantPlayToy;
    UpdateThoughtText(m);
    return dir;
}

void
MindFormatStatus(const MindState *m, char *buf, unsigned long bufSize)
{
    snprintf(buf, bufSize,
             "enabled=%d mood=%s energy=%.2f arousal=%.2f curiosity=%.2f "
             "nervousness=%.2f attention=%.2f boredom=%.2f trust=%.2f "
             "grooming=%.2f play=%.2f bold=%.2f social=%.2f energetic=%.2f thought=%s\n",
             m->cfg.enabled,
             MindMoodName(m->mood),
             m->energy,
             m->arousal,
             m->curiosity,
             m->nervousness,
             m->attentionNeed,
             m->boredom,
             m->trust,
             m->grooming,
             m->cfg.playfulness,
             m->cfg.boldness,
             m->cfg.sociability,
             m->cfg.energetic,
             m->thought);
}
