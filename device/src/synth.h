/* The sounds of Stretch a Sketch, made from scratch (no sound files): a pencil-on-paper scratch that follows the pen,
 * and a few short effects. Mono, 22050 Hz. syn_next() makes one sample at a time, so the game can stream it. */
#ifndef SYNTH_H
#define SYNTH_H
#include <math.h>

#define SYN_RATE 22050
#define SYN_PI 3.14159265f

enum { SFX_NONE = 0, SFX_TICK, SFX_CLICK, SFX_SWOOSH, SFX_REVEAL, SFX_ERROR, SFX_THUD };

typedef struct { int type; long age; } SynVoice;
typedef struct { float freq, amp, decay, harm; long age, len; int noise; } MusicVoice;   /* one note of the elevator music */
typedef struct {
    SynVoice v[8];
    MusicVoice m[24];
    long musicPos;                   /* samples into the loop */
    float musicGain;                 /* fades in and out */
    int musicOn;
    unsigned rng;
    float lp1, lp2, lp3, env, grain;      /* the scratch's filters, its loudness, and its random crackle */
    int grainLeft;
} Synth;

static void syn_init(Synth *s) {
    for (int i = 0; i < 8; i++) s->v[i].type = SFX_NONE;
    for (int i = 0; i < 24; i++) s->m[i].len = 0;
    s->musicPos = 0; s->musicGain = 0; s->musicOn = 0;
    s->rng = 2463534242u; s->lp1 = s->lp2 = s->lp3 = s->env = 0; s->grain = 1; s->grainLeft = 0;
}

static float syn_rand(Synth *s) {                        /* white noise, -1 to 1 */
    s->rng ^= s->rng << 13; s->rng ^= s->rng >> 17; s->rng ^= s->rng << 5;
    return (s->rng & 0xFFFF) / 32768.0f - 1.0f;
}

static long syn_length(int type) {
    switch (type) {
        case SFX_TICK: return SYN_RATE * 3 / 100;
        case SFX_CLICK: return SYN_RATE * 6 / 100;
        case SFX_SWOOSH: return SYN_RATE * 4 / 10;
        case SFX_ERROR: return SYN_RATE / 2;
        case SFX_THUD: return SYN_RATE / 4;
        case SFX_REVEAL: return SYN_RATE * 39 / 10;
    }
    return 0;
}

static void syn_play(Synth *s, int type) {
    for (int i = 0; i < 8; i++) if (s->v[i].type == SFX_NONE) { s->v[i].type = type; s->v[i].age = 0; return; }
}

/* one sample of one effect; t is seconds since it began */
static float syn_voice(Synth *s, int type, float t) {
    switch (type) {
        case SFX_TICK: {                                     /* a small soft tick for menus and the gallery */
            float e = expf(-t * 190);
            return sinf(2 * SYN_PI * 1700 * t) * e * 0.22f + syn_rand(s) * e * 0.05f;
        }
        case SFX_CLICK: {                                    /* pen down: a slightly fuller click */
            float e = expf(-t * 85);
            return (sinf(2 * SYN_PI * 820 * t) * 0.32f + syn_rand(s) * 0.22f) * e;
        }
        case SFX_SWOOSH: {                                   /* the drawing goes off: a rising whoosh */
            float u = t / 0.4f, shape = sinf(SYN_PI * u);
            float ph = 300 * t + 700 * t * t * t / (3 * 0.16f);
            return sinf(2 * SYN_PI * ph) * shape * 0.17f + syn_rand(s) * shape * 0.05f;
        }
        case SFX_ERROR: {                                    /* two low notes going down */
            float lt = t < 0.25f ? t : t - 0.25f, f = t < 0.25f ? 220 : 165, e = expf(-lt * 9);
            return (sinf(2 * SYN_PI * f * t) + 0.3f * sinf(6 * SYN_PI * f * t)) * 0.2f * e;
        }
        case SFX_THUD: {                                     /* a deleted picture: a low thump */
            float ph = 15 * (1 - expf(-6 * t));
            return sinf(2 * SYN_PI * ph) * expf(-t * 14) * 0.45f + syn_rand(s) * expf(-t * 60) * 0.15f;
        }
        case SFX_REVEAL: {                                   /* the art arrives: a swelling rise, then a big boom and a chord */
            const float BUILD = 2.4f;                        /* matches the 2.4 second dissolve */
            if (t < BUILD) {
                float u = t / BUILD, u2 = u * u;
                float ph = 150 * t + 750 * t * t * t / (3 * BUILD * BUILD);
                return syn_rand(s) * u2 * 0.14f + sinf(2 * SYN_PI * ph) * u2 * 0.22f;
            }
            float tt = t - BUILD, sum = 0;
            /* a small speaker cannot play a 55 Hz boom, so the boom is built from a higher note and its overtones */
            sum += (sinf(2 * SYN_PI * 75 * tt) * 0.5f + sinf(2 * SYN_PI * 150 * tt) * 0.35f + sinf(2 * SYN_PI * 225 * tt) * 0.15f) * expf(-tt * 2.2f) * 0.85f;
            sum += syn_rand(s) * expf(-tt * 25) * 0.30f;
            static const float notes[4] = {523.25f, 659.25f, 783.99f, 1046.5f};
            for (int k = 0; k < 4; k++) {
                float tk = tt - 0.12f * k;
                if (tk > 0) sum += sinf(2 * SYN_PI * notes[k] * tk) * expf(-tk * 2.5f) * 0.07f;
            }
            return sum;
        }
    }
    return 0;
}

/* ---- the elevator music: a cute eight-bar loop at 108 beats a minute, in C major ----
 * soft bass, little electric-piano chords on the off-beats, a bell tune on top, and a quiet brush on the hi-hat. */
#define MUSIC_STEP 6125                                      /* one eighth note */
static const int M_BASS[8] = {48, 57, 50, 55, 48, 52, 53, 55};
static const int M_CHORD[8][4] = {{60, 64, 67, 71}, {57, 60, 64, 67}, {62, 65, 69, 72}, {55, 59, 62, 65},
                                  {60, 64, 67, 71}, {64, 67, 71, 74}, {53, 57, 60, 64}, {55, 59, 62, 65}};
static const int M_TUNE[8][8] = {{76, 0, 79, 0, 83, 0, 79, 0}, {81, 0, 79, 0, 76, 0, 72, 0},
                                 {74, 0, 77, 0, 81, 0, 77, 0}, {79, 0, 77, 0, 74, 0, 71, 0},
                                 {76, 0, 79, 0, 84, 0, 83, 0}, {83, 0, 79, 0, 76, 0, 79, 0},
                                 {77, 0, 81, 0, 84, 0, 81, 0}, {83, 0, 81, 0, 79, 0, 0, 0}};

static void syn_music(Synth *s, int on) { s->musicOn = on; }

static void music_note(Synth *s, int midi, float amp, float decay, float harm, float seconds) {
    for (int i = 0; i < 24; i++) if (s->m[i].len == 0) {
        s->m[i].freq = 440.0f * powf(2.0f, (midi - 69) / 12.0f); s->m[i].amp = amp; s->m[i].decay = decay;
        s->m[i].harm = harm; s->m[i].age = 0; s->m[i].len = (long)(seconds * SYN_RATE); s->m[i].noise = 0;
        return;
    }
}
static void music_hat(Synth *s, float amp) {
    for (int i = 0; i < 24; i++) if (s->m[i].len == 0) {
        s->m[i].noise = 1; s->m[i].amp = amp; s->m[i].decay = 70; s->m[i].age = 0; s->m[i].len = SYN_RATE / 10; return;
    }
}

static void music_step(Synth *s, int bar, int step) {
    if (step == 0 || step == 3 || step == 6) music_note(s, M_BASS[bar], 0.30f, 4.5f, 0.55f, 0.6f);          /* bass */
    if (step == 2 || step == 5)                                                                             /* chord stabs */
        for (int k = 0; k < 4; k++) music_note(s, M_CHORD[bar][k], 0.060f, 5.5f, 0.25f, 0.5f);
    if (M_TUNE[bar][step]) music_note(s, M_TUNE[bar][step], 0.20f, 5.0f, 0.4f, 0.55f);                      /* bells */
    music_hat(s, step % 2 ? 0.035f : 0.05f);
}

static float syn_music_sample(Synth *s) {
    s->musicGain += ((s->musicOn ? 1.0f : 0.0f) - s->musicGain) * 0.00009f;       /* about half a second to fade */
    if (!s->musicOn && s->musicGain < 0.002f) {                                     /* silent: start from the top next time */
        s->musicGain = 0; s->musicPos = 0;
        for (int i = 0; i < 24; i++) s->m[i].len = 0;
        return 0;
    }
    if (s->musicPos % MUSIC_STEP == 0) { long st = (s->musicPos / MUSIC_STEP) % 64; music_step(s, (int)(st / 8), (int)(st % 8)); }
    s->musicPos++;
    float sum = 0;
    for (int i = 0; i < 24; i++) {
        MusicVoice *m = &s->m[i];
        if (m->len == 0) continue;
        float t = m->age / (float)SYN_RATE, env = (t < 0.006f ? t / 0.006f : 1.0f) * expf(-t * m->decay);
        if (m->noise) sum += syn_rand(s) * env * m->amp;
        else sum += (sinf(2 * SYN_PI * m->freq * t) + m->harm * sinf(4 * SYN_PI * m->freq * t)) * env * m->amp;
        if (++m->age >= m->len) m->len = 0;
    }
    return sum * s->musicGain * 0.7f;
}

/* the pencil: noise with the low rumble and the hiss taken off, a random crackle like paper grain, and a loudness that
 * follows target (0 to 1, how hard the stick is pushed) */
static float syn_scratch(Synth *s, float target) {
    float n = syn_rand(s);
    s->lp1 += 0.10f * (n - s->lp1);                          /* high-pass at about 350 Hz: keeps some body */
    float hp = n - s->lp1;
    s->lp2 += 0.20f * (hp - s->lp2);                          /* low-pass at about 1.4 kHz: no sharp hiss */
    s->lp3 += 0.35f * (s->lp2 - s->lp3); hp = s->lp3;        /* a second, gentler pole, softer still */
    if (--s->grainLeft <= 0) { s->grain = 0.35f + 0.65f * (syn_rand(s) * 0.5f + 0.5f); s->grainLeft = 200 + (int)((syn_rand(s) * 0.5f + 0.5f) * 500); }
    float want = target * 0.34f;
    s->env += (want - s->env) * (want > s->env ? 0.012f : 0.002f);
    return hp * s->grain * s->env * 5.0f;
}

/* the next sample, scratch and effects mixed, kept in range */
static float syn_next(Synth *s, float scratchTarget) {
    float out = syn_scratch(s, scratchTarget) + syn_music_sample(s);
    for (int i = 0; i < 8; i++) {
        if (s->v[i].type == SFX_NONE) continue;
        out += syn_voice(s, s->v[i].type, s->v[i].age / (float)SYN_RATE);
        if (++s->v[i].age >= syn_length(s->v[i].type)) s->v[i].type = SFX_NONE;
    }
    return tanhf(out * 2.2f) * 0.95f;                      /* louder, and squashed gently instead of cutting off */
}
#endif
