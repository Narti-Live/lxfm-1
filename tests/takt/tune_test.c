/* the tuner against synthetic synth signals: a detuned note, sampled like the FM-1 does (opto threshold, 10 kHz) */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <math.h>
static uint32_t now_t, ms_;
static uint32_t tt_plat_now(void) { return now_t; }
static uint32_t tt_plat_ticks_of_sample(uint32_t s) { return (uint32_t)((uint64_t)s * 24000000u / 44100u); }
static uint32_t plat_ms(void) { return ms_; }
#include "tk_tune.c"

/* a filtered saw with a resonant bump: the signal, phase 0..1 */
static double wave(double ph, int kind, double res)
{
    double s = 1.0 - 2.0 * ph;                                  /* saw */
    if (kind == 1) s = ph < 0.5 ? 1 : -1;                       /* square */
    if (kind == 2) s = sin(2 * M_PI * ph);
    return s + res * sin(2 * M_PI * ph * 5.0) * exp(-ph * 3);   /* ringing: extra crossings */
}
/* measure one note of length dur_ms; returns cents10 or 99999 */
static int run(int note, double cents, int kind, double res, double amp, double dur_ms, double noise, int *semi)
{
    double f = 440 * pow(2, (note - 69 + cents / 100.0) / 12), t;
    uint32_t q, P;
    static uint32_t e[4096];
    uint32_t n = 0, lvl, last = 1;
    double thr = -1.3;                                         /* the opto: ~1.3 V on the negative swing */
    for (t = 0; t < dur_ms / 1000.0; t += 1e-4) {              /* 10 kHz looks */
        double v = amp * wave(fmod(f * t + 0.37, 1.0), kind, res) + noise * ((rand() / (double)RAND_MAX) * 2 - 1);
        lvl = v < thr ? 0 : 1;
        if (!lvl && last && n < 4096) e[n++] = (uint32_t)((t - 0.5e-4) * 24e6) + 1000000u;
        last = lvl;
    }
    if (n < 6) return 99999;
    for (uint32_t k = n; k-- > 0;) e[k] -= e[0];
    P = tt_measure(e, n, tt_period_q8((uint32_t)note), &q);
    if (!P) return 99999;
    int32_t c = tt_cents10(tt_period_q8((uint32_t)note), P);
    *semi = (c >= 0 ? c + 500 : c - 500) / 1000;
    return c - *semi * 1000;
}
int main(void)
{
    static const int notes[] = {31, 36, 43, 48, 55, 60, 67, 72, 79, 84};
    static const double offs[] = {-37.5, -8.2, 0, 3.3, 21.7, 48};
    int bad = 0, total = 0;
    double worst = 0;
    srand(1);
    for (int kind = 0; kind < 3; kind++)
        for (unsigned a = 0; a < sizeof notes / sizeof *notes; a++)
            for (unsigned b = 0; b < sizeof offs / sizeof *offs; b++)
                for (int dur = 0; dur < 2; dur++) {
                    int semi = 0;
                    double res = kind == 0 ? 0.6 : 0.0, len = dur ? 500 : 90;
                    int c = run(notes[a], offs[b], kind, res, 2.5, len, 0.05, &semi);
                    double want = offs[b], got = c / 10.0 + semi * 100.0, err = fabs(got - want);
                    if (len / 1000.0 * 440 * pow(2, (notes[a] - 69) / 12.0) < 6.0)
                        continue;               /* under 6 cycles: nothing to measure (the tuner waits) */
                    total++;
                    if (c == 99999 || err > (dur ? 2.0 : 6.0)) {
                        bad++;
                        printf("  kind %d note %d off %+.1f %s: got %+.1f (semi %d)\n", kind, notes[a], offs[b],
                               dur ? "500ms" : "90ms", c == 99999 ? 999.0 : got, semi);
                    } else if (err > worst) worst = err;
                }
    /* octave errors: the synth an octave up / a fifth up */
    for (int o = 0; o < 3; o++) {
        int semi = 0, sh = o == 0 ? 12 : o == 1 ? 7 : -12;
        double f0 = 0;
        (void)f0;
        int c = run(43 + sh, 5.0, 0, 0.4, 2.5, 300, 0.05, &semi);  /* plays note+sh, compare to 43 */
        /* run() compares against its own note: compare against 43 instead */
        double f = 440 * pow(2, (43 + sh - 69 + 0.05) / 12), ph; (void)ph; (void)c;
        static uint32_t e[4096]; uint32_t n = 0, last = 1, q, P;
        for (double t = 0; t < 0.3; t += 1e-4) {
            double v = 2.5 * wave(fmod(f * t, 1.0), 0, 0.4);
            uint32_t l = v < -1.3 ? 0 : 1;
            if (!l && last) e[n++] = (uint32_t)(t * 24e6);
            last = l;
        }
        for (uint32_t k = n; k-- > 0;) e[k] -= e[0];
        P = tt_measure(e, n, tt_period_q8(43), &q);
        int32_t cc = P ? tt_cents10(tt_period_q8(43), P) : 99999;
        printf("sent G2, synth plays %+d st: measured %+.1f cents (%s)\n", sh, cc / 10.0,
               P && abs(cc - sh * 1000 - 50) < 30 ? "ok" : "WRONG");
        if (!(P && abs(cc - sh * 1000 - 50) < 30)) bad++;
    }
    /* a held note (REC while stopped): the window grows to 2 s; how close does it get? */
    {
        static uint32_t e2[TT_RING];
        static const double win[3] = {0.5, 1.0, 2.0}, lim[3] = {2.0, 0.6, 0.15};
        for (int w = 0; w < 3; w++) {
            double wr = 0;
            for (int a = 0; a < 10; a++)
                for (int k = 0; k < 12; k++) {
                    double cents = (rand() / (double)RAND_MAX) * 20 - 10, ph = rand() / (double)RAND_MAX;
                    double f = 440 * pow(2, (notes[a] - 69 + cents / 100.0) / 12);
                    uint32_t n = 0, last = 1, q, P;
                    for (double t = 0; t < win[w] && n < TT_RING; t += 1e-4) {
                        double v = 2.5 * wave(fmod(f * t + ph, 1.0), k % 3, 0.5) + 0.05 * ((rand() / (double)RAND_MAX) * 2 - 1);
                        uint32_t l = v < -1.3 ? 0 : 1;
                        if (!l && last) e2[n++] = (uint32_t)((t - 0.5e-4) * 24e6) + 1000000u;
                        last = l;
                    }
                    for (uint32_t i = n; i-- > 0;) e2[i] -= e2[0];
                    P = tt_measure(e2, n, tt_period_q8((uint32_t)notes[a]), &q);
                    double err = P ? fabs(tt_cents10(tt_period_q8((uint32_t)notes[a]), P) / 10.0 - cents) : 99;
                    if (err > wr) wr = err;
                }
            printf("held note, %.1f s window: worst %.2f cents (limit %.2f)\n", win[w], wr, lim[w]);
            if (wr > lim[w]) bad++;
        }
        /* the reference: A4 = 442 Hz, a synth tuned to it reads 0 */
        tt_a4 = 442;
        {
            double f = 442 * pow(2, (55 - 69) / 12.0);
            uint32_t n = 0, last = 1, q, P;
            for (double t = 0; t < 2.0; t += 1e-4) {
                uint32_t l = 2.5 * wave(fmod(f * t, 1.0), 0, 0.5) < -1.3 ? 0 : 1;
                if (!l && last) e2[n++] = (uint32_t)((t - 0.5e-4) * 24e6);
                last = l;
            }
            for (uint32_t i = n; i-- > 0;) e2[i] -= e2[0];
            P = tt_measure(e2, n, tt_ref_q8(55), &q);
            double c = P ? tt_cents10(tt_ref_q8(55), P) / 10.0 : 99;
            printf("A4 = 442 Hz, G3 tuned to it: %+.2f cents\n", c);
            if (fabs(c) > 0.15) bad++;
        }
        tt_a4 = 440;
    }
    printf("%d / %d measurements outside the limit, worst inside %.2f cents\n", bad, total, worst);
    return bad ? 1 : 0;
}
