/*
 * CHORDWAVE: a wavetable chord oscillator for the Korg NTS-1 (mk1).
 *
 * One MIDI note in, a chord of up to four wavetable voices out.
 *   SHAPE (knob A, CC 54) : position in the wavetable (morph)
 *   ALT   (knob B, CC 55) : chord type, 12 zones (see cw_chords), and three
 *                           dissonant ones in the top quarter of zones 1, 6, 9
 *   params 1-6            : table, voicing, detune, sweep, sweep time, grit
 *
 * 1.1: all four voices always sound. The ones a chord does not need double its
 * root, quieter, a few cents apart, one of them an octave up; every voice drifts slowly in pitch and in wave
 * position; the phases run on through notes and chord changes and a voice's
 * weight glides, so nothing in the oscillator ever jumps (no clicks).
 *
 * Plain C with no SDK dependencies, so the same code runs on the NTS-1
 * and in the host test (tests/cw_test.c). The platform provides
 * CW_W0(note, fine) -> phase increment per sample (cycles/sample).
 */
#pragma once
#include <stdint.h>
#include "chordwave_tables.h"

#define CW_CHORDS 15
#define CW_ZONES 12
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
  { 0,  7, 13, 99},   /* 12 FLAT 2   root, 5th, minor 9th     */
  { 0,  6, 12, 99},   /* 13 TRITONE  root, tritone, octave    */
  { 0, 10, 13, 99},   /* 14 FLAT 9   root, minor 7th, minor 9 */
};

/* ALT value (0..1023) to chord zone. A MIDI CC value c arrives as about
 * c*8, so TAKT sends cw_cc_for_chord(i) to hit the middle of zone i. */
/* The dissonant chords live at the edge of a dark neighbour's zone: 1.0 plays that neighbour (FIFTH, MIN7, M7b5)
 * for the same CC, so any TAKT works with any CHORDWAVE. */
static inline int cw_chord_of(uint16_t v10) {
  int x = (int)v10 * CW_ZONES, z = x / 1024;
  if (z >= CW_ZONES) return CW_ZONES - 1;
  if ((x & 1023) >= 768) {
    if (z == 1) return 12;
    if (z == 9) return 13;
    if (z == 6) return 14;
  }
  return z;
}
static inline int cw_cc_for_chord(int i) {
  return i == 12 ? 20 : i == 13 ? 105 : i == 14 ? 73 : (i * 128 + 64) / CW_ZONES;
}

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
  /* 1.1 */
  float w[4];          /* phase step now                           */
  float amp[4];        /* each voice's weight now, glides too      */
  float mip[4];        /* each voice's mip crossfade now           */
  float lfo_ph[4];     /* the slow drifts                          */
  float move;          /* 1: unison and drift; 0: off (host tests) */
  int started;
} cw_t;

static inline float cw_clip01(float x) { return x < 0.f ? 0.f : x > 1.f ? 1.f : x; }

static void cw_init(cw_t *c) {
  int i;
  c->table = 0; c->voicing = 0; c->grit = 0; c->chord = 6;
  c->shape = 0.f; c->detune = 0.f; c->sweep = 0.f; c->sweep_time = 0.3f;
  for (i = 0; i < 4; i++) c->ph[i] = 0.f;
  c->env = 0.f; c->env_k = 0.9995f; c->pos_last = -1.f;
  c->hold = 0.f; c->hold_n = 0;
  for (i = 0; i < 4; i++) {
    c->ph[i] = 0.25f * (float)i;
    c->w[i] = c->amp[i] = c->mip[i] = 0.f;
    c->lfo_ph[i] = 0.29f * (float)i;
  }
  c->move = 1.f; c->started = 0;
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
  c->env = 1.f;          /* the sweep starts again; the phases run on (no click) */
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

/* A slow, smooth wave from a phase 0..1: -1..1, two parabolas, no libm. */
static inline float cw_wave(float p) {
  const float x = p < 0.5f ? p * 4.f - 1.f : p * 4.f - 3.f;
  return p < 0.5f ? 1.f - x * x : x * x - 1.f;
}

/* Render n samples (float, about -1..1) for MIDI note + fine (0..255 of
 * a semitone). lfo is the NTS-1's shape LFO, -1..1. */
static void cw_render(cw_t *c, int note, int fine, float lfo, float *out, int n) {
  static const float det[4] = {0.f, 1.f, -0.8f, 0.6f};
  /* a doubled root: a few cents either side, softer than the chord itself */
  static const float udet[4] = {0.f, 0.0034f, -0.0023f, -0.0029f};
  /* the main voice stays well above them, or they would cancel it now and then; one is an octave up, for air */
  static const float uamp[4] = {0.f, 0.36f, 0.32f, 0.22f};
  /* drift: cycles a second, never the same place twice in a set */
  static const float rate[4] = {0.053f, 0.071f, 0.089f, 0.113f};
  int off[4], nv = cw_voices(c, off), v, s;
  float w1[4], a1[4], m1[4], da[4], dm[4], dpos_v[4];
  const float inv = 1.f / (float)n;
  float pos_end, pos_a, dpos, sum = 0.f, gain;

  for (v = 0; v < 4; v++) {
    const int fill = v >= nv;
    int nn = note + (!fill ? off[v] : v == 2 ? 12 : 0);
    float f, dr;
    c->lfo_ph[v] += rate[v] * (float)n * (1.f / 48000.f);
    if (c->lfo_ph[v] >= 1.f) c->lfo_ph[v] -= 1.f;
    dr = cw_wave(c->lfo_ph[v]) * c->move;
    dpos_v[v] = dr * 0.05f;                        /* a little brighter, a little darker */
    if (nn < 0) nn = 0;
    if (nn > 150) nn = 150;
    /* detune up to about +/-12 cents per voice, drift +/-2 (the lowest voice 0.5: it holds the pitch) */
    w1[v] = CW_W0(nn, fine) * (1.f + c->detune * 0.007f * det[v] + (fill ? udet[v] * c->move : 0.f) +
                               dr * (v ? 0.0012f : 0.0003f));
    if (w1[v] > 0.45f) w1[v] = 0.45f;
    f = w1[v] * 48000.f;
    a1[v] = fill ? uamp[v] * c->move : 1.f;
    sum += a1[v] * a1[v];
    /* mip crossfade 560..800 Hz: 32 harmonics below, 10 harmonics above */
    m1[v] = cw_clip01((f - 560.f) / 240.f);
  }
  {   /* the same loudness for every chord: 1 / sqrt(sum), three Newton steps from a guess good for 1..4 */
    float r = 1.15f - 0.17f * sum;
    int k;
    for (k = 0; k < 4; k++) r *= 1.5f - 0.5f * sum * r * r;
    gain = 0.74f * r;
  }
  for (v = 0; v < 4; v++) {
    a1[v] *= gain * (1.f / 32768.f);
    if (!c->started) { c->w[v] = w1[v]; c->amp[v] = a1[v]; c->mip[v] = m1[v]; }
    c->w[v] = w1[v];                               /* the pitch steps, the phase never does */
    /* a weight takes about 4 ms to change, whatever the block size */
    da[v] = (a1[v] - c->amp[v]) * (n >= 192 ? inv : 1.f / 192.f);
    dm[v] = (m1[v] - c->mip[v]) * (n >= 192 ? inv : 1.f / 192.f);
  }
  c->started = 1;

  /* wave position for this block: knob + LFO + sweep envelope */
  {
    float env_end = c->env;
    for (s = 0; s < n; s++) env_end *= c->env_k;
    pos_end = cw_clip01(c->shape + lfo * 0.5f + c->sweep * env_end);
    pos_a = c->pos_last < 0.f ? pos_end : c->pos_last;
    /* a new note's sweep jumps the position: it gets there in 4 ms at the soonest */
    dpos = (pos_end - pos_a) * inv;
    if (dpos > 1.f / 192.f) dpos = 1.f / 192.f;
    if (dpos < -1.f / 192.f) dpos = -1.f / 192.f;
    c->env = env_end;
    c->pos_last = pos_a + dpos * (float)n;
  }

  {
    const int base = c->table * CW_NF;
    static float acc[64];                          /* (static: the NTS-1 gives an oscillator little stack) */
    int k0 = 0;
    while (k0 < n) {
      int m = n - k0 > 64 ? 64 : n - k0;
      for (s = 0; s < m; s++) acc[s] = 0.f;
      for (v = 0; v < 4; v++) {
        float ph = c->ph[v], am = c->amp[v], mp = c->mip[v];
        const float wv = c->w[v], dav = da[v], dmv = dm[v], pv = dpos_v[v];
        if (am == 0.f && dav == 0.f) {             /* silent (host tests only) */
          ph += wv * (float)m; ph -= (float)(int)ph; c->ph[v] = ph; c->mip[v] = m1[v];
          continue;
        }
        for (s = 0; s < m; s++) {
          float pos = cw_clip01(pos_a + dpos * (float)(k0 + s + 1) + pv) * (float)(CW_NF - 1), y, fr;
          int f0 = (int)pos;
          if (f0 >= CW_NF - 1) f0 = CW_NF - 2;
          fr = pos - (float)f0;
          /* only the table(s) this voice needs: both only inside the crossfade */
          y = mp < 0.9995f ? cw_read2(cw_mip0[base + f0], cw_mip0[base + f0 + 1], CW_N0, fr, ph) : 0.f;
          if (mp > 0.0005f) {
            float y1 = cw_read2(cw_mip1[base + f0], cw_mip1[base + f0 + 1], CW_N1, fr, ph);
            y = mp < 0.9995f ? y + mp * (y1 - y) : y1;
          }
          acc[s] += y * am;
          am += dav; mp += dmv;
          ph += wv;
          if (ph >= 1.f) ph -= 1.f;
        }
        c->ph[v] = ph; c->amp[v] = am; c->mip[v] = cw_clip01(mp);
      }
      for (s = 0; s < m; s++) {
        float x = acc[s];
        if (c->grit) {
          float q = c->grit == 1 ? 128.f : 32.f;         /* 8-bit, then 6-bit */
          x = (float)(int)(x * q + (x >= 0.f ? 0.5f : -0.5f)) / q;
          if (c->grit == 2) {                            /* hold every other sample */
            if (c->hold_n++ & 1) x = c->hold; else c->hold = x;
          }
        }
        out[k0 + s] = cw_soft(x);
      }
      k0 += m;
    }
  }
}
