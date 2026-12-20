/*
 * CHORDWAVE: a wavetable chord oscillator for the Korg NTS-1 (mk1).
 *
 * One MIDI note in, a chord of up to four wavetable voices out.
 *   SHAPE (knob A, CC 54) : position in the wavetable (morph)
 *   ALT   (knob B, CC 55) : chord type, 12 zones (see cw_chords)
 *   params 1-6            : table, voicing, detune, sweep, sweep time, grit
 *
 * Plain C with no SDK dependencies, so the same code runs on the NTS-1
 * and in the host test (tests/cw_test.c). The platform provides
 * CW_W0(note, fine) -> phase increment per sample (cycles/sample).
 */
#pragma once
#include <stdint.h>
#include "chordwave_tables.h"

#define CW_CHORDS 12
#define CW_VOICINGS 4
#define CW_GRITS 3

/* Semitone offsets; 99 = unused voice. */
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
};

/* ALT value (0..1023) to chord zone. A MIDI CC value c arrives as about
 * c*8, so TAKT sends cw_cc_for_chord(i) to hit the middle of zone i. */
static inline int cw_chord_of(uint16_t v10) {
  int z = (int)v10 * CW_CHORDS / 1024;
  return z < 0 ? 0 : z >= CW_CHORDS ? CW_CHORDS - 1 : z;
}
static inline int cw_cc_for_chord(int i) { return (i * 128 + 64) / CW_CHORDS; }

typedef struct {
  /* parameters */
  int table, voicing, grit, chord;
  float shape, detune, sweep, sweep_time;
  /* state */
  float ph[4];
  float env, env_k;
  float pos_last;
  float hold;
  int hold_n;
} cw_t;

static inline float cw_clip01(float x) { return x < 0.f ? 0.f : x > 1.f ? 1.f : x; }

static void cw_init(cw_t *c) {
  int i;
  c->table = 0; c->voicing = 0; c->grit = 0; c->chord = 6;
  c->shape = 0.f; c->detune = 0.f; c->sweep = 0.f; c->sweep_time = 0.3f;
  for (i = 0; i < 4; i++) c->ph[i] = 0.f;
  c->env = 0.f; c->env_k = 0.9995f; c->pos_last = -1.f;
  c->hold = 0.f; c->hold_n = 0;
}

/* Sweep time 0..1 -> 15 ms .. 3 s decay (per-sample factor at 48 kHz). */
static void cw_set_sweep_time(cw_t *c, float t) {
  /* tau = 15 ms * 200^t, with 200^t = e^(5.3 t) as (1 + 5.3t/256)^256 */
  float tau, g = 1.f + 5.2983f * cw_clip01(t) / 256.f;
  int i;
  c->sweep_time = t;
  for (i = 0; i < 8; i++) g *= g;
  tau = 0.015f * g;
  if (tau > 3.f) tau = 3.f;
  /* exp(-1/(tau*48000)) without libm: 1 - x + x^2/2 is exact enough here */
  {
    float x = 1.f / (tau * 48000.f);
    c->env_k = 1.f - x + 0.5f * x * x;
  }
}

static void cw_note_on(cw_t *c) {
  c->ph[0] = 0.f; c->ph[1] = 0.25f; c->ph[2] = 0.5f; c->ph[3] = 0.75f;
  c->env = 1.f;
}

/* Voice semitone offsets for the current chord and voicing. Returns voice count. */
static int cw_voices(const cw_t *c, int off[4]) {
  const int8_t *ch = cw_chords[c->chord];
  int n = 0, i;
  for (i = 0; i < 4; i++) if (ch[i] != 99) off[n++] = ch[i];
  if (n >= 3) {
    switch (c->voicing) {
    case 1: off[1] += 12; break;                  /* OPEN: 2nd voice up an octave   */
    case 2: off[n - 2] -= 12; break;              /* DROP: 2nd from top down an oct */
    case 3: off[1] += 12; off[3 < n ? 3 : n - 1] += 12; break; /* WIDE */
    default: break;
    }
  } else if (n == 2 && c->voicing == 3) {
    off[1] += 12;
  }
  return n;
}

/* 4-point polynomial read of two neighbouring frames a and b, mixed
 * by fr. Mixing the four points first keeps it to one cubic per voice. */
static inline __attribute__((always_inline))
float cw_read2(const int16_t *a, const int16_t *b, int len, float fr, float ph) {
  const int m = len - 1;
  float x = ph * (float)len, t, y[4];
  int i = (int)x, k;
  t = x - (float)i;
  for (k = 0; k < 4; k++) {
    int j = (i + k - 1) & m;
    y[k] = (float)a[j] + fr * (float)(b[j] - a[j]);
  }
  {
    /* Optimal 4-point 3rd-order interpolator for 2x oversampled data
     * (O. Niemitalo, "Polynomial interpolators for high-quality resampling
     * of oversampled audio", 2001). Each table holds 32 harmonics in 128
     * samples, i.e. exactly 2x oversampled, so this rejects the images
     * that cause inharmonic grit far better than a plain cubic. */
    const float z = t - 0.5f;
    const float e1 = y[2] + y[1], o1 = y[2] - y[1];
    const float e2 = y[3] + y[0], o2 = y[3] - y[0];
    const float c0 = e1 * 0.45868970870461956f + e2 * 0.04131401926395584f;
    const float c1 = o1 * 0.48068024766578432f + o2 * 0.17577925564495955f;
    const float c2 = e1 * -0.246185007019907091f + e2 * 0.24614027139700284f;
    const float c3 = o1 * -0.36030925263849456f + o2 * 0.10174985775982505f;
    return ((c3 * z + c2) * z + c1) * z + c0;
  }
}

static inline float cw_soft(float x) {
  if (x > 3.f) return 1.f;
  if (x < -3.f) return -1.f;
  return x * (27.f + x * x) / (27.f + 9.f * x * x);
}

/* Render n samples (float, about -1..1) for MIDI note + fine (0..255 of
 * a semitone). lfo is the NTS-1's shape LFO, -1..1. */
static void cw_render(cw_t *c, int note, int fine, float lfo, float *out, int n) {
  static const float det[4] = {0.f, 1.f, -0.8f, 0.6f};
  int off[4], nv = cw_voices(c, off), v, s;
  float w[4], m1[4];
  /* per voice count, measured so every chord type plays at the same level */
  static const float gn[5] = {0.f, 0.78f, 0.53f, 0.45f, 0.37f};
  float gain = gn[nv] * (1.f / 32768.f);
  float pos_end, pos_a, dpos;

  for (v = 0; v < nv; v++) {
    int nn = note + off[v];
    float f;
    if (nn < 0) nn = 0;
    if (nn > 150) nn = 150;
    /* detune up to about +/-12 cents per voice */
    w[v] = CW_W0(nn, fine) * (1.f + c->detune * 0.007f * det[v]);
    if (w[v] > 0.45f) w[v] = 0.45f;
    f = w[v] * 48000.f;
    /* mip crossfade 560..800 Hz: 32 harmonics below, 10 harmonics above */
    m1[v] = cw_clip01((f - 560.f) / 240.f);
  }

  /* wave position for this block: knob + LFO + sweep envelope */
  {
    float env_end = c->env;
    for (s = 0; s < n; s++) env_end *= c->env_k;
    pos_end = cw_clip01(c->shape + lfo * 0.5f + c->sweep * env_end);
    pos_a = c->pos_last < 0.f ? pos_end : c->pos_last;
    dpos = (pos_end - pos_a) / (float)n;
    c->env = env_end;
    c->pos_last = pos_end;
  }

  {
    const int base = c->table * CW_NF;
    for (s = 0; s < n; s++) {
      float pos = (pos_a + dpos * (float)(s + 1)) * (float)(CW_NF - 1);
      int f0 = (int)pos;
      float fr, acc = 0.f;
      if (f0 >= CW_NF - 1) { f0 = CW_NF - 2; fr = 1.f; } else fr = pos - (float)f0;
      for (v = 0; v < nv; v++) {
        float ph = c->ph[v], y;
        /* read only the table(s) this voice needs: both only inside the
         * 560..800 Hz crossfade band */
        if (m1[v] < 1.f)
          y = cw_read2(cw_mip0[base + f0], cw_mip0[base + f0 + 1], CW_N0, fr, ph);
        else
          y = 0.f;
        if (m1[v] > 0.f) {
          float y1 = cw_read2(cw_mip1[base + f0], cw_mip1[base + f0 + 1], CW_N1, fr, ph);
          y += m1[v] * (y1 - y);
        }
        acc += y;
        ph += w[v];
        if (ph >= 1.f) ph -= 1.f;
        c->ph[v] = ph;
      }
      acc *= gain;
      if (c->grit) {
        float q = c->grit == 1 ? 128.f : 32.f;           /* 8-bit, then 6-bit */
        acc = (float)(int)(acc * q + (acc >= 0.f ? 0.5f : -0.5f)) / q;
        if (c->grit == 2) {                              /* hold every other sample */
          if (c->hold_n++ & 1) acc = c->hold; else c->hold = acc;
        }
      }
      out[s] = cw_soft(acc);
    }
  }
}
