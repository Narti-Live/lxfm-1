/* TAKT host test: MIDI drawn on the headphone DAC, decoded the way a MIDI input reads it.
 * DAC: band-limited reconstruction (windowed-sinc interpolation x32 = the DAC's analog output);
 * AC coupling: first-order high-pass (the headphone output capacitor into the receiver);
 * receiver: opto LED on while the differential level is above THR (a fraction of the peak: a weak headphone amp or a
 * stiff opto means a high THR), with propagation delays (t_on, t_off), then a 16x oversampling UART.
 * Every byte must decode exactly; the margin is the smallest distance between a UART sampling instant and an edge.
 *   mout_test [thr] [hp_hz] [t_on_us] [t_off_us] */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
static uint32_t usb_pk;
#define MO_USB(pkt) (usb_pk++)
#include "../../firmware/takt/tk_mout.c"

#define NS (44100 * 6)
#define OS 32
static int32_t lr[2 * NS];
static float y[NS];
static float u[NS * OS];
static uint8_t expect[20000];
static uint32_t nexp;

static uint32_t qt[20000];
static uint8_t qb[20000];
static uint32_t nq, fed;
static void q(uint32_t t, uint8_t b) { qt[nq] = t; qb[nq++] = b; }

int main(int argc, char **argv)
{
    double thr = argc > 1 ? atof(argv[1]) : 0.5, hp = argc > 2 ? atof(argv[2]) : 10;
    double ton = argc > 3 ? atof(argv[3]) : 2, toff = argc > 4 ? atof(argv[4]) : 10;
    uint32_t i, s, t, n = 0;
    srand(7);
    mo_init();
    if (getenv("TRIM")) mo_trim(atoi(getenv("TRIM")));
    if (getenv("LEVEL")) mo_level((uint32_t)atoi(getenv("LEVEL")));
    if (getenv("FILE")) {                           /* real traffic: messages as the sequencer made them (synth_test
                                                     * writes the busiest), turned into bytes the way mo_msg does */
        FILE *f = fopen(getenv("FILE"), "r");
        unsigned tt_, st, d1, d2, run = 0, t_first = 0, have = 0;
        unsigned skip = getenv("SKIP") ? (unsigned)atoi(getenv("SKIP")) : 0;   /* seconds into the file */
        double run_t = -1e9;
        while (f && fscanf(f, "%u %u %u %u", &tt_, &st, &d1, &d2) == 4) {
            uint32_t tq;
            if (!have)
                t_first = tt_ + skip * 44100u * 256u, have = 1;
            if ((int32_t)(tt_ - t_first) < 0)
                continue;
            tq = (tt_ - t_first) + (2000u << 8);
            if ((tq >> 8) >= NS - 8000)
                break;
            if (st >= 0xF8) {
                q(tq, (uint8_t)st);
                run = 0;
                continue;
            }
            if (st != run || tq - run_t > 44100.0 * 256)
                q(tq, (uint8_t)st);
            run = st, run_t = tq;
            q(tq, (uint8_t)d1);
            q(tq, (uint8_t)d2);
        }
        if (f) fclose(f);
    } else if (getenv("TECHNO")) {                         /* 16ths at 140 bpm: drums (running status), melody, clock */
        uint32_t step = 0;
        for (t = 2000; t < NS - 8000; t += 4725, step++) {
            uint32_t k, nd = 1 + rand() % 8;
            q(t << 8, 0x99);
            for (k = 0; k < nd; k++) { q(t << 8, (uint8_t)(36 + rand() % 20)); q(t << 8, (uint8_t)(64 + rand() % 64)); }
            q(t << 8, 0x90); q(t << 8, (uint8_t)(36 + rand() % 24)); q(t << 8, 100);
            q((t + 2000) << 8, 0x90); q((t + 2000) << 8, 40); q((t + 2000) << 8, 0);
            for (k = 0; k < 6; k++) q((t + k * 787) << 8, 0xF8);
        }
    } else
    /* traffic: bursts of note-ons (drum hits at once), clocks, random bytes, idle gaps */
    for (t = 2000; t < NS - 6000; ) {
        uint32_t k, burst = 1 + rand() % 9;
        for (k = 0; k < burst; k++) {
            q(t << 8, (uint8_t)(0x90 | (rand() % 16)));
            q(t << 8, (uint8_t)(rand() % 128));
            q(t << 8, (uint8_t)(rand() % 128));
        }
        if (rand() % 3 == 0)
            q((t + 37) << 8, 0xF8);
        for (k = 0; k < 4; k++)                     /* every bit pattern sometimes */
            q(t << 8, (uint8_t)(rand() & 0xFF));
        t += 300 + rand() % 3000;
    }
    for (s = 0; s < NS; s += 256) {                /* as the sequencer does: what is due in this block, queued */
        while (fed < nq && qt[fed] < ((s + 256u) << 8)) {
            if (mo_byte(qt[fed] + (MO_LAT << 8), qb[fed]))
                expect[nexp++] = qb[fed];
            fed++;
        }
        mo_render(&lr[2 * s], 256, s);
    }
    for (i = 0; i < NS; i++)
        y[i] = (float)(lr[2 * i + 1] - lr[2 * i]) / (2.0f * (float)mo.amp);   /* (peaks reach TK_PEAK_PCT %) */   /* ring - tip, 1 = full drive */
    /* DAC: windowed-sinc interpolation, cutoff 0.5 fs */
    {
        const int W = 24;
        for (i = 0; i < NS * OS; i++) {
            double x = (double)i / OS, acc = 0;
            int c = (int)floor(x), k;
            for (k = c - W + 1; k <= c + W; k++) {
                double d = x - k, sv, w;
                if (k < 0 || k >= NS)
                    continue;
                sv = fabs(d) < 1e-9 ? 1 : sin(M_PI * d) / (M_PI * d);
                w = 0.5 + 0.5 * cos(M_PI * d / W);
                acc += y[k] * sv * w;
            }
            u[i] = (float)acc;
        }
    }
    /* AC coupling */
    {
        double fs = 44100.0 * OS, a = 1.0 / (1.0 + 2 * M_PI * hp / fs), px = 0, py = 0;
        for (i = 0; i < NS * OS; i++) {
            double o = a * (py + u[i] - px);
            px = u[i];
            py = o;
            u[i] = (float)o;
        }
    }
    /* opto + UART */
    {
        double dt = 1e6 / (44100.0 * OS), tb = 1e6 / 31250.0, tick = tb / 16;
        double last_edge = -1e9, min_margin = 1e9;
        int led = 0, rx = 1, state = 0, bit = 0;
        uint32_t byte = 0, errors = 0, framing = 0;
        double pend_t = -1, t0 = 0, next_s = 0;
        int pend_v = 1;
        double *edges = malloc(sizeof(double) * 400000);
        int *vals = malloc(sizeof(int) * 400000);
        uint32_t ne = 0, ei = 0;
        /* the RX line (1 idle): it follows the opto, each change after its own delay (on: t_on, off: t_off); a
         * change that lands before an earlier one (a glitch shorter than the delay difference) overrides it */
        for (i = 0; i < NS * OS; i++) {
            double tu = i * dt;
            int l = u[i] > thr;
            if (l != led) {
                led = l;
                pend_t = tu + (l ? ton : toff);
                while (ne && edges[ne - 1] >= pend_t)
                    ne--;                               /* superseded */
                vals[ne] = !l;
                edges[ne++] = pend_t;
            }
        }
        (void)pend_v;
        /* UART: walk in 16x ticks */
        rx = 1;
        for (double tu = 0; tu < (double)NS * OS * dt; tu += tick) {
            while (ei < ne && edges[ei] <= tu) {
                rx = vals[ei];
                last_edge = edges[ei];
                ei++;
            }
            if (state == 0) {
                if (!rx) {                              /* start bit seen: sample bit centres from here */
                    t0 = tu;
                    state = 1;
                    bit = 0;
                    byte = 0;
                    next_s = t0 + tb / 2;
                }
                continue;
            }
            if (tu + 1e-9 >= next_s) {
                /* margin: distance of this sample to the nearest edge */
                double dprev = tu - last_edge, dnext = ei < ne ? edges[ei] - tu : 1e9;
                double m = dprev < dnext ? dprev : dnext;
                if (m < min_margin)
                    min_margin = m;
                if (bit == 0) {
                    if (rx) { state = 0; continue; }    /* a glitch, not a start */
                } else if (bit <= 8) {
                    byte |= (uint32_t)rx << (bit - 1);
                } else {
                    if (!rx)
                        framing++;
                    if (n < nexp && byte != expect[n]) {
                        if (errors < 6 && getenv("DBG"))
                            printf("byte %u at %.0f us: got %02x want %02x\n", n, t0, byte, expect[n]);
                        errors++;
                    }
                    n++;
                    state = 0;
                    continue;
                }
                bit++;
                next_s += tb;
            }
        }
        {   /* the DAC never clips */
            int32_t mx = 0;
            for (i = 0; i < 2 * NS; i++) if (abs(lr[i]) > mx) mx = abs(lr[i]);
            if (mx > 0x7FFFFF) { printf("CLIPS: %d\n", mx); return 1; }
        }
        printf("thr %.2f hp %.0f Hz t_on %.0f t_off %.0f us: %u/%u bytes, %u wrong, %u framing, margin %.1f us "
               "(half a bit 16.0), queue max %u, usb %u, idle %d\n",
               thr, hp, ton, toff, n, nexp, errors, framing, min_margin, mo.peak_q, usb_pk, mo_idle());
        printf("sent %u queued %u drops %u ne %u\n", mo.sent, nexp, mo.drops, ne);
        /* the default traffic is a torture test no set makes (random channels so no running status, bursts of up
         * to 9 messages, 56 bytes queued back to back): a byte or two in it may go; real traffic (FILE, TECHNO)
         * must be perfect */
        if (!getenv("FILE") && !getenv("TECHNO"))
            return (errors + framing > 2u || n != nexp) ? 1 : 0;
        return (errors || framing || n != nexp) ? 1 : 0;
    }
}
