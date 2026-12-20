/* The tuner against a modelled Dreadbox Nyx RE: two oscillators (saw / square / triangle, octave switches, DTN),
 * a 24 dB low-pass with resonance, the VCA, a digital reverb, vibrato, analog drift and noise. Its OUT goes into the
 * FM-1's MIDI IN through a mono cable: the opto lights below about -1.3 V, TIMER5 looks at the pin 10 000 times a
 * second. The real tuner code (tk_tune.c) runs on that, as the firmware calls it (tt_sample, tt_poll), and the test
 * reports what the screen would show.
 *   gcc -O2 -I../../firmware/takt -o /tmp/nyx_tune_test nyx_tune_test.c -lm && /tmp/nyx_tune_test [-v] */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
static uint32_t now_t, ms_;
static uint32_t tt_plat_now(void) { return now_t; }
static uint32_t tt_plat_ticks_of_sample(uint32_t s) { return (uint32_t)((uint64_t)s * 24000000u / 44100u); }
static uint32_t plat_ms(void) { return ms_; }
#include "tk_tune.c"

#define FS 96000.0
static uint32_t rng = 1;
static uint32_t base_t = 5000000u;                  /* time runs on from run to run (the edge ring keeps old ones) */
static double frand(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng / 4294967296.0; }

typedef struct {
    const char *name;
    int w1, w2;           /* 0 saw, 1 square, 2 triangle */
    double lvl1, lvl2;    /* oscillator levels 0..1 */
    double oct2;          /* osc 2 against osc 1, octaves (switch positions) */
    double dtn2;          /* osc 2 detune from that, cents */
    double cutoff, res;   /* Hz, 0..1 (1 = self-oscillation) */
    double rev;           /* reverb mix 0..1 */
    double vib;           /* vibrato depth, cents (5.5 Hz) */
    double amp;           /* OUT peak volts */
    double off;           /* the whole synth's tuning off, cents (what the tuner should find) */
    double ramp;          /* someone turning TUNE: cents a second (from off at 1 s) */
} cfg_t;

/* a running Nyx voice, one note held */
typedef struct {
    double p1, p2, lp[4], comb[4][4800], ap[2][1200], cz[4];
    int ci[4], ai[2];
    double drift, t;
} voice_t;

static double polyblep(double t, double dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
    if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
    return 0.0;
}
static double osc(int w, double p, double dt)
{
    if (w == 0) return (2.0 * p - 1.0) - polyblep(p, dt);
    if (w == 1) { double s = p < 0.5 ? 1.0 : -1.0; s += polyblep(p, dt); s -= polyblep(fmod(p + 0.5, 1.0), dt); return s; }
    return 4.0 * fabs(p - 0.5) - 1.0;
}

static double nyx_sample(voice_t *v, const cfg_t *c, double f0)
{
    static const int CL[4] = {3613, 3931, 4271, 4597}, AL[2] = {556, 441};
    double vib = c->vib * sin(2 * M_PI * 5.5 * v->t), f1, f2, x, g, k, y;
    int i;
    v->drift += (frand() - 0.5) * 0.002;                    /* analog: a slow random walk, a fraction of a cent */
    v->drift *= 0.9999;
    f1 = f0 * pow(2.0, (c->off + (v->t > 1.0 ? (v->t - 1.0) * c->ramp : 0) + vib + v->drift) / 1200.0);
    f2 = f1 * pow(2.0, c->oct2 + (c->dtn2 + v->drift * 0.7) / 1200.0);
    v->p1 += f1 / FS; if (v->p1 >= 1) v->p1 -= 1;
    v->p2 += f2 / FS; if (v->p2 >= 1) v->p2 -= 1;
    x = c->lvl1 * osc(c->w1, v->p1, f1 / FS) + c->lvl2 * osc(c->w2, v->p2, f2 / FS);
    /* 4-pole ladder-ish low-pass with resonance (two 12 dB filters in series, as LPF routing) */
    g = 1.0 - exp(-2 * M_PI * c->cutoff / FS);
    k = c->res * 3.9;
    x = tanh(x - k * v->lp[3]);
    for (i = 0; i < 4; i++) { v->lp[i] += g * ((i ? v->lp[i - 1] : x) - v->lp[i]); }
    y = v->lp[3] * (1.0 + c->res * 0.8);
    /* the digital reverb: four combs, two all-passes (Schroeder) */
    if (c->rev > 0) {
        double w = 0, a;
        for (i = 0; i < 4; i++) {
            double o = v->comb[i][v->ci[i]];
            v->cz[i] = o * 0.6 + v->cz[i] * 0.4;
            v->comb[i][v->ci[i]] = y + v->cz[i] * 0.84;
            v->ci[i] = (v->ci[i] + 1) % CL[i];
            w += o;
        }
        w *= 0.25;
        for (i = 0; i < 2; i++) {
            double b = v->ap[i][v->ai[i]];
            a = -0.5 * w + b;
            v->ap[i][v->ai[i]] = w + 0.5 * a;
            v->ai[i] = (v->ai[i] + 1) % AL[i];
            w = a;
        }
        y = y * (1.0 - c->rev) + w * c->rev * 1.6;
    }
    v->t += 1.0 / FS;
    return c->amp * y / 1.2 + (frand() - 0.5) * 0.02;
}

/* hold note n for dur seconds while stopped (REC while stopped) and collect what the screen shows; returns the share
 * of readings (after the first second) that show the right note with |cents - want| < tol */
typedef struct { int n_read, ok, wrong_note, oct_only, none; double worst, spread_lo, spread_hi; int semis[8]; int nsemi;
                 int v_ok, v_ok_bad, v_wrong, v_wrong_right, v_unsteady; } res_t;

static res_t hold(const cfg_t *c, int note, double dur, double tol, int verbose)
{
    static voice_t v;
    res_t r;
    double f0 = 440.0 * pow(2.0, (note - 69) / 12.0), ts = 0, lastpoll = 0;
    uint32_t last_hw = 0;
    int last_level = 1;
    memset(&v, 0, sizeof v);
    memset(&r, 0, sizeof r);
    r.spread_lo = 1e9, r.spread_hi = -1e9;
    tt_reset();
    tt_a4 = 440;
    ms_ = 1000;
    base_t += 200000000u;
    now_t = base_t;
    tt_poll(note, 1, 0);                                    /* the note starts now */
    tt.t_on = now_t;
    tt.t_last_meas = tt.stable_t = now_t;
    for (int s = 0; s < (int)(dur * FS); s++) {
        double vv = nyx_sample(&v, c, f0);
        double t = s / FS;
        int lvl = vv < -1.3 ? 0 : 1;                        /* the opto */
        (void)last_level;
        last_level = lvl;
        if (t >= ts) {                                      /* a TIMER5 look (with a little jitter) */
            now_t = base_t + (uint32_t)(t * 24e6);
            tt_sample((uint32_t)lvl, now_t);
            ts += 1e-4 + (frand() - 0.5) * 4e-6;
        }
        if (t - lastpoll >= 0.01) {                         /* the main loop */
            lastpoll = t;
            now_t = base_t + (uint32_t)(t * 24e6);
            ms_ = 1000 + (uint32_t)(t * 1000);
            tt_poll(note, 1, 0);
            if (tt.hw != last_hw) {
                last_hw = tt.hw;
                if (t > 1.0) {
                    double shown = tt.ema10 / 10.0;
                    r.n_read++;
                    if (tt.semi == 0 && fabs(shown - c->off) < tol)
                        r.ok++;
                    else if (tt.semi && tt.semi % 12 == 0)
                        r.oct_only++;
                    else if (tt.semi)
                        r.wrong_note++;
                    if (tt.semi == 0) {
                        if (shown < r.spread_lo) r.spread_lo = shown;
                        if (shown > r.spread_hi) r.spread_hi = shown;
                        if (fabs(shown - c->off) > r.worst) r.worst = fabs(shown - c->off);
                    }
                    {
                        int k, f = 0;
                        for (k = 0; k < r.nsemi; k++) if (r.semis[k] == tt.semi) f = 1;
                        if (!f && r.nsemi < 8) r.semis[r.nsemi++] = tt.semi;
                    }
                    {   /* what the screen says */
                        tt_verdict_t vd;
                        double cents = 0;
                        tt_verdict(&vd);
                        cents = (vd.total10 - vd.semi * 1000) / 10.0;
                        if (vd.state == TT_OK) {
                            double lo = c->off + (t - 1.0) * c->ramp, hi = lo;   /* (two oscillators: anywhere between them is true) */
                            if (c->lvl2 > 0 && fabs(c->dtn2) < 50) {
                                if (lo + c->dtn2 < lo) lo += c->dtn2;
                                else hi += c->dtn2;
                            }
                            if (c->ramp != 0)                  /* (the reading looks back up to 0.3 s) */
                                (c->ramp > 0 ? (lo -= 0.35 * c->ramp) : (hi -= 0.35 * c->ramp));
                            if (cents > lo - tol && cents < hi + tol) r.v_ok++;
                            else r.v_ok_bad++;
                        } else if (vd.state == TT_WRONG) {
                            double want = c->off / 100.0, got = vd.total10 / 1000.0;
                            r.v_wrong++;
                            if (fabs(got - want) < 0.08) r.v_wrong_right++;
                        } else if (vd.state == TT_UNSTEADY)
                            r.v_unsteady++;
                    }
                    if (verbose) {
                        tt_verdict_t vd;
                        tt_verdict(&vd);
                        printf("      t %.2f  semi %+d  cents %+.1f  shown %+.1f  win %u ms  verdict %d spread %.1f\n", t,
                               tt.semi, tt.cents10 / 10.0, shown, tt.win_ms, vd.state, vd.spread10 / 10.0);
                    }
                }
            }
        }
    }
    return r;
}

/* what the screen must do with each setting:
 *   OK      the right note (an octave off is fine), within 3 cents: 3 readings in 4 at least, the rest may say
 *           UNSTEADY (a reverb tail, two oscillators), never more than 1 in 20 a wrong answer
 *   WRONG   the synth itself is off by semitones: "WRONG NOTE" with the right amount, the same shares
 *   GUARD   two oscillators against each other: never a confident wrong answer (each reading is either within
 *           5 cents of the truth, or flagged UNSTEADY, which tells you to turn OSC 2 down)
 *   QUIET   too quiet for the input: no reading (NO SIGNAL, raise the volume)
 *   HINT    OSC 2 a few semitones off its octave (the case behind "+10 / +22"): never IN TUNE; WRONG NOTE (with the
 *           OSC 2 hint on SYN A) or UNSTEADY */
enum { E_OK, E_WRONG, E_GUARD, E_QUIET, E_HINT };
int main(int argc, char **argv)
{
    int verbose = argc > 1 && !strcmp(argv[1], "-v"), fails = 0;
    if (argc > 1 && argv[1][0] != '-')
        rng = (uint32_t)atoi(argv[1]) * 2654435761u | 1u;   /* another seed: the noise, the drift, the jitter */
    static const struct { cfg_t c; int expect; } C[] = {
        /* name                                 w1 w2 lvl1 lvl2 oct2 dtn2  cutoff res  rev  vib  amp  off */
        {{"OSC1 saw alone, filter open",         0, 0, 1.0, 0.0, 0,   0,    9000, 0.0, 0.0, 0,   4.0, -12.0}, E_OK},
        {{"OSC1 saw alone, too quiet (1.6 V)",   0, 0, 1.0, 0.0, 0,   0,    9000, 0.0, 0.0, 0,   1.6, +7.0}, E_QUIET},
        {{"OSC1 saw, 2.5 V",                     0, 0, 1.0, 0.0, 0,   0,    9000, 0.0, 0.0, 0,   2.5, +7.0}, E_OK},
        {{"OSC1 square alone",                   1, 0, 1.0, 0.0, 0,   0,    9000, 0.0, 0.0, 0,   4.0, +3.0}, E_OK},
        {{"OSC2 tri alone (OSC1 LVL 0)",         0, 2, 0.0, 1.0, 1,   0,    9000, 0.0, 0.0, 0,   4.0, -9.0}, E_OK},
        {{"OSC1+OSC2 octave, DTN exact",         0, 0, 1.0, 0.8, 1,   0,    9000, 0.0, 0.0, 0,   4.0, -5.0}, E_OK},
        {{"OSC1+OSC2 2 oct up, tri",             0, 2, 1.0, 1.0, 2,   0,    9000, 0.0, 0.0, 0,   4.0, +15.0}, E_OK},
        {{"OSC1+OSC2 octave, DTN 4 c off",       0, 0, 1.0, 0.8, 1,   4,    9000, 0.0, 0.0, 0,   4.0, -5.0}, E_GUARD},
        {{"OSC1+OSC2 octave, DTN 12 c off",      0, 0, 1.0, 0.8, 1,   12,   9000, 0.0, 0.0, 0,   4.0, -5.0}, E_GUARD},
        {{"OSC1+OSC2 unison, DTN 7 c (fat)",     0, 0, 1.0, 1.0, 0,   7,    9000, 0.0, 0.0, 0,   4.0, 0.0}, E_GUARD},
        {{"OSC2 DTN -2 st off its octave",       0, 0, 0.7, 1.0, 1,   -200, 9000, 0.0, 0.0, 0,   4.0, 0.0}, E_HINT},
        {{"OSC1 saw, resonant filter",           0, 0, 1.0, 0.0, 0,   0,    700,  0.8, 0.0, 0,   4.0, -3.0}, E_OK},
        {{"OSC1 saw, reverb 40%",                0, 0, 1.0, 0.0, 0,   0,    9000, 0.0, 0.4, 0,   4.0, +2.0}, E_OK},
        {{"OSC1 saw, vibrato 15 c",              0, 0, 1.0, 0.0, 0,   0,    9000, 0.0, 0.0, 15,  4.0, +2.0}, E_GUARD},
        {{"whole synth -2 st (TUNE knob)",       0, 0, 1.0, 0.0, 0,   0,    9000, 0.0, 0.0, 0,   4.0, -188.0}, E_WRONG},
        {{"turning TUNE, 8 c a second",          0, 0, 1.0, 0.0, 0,   0,    9000, 0.0, 0.0, 0,   4.0, -14.0, 8.0}, E_OK},
        {{"turning TUNE fast, 30 c a second",    0, 0, 1.0, 0.0, 0,   0,    9000, 0.0, 0.0, 0,   4.0, -45.0, 30.0}, E_GUARD},
        {{"whole synth +1 st, 2 oscs oct",       0, 0, 1.0, 0.8, 1,   0,    9000, 0.3, 0.2, 0,   4.0, +107.0}, E_WRONG},
    };
    static const int notes[] = {33, 45, 57, 69};
    static const char *const EN[] = {"OK", "WRONG", "GUARD", "QUIET", "HINT"};
    printf("Nyx RE model into MIDI IN, a held note (REC while stopped), 4 s, readings after the first second:\n");
    printf("  %-36s %-6s  per note: right / unsteady / confidently wrong, of all readings\n", "setting", "must");
    for (unsigned i = 0; i < sizeof C / sizeof *C; i++) {
        const cfg_t *c = &C[i].c;
        int bad = 0;
        printf("  %-36s %-6s", c->name, EN[C[i].expect]);
        for (unsigned j = 0; j < sizeof notes / sizeof *notes; j++) {
            res_t r = hold(c, notes[j], 4.0, 3.0, 0);
            int n = r.n_read ? r.n_read : 1, right, unst, conf_wrong;
            if (C[i].expect == E_HINT)
                right = r.v_wrong + r.v_unsteady, conf_wrong = r.v_ok + r.v_ok_bad;
            else if (C[i].expect == E_WRONG)
                right = r.v_wrong_right, conf_wrong = r.n_read - r.v_wrong_right - r.v_unsteady;
            else
                right = r.v_ok, conf_wrong = r.v_ok_bad + r.v_wrong;
            unst = r.v_unsteady;
            printf("  n%-2d %3d/%3d/%3d", notes[j], right * 100 / n, unst * 100 / n, conf_wrong * 100 / n);
            switch (C[i].expect) {
            case E_OK: case E_WRONG: if (!r.n_read || right * 4 < r.n_read * 3 || conf_wrong * 20 > r.n_read) bad = 1; break;
            case E_GUARD: if (conf_wrong * 10 > r.n_read) bad = 1; break;   /* (a stray one in ten at most) */
            case E_QUIET: if (r.n_read) bad = 1; break;
            case E_HINT: if (r.v_ok + r.v_ok_bad > r.n_read / 10) bad = 1; break;
            }
        }
        printf("%s\n", bad ? "  << FAIL" : "");
        fails += bad;
        if (verbose) hold(c, 45, 4.0, 3.0, 1);
    }
    printf(fails ? "nyx_tune_test: %d FAILED\n" : "nyx_tune_test: all passed\n", fails);
    return fails != 0;
}
