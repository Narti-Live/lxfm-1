/*
 * CHORDWAVE 2: a polyphonic chord synth inside one oscillator slot of the Korg NTS-1 (mk1).
 *
 * One MIDI note in, a chord out: four notes of two oscillators each, their own envelope, a 24 dB filter, a sub, a
 * little noise and an ensemble chorus. A new chord does not cut the last one: that one rings out on the second set
 * of voices, as on a polyphonic synth.
 *   SHAPE (knob A, CC 54) : WAVE. through the sound's six waves, dark to bright, the filter opening a little with it
 *   ALT   (knob B, CC 55) : ENVELOPE. left a short dark pluck, middle the dub stab, right a slow open pad: attack,
 *                           decay, release and filter in one
 *   params 1-6            : sound, chord, voicing, chorus, sub, motion
 * TAKT picks the chord and the sound over the same CC 55, in a code no hand can turn (see cw_alt), so the knob stays
 * the player's. A note under E2 (40) is a bass: one note with its sub.
 *
 * Nothing in here jumps: phases run on, levels, filter and wave glide. Plain C with no SDK dependencies, so the same
 * code runs on the NTS-1 and in the host test. The platform provides CW_W0(note, fine) -> cycles per sample.
 */
#pragma once
#include <stdint.h>
#include "chordwave_tables.h"

#define CW_CHORDS 21
#define CW_ZONES 12
#define CW_VOICINGS 4
#define CW_BASS_BELOW 40
#define CW_CHUNK 32

/* Semitone offsets; 99 = unused voice. 0-14 as in 1.1. */
static const int8_t cw_chords[CW_CHORDS][4] = {
  { 0, 99, 99, 99},   /*  0 ROOT   single note                */
  { 0,  7, 12, 99},   /*  1 FIFTH  root, 5th, octave          */
  { 0,  3,  7, 12},   /*  2 MINOR  with octave                */
  { 0,  4,  7, 12},   /*  3 MAJOR  with octave                */
  { 0,  2,  7, 12},   /*  4 SUS2                              */
  { 0,  5,  7, 12},   /*  5 SUS4                              */
  { 0,  3,  7, 10},   /*  6 MIN7                              */
  { 0,  4,  7, 11},   /*  7 MAJ7                              */
  { 0,  4,  7, 10},   /*  8 DOM7                              */
  { 0,  3,  6, 10},   /*  9 M7b5   (half-diminished)          */
  { 0,  3, 10, 14},   /* 10 MIN9   (no 5th)                   */
  { 0,  7, 10, 15},   /* 11 DUB    open minor 7               */
  { 0,  7, 13, 99},   /* 12 FLAT 2   root, 5th, minor 9th     */
  { 0,  6, 12, 99},   /* 13 TRITONE  root, tritone, octave    */
  { 0, 10, 13, 99},   /* 14 FLAT 9   root, minor 7th, minor 9 */
  { 0,  3,  7, 14},   /* 15 ADD9     minor add 9              */
  { 0,  5, 10, 15},   /* 16 QUART    stacked fourths          */
  { 0,  5, 10, 12},   /* 17 SUS7                              */
  { 0,  4, 11, 14},   /* 18 MAJ9     (no 5th)                 */
  { 0,  3, 10, 17},   /* 19 MIN11    (no 5th, no 9th)         */
  { 0,  7,  9, 15},   /* 20 MIN6     open                     */
};
/* the CC for each chord. 0-11 the middle of 1.1's zones; the others the top edge of a relative's zone, which is what
 * an older CHORDWAVE plays for them */
static const uint8_t cw_cc[CW_CHORDS] = {5, 16, 26, 37, 48, 58, 69, 80, 90, 101, 112, 122, 20, 105, 73, 30, 62, 94, 84,
                                         116, 126};
static inline int cw_cc_for_chord(int i) { return cw_cc[i]; }
/* a 10-bit value to the nearest code's number, -1 if none is within a step and a half */
static int cw_near(uint32_t v10, const uint8_t *codes, int n) {
  int i, best = -1, bd = 13;
  for (i = 0; i < n; i++) {
    int d = (int)v10 - ((codes[i] << 3) | (codes[i] >> 4));
    if (d < 0) d = -d;
    if (d < bd) bd = d, best = i;
  }
  return best;
}

/* ---- the sounds ------------------------------------------------------------------------------------------------ */
typedef struct {
  float mix2;          /* the second oscillator: below 0 it is subtracted, which with a saw makes a pulse      */
  float cents;         /* its detune; the whole chord spreads by the same                                       */
  float pw, pwr;       /* locked to the first and shifted by pw, swaying at pwr Hz (0: runs free, detuned)      */
  float pos2;          /* where in the waves it reads, against the first                                       */
  float scan;          /* the filter envelope also moves the wave                                              */
  float cut, env;      /* the filter: octaves against knob B's own, and how far the envelope opens it (x)      */
  float res, bp;       /* resonance 0..1, bandpass share                                                       */
  float sub, noise, chorus, rate;
  float drive;
  float g0, g1;        /* loudness, wave knob at 0 and at 1 (measured: every sound plays equally loud)      */
} cw_sound_t;
static const cw_sound_t cw_sounds[CW_NT] = {
  /*           mix2  cents  pw    pwr   pos2  scan   cut   env   res   bp    sub   noise  chor  rate  drive */
  /* DUB    */ { .75f, 11.f, 0.f,  0.f,  .06f, .10f,  0.0f, 1.00f, .34f, .30f, .20f, .030f, .35f, .31f, 1.25f, 1.48f, 1.39f},
  /* POLY   */ {-.85f,  5.f, .33f, .37f, .00f, .05f,  0.3f, .85f, .16f, .00f, .32f, .012f, .85f, .51f, 1.05f, 1.10f, 1.06f},
  /* BRASS  */ { .80f, 14.f, 0.f,  0.f, -.10f, .22f,  0.2f, 1.10f, .22f, .00f, .15f, .006f, .30f, .27f, 1.20f, 1.11f, 1.32f},
  /* STRING */ { .90f, 10.f, 0.f,  0.f,  .10f, .00f,  0.9f, .55f, .08f, .00f, .06f, .014f, 1.0f, .62f, 1.00f, 1.27f, 1.55f},
  /* WAVE   */ { .70f,  7.f, 0.f,  0.f,  .22f, .42f,  1.0f, .75f, .12f, .00f, .16f, .004f, .30f, .23f, 1.10f, 1.90f, 2.65f},
  /* VOX    */ { .75f,  8.f, 0.f,  0.f, -.16f, .16f,  0.8f, .60f, .12f, .00f, .12f, .026f, .70f, .41f, 1.00f, 1.38f, 1.93f},
  /* GLASS  */ { .60f,  6.f, 0.f,  0.f,  .08f, .24f,  1.1f, .70f, .06f, .00f, .24f, .004f, .55f, .47f, 1.05f, 1.28f, 1.39f},
  /* METAL  */ { .70f, 19.f, 0.f,  0.f,  .30f, .30f,  0.2f, 1.15f, .46f, .20f, .22f, .022f, .20f, .19f, 1.45f, 1.22f, 1.21f},
};

/* the sub under a chord or a single note, against a bass's: measured, so that the note played is what you hear and the
 * sub, an octave down, stays 9 dB under it (2.0 had it on top, which sounded an octave too low) */
static const float cw_subc[CW_NT] = {.26f, .20f, .38f, .68f, .17f, .25f, .20f, .29f};

/* one set of voices: a whole chord */
typedef struct {
  uint32_t ph[4], ph2[4], sph;
  float amp[4];                    /* each note's weight, glides */
  float w[4];                      /* its pitch, cycles a sample */
  float pw[4];                     /* the second read's offset now, cycles */
  float lv, fe;                    /* the level and the filter envelope */
  float atk, dec, sus, rel, fdec;  /* per chunk */
  float bright, wob;               /* this note's own little difference */
  float z[4];                      /* the filter: two 12 dB stages */
  float g, sub, posa, mk, back;
  float floor;                     /* a pad after a pad: it starts from the level of the last */
  int stage;                       /* 0 off, 1 attack, 2 decay, 3 released */
  int note, fine, bass, chord, snd;
} cw_set_t;

typedef struct {
  /* the player's */
  float wave, envk;                /* knob A, knob B */
  int sound_p, chord_p, voicing_p; /* the menu: 0 = AUTO (TAKT), else 1.. */
  float chorus_p, sub_p, motion;   /* -1..1, 0 the sound's own */
  /* TAKT's */
  int sound, chord, voicing;
  float sub_t;
  /* the code on ALT */
  uint32_t r1, r2;                 /* the last two values */
  int pend, late;                  /* a jump waiting to be told from a code; chunks since the note began */
  uint32_t pend_v;
  int undo_n; float undo;          /* a code that began right next to the knob was taken for a turn: taken back */
  /* state */
  cw_set_t s[2];
  int cur, gate;
  float lfo[10];
  float walk, walk_to;
  uint32_t rnd;
  float wave_s, env_s;             /* the knobs, smoothed */
  float hp, cph[2], cd[2];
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
static inline float cw_rand(cw_t *c) {             /* -1..1 */
  c->rnd = c->rnd * 1664525u + 1013904223u;
  return (float)(int32_t)c->rnd * (1.f / 2147483648.f);
}

static void cw_init(cw_t *c) {
  uint32_t i;
  uint8_t *p = (uint8_t *)c;
  for (i = 0; i < sizeof *c; i++) p[i] = 0;
  c->wave = c->wave_s = .4f; c->envk = c->env_s = .45f;
  c->chord = 6;
  c->sub_t = 1.f;
  c->rnd = 0x2F6E2B1u;
  c->pend = 0; c->late = 1000;
  c->r1 = c->r2 = 512;
  for (i = 0; i < 10; i++) c->lfo[i] = .137f * (float)i;
  for (i = 0; i < 4; i++) {
    c->s[0].ph[i] = i * 0x3A000000u; c->s[1].ph[i] = i * 0x51000000u + 0x1000000u;
    c->s[0].ph2[i] = i * 0x67000000u + 0x9000000u; c->s[1].ph2[i] = i * 0x2B000000u;
    c->s[0].pw[i] = c->s[1].pw[i] = .3f;
  }
  c->cph[1] = .5f;
  c->cd[0] = c->cd[1] = 150.f;
  c->out_n = CW_CHUNK;
}

/* ---- ALT: the player's knob and TAKT's code on one controller ---------------------------------------------------
 * 0, 127, v  : v = the chord (cw_cc_for_chord)
 * 127, 0, v  : v = a command, 4 n + 2: 0-7 the sound, 8-11 the voicing, 12-15 the sub (off .. full)
 * A knob cannot go from one end to the other between two readings, so nothing it does is taken for a code. A value far
 * from the knob's last waits 60 ms for the rest of a code before it counts as a (very fast) turn. */
#define CW_LATE (48000 * 30 / 1000 / CW_CHUNK)     /* a chord that comes up to 30 ms after its note still is that note's */
static int cw_chord_now(const cw_t *c) { return c->chord_p ? c->chord_p - 1 : c->chord; }
static void cw_alt(cw_t *c, uint32_t v) {
  const uint32_t a = c->r2, b = c->r1;
  int32_t d;
  c->r2 = b; c->r1 = v;
  if (a <= 15u && b >= 1000u) {
    int i = cw_near(v, cw_cc, CW_CHORDS);
    if (i >= 0) {
      c->pend = 0;
      if (c->undo_n) c->envk = c->undo, c->undo_n = 0;
      c->chord = i;
      if (c->late < CW_LATE && !c->s[c->cur].bass) c->s[c->cur].chord = cw_chord_now(c);
      c->r2 = c->r1 = 512;                         /* (the next code starts afresh) */
      return;
    }
  }
  if (a >= 1000u && b <= 15u && v < 520u) {
    int n = ((int)v - 8) / 32;                     /* 4 n + 2 in 7 bits is 32 n + 16 in 10 */
    c->pend = 0;
    if (c->undo_n) c->envk = c->undo, c->undo_n = 0;
    if (n < 8) c->sound = n;
    else if (n < 12) c->voicing = n - 8;
    else if (n < 16) c->sub_t = (float)(n - 12) * (1.f / 3.f) * 1.5f;
    c->r2 = c->r1 = 512;
    return;
  }
  d = (int32_t)v - (int32_t)(c->envk * 1023.f);
  if (d > 160 || d < -160) {
    c->pend = 48000 * 60 / 1000 / CW_CHUNK;
    c->pend_v = v;
    return;
  }
  c->pend = 0;
  if ((v <= 15u || v >= 1000u) && !c->undo_n) c->undo = c->envk, c->undo_n = 48000 * 60 / 1000 / CW_CHUNK;
  c->envk = (float)v * (1.f / 1023.f);
}

/* ---- notes ------------------------------------------------------------------------------------------------------ */
static void cw_kind(const cw_t *c, cw_set_t *s) {
  s->bass = s->note < CW_BASS_BELOW;
  s->chord = s->bass ? 0 : cw_chord_now(c);
}
static void cw_note_on(cw_t *c, int note, int fine) {
  cw_set_t *o = &c->s[c->cur], *s;
  const float b = c->envk;
  float dec;
  if (o->stage) {                                  /* the chord before rings out, softer, for a while */
    const float r = cw_step(.10f + .5f * b), own = o->stage == 3 ? o->rel : o->dec;
    o->rel = own > r ? own : r;
    o->stage = 3; o->back = .7f;
    c->cur ^= 1;
  }
  s = &c->s[c->cur];
  s->note = note; s->fine = fine;
  cw_kind(c, s);
  s->snd = (c->sound_p ? c->sound_p - 1 : c->sound) % CW_NT;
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
  c->gate = 0;
  if (s->stage == 2) s->stage = 3;                 /* (one still in its attack swells to its top first: a pad speaks
                                                    * however short the note) */
}

/* Voice semitone offsets for a chord and voicing. Returns voice count. */
static int cw_voices(int chord, int voicing, int off[4]) {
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

/* one oscillator into the mix, a chunk: two neighbouring waves read at the same place and mixed
 * (fr, dfr: 16.16 of a wave; am, dam: 16.16). Mixing the two waves first takes the fewest steps */
static __attribute__((noinline))
void cw_osc(int32_t *restrict acc, const int8_t *restrict a, const int8_t *restrict b, uint32_t sh, uint32_t *php,
            uint32_t inc, int32_t fr, int32_t dfr, int32_t am, int32_t dam) {
  uint32_t ph = *php;
  int32_t *const end = acc + CW_CHUNK;
  /* the wave and the level move in steps of 8 samples (a sixth of a millisecond) */
  while (acc != end) {
    const int32_t f8 = fr >> 8, a8 = am >> 6;
    int32_t *const e8 = acc + 8;
#pragma GCC unroll 1
    while (acc != e8) {
      const uint32_t x = ph >> sh, i = x >> 8;     /* 8 bits of a point */
      const int32_t p = a[i], q = a[i + 1u];
      const int32_t u = p * 256 + (b[i] - p) * f8, w = q * 256 + (b[i + 1u] - q) * f8;
      *acc++ += ((u + (((w - u) * (int32_t)(x & 255u)) >> 8)) * a8) >> 10;
      ph += inc;
    }
    fr += dfr * 8; am += dam * 8;
  }
  *php = ph;
}

/* a chunk of one set, through its filter, added to out */
static void cw_set_render(cw_t *c, cw_set_t *s, float *out) {
  const cw_sound_t *S = &cw_sounds[s->snd];
  static int32_t acc[CW_CHUNK];
  static const float spread[4] = {-.35f, .8f, -.9f, .6f};
  static const float uamp[4] = {1.f, .50f, .34f, .24f};   /* one note: doubled, an octave up, a fifth over that */
  static const int8_t uoff[4] = {0, 0, 12, 19};
  const float mot = 1.f + c->motion, inv = 1.f / (float)CW_CHUNK;
  const float b = c->env_s;
  int off[4] = {0, 0, 0, 0}, nv, v, i;
  float a1[4], sum = 0.f, r, lv0 = s->lv, lv1, pos, posb, g1, fc, fmax;
  float voct = 0.f;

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

  /* where in the waves: the knob, the slow wander, the envelope */
  pos = c->wave_s + .05f * mot * cw_wave(c->lfo[8]) + .05f * mot * c->walk + .03f * mot * s->bright;
  pos = pos * (s->bass ? .7f : 1.f) + S->scan * (s->fe - .35f);
  posb = pos + S->pos2;
  if (!s->g) s->posa = pos;                        /* (the first time) */
  {
    float d = pos - s->posa;                       /* a new note's sweep takes 4 ms at the soonest */
    const float mx = (float)CW_CHUNK / 192.f * .5f;
    pos = s->posa; d = d > mx ? mx : d < -mx ? -mx : d;
    s->posa += d; posb = pos + S->pos2;
    pos = cw_clip01(pos); posb = cw_clip01(posb);
    r = d;
  }

  nv = cw_voices(s->chord, s->bass ? 0 : c->voicing_p ? c->voicing_p - 1 : c->voicing, off);
  for (i = 0; i < CW_CHUNK; i++) acc[i] = 0;
  for (v = 0; v < 4; v++) {
    a1[v] = nv > 1 ? (v < nv ? 1.f : .45f) : (s->bass && v == 3 ? 0.f : uamp[v]);
    sum += a1[v] * a1[v];
  }
  {                                                /* the same loudness for every chord: 1 / sqrt(sum) */
    float q = 1.15f - .17f * sum;
    for (i = 0; i < 4; i++) q *= 1.5f - .5f * sum * q * q;
    voct = q * .50f / (1.f + .45f * (S->mix2 < 0.f ? -S->mix2 : S->mix2));
  }
  for (v = 0; v < 4; v++) {
    int nn = s->note + (nv > 1 ? (v < nv ? off[v] : 12) : uoff[v]);
    const float dr = cw_wave(c->lfo[v]) * mot, dr2 = cw_wave(c->lfo[4 + v]) * mot;
    float w, w2, am0 = s->amp[v], am1 = a1[v] * voct, f;
    uint32_t inc, inc2;
    int k, hi;
    if (nn > 120) nn = 120;
    w = CW_W0(nn, s->fine);
    w *= 1.f + 5.8e-4f * (S->cents * .30f * spread[v] + dr * (v ? 1.6f : .5f));
    if (s->w[v] == 0.f) s->w[v] = w;
    s->w[v] = w;
    f = w * 48000.f;
    s->amp[v] = am0 + (am1 - am0) * .25f;          /* a weight takes a few ms to change */
    am1 = s->amp[v];
    if (am0 + am1 < 1e-5f) continue;
    inc = (uint32_t)(w * 4294967296.f);
    if (S->pw != 0.f) {                            /* locked: a pulse, its width swaying */
      const float pw = S->pw + .17f * mot * dr2, dpw = (pw - s->pw[v]) * .02f;
      s->pw[v] += dpw;
      inc2 = inc + (uint32_t)(int32_t)(dpw * inv * 4294967296.f);
      if (s->stage == 1 && lv0 == 0.f) s->ph2[v] = s->ph[v] + (uint32_t)(int32_t)(s->pw[v] * 4294967000.f);
    } else {
      w2 = w * (1.f + 5.8e-4f * (S->cents * (v & 1 ? -1.f : 1.f) * (s->bass ? .5f : 1.f) + 1.4f * dr2));
      inc2 = (uint32_t)(w2 * 4294967296.f);
    }
    hi = f > 720.f;                                /* high notes: the waves with fewer harmonics */
    for (k = 0; k < 2; k++) {
      const float p = (k ? posb : pos) * (float)(CW_NF - 1);
      int f0 = (int)p;
      int32_t fr, dfr;
      const float g = (k ? S->mix2 : 1.f) * 65536.f;
      const uint32_t phs = k ? s->ph2[v] : s->ph[v];
      uint32_t ph = phs;
      if (f0 > CW_NF - 2) f0 = CW_NF - 2;
      fr = (int32_t)((p - (float)f0) * 65536.f);
      dfr = (int32_t)(r * (float)(CW_NF - 1) * inv * 65536.f);
      if (p + r * 5.f > 5.f || p + r * 5.f < 0.f) dfr = 0;
      {
        const int32_t A = (int32_t)(am0 * g), D = (int32_t)((am1 - am0) * g * inv);
        if (hi) cw_osc(acc, cw_mip1[s->snd * CW_NF + f0], cw_mip1[s->snd * CW_NF + f0 + 1], 17, &ph, k ? inc2 : inc, fr, dfr, A, D);
        else cw_osc(acc, cw_mip0[s->snd * CW_NF + f0], cw_mip0[s->snd * CW_NF + f0 + 1], 16, &ph, k ? inc2 : inc, fr, dfr, A, D);
      }
      if (k) s->ph2[v] = ph; else s->ph[v] = ph;
    }
  }

  /* the filter: knob B's place, the envelope, the wave knob, a slow breath, and the pitch */
  {
    float key = (float)(s->note - 60) * (1.f / 12.f) * (s->bass ? 1.f : .6f);
    float base = b < .5f ? cw_lerp(-.3f, .3f, b * 2.f) : cw_lerp(.3f, 2.1f, (b - .5f) * 2.f);
    float amt = b < .5f ? cw_lerp(1.7f, 3.3f, b * 2.f) : cw_lerp(3.3f, 2.2f, (b - .5f) * 2.f);
    if (s->bass) { base -= .5f; amt *= .8f; key -= .0f; }
    fc = 8.35f + key + base + S->cut + (c->wave_s - .35f) * (c->wave_s < .35f ? 1.6f : 2.6f) + amt * S->env * s->fe + .28f * s->bright * mot +
         .22f * mot * cw_wave(c->lfo[9]) + .15f * mot * c->walk;
    fmax = 13.5f;                                  /* 11.6 kHz */
    if (fc > fmax) fc = fmax;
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
    const float ns = S->noise * (.4f + .6f * s->fe) * (1.f / 2147483648.f);
    const float su = (s->bass ? 1.9f : cw_subc[s->snd]) * S->sub * c->sub_t * (1.f + c->sub_p) * .55f;
    const float dsu = (su - s->sub) * inv;
    /* a pluck is short and a pad soft: a little more of both */
    const float eb = b < .45f ? 1.f + (.45f - b) * .95f : b < .72f ? 1.f - (b - .45f) * .7f : .81f + (b - .72f) * 1.6f;
    const float mk = cw_lerp(S->g0, S->g1, c->wave_s) * eb;
    float lv, dl, sb = s->sub;
    if (s->mk == 0.f) s->mk = mk;
    lv = lv0 * s->mk;
    s->mk += (mk * s->back - s->mk) * .1f;
    dl = (lv1 * s->mk - lv) * inv;
    float z0 = s->z[0], z1 = s->z[1], z2 = s->z[2], z3 = s->z[3];
    /* the sub: a rounded square an octave down (a bass: at its own pitch, under it the ear needs nothing more) */
    const uint32_t sinc = (uint32_t)(s->w[0] * (s->bass ? 1.f : .5f) * 4294967296.f);
    uint32_t sp = s->sph, rn = c->rnd;
    for (i = 0; i < CW_CHUNK; i++) {
      float x, v3, v1, v2, y, q = (float)(int32_t)sp * (1.f / 2147483648.f);
      q = 4.f * q * (1.f - (q < 0.f ? -q : q));    /* a parabola sine */
      rn = rn * 1664525u + 1013904223u;
      x = (float)acc[i] * (1.f / 32768.f) + (float)(int32_t)rn * ns + q * (1.5f - .5f * q * q) * sb;
      sb += dsu; sp += sinc;
      v3 = x - z1; v1 = a * z0 + a2 * v3; v2 = z1 + a2 * z0 + a3 * v3;
      z0 = 2.f * v1 - z0; z1 = 2.f * v2 - z1;
      y = lp * v2 + bp * v1;
      v3 = y - z3; v1 = e * z2 + e2 * v3; v2 = z3 + e2 * z2 + e3 * v3;
      z2 = 2.f * v1 - z2; z3 = 2.f * v2 - z3;
      out[i] += v2 * lv;
      lv += dl;
    }
    s->z[0] = z0; s->z[1] = z1; s->z[2] = z2; s->z[3] = z3;
    s->sph = sp; s->sub = su; c->rnd = rn;
  }
}

static void cw_chunk(cw_t *c) {
  /* the slow movers: cycles a second, none a multiple of another, so a set never comes back to the same place */
  static const float rate[10] = {.31f, .23f, .37f, .29f, .41f, .33f, .47f, .38f, .021f, .013f};
  const cw_sound_t *S = &cw_sounds[c->s[c->cur].snd];
  const float dt = (float)CW_CHUNK / 48000.f, inv = 1.f / (float)CW_CHUNK;
  static float dry[CW_CHUNK];
  float ch, d1[2], dd[2], hp = c->hp;
  uint32_t di = c->di;
  int i;

  if (c->pend && !--c->pend) c->envk = (float)c->pend_v * (1.f / 1023.f);
  if (c->undo_n) c->undo_n--;
  if (c->late < 1000) c->late++;
  for (i = 0; i < 10; i++) {
    float r = rate[i];
    if (i >= 4 && i < 8 && S->pwr > 0.f) r *= S->pwr * 2.4f;
    c->lfo[i] += r * dt;
    if (c->lfo[i] >= 1.f) c->lfo[i] -= 1.f;
  }
  if ((c->walk_to - c->walk) * (c->walk_to - c->walk) < .0025f) c->walk_to = cw_rand(c);
  c->walk += (c->walk_to - c->walk) * (dt / 9.f);  /* a random walk, some 20 s a leg */
  c->wave_s += (c->wave - c->wave_s) * .06f;
  c->env_s += (c->envk - c->env_s) * .06f;

  for (i = 0; i < CW_CHUNK; i++) dry[i] = 0.f;
  for (i = 0; i < 2; i++)
    if (c->s[i].stage) cw_set_render(c, &c->s[i], dry);

  /* the ensemble: two delays swaying against each other; the lows stay out of it, so they stay solid */
  ch = cw_clip01(S->chorus * (1.f + c->chorus_p)) * .72f;
  for (i = 0; i < 2; i++) {
    float t;
    c->cph[i] += S->rate * (i ? 1.31f : 1.f) * dt;
    if (c->cph[i] >= 1.f) c->cph[i] -= 1.f;
    t = 170.f + 82.f * cw_wave(c->cph[i]) * (.5f + .5f * S->chorus) + (i ? 60.f : 0.f);
    d1[i] = c->cd[i];
    dd[i] = (t - c->cd[i]) * .05f * inv;           /* (a new sound's sway starts without a jump) */
    c->cd[i] = d1[i] + dd[i] * (float)CW_CHUNK;
  }
  {
    const float dch = (ch - c->ch_now) * .02f * inv, drv = S->drive * .92f;
    float cn = c->ch_now;
    for (i = 0; i < CW_CHUNK; i++) {
      float x = dry[i], h, w = 0.f, y;
      int k;
      hp += (x - hp) * .022f;                      /* 170 Hz */
      h = (x - hp) * 16384.f;
      c->dl[di & 511u] = (int16_t)(h > 32767.f ? 32767.f : h < -32767.f ? -32767.f : h);
      for (k = 0; k < 2; k++) {
        const int32_t q = (int32_t)(d1[k] * 256.f), a = q >> 8;
        const int32_t p0 = c->dl[(di - (uint32_t)a) & 511u], p1 = c->dl[(di - (uint32_t)a - 1u) & 511u];
        w += (float)(p0 * 256 + (p1 - p0) * (q & 255));
        d1[k] += dd[k];
      }
      y = x * (1.f - .22f * cn) + w * (1.f / (16384.f * 256.f)) * cn;
      cn += dch;
      di++;
      c->out[i] = cw_soft(y * drv) * .94f;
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
  if (s->stage && c->gate) {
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
