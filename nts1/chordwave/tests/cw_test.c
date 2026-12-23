/* Host test for CHORDWAVE 2. Build:
 *   gcc -O2 -Wall -I.. -o /tmp/cw_test cw_test.c -lm && /tmp/cw_test
 * Levels, clicks, tuning, silence, the ALT code against the knob, and two hours of random playing. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static float host_w0(int note, int fine) {
  return 440.f * powf(2.f, ((float)note + fine / 256.f - 69.f) / 12.f) / 48000.f;
}
#define CW_W0(n, f) host_w0(n, f)
#include "chordwave_core.h"

static int fails = 0, checks = 0;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)
static cw_t c;
static float buf[48000 * 8];
static int note = 60;
static void run(float *o, int n) { while (n) { int k = n > 64 ? 64 : n; cw_render(&c, note, 0, 0.f, o, k); o += k; n -= k; } }
static void on(int n) { note = n; cw_note_on(&c, n, 0); }
static uint32_t v10(int cc, int how) { return how ? (uint32_t)((cc << 3) | (cc >> 4)) : (uint32_t)cc << 3; }
static void cc(int v, int how) { cw_alt(&c, v10(v, how)); }
static void ms(int m) { static float t[48 * 100]; while (m > 0) { run(t, 48 * (m > 100 ? 100 : m)); m -= 100; } }
/* the strongest 5 ms above 15 kHz, dB: a click has much there, the sounds have nothing (filter below 11.6 kHz) */
static float hf(const float *x, int n) {
  double h[4] = {0}, e = 0, mx = 0; int i, k; float p = 0;
  const double a = .72;                            /* four one-pole high-passes */
  double l[4] = {0};
  (void)h; (void)p;
  for (i = 0; i < n; i++) {
    double v = x[i];
    for (k = 0; k < 4; k++) { l[k] += (v - l[k]) * a; v -= l[k]; }
    e += v * v;
    if (i % 240 == 239) { if (e > mx) mx = e; e = 0; }
  }
  return (float)(10 * log10(mx / 240 + 1e-14));
}
static double tone(const float *x, int n, double f) {
  double re = 0, im = 0; int i;
  for (i = 0; i < n; i++) { double h = .5 - .5 * cos(2 * M_PI * i / n), w = 2 * M_PI * f * i / 48000; re += h * x[i] * cos(w); im += h * x[i] * sin(w); }
  return sqrt(re * re + im * im) / n;
}

int main(void) {
  int i, j, how, s;
  /* 1. the ALT code */
  for (how = 0; how < 2; how++) {
    for (i = 0; i < CW_CHORDS; i++) {
      cw_init(&c); c.envk = .8f;
      cc(0, how); ms(6); cc(127, how); ms(6); cc(cw_cc_for_chord(i), how); ms(200);
      CHECK(c.chord == i, "chord %d came as %d", i, c.chord);
      CHECK(c.envk == .8f, "a chord code moved the envelope knob to %f", c.envk);
      for (j = 0; j < i; j++) CHECK(abs(cw_cc[i] - cw_cc[j]) >= 4, "codes %d and %d too close", i, j);
    }
    for (i = 0; i < 16; i++) {
      cw_init(&c); c.envk = .02f;
      cc(127, how); ms(6); cc(0, how); ms(6); cc(4 * i + 2, how); ms(200);
      CHECK(i >= 8 || c.sound == i, "sound %d came as %d", i, c.sound);
      CHECK(i < 8 || i >= 12 || c.voicing == i - 8, "voicing %d came as %d", i - 8, c.voicing);
      CHECK(i < 12 || fabsf(c.sub_t - (i - 12) * .5f) < .01f, "sub %d came as %f", i - 12, c.sub_t);
      CHECK(c.envk == .02f, "a command moved the envelope knob to %f", c.envk);
    }
  }
  /* wherever the knob is, and codes one after another with nothing between */
  for (i = 0; i <= 1023; i += 31) {
    cw_init(&c); c.envk = i / 1023.f;
    cw_alt(&c, (uint32_t)i); ms(100);
    for (j = 0; j < CW_CHORDS; j++) {
      const float k = c.envk;
      cc(0, 1); cc(127, 1); cc(cw_cc_for_chord(j), 1);
      cc(127, 1); cc(0, 1); cc(4 * (j % 8) + 2, 1); ms(80);
      CHECK(c.chord == j && c.sound == j % 8 && c.envk == k, "knob at %d: chord %d sound %d", i, c.chord, c.sound);
    }
  }
  /* hands: any turn, slow to very fast (end to end in 40 ms, read every 1-10 ms), never makes a code; the knob ends
   * where the hand left it */
  srand(5);
  for (i = 0; i < 20000; i++) {
    float p = rand() % 1024, to, st; int per = 1 + rand() % 10, d;
    cw_init(&c); c.chord = 99 % CW_CHORDS; c.sound = 3; c.envk = p / 1023.f; cw_alt(&c, (uint32_t)p);
    for (j = 0; j < 3; j++) {
      to = rand() % 3 ? rand() % 1024 : rand() % 2 * 1023; st = 1023.f / (40 + rand() % 400) * per;
      for (d = 0; d < 500 && p != to; d++) {
        p = fabsf(to - p) <= st ? to : p + (to > p ? st : -st);
        cw_alt(&c, (uint32_t)p); { float t[480]; run(t, 48 * per); }
      }
    }
    ms(70);
    CHECK(c.chord == 99 % CW_CHORDS && c.sound == 3, "a hand made a code");
    CHECK(fabsf(c.envk - (float)(uint32_t)p / 1023.f) < .002f, "the knob is lost: %f %f", c.envk, p / 1023.f);
    if (fails > 9) break;
  }
  /* a chord that comes just after its note is still that note's */
  cw_init(&c); c.chord = 2; on(60); cc(0, 0); ms(6); cc(127, 0); ms(6); cc(cw_cc_for_chord(11), 0); ms(3);
  CHECK(c.s[c.cur].chord == 11, "a late chord missed its note");
  ms(100); cc(0, 0); ms(6); cc(127, 0); ms(6); cc(cw_cc_for_chord(4), 0); ms(3);
  CHECK(c.s[c.cur].chord == 11, "the next chord's code changed the one sounding");

  /* 2. levels, clicks, silence, in every sound */
  for (s = 0; s < 8; s++) for (i = 0; i <= 10; i += 2) {
    float pk = 0, e = 0, h; int k, n = 48000 * 4;
    cw_init(&c); c.sound = s; c.envk = c.env_s = i * .1f; c.wave = c.wave_s = .7f; c.chord = 11;
    for (k = 0; k < 8; k++) {                      /* overlapping chords, a bass between */
      c.chord = (k * 5 + s) % CW_CHORDS; on(k == 5 ? 33 : 48 + k * 3 % 13); run(buf + k * 24000, 12000 + k * 700);
      cw_note_off(&c); run(buf + k * 24000 + 12000 + k * 700, 12000 - k * 700);
    }
    for (k = 0; k < n; k++) { if (fabsf(buf[k]) > pk) pk = fabsf(buf[k]); e += buf[k] * buf[k]; }
    h = hf(buf, n);
    CHECK(pk < .95f && pk > .3f, "sound %d env %d: peak %.2f", s, i, pk);
    CHECK(h < -46.f, "sound %d env %d: a click, %.1f dB", s, i, h);
    if (getenv("V")) printf("sound %d env %.1f peak %.2f rms %.1f dB hf %.1f\n", s, i * .1f, pk, 10 * log10(e / n), h);
    ms(20000);
    { float t[4800]; int z = 1; run(t, 4800); for (k = 0; k < 4800; k++) z &= fabsf(t[k]) < 1e-4f; CHECK(z, "sound %d env %d never ends", s, i); }
  }
  /* 3. in tune: the root and each chord note are where they should be, within 12 cents */
  for (i = 0; i < CW_CHORDS; i++) for (j = 0; j < 4; j++) if (cw_chords[i][j] != 99) {
    double f0 = 440 * pow(2, (55 + cw_chords[i][j] - 69) / 12.), best = 0, bf = 0, r;
    cw_init(&c); c.envk = c.env_s = 1.f; c.chord = i; c.sound = 6; c.wave = c.wave_s = .1f; on(55); ms(900); run(buf, 48000 * 2);
    for (r = -30; r <= 30; r += 2) { double a = tone(buf, 96000, f0 * pow(2, r / 1200)); if (a > best) best = a, bf = r; }
    CHECK(fabs(bf) <= 12 && best > .004, "chord %d note %d: %.0f cents, %.4f", i, j, bf, best);
  }
  /* 4. one note is alive: its colour is never the same twice in 30 s */
  for (s = 0; s < 8; s++) {
    float lo = 1e9, hi = 0; int k;
    cw_init(&c); c.sound = s; c.envk = c.env_s = 1.f; c.chord = 0; on(48); ms(3000);
    for (k = 0; k < 60; k++) { double a = 0, b = 0, l = 0; int q; float br; run(buf, 24000);
      for (q = 0; q < 24000; q++) { l += (buf[q] - l) * .06; a += l * l; b += (buf[q] - l) * (buf[q] - l); }
      br = (float)sqrt(b / a); if (br < lo) lo = br; if (br > hi) hi = br; }
    CHECK(hi > lo * 1.18f, "sound %d stands still: %.3f..%.3f", s, lo, hi);
    if (getenv("V")) printf("sound %d alone: brightness %.3f..%.3f\n", s, lo, hi);
  }
  /* 5. two hours of anything */
  { long t = 0, end = 48000l * 7200; int bad = 0; float pk = 0; cw_init(&c);
    while (t < end) {
      int n = 64 * (1 + rand() % 200), k;
      switch (rand() % 10) {
      case 0: case 1: case 2: case 3: on(rand() % 20 ? 24 + rand() % 72 : rand() % 128); break;
      case 4: case 5: cw_note_off(&c); break;
      case 6: cw_alt(&c, (uint32_t)rand() % 1024); break;
      case 7: c.wave = (rand() % 1024) / 1023.f; break;
      case 8: cc(0, 1); cc(127, 1); cc(cw_cc_for_chord(rand() % CW_CHORDS), 1); break;
      default: cc(127, 1); cc(0, 1); cc(rand() % 16 * 4 + 2, 1); c.chorus_p = rand() % 201 * .01f - 1; c.sub_p = rand() % 201 * .01f - 1;
        c.motion = rand() % 201 * .01f - 1; c.sound_p = rand() % 3 ? 0 : rand() % 9; c.chord_p = rand() % 5 ? 0 : rand() % 22; c.voicing_p = rand() % 5;
      }
      run(buf, n); t += n;
      for (k = 0; k < n; k++) { if (!(fabsf(buf[k]) < .96f)) bad++; if (fabsf(buf[k]) > pk) pk = fabsf(buf[k]); }
      if (bad) break;
    }
    CHECK(!bad, "two hours: broke at %.1f s", t / 48000.);
    printf("two hours of random playing: peak %.2f\n", pk);
  }
  printf("%d checks, %d failed\n", checks, fails);
  return fails != 0;
}
