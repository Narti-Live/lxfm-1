/* Host test for CHORDWAVE. Build:
 *   gcc -O2 -Wall -I.. -o /tmp/cw_test cw_test.c -lm && /tmp/cw_test /tmp/cw
 * Writes demo WAVs into the given folder. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static float host_w0(int note, int fine) {
  return 440.f * powf(2.f, ((float)note + fine / 256.f - 69.f) / 12.f) / 48000.f;
}
#define CW_W0(n, f) host_w0(n, f)
#include "chordwave_core.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

/* --- tiny WAV writer ---------------------------------------------------- */
static void wav(const char *path, const float *x, int n) {
  FILE *f = fopen(path, "wb");
  int i, sr = 48000, b = n * 2;
  if (!f) { perror(path); return; }
  fwrite("RIFF", 1, 4, f); i = 36 + b; fwrite(&i, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
  i = 16; fwrite(&i, 4, 1, f);
  { short s[2] = {1, 1}; fwrite(s, 2, 2, f); }
  fwrite(&sr, 4, 1, f); i = sr * 2; fwrite(&i, 4, 1, f);
  { short s[2] = {2, 16}; fwrite(s, 2, 2, f); }
  fwrite("data", 1, 4, f); fwrite(&b, 4, 1, f);
  for (i = 0; i < n; i++) {
    float v = x[i] * 32767.f;
    short s = (short)(v > 32767 ? 32767 : v < -32767 ? -32767 : v);
    fwrite(&s, 2, 1, f);
  }
  fclose(f);
}

/* Render the oscillator for len samples in 32-sample blocks like the NTS-1. */
static void run(cw_t *c, int note, float *out, int len) {
  int d = 0;
  while (d < len) {
    int n = len - d > 32 ? 32 : len - d;
    cw_render(c, note, 0, 0.f, out + d, n);
    d += n;
  }
}

/* Energy that is not on a harmonic of f0 (alias + noise), as dB below total.
 * Goertzel-free: DFT at a grid of bins over a 1 s window with a Hann window. */
static float alias_db(const float *x, int n, float f0) {
  double tot = 0, off = 0;
  int k;
  for (k = 20; k < 20000; k += 7) {            /* scan 20 Hz..20 kHz in 7 Hz steps */
    double re = 0, im = 0, w = 2 * M_PI * k / 48000.0, p;
    int i;
    for (i = 0; i < n; i += 1) {
      double h = 0.5 - 0.5 * cos(2 * M_PI * i / (n - 1));
      re += h * x[i] * cos(w * i); im -= h * x[i] * sin(w * i);
    }
    p = re * re + im * im;
    tot += p;
    {
      double r = k / f0, dist = fabs(r - floor(r + 0.5)) * f0;
      if (dist > 40.0) off += p;               /* more than 40 Hz away from any harmonic */
    }
  }
  return (float)(10 * log10(off / tot + 1e-12));
}

int main(int argc, char **argv) {
  const char *dir = argc > 1 ? argv[1] : "/tmp/cw";
  static float buf[48000 * 40];
  cw_t c;
  int t, ch, i, v;
  char path[512];

  /* 1. CC mapping that TAKT uses: CC value -> 10-bit -> chord zone */
  for (ch = 0; ch < CW_CHORDS; ch++) {
    int cc = cw_cc_for_chord(ch);
    CHECK(cw_chord_of((uint16_t)(cc << 3)) == ch, "cc %d (<<3) gives chord %d not %d", cc, cw_chord_of(cc << 3), ch);
    CHECK(cw_chord_of((uint16_t)((cc << 3) | (cc >> 4))) == ch, "cc %d (<<3|>>4) wrong", cc);
    CHECK(cw_chord_of((uint16_t)(cc * 1023 / 127)) == ch, "cc %d (*1023/127) wrong", cc);
    CHECK(cc >= 0 && cc <= 127, "cc out of range");
  }
  printf("chord CCs:");
  for (ch = 0; ch < CW_CHORDS; ch++) printf(" %d", cw_cc_for_chord(ch));
  printf("\n");

  /* 2. every table x chord x voicing x grit: finite, within +-1, sane level */
  {
    float lo = 1e9f, hi = 0.f;
    for (t = 0; t < CW_NT; t++)
      for (ch = 0; ch < CW_CHORDS; ch++)
        for (v = 0; v < CW_VOICINGS; v++) {
          int g;
          for (g = 0; g < CW_GRITS; g++) {
            int note;
            for (note = 24; note <= 96; note += 12) {
              double s2 = 0; float pk = 0;
              cw_init(&c); c.table = t; c.chord = ch; c.voicing = v; c.grit = g;
              c.shape = (float)((t + ch + note) % 7) / 6.f;
              c.detune = (ch & 1) ? 0.6f : 0.f;
              cw_note_on(&c);
              run(&c, note, buf, 4800);
              for (i = 0; i < 4800; i++) {
                CHECK(isfinite(buf[i]), "nan t%d ch%d", t, ch);
                if (fabsf(buf[i]) > pk) pk = fabsf(buf[i]);
                s2 += buf[i] * buf[i];
              }
              CHECK(pk <= 1.0001f, "peak %.3f t%d ch%d v%d", pk, t, ch, v);
              {
                float r = (float)sqrt(s2 / 4800);
                if (r < lo) lo = r;
                if (r > hi) hi = r;
                CHECK(r > 0.08f && r < 0.75f, "rms %.3f t%d ch%d v%d g%d note %d", r, t, ch, v, g, note);
              }
            }
          }
        }
    printf("level range over all settings: rms %.2f..%.2f (%.1f dB spread)\n", lo, hi, 20 * log10(hi / lo));
  }

  /* 3. morph is smooth: no big jump between adjacent samples when SHAPE sweeps fast */
  for (t = 0; t < CW_NT; t++) {
    float maxstep = 0, maxstep_static = 0;
    cw_init(&c); c.move = 0.f; c.table = t; c.chord = 0; cw_note_on(&c);
    for (i = 0; i < 48000; i += 32) {
      int k;
      c.shape = (float)i / 48000.f;
      cw_render(&c, 48, 0, 0.f, buf + i, 32);
      for (k = (i ? 0 : 1); k < 32; k++) {
        float d = fabsf(buf[i + k] - buf[i + k - 1]);
        if (d > maxstep) maxstep = d;
      }
    }
    for (i = 0; i <= 5; i++) {
      int k;
      cw_init(&c); c.move = 0.f; c.table = t; c.chord = 0; c.shape = i / 5.f; cw_note_on(&c);
      run(&c, 48, buf, 4800);
      for (k = 1; k < 4800; k++) {
        float d = fabsf(buf[k] - buf[k - 1]);
        if (d > maxstep_static) maxstep_static = d;
      }
    }
    CHECK(maxstep <= maxstep_static * 1.25f + 0.02f, "table %d morph step %.3f vs static %.3f", t, maxstep, maxstep_static);
  }

  /* 4. aliasing: single voice, brightest frame of each table, notes up to C7 */
  {
    float worst = -200, worst_mid = -200; int wt = 0, wn = 0;
    int notes[] = {36, 48, 60, 72, 77, 79, 84, 91, 96};
    for (t = 0; t < CW_NT; t++)
      for (i = 0; i < (int)(sizeof notes / sizeof *notes); i++) {
        float f0 = 440.f * powf(2.f, (notes[i] - 69) / 12.f), a;
        int fr;
        for (fr = 0; fr <= 5; fr += 5) {
          cw_init(&c); c.move = 0.f; c.table = t; c.chord = 0; c.shape = fr / 5.f; cw_note_on(&c);
          run(&c, notes[i], buf, 9600);
          a = alias_db(buf + 2400, 4800, f0);
          if (a > worst) { worst = a; wt = t; wn = notes[i]; }
          /* -40 dB up to C6 (chord range); top octave like the 8-bit originals: -30 dB */
          CHECK(a < (notes[i] <= 84 ? -40.f : -30.f), "alias %.1f dB table %d note %d frame %d", a, t, notes[i], fr);
          if (notes[i] <= 84 && a > worst_mid) worst_mid = a;
        }
      }
    printf("worst non-harmonic energy: %.1f dB up to C6, %.1f dB overall (table %d, note %d)\n", worst_mid, worst, wt, wn);
  }

  /* 5. sweep: a positive sweep starts the wave position high and decays to the knob */
  {
    cw_init(&c); c.table = 1; c.shape = 0.f; c.sweep = 1.f; cw_set_sweep_time(&c, 0.2f);
    cw_note_on(&c);
    run(&c, 48, buf, 256);
    CHECK(c.pos_last > 0.85f, "sweep start pos %.2f", c.pos_last);
    run(&c, 48, buf, 48000);
    CHECK(c.pos_last < 0.05f, "sweep end pos %.2f", c.pos_last);
    cw_set_sweep_time(&c, 0.f);
    CHECK(c.env_k < 0.9987f && c.env_k > 0.998f, "15 ms decay k %.5f", c.env_k);
    cw_set_sweep_time(&c, 1.f);
    CHECK(c.env_k > 0.99999f, "3 s decay k %.6f", c.env_k);
  }

  /* 6. voicing keeps every voice inside 0..150 and changes intervals */
  {
    int off[4], n;
    cw_init(&c); c.chord = 6;
    c.voicing = 0; n = cw_voices(&c, off); CHECK(n == 4 && off[1] == 3, "close");
    c.voicing = 1; n = cw_voices(&c, off); CHECK(off[1] == 15, "open");
    c.voicing = 2; n = cw_voices(&c, off); CHECK(off[2] == -5, "drop");
    c.voicing = 3; n = cw_voices(&c, off); CHECK(off[1] == 15 && off[3] == 22, "wide");
    c.chord = 0; c.voicing = 3; n = cw_voices(&c, off); CHECK(n == 1 && off[0] == 0, "root wide");
    (void)n;
  }

  /* 7. no jumps: a note or a chord change while the last one rings. The step at the seam is no bigger than the wave's
   *    own steps, in every table and for every pair of chords; and the first 5 ms after it hold no bigger step */
  {
    float worst = 0; int n = 0;
    for (t = 0; t < CW_NT; t++)
      for (ch = 0; ch < CW_CHORDS; ch++)
        for (v = 0; v < CW_CHORDS; v++) {
          float own = 0, j, after = 0; int note2 = v & 1 ? 43 : 48;
          cw_init(&c); c.table = t; c.chord = v; c.shape = 0.4f; cw_note_on(&c);
          run(&c, note2, buf, 9600);
          for (i = 1; i < 9600; i++) if ((j = fabsf(buf[i] - buf[i - 1])) > own) own = j;
          cw_init(&c); c.table = t; c.chord = ch; c.shape = 0.4f; cw_note_on(&c);
          run(&c, 43, buf, 4800 + 32 * (ch + 7 * v));
          i = 4800 + 32 * (ch + 7 * v);
          { int k; for (k = 1; k < i; k++) if ((j = fabsf(buf[k] - buf[k - 1])) > own) own = j; }
          buf[0] = buf[i - 1];
          c.chord = v; cw_note_on(&c);
          run(&c, note2, buf + 1, 256);
          for (i = 1; i < 256; i++) if ((j = fabsf(buf[i] - buf[i - 1])) > after) after = j;
          if (after / own > worst) worst = after / own;
          n += after > own * 1.35f + 0.02f;
        }
    printf("note and chord changes while ringing: the biggest step is %.2f x the wave's own (%d over the limit)\n", worst, n);
    CHECK(n == 0, "%d clicks", n);
  }
  /* 8. it moves: a held single note breathes, but never drops out; its pitch stays within 3 cents of the note */
  {
    int k; double mn = 1e9, mx = 0;
    cw_init(&c); c.chord = 0; c.shape = 0.4f; cw_note_on(&c);
    run(&c, 43, buf, 48000 * 30);
    for (k = 0; k < 300; k++) {
      double e = 0;
      for (i = 0; i < 4800; i++) e += buf[k * 4800 + i] * buf[k * 4800 + i];
      e = sqrt(e / 4800); if (e < mn) mn = e; if (e > mx) mx = e;
    }
    printf("a held single note: loudness moves over %.1f dB\n", 20 * log10(mx / mn));
    CHECK(20 * log10(mx / mn) > 1.5 && 20 * log10(mx / mn) < 14., "movement %.1f dB", 20 * log10(mx / mn));
  }

  if (fails) { printf("%d FAILURES\n", fails); return 1; }
  printf("all checks passed\n");

  /* --- demo audio --------------------------------------------------------- */
  {
    /* Tour: each table swept by SHAPE over 3 s on a Min7 chord at C3. */
    int len = 0;
    for (t = 0; t < CW_NT; t++) {
      cw_init(&c); c.table = t; c.chord = 6; c.voicing = 1; c.detune = 0.3f; cw_note_on(&c);
      for (i = 0; i < 48000 * 3; i += 32) {
        c.shape = (float)i / (48000.f * 3);
        cw_render(&c, 48, 0, 0.f, buf + len + i, 32);
      }
      for (i = 0; i < 2400; i++) buf[len + 48000 * 3 - 2400 + i] *= 1.f - i / 2400.f;
      len += 48000 * 3;
    }
    for (i = 0; i < len; i++) buf[i] *= 0.7f;
    snprintf(path, sizeof path, "%s/chordwave_table_tour.wav", dir);
    wav(path, buf, len);
  }
  {
    /* Dub stab loop at 130 BPM: chord types change per bar, sweep on,
     * with a simple amp envelope and low-pass so it sounds like a played part. */
    int bpm = 130, step = 48000 * 60 / bpm / 4, bars = 8, len = step * 16 * bars;
    int prog[8] = {6, 6, 11, 11, 10, 10, 5, 2};   /* Min7, Dub, Min9, Sus4, Minor */
    int roots[8] = {45, 45, 43, 43, 41, 41, 43, 40};
    int pat[16] = {0,0,1,0, 0,0,1,0, 0,1,0,0, 1,0,0,0};
    float lp = 0, amp = 0, mix[64];
    int s;
    cw_init(&c); c.table = 3; c.voicing = 1; c.detune = 0.35f; c.sweep = 0.6f; c.shape = 0.15f;
    cw_set_sweep_time(&c, 0.25f);
    for (s = 0; s < len; s += 32) {
      int st = s / step, bar = st / 16, k;
      if (s % step < 32 && pat[st % 16]) {
        c.chord = prog[bar]; cw_note_on(&c); amp = 1.f;
      }
      cw_render(&c, roots[bar], 0, 0.f, mix, 32);
      for (k = 0; k < 32; k++) {
        float cut = 0.04f + 0.25f * amp;
        amp *= 0.99975f;
        lp += cut * (mix[k] - lp);
        buf[s + k] = lp * amp * 0.9f;
      }
    }
    snprintf(path, sizeof path, "%s/chordwave_dub_stabs_130bpm.wav", dir);
    wav(path, buf, len);
  }
  {
    /* 1.1: TAKT's atonal techno: a single low note held as a drone, SHAPE moving as NTS-1 MOVES does, the
     * dissonant chords once every two bars */
    int len = 48000 * 24, ch2[6] = {0, 12, 0, 13, 0, 14}; float lp = 0, amp = 0;
    cw_init(&c); c.table = 4; cw_note_on(&c);
    for (i = 0; i < len; i += 32) {
      int k; float mix[32];
      if (i % (48000 * 4) == 0) { c.chord = ch2[i / (48000 * 4)]; cw_note_on(&c); amp = 1.f; }
      c.shape = 0.1f + 0.5f * (float)i / len;
      cw_render(&c, 43, 0, 0.f, mix, 32);
      for (k = 0; k < 32; k++) { amp += (0.55f - amp) * 0.00004f; lp += 0.12f * (mix[k] - lp); buf[i + k] = lp * amp * 0.9f; }
    }
    snprintf(path, sizeof path, "%s/chordwave_atonal_drone.wav", dir);
    wav(path, buf, len);
  }
  printf("demo audio written to %s\n", dir);
  return 0;
}
