/* Host test for CHORDWAVE 5. Build:
 *   gcc -O2 -Wall -I.. -o /tmp/cw_test cw_test.c -lm && /tmp/cw_test
 * The waves (DC, phase, loudness), aliasing, clicks while the knobs fly, the mix EQ, the duck, tuning, silence, the ALT
 * codes against a hand, and two hours of random playing. */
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
static double f00;                                 /* wave 0's fundamental: they all have the same */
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
    for (i = 0; i < 32; i++) {
      static const float DB[8] = {0.f, 1.5f, 2.5f, 3.5f, 4.5f, 6.f, 8.f, 10.f};
      cw_init(&c); c.envk = .02f; c.sound = 5;
      cc(127, how); ms(6); cc(0, how); ms(6); cc(4 * i + 2, how); ms(200);
      CHECK(i >= 8 || c.sound == i, "sound %d came as %d", i, c.sound);
      CHECK(i < 8 || i >= 12 || c.voicing == i - 8, "voicing %d came as %d", i - 8, c.voicing);
      CHECK(i < 16 || i > 22 || (c.sound == -1 && fabsf(c.scene - (i - 19) * .5f) < .01f), "morph %d: %d %.2f", i, c.sound, c.scene);
      CHECK(i < 24 || c.duck_db == DB[i - 24], "duck %d came as %.1f", i, c.duck_db);
      CHECK(c.envk == .02f, "a command moved the envelope knob to %f", c.envk);
    }
    for (i = 0; i <= 1023; i += 11) {              /* a kick, wherever the knob is */
      cw_init(&c); c.envk = c.env_s = i / 1023.f; cw_alt(&c, (uint32_t)i); ms(100); { float k = c.envk;
      cc(32, how); ms(6); cc(95, how); CHECK(c.dk_n > 0, "knob at %d: a kick missed", i); ms(40);
      CHECK(c.dk < .66f && c.dk > .6f && c.envk == k, "knob at %d: ducked to %.2f, knob %.3f was %.3f", i, c.dk, c.envk, k);
      ms(500); CHECK(c.dk > .97f && c.envk == k, "the duck stays"); }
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
    CHECK(c.chord == 99 % CW_CHORDS && c.sound == 3 && c.dk > .999f, "a hand made a code");
    CHECK(fabsf(c.envk - (float)(uint32_t)p / 1023.f) < .002f, "the knob is lost: %f %f", c.envk, p / 1023.f);
    if (fails > 9) break;
  }
  /* a chord that comes just after its note is still that note's */
  cw_init(&c); c.chord = 2; on(60); cc(0, 0); ms(6); cc(127, 0); ms(6); cc(cw_cc_for_chord(11), 0); ms(3);
  CHECK(c.s[c.cur].chord == 11, "a late chord missed its note");
  ms(100); cc(0, 0); ms(6); cc(127, 0); ms(6); cc(cw_cc_for_chord(4), 0); ms(3);
  CHECK(c.s[c.cur].chord == 11, "the next chord's code changed the one sounding");

  /* 2. the waves themselves */
  for (i = 0; i < CW_NW; i++) {
    long d0 = 0, d1 = 0; double f0re = 0, f0im = 0, up = 0; int q;
    for (q = 0; q < 256; q++) { double a = 2 * M_PI * q / 256; d0 += cw_mip0[i][q + 1]; f0re += cw_mip0[i][q + 1] * sin(a) / 128; f0im += cw_mip0[i][q + 1] * cos(a) / 128; }
    for (j = 2; j < 33; j++) { double re = 0, im = 0; for (q = 0; q < 256; q++) { double a = 2 * M_PI * q * j / 256; re += cw_mip0[i][q + 1] * sin(a) / 128; im += cw_mip0[i][q + 1] * cos(a) / 128; }
      CHECK(re > -3 && fabs(im) < 3, "wave %d harmonic %d out of phase (%.1f %.1f)", i, j, re, im); up += re * re; }
    CHECK(d0 == 0 && d1 == 0, "wave %d has DC %ld %ld", i, d0, d1);
    if (!i) f00 = f0re;
    CHECK(fabs(f0re / f00 - 1) < .001 && f0re > 15000 && fabs(f0im) < 3, "wave %d: the fundamental is %.0f %.1f", i, f0re, f0im);
    CHECK(sqrt(up) < .97 * f0re, "wave %d: more above than at the fundamental", i);
  }
  /* 3. aliasing: one oscillator alone, every wave and half way between, up to the highest note it plays. Whatever is
   * not a harmonic is dirt */
  { double worst = -200; int wi = 0; float wf = 0;
    static const float F[7] = {82.4f, 233.1f, 466.2f, 479.f, 493.9f, 740.f, 830.6f};
    for (i = 0; i < CW_NW - 1; i++) for (j = 0; j < 7; j++) {
      static int32_t a[48000]; uint32_t ph = 0, inc = (uint32_t)((double)F[j] / 48000 * 4294967296.); int q;
      double tot = 0, har = 0, dirt;
      memset(a, 0, sizeof a);
      for (q = 0; q + 32 <= 48000; q += 32) cw_osc(a + q, cw_mip0[i], cw_mip0[i + 1], 24, &ph, inc, (i & 1) * 32768, 0, 16384 * 2, 0);
      for (q = 0; q < 48000; q++) { double h = .5 - .5 * cos(2 * M_PI * q / 48000.); tot += h * h * a[q] * (double)a[q]; }
      for (q = 1; q * F[j] < 24000 && q < 33; q++) { double re = 0, im = 0; int z; double st = 2 * M_PI * inc / 4294967296. * q, cr = 1, ci = 0, sr = cos(st), si = sin(st);
        for (z = 0; z < 48000; z++) { double h = .5 - .5 * cos(2 * M_PI * z / 48000.), n; re += h * a[z] * cr; im += h * a[z] * ci; n = cr * sr - ci * si; ci = cr * si + ci * sr; cr = n; }
        har += (re * re + im * im) * 2 / 48000 * 1.5; }
      dirt = 10 * log10(fabs(tot - har) / tot + 1e-12);
      if (dirt > worst) worst = dirt, wi = i, wf = F[j];
    }
    printf("aliasing and reading noise: %.0f dB at worst (wave %d, %.0f Hz)\n", worst, wi, wf);
    CHECK(worst < -55, "dirt %.1f dB", worst);
  }

  /* 4. levels, clicks, silence, along the knob and in each family */
  for (s = 0; s < 16; s++) for (i = 0; i <= 10; i += 2) {
    float pk = 0, e = 0, h; int k, n = 48000 * 4;
    cw_init(&c); c.sound = s < 8 ? s : -1; c.envk = c.env_s = i * .1f; c.wave = c.wave_s = s < 8 ? .7f : (s - 8) / 7.f; c.chord = 11;
    c.x_s = s < 8 ? s * 3 + 1.4f : c.wave * 23;
    for (k = 0; k < 8; k++) {                      /* overlapping chords, a bass between */
      c.chord = (k * 5 + s) % CW_CHORDS; on(k == 5 ? 33 : 48 + k * 3 % 13); run(buf + k * 24000, 12000 + k * 700);
      cw_note_off(&c); run(buf + k * 24000 + 12000 + k * 700, 12000 - k * 700);
    }
    for (k = 0; k < n; k++) { if (fabsf(buf[k]) > pk) pk = fabsf(buf[k]); e += buf[k] * buf[k]; }
    h = hf(buf, n);
    CHECK(pk < .95f && pk > .2f, "sound %d env %d: peak %.2f", s, i, pk);
    CHECK(h < -50.f, "sound %d env %d: a click, %.1f dB", s, i, h);
    if (getenv("V")) printf("sound %d env %.1f peak %.2f rms %.1f dB hf %.1f\n", s, i * .1f, pk, 10 * log10(e / n), h);
    ms(20000);
    { float t[4800]; int z = 1; run(t, 4800); for (k = 0; k < 4800; k++) z &= fabsf(t[k]) < 1e-4f; CHECK(z, "sound %d env %d never ends", s, i); }
  }
  /* 5. the WAVE knob, thrown: end to end in 30 ms, over and over, on a held chord and a held note, in the knob's own
   * steps; and family to family. No click, no jump in level */
  for (s = 0; s < 3; s++) { float h, mn = 1e9, mxx = 0; int k, n = 0;
    cw_init(&c); c.envk = c.env_s = 1.f; c.chord = s == 1 ? 0 : 11; c.wave = 0; c.width_p = -1; on(s == 1 ? 45 : 55); ms(3000);
    for (k = 0; k < 600; k++) {
      if (s < 2) { int z = k % 60; c.wave = z < 30 ? (float)((z % 30) * 1023 / 29) / 1023.f : 1.f - (float)((z % 30) * 1023 / 29) / 1023.f; }
      else if (k % 75 == 0) c.sound = (k / 75 * 5) % 9 - 1;
      run(buf + n, s < 2 ? 48 : 480); n += s < 2 ? 48 : 480;
    }
    h = hf(buf, n);
    for (k = 0; k + 4800 <= n; k += 1200) { float e = 0; int q; for (q = 0; q < 4800; q++) e += buf[k + q] * buf[k + q]; e = sqrtf(e / 4800); if (e < mn) mn = e; if (e > mxx) mxx = e; }
    printf("knob thrown %d: %.1f dB above 15 kHz, level moves %.1f dB\n", s, h, 20 * log10(mxx / mn));
    CHECK(h < -58.f, "a click while the wave flies: %.1f dB", h);
  }
  /* 6. the mix EQ, measured on noise: the curve asked for, and flat when it is off */
  { static const float F[9] = {60, 100, 160, 320, 1000, 3700, 6000, 9000, 14000}; double on_[9], off_[9]; int m;
    for (m = 0; m < 2; m++) { static float x[96000]; int q; float z[5][2] = {{0}};
      const float a = m ? 0.f : 1.f, gh = .00262f + a * .00785f, gl = .99f - a * .3218f; unsigned r = 1;
      for (q = 0; q < 96000; q++) { r = r * 1664525u + 1013904223u; x[q] = (float)(int)r / 2147483648.f; }
      for (q = 0; q < 96000; q += 32) { cw_eq(x + q, z[0], gh, .7654f, 1.f, -.7654f, -1.f); cw_eq(x + q, z[1], gh, 1.8478f, 1.f, -1.8478f, -1.f);
        cw_eq(x + q, z[2], .020947f, 1.5f, 1.f, -.292f * 1.5f * a, 0.f); cw_eq(x + q, z[3], .24704f, 1.1f, 1.f, -.206f * 1.1f * a, 0.f); cw_eq(x + q, z[4], gl, 1.35f, 0.f, 0.f, 1.f); }
      for (j = 0; j < 9; j++) { double e = 0, u = 0; int z2; for (z2 = -20; z2 <= 20; z2++) { double f = F[j] * (1 + z2 * .003); u += pow(tone(x + 8000, 88000, f), 2); }
        r = 1; e = u; (m ? off_ : on_)[j] = 10 * log10(e); } }
    printf("mix EQ against off:"); for (j = 0; j < 9; j++) printf(" %.0f Hz %+.1f", F[j], on_[j] - off_[j]); printf("\n");
    CHECK(on_[0] - off_[0] < -20 && on_[1] - off_[1] < -12 && fabs(on_[2] - off_[2] + 3) < 1.6, "the low cut");
    CHECK(fabs(on_[3] - off_[3] + 3) < .8 && fabs(on_[5] - off_[5] + 2) < 1.2 && fabs(on_[4] - off_[4]) < 1.2, "the dips");
  }
  { double lo, all; int k;                         /* and in the sound: a chord leaves the lows, a bass keeps them */
    cw_init(&c); c.envk = c.env_s = .9f; c.chord = 11; on(55); ms(1500); run(buf, 48000);
    for (lo = all = 0, k = 20; k < 160; k += 1) lo += pow(tone(buf, 48000, k), 2);
    for (k = 0; k < 48000; k++) all += buf[k] * buf[k];
    printf("chord: %.0f dB of it below 160 Hz\n", 10 * log10(lo * 4 / (all / 48000) + 1e-12));
    CHECK(10 * log10(lo * 4 / (all / 48000)) < -30, "a chord has lows");
    ms(9000); on(33); ms(300); run(buf, 24000);
    CHECK(tone(buf, 24000, 55) > .04, "a bass lost its lows (%.3f)", tone(buf, 24000, 55));
  }
  /* 7. in tune: the root and each chord note are where they should be, within 12 cents */
  for (i = 0; i < CW_CHORDS; i++) for (j = 0; j < 4; j++) if (cw_chords[i][j] != 99) {
    double f0 = 440 * pow(2, (55 + cw_chords[i][j] - 69) / 12.), best = 0, bf = 0, r;
    cw_init(&c); c.envk = c.env_s = 1.f; c.chord = i; c.wave = c.wave_s = 0.f; c.x_s = 0; c.motion = -1; on(55); ms(900); run(buf, 48000 * 2);
    for (r = -30; r <= 30; r += 2) { double a = tone(buf, 96000, f0 * pow(2, r / 1200)); if (a > best) best = a, bf = r; }
    CHECK(fabs(bf) <= 12 && best > .004, "chord %d note %d: %.0f cents, %.4f", i, j, bf, best);
  }
  /* 8. one note is alive: its colour is never the same twice in 30 s */
  for (s = 0; s < 8; s++) {
    float lo = 1e9, hi = 0; int k;
    cw_init(&c); c.sound = s; c.envk = c.env_s = 1.f; c.chord = 0; on(48); ms(3000);
    for (k = 0; k < 60; k++) { double a = 0, b = 0, l = 0; int q; float br; run(buf, 24000);
      for (q = 0; q < 24000; q++) { l += (buf[q] - l) * .06; a += l * l; b += (buf[q] - l) * (buf[q] - l); }
      br = (float)sqrt(b / a); if (br < lo) lo = br; if (br > hi) hi = br; }
    CHECK(hi > lo * 1.18f, "sound %d stands still: %.3f..%.3f", s, lo, hi);
    if (getenv("V")) printf("sound %d alone: brightness %.3f..%.3f\n", s, lo, hi);
  }
  /* 8b. the NTS-1's own keyboard: long notes, in the scale, and what the FM-1 plays stays as it is */
  { static float ref[48000 * 3], x[48000 * 3]; int k, q, in = 0; float e0, len[2]; const uint32_t M = 0x4AD;   /* C minor, no A flat */
    for (how = 0; how < 2; how++) {
      cw_init(&c); c.envk = .3f;
      for (q = 0; q < 4; q++) { cc(95, how); ms(6); cc(32, how); ms(6); cc(4 * ((q << 3) | (M >> (3 * q) & 7)) + 2, how); ms(90); }
      CHECK(c.have == 15 && c.mask == M, "the scale came as %x", c.mask);
      CHECK(c.envk == .3f, "the scale moved knob B");
    }
    for (k = 45; k <= 62; k++) {                   /* every key lands in the scale */
      double best = 0; int b = 0, n;
      cw_init(&c); c.have = 15; c.mask = M; c.envk = 0; on(k); ms(1200); run(buf, 24000);
      for (n = 45; n < 80; n++) { double t = tone(buf, 24000, 440 * pow(2, (n - 69) / 12.)); if (t > best) best = t, b = n; }
      CHECK(M >> (b % 12) & 1, "key %d plays %d, outside the scale", k, b); in++;
      CHECK(b >= k + 9 && b <= k + 12, "key %d plays %d", k, b);
      CHECK(best > .012, "key %d is silent (%.3f)", k, best);
    }
    for (s = 0; s < 2; s++) {                      /* how long: until 40 dB down */
      cw_init(&c); c.have = 15; c.mask = M; c.envk = c.env_s = s; on(55); ms(700); cw_note_off(&c); run(buf, 4800);
      for (e0 = 0, k = 0; k < 4800; k++) e0 += buf[k] * buf[k];
      for (q = 7; q < 300; q++) { float e = 0; run(buf, 4800); for (k = 0; k < 4800; k++) e += buf[k] * buf[k]; if (e < e0 * 1e-4f) break; }
      len[s] = q * .1f;
    }
    printf("a key sounds %.1f s with knob B left, %.1f s right\n", len[0], len[1]);
    CHECK(len[0] > 4.5f && len[0] < 6.5f && len[1] > 13 && len[1] < 16.5f, "a key's length");
    for (s = 0; s < 2; s++) {                      /* the same chords with and without a finger on the keys: the notes and the
                                                    * chords the oscillator plays are the same */
      cw_init(&c); c.have = 15; c.mask = M; c.envk = c.env_s = .4f; c.chord = 11; c.motion = -1;
      for (k = 0; k < 12; k++) {
        static const int R[4] = {55, 60, 55, 67}; int r = R[k & 3]; on(r <= 62 ? r + 64 : r); run((s ? x : ref) + k * 12000, 6000);
        CHECK(c.s[c.cur].note == r && !c.s[c.cur].bass, "note %d came as %d", r, c.s[c.cur].note);
        if (s) { const int w = c.cur, st = c.s[w].note; on(45 + k); run(x + k * 12000 + 6000, 3000); cw_note_off(&c); CHECK(c.cur == w && c.s[w].note == st, "a key took the chord's place"); run(x + k * 12000 + 9000, 3000); }
        else run(ref + k * 12000 + 6000, 6000);
      }
    }
    cw_init(&c); on(55); CHECK(c.s[c.cur].stage && c.s[c.cur].note == 55, "without an FM-1 the keyboard plays chords as before");
    cw_init(&c); c.have = 15; c.mask = M; c.envk = c.env_s = 1; on(119); ms(500); on(50); ms(3000); CHECK(c.gate == 0, "a pad hangs under a key");
  }
  /* 9. two hours of anything */
  { long t = 0, end = 48000l * 7200; int bad = 0; float pk = 0; cw_init(&c);
    while (t < end) {
      int n = 64 * (1 + rand() % 200), k;
      switch (rand() % 10) {
      case 0: case 1: case 2: case 3: on(rand() % 20 ? 24 + rand() % 72 : rand() % 128); break;
      case 4: case 5: cw_note_off(&c); break;
      case 6: cw_alt(&c, (uint32_t)rand() % 1024); break;
      case 7: c.wave = (rand() % 1024) / 1023.f; break;
      case 8: cc(0, 1); cc(127, 1); cc(cw_cc_for_chord(rand() % CW_CHORDS), 1); break;
      default: cc(127, 1); cc(0, 1); cc(rand() % 32 * 4 + 2, 1); if (rand() & 1) cc(32, 1), cc(95, 1); c.width_p = rand() % 201 * .01f - 1; c.eq_p = rand() % 201 * .01f - 1;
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
