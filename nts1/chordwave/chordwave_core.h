/*
 * CHORDWAVE 5: a polyphonic chord synth inside one oscillator slot of the Korg NTS-1 (mk1), mixed for a club.
 *
 * One MIDI note in, a chord out: four notes of two oscillators each, their own envelope and 24 dB filter, a little
 * noise, a mix EQ, an ensemble chorus, a duck on the kick. A new chord lets the last one ring out on a second set.
 *   SHAPE (knob A, CC 54) : WAVE. one trip through 24 waves, eight families, dark to bright; everything that makes a
 *                           family (detune, pulse, filter, chorus, noise) morphs with the wave
 *   ALT   (knob B, CC 55) : ENVELOPE. left a short dark pluck, middle the dub stab, right a slow open pad
 *   params 1-6            : sound (AUTO/MORPH or one family), chord, voicing, chorus, mix EQ, motion
 * TAKT sends chords, commands and kicks over the same CC 55, in codes no hand can turn (see cw_alt). A note under E2
 * (40) is a bass: one note on a clean sine locked to it, past the low cut.
 *
 * The mix: 160 Hz low cut 24 dB, a wide -3 dB at 320 Hz, -2 dB at 3.7 kHz, 9 kHz low-pass, soft safety clip.
 * Nothing jumps: phases run on; levels, filter, wave and EQ glide. Plain C with no SDK dependencies, so the same code
 * runs on the NTS-1 and in the host test. The platform provides CW_W0(note, fine) -> cycles per sample.
 */
#pragma once
#include <stdint.h>
#include "chordwave_tables.h"
#if defined(__ARM_FEATURE_DSP)
#include <arm_acle.h>
#endif

#if defined(__arm__)
#define CW_MID __attribute__((noinline, optimize("O2")))
#define CW_SMALL __attribute__((noinline, optimize("Os")))   /* (32 KB hold all of it: not every line need be fast) */
#else
#define CW_SMALL
#define CW_MID __attribute__((noinline))
#endif
#define CW_CHORDS 21
#define CW_ZONES 12
#define CW_VOICINGS 4
#define CW_BASS_BELOW 40
#define CW_CHUNK 32

/* Semitone offsets; 99 = unused voice. None is major: 3, 7, 8 and 18 were MAJOR, MAJ7, DOM7 and MAJ9 until 3.0. */
static const int8_t cw_chords[CW_CHORDS][4] = {
  { 0, 99, 99, 99},   /*  0 ROOT   single note                */
  { 0,  7, 12, 99},   /*  1 FIFTH  root, 5th, octave          */
  { 0,  3,  7, 12},   /*  2 MINOR  with octave                */
  { 0,  3,  5, 10},   /*  3 MIN7 ADD4                         */
  { 0,  2,  7, 12},   /*  4 SUS2                              */
  { 0,  5,  7, 12},   /*  5 SUS4                              */
  { 0,  3,  7, 10},   /*  6 MIN7                              */
  { 0,  7, 10, 17},   /*  7 OPEN 11  no third                 */
  { 0,  3,  6, 12},   /*  8 DIM                               */
  { 0,  3,  6, 10},   /*  9 M7b5   (half-diminished)          */
  { 0,  3, 14, 10},   /* 10 MIN9   (no 5th)                   */
  { 0,  7, 10, 15},   /* 11 DUB    open minor 7               */
  { 0,  7, 13, 99},   /* 12 FLAT 2   root, 5th, minor 9th     */
  { 0,  6, 12, 99},   /* 13 TRITONE  root, tritone, octave    */
  { 0, 10, 13, 99},   /* 14 FLAT 9   root, minor 7th, minor 9 */
  { 0,  3,  7, 14},   /* 15 ADD9     minor add 9              */
  { 0,  5, 10, 15},   /* 16 QUART    stacked fourths          */
  { 0,  5, 10, 12},   /* 17 SUS7                              */
  { 0,  7, 12, 20},   /* 18 FLAT 6   a fifth and a flat 6th over it */
  { 0,  3, 10, 17},   /* 19 MIN11    (no 5th, no 9th)         */
  { 0,  7,  9, 15},   /* 20 MIN6     open                     */
};
/* the CC for each chord. 0-11 the middle of 1.1's zones; the others the top edge of a relative's zone, which is what
 * an older CHORDWAVE plays for them */
static const uint8_t cw_cc[CW_CHORDS] = {5, 16, 26, 37, 48, 58, 69, 80, 90, 101, 112, 122, 20, 105, 73, 30, 62, 94, 84,
                                         116, 126};
static inline int cw_cc_for_chord(int i) { return cw_cc[i]; }
/* a 10-bit value to the nearest code's number, -1 if none is within a step and a half */
static CW_SMALL int cw_near(uint32_t v10, const uint8_t *codes, int n) {
  int i, best = -1, bd = 13;
  for (i = 0; i < n; i++) {
    int d = (int)v10 - ((codes[i] << 3) | (codes[i] >> 4));
    if (d < 0) d = -d;
    if (d < bd) bd = d, best = i;
  }
  return best;
}

/* ---- the families, in the knob's order --------------------------------------------------------------------------- */
#define CW_KEYS .38f                               /* how loud a key's note is */
#define CW_NS 12
typedef struct {
  float mix2;          /* the second oscillator: below 0 it is subtracted, which with a saw makes a pulse      */
  float cents;         /* its detune; the whole chord spreads by the same                                       */
  float pw;            /* (subtracted: shifted by pw, swaying)                                                  */
  float pos2;          /* which wave it reads, against the first                                                */
  float scan;          /* the filter envelope also moves the wave, so many waves                                */
  float cut, env;      /* the filter: octaves against knob B's own, and how far the envelope opens it (x)      */
  float res, bp;       /* resonance 0..1, bandpass share                                                       */
  float chorus, rate;
  float wow;           /* worn tape: the whole chord drifts, cents                                              */
} cw_sound_t;
/* from small and pure on the left to wide and deep on the right. Nothing in here distorts (a chord sent through one
 * distortion, as in 4.0, makes tones between its notes that are never in tune with it) and nothing hisses */
static const cw_sound_t cw_sounds[CW_NT] = {
  /*           mix2  cents  pw    pos2  scan   cut   env   res   bp    chor  rate  wow */
  /* GLASS  */ { .70f,  6.f, .33f, .40f,  .60f, 0.7f, .60f, .04f, .00f, .55f, .27f, 3.f},
  /* TAPE   */ { .80f,  8.f, .33f, .40f,  .40f, 0.5f, .60f, .05f, .00f, .55f, .29f, 6.f},
  /* ORGAN  */ { .60f,  6.f, .33f, .40f,  .40f, 0.6f, .60f, .04f, .00f, .50f, .41f, 2.f},
  /* DUB    */ { .75f,  9.f, .33f, .30f,  .50f, 0.1f, 1.0f, .22f, .18f, .60f, .31f, 3.f},
  /* POLY   */ {-.85f,  7.f, .33f, .10f,  .30f, 0.1f, .75f, .08f, .00f, .90f, .47f, 3.f},
  /* STRING */ { .90f, 10.f, .33f, .30f,  .20f, 0.1f, .55f, .05f, .00f, 1.0f, .53f, 4.f},
  /* SAWS   */ { .95f, 14.f, .33f, .30f,  .40f,-0.2f, .75f, .05f, .00f, 1.0f, .37f, 3.f},
  /* HORN   */ { .95f, 10.f, .33f, .20f,  .40f,-0.4f, .55f, .08f, .00f, .90f, .23f, 5.f},
};
/* the loudness of each wave, measured (weighted as the ear hears it) so that the whole knob plays equally loud */
static const float cw_lvl[CW_NW] = {0.726f, 0.705f, 0.732f, 0.751f, 0.683f, 0.650f, 0.665f, 0.682f, 0.639f, 0.761f, 0.778f, 0.658f, 0.594f, 0.511f, 0.558f, 0.625f, 0.565f, 0.558f, 0.515f, 0.503f, 0.590f, 0.587f, 0.621f, 0.605f};

/* one set of voices: a whole chord */
typedef struct {
  uint32_t ph[4], ph2[4];
  float amp[4];                    /* each note's weight, glides */
  float w[4];                      /* its pitch, cycles a sample */
  float pw[4];                     /* the second read's offset now, cycles */
  float lv, fe;                    /* the level and the filter envelope */
  float atk, dec, sus, rel, fdec;  /* per chunk */
  float bright, wob;               /* this note's own little difference */
  float z[4];                      /* the filter: two 12 dB stages */
  float g, posa, mk, back, m2;
  float floor;                     /* a pad after a pad: it starts from the level of the last */
  int stage;                       /* 0 off, 1 attack, 2 decay, 3 released */
  int note, fine, bass, chord;
} cw_set_t;

typedef struct {
  /* the player's */
  float wave, envk;                /* knob A, knob B */
  int sound_p, chord_p, voicing_p; /* the menu: 0 = AUTO (TAKT), else 1.. */
  float width_p, eq_p, motion;     /* -1..1, 0 the sound's own; the EQ: -1 off, 1 twice as deep */
  /* TAKT's */
  int sound, chord, voicing;       /* sound: -1 MORPH, 0-7 one family */
  float scene, duck_db;            /* where round the knob this track lives; how deep a kick ducks */
  float wow_s;                     /* the tape's place, cents */
  float heat, wide;                /* the set's energy, 0..1: it opens and widens the sound; the width now */
  /* the code on ALT */
  uint32_t r1, r2;                 /* the last two values */
  int pend, late;                  /* a jump waiting to be told from a code; chunks since the note began */
  uint32_t pend_v;
  /* state */
  cw_set_t s[2];
  int cur, gate, hang;             /* (hang: chunks until a chord whose end a key may have hidden is ended) */
  uint32_t mask, have;             /* the FM-1's scale, a bit for each pitch class; which quarters of it have come */
  int key, k_to, k_wait, k_cur;    /* the NTS-1's own keyboard: down, its note, chunks until it begins */
  uint32_t k_ph[2];
  float k_w[2], k_lv[2], k_d[2];   /* two long notes, one over the other */
  int k_up[2];
  float lfo[10];
  float walk, walk_to;
  uint32_t rnd;
  float wave_s, env_s;             /* the knobs, smoothed */
  float x_s;                       /* where on the row of waves */
  float q[5][2], eq_s;             /* the mix EQ */
  float dk, dk_g; int dk_n;        /* the duck: now, its floor, chunks it still holds */
  float hp, cph[2], cd[3];
  float ch_now;
  int16_t dl[512];
  uint32_t di;
  float out[CW_CHUNK];
  int out_n;
} cw_t;

static inline float cw_clip01(float x) { return x < 0.f ? 0.f : x > 1.f ? 1.f : x; }
static inline float cw_lerp(float a, float b, float x) { return a + (b - a) * x; }

/* 2^x for x about -14..14, within 0.2 % */
static inline float cw_exp2(float x) {
  union { float f; int32_t i; } u;
  int32_t i = (int32_t)(x + 32.f) - 32;
  float f = x - (float)i;
  u.i = (i + 127) << 23;
  return u.f * (1.f + f * (0.6951f + f * (0.2262f + f * 0.0787f)));
}
/* how far a decay of tau seconds goes in one chunk */
static inline float cw_step(float tau) {
  float x = (float)CW_CHUNK / (48000.f * tau);
  return x > .7f ? .7f : x - .5f * x * x;
}
/* A slow, smooth wave from a phase 0..1: -1..1, two parabolas, no libm. */
static inline float cw_wave(float p) {
  const float x = p < 0.5f ? p * 4.f - 1.f : p * 4.f - 3.f;
  return p < 0.5f ? 1.f - x * x : x * x - 1.f;
}
static inline float cw_soft(float x) {
  if (x > 3.f) return 1.f;
  if (x < -3.f) return -1.f;
  return x * (27.f + x * x) / (27.f + 9.f * x * x);
}
/* exactly what went in up to 0.7, then a soft shoulder that never passes 1 */
static inline float cw_safe(float x) {
  return x > .7f ? .7f + .3f * cw_soft((x - .7f) * 3.3333f) : x < -.7f ? -.7f + .3f * cw_soft((x + .7f) * 3.3333f) : x;
}
static inline float cw_rand(cw_t *c) {             /* -1..1 */
  c->rnd = c->rnd * 1664525u + 1013904223u;
  return (float)(int32_t)c->rnd * (1.f / 2147483648.f);
}

static CW_SMALL void cw_init(cw_t *c) {
  uint32_t i;
  uint8_t *p = (uint8_t *)c;
  for (i = 0; i < sizeof *c; i++) p[i] = 0;
  c->wave = c->wave_s = .4f; c->envk = c->env_s = .45f;
  c->chord = 6;
  c->sound = -1;
  c->x_s = c->wave * (float)(CW_NW - 1);
  c->dk = 1.f; c->duck_db = 4.f; c->heat = .33f;
  c->rnd = 0x2F6E2B1u;
  c->pend = 0; c->late = 1000;
  c->r1 = c->r2 = 512;
  for (i = 0; i < 10; i++) c->lfo[i] = .137f * (float)i;
  for (i = 0; i < 4; i++) {
    c->s[0].ph[i] = i * 0x3A000000u; c->s[1].ph[i] = i * 0x51000000u + 0x1000000u;
    c->s[0].ph2[i] = i * 0x67000000u + 0x9000000u; c->s[1].ph2[i] = i * 0x2B000000u;
    c->s[0].pw[i] = c->s[1].pw[i] = .3f;
  }
  c->cd[0] = c->cd[1] = c->cd[2] = 200.f; c->wide = 1.f;
  c->out_n = CW_CHUNK;
}

/* ---- ALT: the player's knob and TAKT's codes on one controller --------------------------------------------------
 * 0, 127, v  : v = the chord (cw_cc_for_chord)
 * 127, 0, v  : v = a command, 4 n + 2: 0-7 one family, 8-11 the voicing, 16-22 the whole row,
 *              from a little darker to a little brighter, 24-31 how deep a kick ducks; 12-15 the energy: wider, a little more open
 * 32, 95     : a kick, now
 * 95, 32, v  : a quarter of the FM-1's scale: v = 4 (8 q + three pitch classes from 3 q) + 2
 * A knob cannot go that far between two readings, so nothing it does is taken for a code. A value far from the knob's
 * last waits 60 ms for the rest of a code before it counts as a (very fast) turn; one that a code starts or goes on
 * with waits 15 ms. */
#define CW_LATE (48000 * 45 / 1000 / CW_CHUNK)     /* a chord that comes up to 45 ms after its note still is that note's */
static int cw_chord_now(const cw_t *c) { return c->chord_p ? c->chord_p - 1 : c->chord; }
static CW_SMALL void cw_alt(cw_t *c, uint32_t v) {
  static const float DB[8] = {0.f, 1.5f, 2.5f, 3.5f, 4.5f, 6.f, 8.f, 10.f};
  const uint32_t a = c->r2, b = c->r1;
  int32_t d;
  int code = v <= 7u || v >= 1016u || (v >= 256u && v <= 262u) || (v >= 760u && v <= 767u);
  c->r2 = b; c->r1 = v;
  if (a >= 760u && a <= 767u && b >= 256u && b <= 262u && v >= 16u && ((v - 16u) & 31u) <= 7u) {
    const uint32_t n = (v - 16u) >> 5, q = (n >> 3) & 3u;
    c->mask = (c->mask & ~(7u << (3u * q))) | (n & 7u) << (3u * q);
    c->have |= 1u << q;
    c->pend = 0; c->r2 = c->r1 = 512;
    return;
  }
  if (b >= 256u && b <= 262u && v >= 760u && v <= 767u) {
    c->k_wait = c->k_wait > 1 ? 1 : c->k_wait;     /* (a key waits for the beat) */
    if (c->duck_db > 0.f) {
      c->dk_g = cw_exp2(-c->duck_db * .16610f);
      c->dk_n = 48000 * 35 / 1000 / CW_CHUNK;
    }
    c->pend = 0; c->r2 = c->r1 = 512;
    return;
  }
  if (a <= 15u && b >= 1000u) {
    int i = cw_near(v, cw_cc, CW_CHORDS);
    if (i >= 0) {
      c->pend = 0;
      c->chord = i;
      if (c->late < CW_LATE && !c->s[c->cur].bass) c->s[c->cur].chord = cw_chord_now(c);
      c->r2 = c->r1 = 512;                         /* (the next code starts afresh) */
      return;
    }
  }
  if (a >= 1000u && b <= 15u && v >= 16u && v < 1016u && ((v - 16u) & 31u) <= 7u) {
    const int n = (int)(v - 16u) >> 5;
    c->pend = 0;
    if (n < 8) c->sound = n;
    else if (n < 12) c->voicing = n - 8;
    else if (n < 16) c->heat = (float)(n - 12) * .3333f;
    else if (n >= 16 && n < 23) c->sound = -1, c->scene = (float)(n - 19) * .5f;
    else if (n >= 24) c->duck_db = DB[n - 24];
    c->r2 = c->r1 = 512;
    return;
  }
  d = (int32_t)v - (int32_t)(c->envk * 1023.f);
  if (d > 160 || d < -160 || code) {
    c->pend = 48000 * (d > 160 || d < -160 ? 60 : 15) / 1000 / CW_CHUNK;
    c->pend_v = v;
    return;
  }
  c->pend = 0;
  c->envk = (float)v * (1.f / 1023.f);
}

/* ---- notes ------------------------------------------------------------------------------------------------------ */
static void cw_kind(const cw_t *c, cw_set_t *s) {
  s->bass = s->note < CW_BASS_BELOW;
  s->chord = s->bass ? 0 : cw_chord_now(c);
}
/* The NTS-1's own keyboard only has the notes 45-62 (Korg's MIDI chart). An FM-1 that has told its scale never sends those:
 * its own come 64 higher. So here is TAKT's note, or -1: a finger on the NTS-1 */
static CW_SMALL int cw_own(const cw_t *c, int note) {
  if (note >= 109 && note <= 126) return note - 64;
  return c->have == 15u && c->mask && note >= 45 && note <= 62 ? -1 : note;
}
/* a key's long note begins, moved into the scale: an octave over the chord's root, 5 s with knob B at the left, 15 at the
 * right. It changes nothing of what the FM-1 plays */
static CW_SMALL void cw_key(cw_t *c) {
  int n = c->k_to, i;
  while (!((c->mask >> ((unsigned)n % 12u)) & 1u)) n--;
  i = c->k_cur ^= 1;
  c->k_w[i] = CW_W0(n + 12, 0);
  c->k_up[i] = 1; c->k_up[i ^ 1] = 0;
  c->k_d[i] = cw_step(1.1f + 2.1f * c->envk);
  c->k_d[i ^ 1] = cw_step(.7f);
}
static CW_SMALL void cw_note_on(cw_t *c, int note, int fine) {
  cw_set_t *o = &c->s[c->cur], *s;
  const float b = c->envk;
  float dec;
  if ((note = cw_own(c, c->k_to = note)) < 0) {
    c->key = 1; c->k_wait = 48000 / 2 / CW_CHUNK;  /* (with the next kick or chord, half a second at the most) */
    if (c->gate) c->hang = 48000 * 3 / 2 / CW_CHUNK;
    return;
  }
  c->key = c->hang = 0; c->k_wait = c->k_wait > 1 ? 1 : c->k_wait;
  if (o->stage) {                                  /* the chord before rings out, softer, for a while */
    const float r = cw_step(.10f + .5f * b), own = o->stage == 3 ? o->rel : o->dec;
    o->rel = own > r ? own : r;
    o->stage = 3; o->back = .7f;
    c->cur ^= 1;
  }
  s = &c->s[c->cur];
  s->note = note; s->fine = fine;
  cw_kind(c, s);
  s->back = 1.f;
  s->floor = o != s && b > .5f ? o->lv * .8f : 0.f;
  s->wob = cw_rand(c);
  s->bright = cw_rand(c);
  dec = b < .5f ? cw_lerp(-3.9f, -1.7f, b * 2.f) : cw_lerp(-1.7f, 1.8f, (b - .5f) * 2.f);
  dec = cw_exp2(dec + .22f * s->wob);              /* 67 ms .. 0.3 s .. 3.5 s */
  if (s->bass) dec *= .8f;
  s->atk = (float)CW_CHUNK / 48000.f / (b < .5f ? .002f : .002f * cw_exp2((b - .5f) * 2.f * 9.0f));
  s->dec = cw_step(dec);
  s->fdec = cw_step(dec * .55f);
  s->sus = b < .55f ? 0.f : (b - .55f) * 1.65f;
  s->rel = cw_step(b < .5f ? dec : dec < 1.4f ? dec : 1.4f);
  s->stage = 1;
  c->gate = 1;
  c->late = 0;
}
static void cw_note_off(cw_t *c) {
  cw_set_t *s = &c->s[c->cur];
  if (c->key) { c->key = 0; return; }              /* (the finger's) */
  c->gate = 0;
  if (s->stage == 2) s->stage = 3;                 /* (one still in its attack swells to its top first: a pad speaks
                                                    * however short the note) */
}

/* Voice semitone offsets for a chord and voicing. Returns voice count. */
static CW_SMALL int cw_voices(int chord, int voicing, int off[4]) {
  const int8_t *ch = cw_chords[chord];
  int n = 0, i;
  for (i = 0; i < 4; i++) if (ch[i] != 99) off[n++] = ch[i];
  if (n >= 3) {
    switch (voicing) {
    case 1: off[1] += 12; break;                  /* OPEN: 2nd voice up an octave   */
    case 2: off[n - 2] -= 12; break;              /* DROP: 2nd from top down an oct */
    case 3: off[1] += 12; off[n - 1] += n == 4 ? 12 : 0; break;   /* WIDE */
    default: break;
    }
  }
  return n;
}

/* one oscillator into the mix, a chunk: four points of two neighbouring waves, interpolated, then the two mixed
 * (fr, dfr: 16.16 of a wave; am, dam: 16.16) */
static __attribute__((noinline))
void cw_osc(int32_t *restrict acc, const int16_t *restrict a, const int16_t *restrict b, uint32_t sh, uint32_t *php,
            uint32_t inc, int32_t fr, int32_t dfr, int32_t am, int32_t dam) {
  uint32_t ph = *php;
  int32_t *const end = acc + CW_CHUNK;
  /* the wave and the level move in steps of 8 samples (a sixth of a millisecond) */
  while (acc != end) {
    const int32_t f14 = fr >> 2, a14 = am >> 2, A = (a14 * (16384 - f14)) >> 8, B = (a14 * f14) >> 8;
    int32_t *const e8 = acc + 8;
#pragma GCC unroll 1
    while (acc != e8) {
      const uint32_t i = ph >> sh;
      const int16_t *const c = cw_ip[(ph >> (sh - 7u)) & 127u], *const pa = a + i, *const pb = b + i;
#if defined(__ARM_FEATURE_DSP)
      int32_t c0, c1, p0, p1, u, w;
      __builtin_memcpy(&c0, c, 4); __builtin_memcpy(&c1, c + 2, 4);
      __builtin_memcpy(&p0, pa, 4); __builtin_memcpy(&p1, pa + 2, 4);
      u = __smlad(p1, c1, __smuad(p0, c0));
      __builtin_memcpy(&p0, pb, 4); __builtin_memcpy(&p1, pb + 2, 4);
      w = __smlad(p1, c1, __smuad(p0, c0));
      *acc = __smlawt(__smlawt(*acc, A, u), B, w);
#else
      const int32_t u = pa[0] * c[0] + pa[1] * c[1] + pa[2] * c[2] + pa[3] * c[3];
      const int32_t w = pb[0] * c[0] + pb[1] * c[1] + pb[2] * c[2] + pb[3] * c[3];
      *acc += (int32_t)(((int64_t)A * (u >> 16)) >> 16) + (int32_t)(((int64_t)B * (w >> 16)) >> 16);
#endif
      acc++;
      ph += inc;
    }
    fr += dfr * 8; am += dam * 8;
  }
  *php = ph;
}

/* the family at x on the row: its middle wave is its own, between two families everything is between */
static CW_SMALL void cw_at(float x, cw_sound_t *o) {
  float t = (x - 1.f) * (1.f / (float)CW_NF);
  const float *a, *b;
  float *d = (float *)o;
  int i, f;
  t = t < 0.f ? 0.f : t > (float)(CW_NT - 1) - .001f ? (float)(CW_NT - 1) - .001f : t;
  i = (int)t; t -= (float)i;
  a = (const float *)&cw_sounds[i]; b = (const float *)&cw_sounds[i + 1];
  for (f = 0; f < CW_NS; f++) d[f] = a[f] + (b[f] - a[f]) * t;
}
static int cw_family(const cw_t *c) { return c->sound_p ? c->sound_p - 1 : c->sound; }   /* -1: the whole row */

/* a chunk of one set, through its filter, added to out */
static void cw_set_render(cw_t *c, cw_set_t *s, float *out) {
  cw_sound_t SS;
  const cw_sound_t *const S = &SS;
  static int32_t acc[CW_CHUNK];
  static const float spread[4] = {-.35f, .8f, -.9f, .6f};
  static const float uamp[2][4] = {{1.f, .50f, .34f, .24f}, {1.f, .25f, .25f, 0.f}};  /* one note: doubled, an octave up,
                                                                       * a fifth over that; a bass: mostly itself */
  static const int8_t uoff[4] = {0, 0, 12, 19};
  const float mot = 1.f + c->motion, inv = 1.f / (float)CW_CHUNK;
  const float b = c->env_s;
  const int fam = cw_family(c);
  int off[4] = {0, 0, 0, 0}, nv, v, i;
  const float wow = c->wow_s;
  float cents;
  float a1[4], sum = 0.f, r, lv0 = s->lv, lv1, pos, g1, fc, norm, m20, m21;

  /* the envelopes */
  if (s->stage == 1) {
    s->lv += s->lv < s->floor && s->atk < .06f ? .06f : s->atk;
    s->fe += (1.f - s->fe) * (s->lv < s->floor ? .06f : s->atk > .5f ? .5f : s->atk);
    if (s->lv >= 1.f) s->lv = 1.f, s->fe = s->fe > .8f ? s->fe : .8f, s->stage = c->gate || c->envk < .5f ? 2 : 3;
  } else if (s->stage == 2) {
    s->lv += (s->sus - s->lv) * s->dec;
    s->fe += (s->sus * .7f - s->fe) * s->fdec;
  } else {
    s->lv -= s->lv * s->rel;
    s->fe -= s->fe * (s->fdec < s->rel ? s->fdec : s->rel);
  }
  if (s->stage != 1 && s->lv < .0004f) {           /* over: silence, exactly */
    s->lv = 0.f;
    if (s->stage == 3 || s->sus == 0.f) {
      if (lv0 <= .0004f) { s->stage = 0; s->z[0] = s->z[1] = s->z[2] = s->z[3] = 0.f; return; }
    }
  }
  lv1 = s->lv;

  /* where on the row: the knob, the slow wander, the envelope; one family keeps to its own three waves */
  {
    const float lo = fam < 0 ? 0.f : (float)(fam * CW_NF), hi = fam < 0 ? (float)(CW_NW - 1) : lo + (float)(CW_NF - 1);
    const float wd = (fam < 0 ? .55f : .22f) * mot, mx = .12f;
    float d;
    cw_at(c->x_s, &SS);
    pos = c->x_s + (fam < 0 ? c->scene : 0.f) + wd * (cw_wave(c->lfo[8]) + c->walk + .5f * s->bright) +
          S->scan * (s->fe - .35f);
    pos = pos < lo ? lo : pos > hi ? hi : pos;
    if (!s->g) s->posa = pos;                      /* (the first time) */
    d = pos - s->posa;                             /* a wave takes 5 ms at the soonest, whoever moves it */
    d = d > mx ? mx : d < -mx ? -mx : d;
    pos = s->posa; s->posa += d; r = d;
    if (d) cw_at(pos, &SS);
  }

  cents = S->cents * c->wide;
  nv = cw_voices(s->chord, s->bass ? 0 : c->voicing_p ? c->voicing_p - 1 : c->voicing, off);
  for (i = 0; i < CW_CHUNK; i++) acc[i] = 0;
  for (v = 0; v < 4; v++) {
    /* (a high note alone: less of the octave and the fifth over it, they would be the loudest thing at 2 kHz) */
    a1[v] = nv > 1 ? (v < nv ? 1.f : .45f) : uamp[s->bass][v] * (v > 1 ? 1.f - .85f * cw_clip01((float)(s->note - 58) * .05f) : 1.f);
    sum += a1[v] * a1[v];
  }
  /* the second oscillator's level: on its way from added to subtracted it passes zero, and only there it changes from
   * running free to being locked */
  m20 = s->m2; m21 = S->mix2 * (s->bass ? .5f : nv > 1 ? 1.f : 1.f - .55f * cw_clip01((float)(s->note - 58) * .05f));
  if (s != &c->s[c->cur] && c->k_lv[0] + c->k_lv[1] > 0.f) m21 = 0.f;   /* (room for the keys' notes: the chord before
                                                    * rings out on one oscillator) */
  if (m20 == 0.f && lv0 == 0.f) m20 = m21;
  m21 = m20 + (m21 - m20 > .08f ? .08f : m21 - m20 < -.08f ? -.08f : m21 - m20);
  if (m20 * m21 < 0.f) m21 = 0.f;
  s->m2 = m21;
  {                                                /* the same loudness for every chord: 1 / sqrt(sum) */
    float q = 1.15f - .17f * sum;
    for (i = 0; i < 4; i++) q *= 1.5f - .5f * sum * q * q;
    norm = q * .50f / (1.f + .45f * (m21 < 0.f ? -m21 : m21));
  }
  for (v = 0; v < 4; v++) {
    int nn = s->note + (nv > 1 ? (v < nv ? off[v] : 12) : uoff[v]);
    const float dr = cw_wave(c->lfo[v]) * mot, dr2 = cw_wave(c->lfo[4 + v]) * mot;
    float w, w2, am0 = s->amp[v], am1 = a1[v] * norm;
    uint32_t inc, inc2;
    int k;
    while (nn > 80) nn -= 12;                      /* (over 830 Hz a chord's top only hurts: an octave down) */
    w = CW_W0(nn, s->fine);
    w *= 1.f + 5.8e-4f * (cents * .30f * spread[v] + dr * (v ? 1.6f : .5f) + wow);
    s->w[v] = w;
    s->amp[v] = am0 + (am1 - am0) * .25f;          /* a weight takes a few ms to change */
    am1 = s->amp[v];
    if (am0 + am1 < 1e-5f) continue;
    inc = (uint32_t)(w * 4294967296.f);
    if (m20 < 0.f || m21 < 0.f) {                  /* locked: a pulse, its width swaying */
      const float pw = S->pw + .15f * mot * dr2, dpw = (pw - s->pw[v]) * .02f;
      if (m20 == 0.f) s->ph2[v] = s->ph[v] + (uint32_t)(int32_t)(s->pw[v] * 4294967000.f);
      s->pw[v] += dpw;
      inc2 = inc + (uint32_t)(int32_t)(dpw * inv * 4294967296.f);
      if (s->stage == 1 && lv0 == 0.f) s->ph2[v] = s->ph[v] + (uint32_t)(int32_t)(s->pw[v] * 4294967000.f);
    } else {
      w2 = w * (1.f + 5.8e-4f * (cents * (v & 1 ? -1.f : 1.f) * (s->bass ? .6f : 1.f) + 1.4f * dr2));
      inc2 = (uint32_t)(w2 * 4294967296.f);
    }
    for (k = 0; k < (m20 == 0.f && m21 == 0.f ? 1 : 2); k++) {
      float p = k ? pos + S->pos2 : pos;
      int f0;
      int32_t fr, dfr = (int32_t)(r * inv * 65536.f), A, D;
      const float g0 = (k ? m20 : 1.f) * 65536.f, gg = (k ? m21 : 1.f) * 65536.f;
      uint32_t ph = k ? s->ph2[v] : s->ph[v];
      if (p > (float)(CW_NW - 1)) p = (float)(CW_NW - 1), dfr = dfr > 0 ? 0 : dfr;
      f0 = (int)p;
      if (f0 > CW_NW - 2) f0 = CW_NW - 2;
      fr = (int32_t)((p - (float)f0) * 65536.f);
      A = (int32_t)(am0 * g0); D = (int32_t)((am1 * gg - am0 * g0) * inv);
      cw_osc(acc, cw_mip0[f0], cw_mip0[f0 + 1], 24, &ph, k ? inc2 : inc, fr, dfr, A, D);
      if (k) s->ph2[v] = ph; else s->ph[v] = ph;
    }
  }

  /* the filter: knob B's place, the envelope, the wave knob, a slow breath, and the pitch */
  {
    /* (it follows the note up to E4 and then turns back a little: high chords stay as dark as low ones) */
    const float n60 = (float)(s->note - 60) * (1.f / 12.f);
    const float key = s->bass ? n60 : n60 < .33f ? .5f * n60 : .165f - .85f * (n60 - .33f), kw = c->wave_s - .35f;
    float base = b < .5f ? cw_lerp(-.3f, .3f, b * 2.f) : cw_lerp(.3f, 2.1f, (b - .5f) * 2.f);
    float amt = b < .5f ? cw_lerp(1.7f, 3.3f, b * 2.f) : cw_lerp(3.3f, 2.2f, (b - .5f) * 2.f);
    if (s->bass) { base -= .5f; amt *= .8f; }
    fc = 8.5f + key + base + S->cut + kw * (fam < 0 ? .4f : kw < 0.f ? 1.6f : 2.4f) + amt * S->env * s->fe +
         .4f * (c->heat - .33f) + .28f * s->bright * mot + .22f * mot * cw_wave(c->lfo[9]) + .15f * mot * c->walk;
    if (fc > 12.4f) fc = 12.4f;                    /* 5.4 kHz */
    if (fc < 5.5f) fc = 5.5f;
    fc = cw_exp2(fc) * (3.14159265f / 48000.f);
    g1 = fc * (1.f + fc * fc * (.33333f + fc * fc * (.13333f + fc * fc * .054f)));
    if (s->g == 0.f) s->g = g1;
    s->g += (g1 - s->g) * .5f;                     /* (it opens in a millisecond or two, without a step) */
  }
  {
    const float g = s->g, k1 = 1.75f - 1.25f * S->res, k2 = 1.5f;
    const float a = 1.f / (1.f + g * (g + k1)), a2 = g * a, a3 = g * a2;
    const float e = 1.f / (1.f + g * (g + k2)), e2 = g * e, e3 = g * e2;
    const float bp = S->bp * k1 * (s->bass ? 0.f : 1.6f), lp = 1.f - S->bp * (s->bass ? 0.f : 1.f);
    /* a pluck is short and a pad soft: a little more of both */
    const float eb = b < .45f ? 1.f + (.45f - b) * .95f : b < .72f ? 1.f - (b - .45f) * .7f : .81f + (b - .72f) * 1.6f;
    const int li = pos >= (float)(CW_NW - 1) ? CW_NW - 2 : (int)pos;
    const float mk = cw_lerp(cw_lvl[li], cw_lvl[li + 1], pos - (float)li) * eb;
    float lv, dl;
    float z0 = s->z[0], z1 = s->z[1], z2 = s->z[2], z3 = s->z[3];
    if (s->mk == 0.f) s->mk = mk;
    lv = lv0 * s->mk;
    s->mk += (mk * s->back - s->mk) * .1f;
    dl = (lv1 * s->mk - lv) * inv;
    if (s->bass) {                                 /* the clean sine under a bass, in step with its own fundamental */
      const uint32_t sinc = (uint32_t)(s->w[0] * 4294967296.f);
      uint32_t sp = s->ph[0] - sinc * CW_CHUNK;
      for (i = 0; i < CW_CHUNK; i++) {
        float q = (float)(int32_t)sp * (1.f / 2147483648.f);
        q = 4.f * q * (1.f - (q < 0.f ? -q : q));  /* two parabolas, then the bend that makes them a sine to -60 dB */
        q = q * (.775f + .225f * (q < 0.f ? -q : q));
        acc[i] += (int32_t)(q * (.42f * 131072.f));
        sp += sinc;
      }
    }
    for (i = 0; i < CW_CHUNK; i++) {
      float x, v3, v1, v2, y;
      x = (float)acc[i] * (1.f / 131072.f);
      v3 = x - z1; v1 = a * z0 + a2 * v3; v2 = z1 + a2 * z0 + a3 * v3;
      z0 = 2.f * v1 - z0; z1 = 2.f * v2 - z1;
      y = lp * v2 + bp * v1;
      v3 = y - z3; v1 = e * z2 + e2 * v3; v2 = z3 + e2 * z2 + e3 * v3;
      z2 = 2.f * v1 - z2; z3 = 2.f * v2 - z3;
      out[i] += v2 * lv;
      lv += dl;
    }
    s->z[0] = z0; s->z[1] = z1; s->z[2] = z2; s->z[3] = z3;
  }
}

/* one stage of the mix EQ, a chunk: a two-pole filter at g = tan(pi f / fs), damping k. y = x + ml low + mb band */
static CW_MID
void cw_eq(float *restrict x, float *restrict z, float g, float k, float mx, float mb, float ml) {
  const float a = 1.f / (1.f + g * (g + k)), a2 = g * a, a3 = g * a2;
  float z0 = z[0], z1 = z[1];
  int i;
  for (i = 0; i < CW_CHUNK; i++) {
    const float in = x[i], v3 = in - z1, v1 = a * z0 + a2 * v3, v2 = z1 + a2 * z0 + a3 * v3;
    z0 = 2.f * v1 - z0; z1 = 2.f * v2 - z1;
    x[i] = mx * in + mb * v1 + ml * v2;
  }
  z[0] = z0; z[1] = z1;
}

static CW_MID void cw_chunk(cw_t *c) {
  /* the slow movers: cycles a second, none a multiple of another, so a set never comes back to the same place */
  static const float rate[10] = {.31f, .23f, .37f, .29f, .41f, .33f, .47f, .38f, .021f, .013f};
  cw_sound_t SS;
  const cw_sound_t *const S = &SS;
  const float dt = (float)CW_CHUNK / 48000.f, inv = 1.f / (float)CW_CHUNK;
  const int fam = cw_family(c);
  static float dry[CW_CHUNK], low[CW_CHUNK];
  float ch, d1[3], dd[3], hp = c->hp;
  uint32_t di = c->di;
  const float mot = 1.f + c->motion;
  int i, bass = 0;

  if (c->pend && !--c->pend) c->envk = (float)c->pend_v * (1.f / 1023.f);
  if (c->late < 1000) c->late++;
  if (c->hang && !--c->hang) c->key = 0, cw_note_off(c);
  if (c->k_wait && !--c->k_wait) cw_key(c);
  for (i = 0; i < 10; i++) {
    c->lfo[i] += rate[i] * dt;
    if (c->lfo[i] >= 1.f) c->lfo[i] -= 1.f;
  }
  if ((c->walk_to - c->walk) * (c->walk_to - c->walk) < .0025f) c->walk_to = cw_rand(c);
  c->walk += (c->walk_to - c->walk) * (dt / 9.f);  /* a random walk, some 20 s a leg */
  c->wave_s += (c->wave - c->wave_s) * .045f;      /* the knobs glide: 15 ms */
  c->env_s += (c->envk - c->env_s) * .045f;
  {                                                /* where on the row, 24 waves in 80 ms at the fastest */
    float d = (fam < 0 ? c->wave_s * (float)(CW_NW - 1) : (float)(fam * CW_NF) + c->wave_s * (float)(CW_NF - 1)) - c->x_s;
    c->x_s += d > .2f ? .2f : d < -.2f ? -.2f : d;
    cw_at(c->x_s, &SS);
  }
  {
    const float wd = 1.f + .3f * (c->heat - .33f) + (c->width_p > 0.f ? .7f : .85f) * c->width_p;
    c->wide += (wd - c->wide) * .01f;
  }
  c->wow_s = S->wow * mot * (.7f * cw_wave(c->lfo[7]) + .6f * c->walk);

  for (i = 0; i < CW_CHUNK; i++) dry[i] = low[i] = 0.f;
  for (i = 0; i < 2; i++)
    if (c->s[i].stage) {
      bass |= c->s[i].bass;
      cw_set_render(c, &c->s[i], c->s[i].bass ? low : dry);
    }

  for (i = 0; i < 2; i++)                          /* the keys' long notes: singing glass */
    if (c->k_lv[i] > 0.f || c->k_up[i]) {
      static int32_t ka[CW_CHUNK];
      const float l0 = c->k_lv[i];
      float l1 = c->k_up[i] ? l0 + .004f : l0 - l0 * c->k_d[i];
      int k;
      if (l1 >= 1.f) l1 = 1.f, c->k_up[i] = 0;
      if (l1 < .0004f) l1 = 0.f;
      c->k_lv[i] = l1;
      for (k = 0; k < CW_CHUNK; k++) ka[k] = 0;
      cw_osc(ka, cw_mip0[0], cw_mip0[1], 24, &c->k_ph[i], (uint32_t)(c->k_w[i] * (1.f + 5.8e-4f * (2.f * cw_wave(c->lfo[i]) + c->wow_s)) * 4294967296.f),
             26000 + (int32_t)(20000.f * cw_wave(c->lfo[4 + i])), 0, (int32_t)(l0 * 65536.f), (int32_t)((l1 - l0) * inv * 65536.f));
      for (k = 0; k < CW_CHUNK; k++) dry[k] += (float)ka[k] * (CW_KEYS / 131072.f);
    }

  /* the mix EQ. Chords leave everything under 160 Hz to the kick and the bass and step back round 320 Hz; a bass
   * passes both. Then all of it: less at 3.7 kHz, where it hurts, and dark above 9 kHz */
  c->eq_s += (c->eq_p - c->eq_s) * .02f;
  {
    const float q = 1.f + c->eq_s, on = q < 1.f ? q : 1.f, more = q > 1.f ? q - 1.f : 0.f;
    const float gh = .00262f + on * .00785f + more * .00393f;       /* 40, 160, 220 Hz */
    const float gl = .99f - on * .3218f - more * .2118f;           /* 14 k, 9 k, 6.5 kHz */
    cw_eq(dry, c->q[0], gh, .7654f, 1.f, -.7654f, -1.f);
    cw_eq(dry, c->q[1], gh, 1.8478f, 1.f, -1.8478f, -1.f);
    cw_eq(dry, c->q[2], .020947f, 1.5f, 1.f, -.292f * 1.5f * (on + .7f * more), 0.f);
    if (bass) for (i = 0; i < CW_CHUNK; i++) dry[i] += low[i];
    cw_eq(dry, c->q[3], .24704f, 1.1f, 1.f, -.206f * 1.1f * (on + .8f * more), 0.f);
    cw_eq(dry, c->q[4], gl, 1.35f, 0.f, 0.f, 1.f);
  }

  /* the ensemble: three delays swaying against each other; the lows stay out of it, so they stay solid */
  ch = cw_clip01(S->chorus * (.4f + .6f * c->wide)) * .78f;
  c->cph[0] += S->rate * dt; c->cph[1] += 5.9f * dt;
  for (i = 0; i < 2; i++) if (c->cph[i] >= 1.f) c->cph[i] -= 1.f;
  for (i = 0; i < 3; i++) {                        /* (a third of a turn apart, slow and wide with a little fast in it: as in
                                                    * the old string machines, where the three pitches always add up to true) */
    float t, p = c->cph[0] + .33333f * (float)i, q = c->cph[1] + .33333f * (float)i;
    p -= p >= 1.f ? 1.f : 0.f; q -= q >= 1.f ? 1.f : 0.f;
    t = 190.f + 90.f * cw_wave(p) * (.5f + .5f * S->chorus) + 2.6f * S->chorus * cw_wave(q);
    d1[i] = c->cd[i];
    dd[i] = (t - c->cd[i]) * .05f * inv;           /* (a new sound's sway starts without a jump) */
    c->cd[i] = d1[i] + dd[i] * (float)CW_CHUNK;
  }
  {
    const float dch = (ch - c->ch_now) * .02f * inv;
    float cn = c->ch_now, dk = c->dk, ddk;
    /* the duck: down in 3 ms, held 35, back in some 150 */
    if (c->dk_n) c->dk_n--, c->dk += (c->dk_g - c->dk) * .22f;
    else c->dk += (1.f - c->dk) * .0095f;
    ddk = (c->dk - dk) * inv;
    for (i = 0; i < CW_CHUNK; i++) {
      float x = dry[i], h, w = 0.f, y;
      int k;
      hp += (x - hp) * .022f;                      /* 170 Hz */
      h = (x - hp) * 16384.f;
      c->dl[di & 511u] = (int16_t)(h > 32767.f ? 32767.f : h < -32767.f ? -32767.f : h);
      for (k = 0; k < 3; k++) {
        const int32_t q = (int32_t)(d1[k] * 256.f), a = q >> 8;
        const int32_t p0 = c->dl[(di - (uint32_t)a) & 511u], p1 = c->dl[(di - (uint32_t)a - 1u) & 511u];
        w += (float)(p0 * 256 + (p1 - p0) * (q & 255));
        d1[k] += dd[k];
      }
      y = x * (1.f - .22f * cn) + w * (.76f / (16384.f * 256.f)) * cn;
      cn += dch;
      di++;
      c->out[i] = cw_safe(y) * dk * .94f;          /* the safety clip: untouched up to 0.7 */
      dk += ddk;
    }
    c->ch_now = cn;
  }
  c->hp = hp; c->di = di;
}

/* Render n samples (float, -1..1). note, fine (0..255 of a semitone): what the NTS-1 plays now (bend, glide). */
static void cw_render(cw_t *c, int note, int fine, float lfo, float *out, int n) {
  int i;
  cw_set_t *s = &c->s[c->cur];
  (void)lfo;
  if ((note = cw_own(c, note)) >= 0 && s->stage && c->gate) {
    s->fine = fine;
    if (note != s->note) {
      s->note = note;
      if (c->late < CW_LATE) cw_kind(c, s);        /* (told of the note before its pitch) */
    }
  }
  for (i = 0; i < n; i++) {
    if (c->out_n >= CW_CHUNK) { cw_chunk(c); c->out_n = 0; }
    out[i] = c->out[c->out_n++];
  }
}
