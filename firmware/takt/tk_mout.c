/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: 2026 */
/* MIDI out of the headphone jack, and the same messages on USB.
 *
 * The FM-1 has no MIDI out socket, so TAKT draws the MIDI current loop with the audio DAC. A MIDI receiver is an
 * opto-coupler LED between pin 4 (source, +) and pin 5 (sink): current = logic 0 (start bit, data 0), no current =
 * logic 1 (idle, stop bit, data 1). Into a TRS Type A MIDI input the jack's ring (RIGHT) is pin 4 and its tip
 * (LEFT) pin 5, so current flows while RIGHT = +A and LEFT = -A (2A across the LED); idle is 0 V on both, silence.
 * POLARITY B swaps the channels (Type B adapters).
 *
 * Edges. 31250 baud is 1.4112 samples a bit at 44.1 kHz: an edge cannot sit on a sample. Each edge is drawn as a
 * band-limited step (tk_kernel.h: a windowed-sinc integral, cut-off 0.46 fs), so the DAC's reconstruction crosses
 * half height at the exact edge time wherever it falls between samples, and as steeply as 22 kHz allows (~15 us).
 * EDGE trims the bits: + delays each rise and advances each fall by EDGE us (narrower current bits, for a receiver
 * that switches low on the edge, a hot drive), - the other way (a weak drive).
 *
 * DC payback. The headphone output reaches the jack through a capacitor; bursts of current bits would charge it and
 * shift the line. The receiver's LED sees only current one way (a MIDI input has a reverse diode across it), so
 * while the line is idle after a burst TAKT holds it slightly negative (BAL) until the burst's charge is paid back:
 * the average stays at zero and burst after burst starts from the same level.
 *
 * Times are absolute sample counts in Q8 (uint32, wrapping every ~6 min; only differences are compared). Everything
 * here runs in the audio ISR (the sequencer queues, mo_render draws); the main loop only sets the options.
 * tests/takt/mout_test.c decodes the output through a DAC, AC-coupling, opto and UART model. */
#include "tk_kernel.h"

#define MO_FS 44100u
#define MO_BITQ16 ((uint32_t)(((uint64_t)MO_FS << 16) / 31250u))   /* samples a bit, Q16 (1.4112) */
#define MO_LAT 32u                                  /* samples between a message's time and its first edge (> TK_KL) */
#define MO_BQ 512u                                  /* queued bytes */
#define MO_TQ 64u                                   /* edges in flight (a few bits around the sample drawn) */
#define MO_ON 256                                   /* the current level, Q8 */
#define MO_BAL 64                                   /* the payback level, Q8 below zero (a quarter) */
#define MO_USPQ8 11u                                /* Q8 samples a microsecond (44100 * 256 / 1e6 = 11.3) */
#define MO_NSTEP 28                                 /* BURST BALANCE: the no-current level steps, Q8 below zero */
#define MO_BREATH 6000                              /* charge still owed (Q8 x samples) that asks for a breath */
#define MO_NMAX 3u                                  /* ... up to 3 steps (-84, a third of the current: the swing stays inside the DAC) */

typedef struct {
    uint32_t t[MO_BQ];                              /* earliest start, Q8 samples */
    uint8_t b[MO_BQ];
    uint32_t w, r;
    uint32_t et[MO_TQ];                             /* edge times, Q8 */
    int16_t ed[MO_TQ];                              /* level change, Q8 */
    uint32_t ew, er;
    int32_t base;                                   /* the level after the edges already drawn whole, Q8 */
    int32_t cur;                                    /* the level after the last edge made, Q8 */
    int32_t charge;                                 /* level integrated over samples (Q8 x samples), to pay back */
    uint32_t free_q8;                               /* the line is free from here (after the last stop bit) */
    uint8_t run;                                    /* running status: the last status byte sent, 0 none */
    uint32_t run_q8;                                /* when it was sent (repeated after 1 s of silence) */
    int32_t amp;                                    /* DAC peak, 24-bit */
    int32_t trim;                                   /* EDGE, Q8 samples (+ narrower current bits) */
    uint8_t pol;                                    /* 0 A (ring +), 1 B (tip +) */
    uint8_t phones;                                 /* 1: draw on the headphone jack */
    uint8_t usb;                                    /* 1: mirror on USB MIDI */
    uint32_t sent, drops, peak_q;                   /* stats: bytes drawn, bytes dropped (full queue), queue max */
    uint8_t neg;                                    /* the no-current level of the byte drawing, in MO_NSTEPs */
    int32_t tau[MO_NMAX + 1u];                      /* per level: how far a step's half-current crossing moves, Q8 */
} mo_t;
static mo_t mo;

#ifndef MO_USB
#define MO_USB(pkt) midi_out_event(pkt)             /* usb_app.c (the host tests define their own) */
#endif

/* LEVEL 30..100 %: of the most the DAC gives without clipping (the steps overshoot by TK_PEAK_PCT %) */
static void mo_level(uint32_t pct)
{
    if (pct < 30u)
        pct = 30u;
    if (pct > 100u)
        pct = 100u;
    mo.amp = (int32_t)((0x7F0000u / TK_PEAK_PCT) * pct);
}
static void mo_trim(int32_t us) { mo.trim = us * (int32_t)MO_USPQ8; }   /* EDGE -8..+8 us */

static void mo_init(void)
{
    uint32_t i;
    uint8_t *p = (uint8_t *)&mo;
    for (i = 0; i < sizeof mo; i++)
        p[i] = 0;
    mo_level(100);
    /* a step from -n to the current crosses half the current past its middle: find how far, on the kernel */
    for (i = 0; i <= MO_NMAX; i++) {
        uint32_t n = i * MO_NSTEP, x = 0;
        int32_t want = (int32_t)(((uint32_t)(MO_ON / 2 + n) << 14) / (MO_ON + n));   /* fraction of the step, Q14 */
        x = TK_KL << 8;                             /* (from the middle: the kernel rings below zero early on) */
        while (x + 1u < TK_KN && TK_KERN[x] < want)
            x++;
        mo.tau[i] = (int32_t)x - (int32_t)(TK_KL << 8);
    }
    mo.phones = 1;
    mo.usb = 1;
}

static int mo_byte(uint32_t t_q8, uint8_t b)
{
    if (mo.w - mo.r >= MO_BQ) {
        mo.drops++;
        return 0;
    }
    mo.t[mo.w % MO_BQ] = t_q8;
    mo.b[mo.w % MO_BQ] = b;
    mo.w++;
    if (mo.w - mo.r > mo.peak_q)
        mo.peak_q = mo.w - mo.r;
    return 1;
}

/* a channel message due at t (drawn MO_LAT later): running status within a burst (receivers must accept it), the
 * status byte again after 1 s of quiet so a device plugged in mid-stream locks on */
static void mo_msg(uint32_t t_q8, uint32_t st, uint32_t d1, uint32_t d2, uint32_t nbytes)
{
    t_q8 += MO_LAT << 8;
    if (mo.phones) {
        if (st != mo.run || (int32_t)(t_q8 - mo.run_q8) > (int32_t)(MO_FS << 8))
            mo_byte(t_q8, (uint8_t)st);
        mo.run = (uint8_t)st;
        mo.run_q8 = t_q8;
        if (nbytes > 1u)
            mo_byte(t_q8, (uint8_t)(d1 & 127u));
        if (nbytes > 2u)
            mo_byte(t_q8, (uint8_t)(d2 & 127u));
    }
    if (mo.usb)
        MO_USB((st >> 4) | st << 8 | (d1 & 127u) << 16 | (d2 & 127u) << 24);
}

static void mo_realtime(uint32_t t_q8, uint32_t st)           /* F8 clock, FA start, FC stop: no running status */
{
    if (mo.phones) {
        mo_byte(t_q8 + (MO_LAT << 8), (uint8_t)st);
        mo.run = 0;                                 /* the next message sends its status again: MIDI keeps running
                                                     * status across real-time bytes, but not every receiver does */
    }
    if (mo.usb)
        MO_USB(0xFu | st << 8);
}

static void mo_edge(uint32_t t_q8, int32_t level)
{
    if (level == mo.cur)
        return;
    mo.et[mo.ew % MO_TQ] = t_q8;
    mo.ed[mo.ew % MO_TQ] = (int16_t)(level - mo.cur);
    mo.ew++;
    mo.cur = level;
}

/* the next queued byte onto the line as edges: start (current), 8 data bits LSB first (0 = current), stop.
 * BURST BALANCE: back-to-back bytes give the coupling capacitor no idle time to pay back, so within a burst the
 * no-current bits sit a little below zero (the receiver's LED sees nothing either way: its reverse diode takes it),
 * as low as the charge still owed asks, in MO_NSTEP steps, set before the byte's start bit. Each edge moves by the
 * level's tau so it still crosses half the current on time, as a step from zero would. */
static void mo_serialize(uint32_t start_q8, uint32_t b)
{
    uint32_t k, n = mo.charge > 0 ? (uint32_t)mo.charge / (8u * MO_NSTEP) : 0u;
    int32_t tau, off;
    if (n > MO_NMAX)
        n = MO_NMAX;
    off = -(int32_t)(n * MO_NSTEP);
    if (mo.cur != off)                              /* the level moves while the line still idles: half a bit ahead */
        mo_edge(start_q8 - (MO_BITQ16 >> 9), off);
    mo.neg = (uint8_t)n;
    tau = mo.tau[n];
    for (k = 0; k < 10u; k++) {
        uint32_t t = start_q8 + ((k * MO_BITQ16 + 128u) >> 8);
        int32_t lv = (k == 0u || (k < 9u && !((b >> (k - 1u)) & 1u))) ? MO_ON : off;
        if (lv != mo.cur)
            t += (uint32_t)(lv > mo.cur ? mo.trim - tau : tau - mo.trim);   /* EDGE: rises later, falls earlier
                                                                             * (+); tau: the level's own shift */
        mo_edge(t, lv);
    }
    mo.free_q8 = start_q8 + ((10u * MO_BITQ16 + 128u) >> 8);
    mo.sent++;
}

/* draw n stereo frames (24-bit in int32, L R) starting at absolute sample s0 */
static void mo_render(int32_t *out, uint32_t n, uint32_t s0)
{
    uint32_t i;
    /* Times wrap every 6 min and are compared by their difference, so none may grow old: after 3 min of silence "free
     * since" read as "busy until", and the first notes after a long stop waited up to 3 min in the queue. While the
     * line is idle its times follow the clock, a minute behind; a status byte is sent anew after a silence */
    if (mo.r == mo.w && (int32_t)((s0 << 8) - mo.free_q8) > (int32_t)(MO_FS * 60u * 256u)) {
        mo.free_q8 = (s0 << 8) - MO_FS * 60u * 256u;
        mo.run = 0;
    }
    for (i = 0; i < n; i++) {
        uint32_t s = (s0 + i) << 8, ahead = s + ((TK_KL + 1u) << 8);
        int32_t acc, v;
        uint32_t e;
        /* bytes whose first edge comes within the kernel's reach become edges (room for 10 more) */
        while (mo.r != mo.w && mo.ew - mo.er <= MO_TQ - 12u) {
            uint32_t st = mo.t[mo.r % MO_BQ];
            if ((int32_t)(mo.free_q8 - st) > 0) {
                st = mo.free_q8;
                /* a long burst at the lowest level and still owing: a breath (two bit times at that level) every
                 * byte, so the capacitor never drifts past what the receiver forgives. Only in bursts no real set
                 * makes (a few dozen bytes back to back); the bytes keep their order */
                if (mo.neg >= MO_NMAX && mo.charge > (int32_t)MO_BREATH)
                    st += (2u * MO_BITQ16) >> 8;
            }
            if ((int32_t)(st - s) > (int32_t)((TK_KL + 2u) << 8))
                break;
            if ((int32_t)(st - ahead) < 0)          /* late (queued for a time already drawn): as soon as its */
                st = ahead;                         /* first edge can be drawn whole */
            mo_serialize(st, mo.b[mo.r % MO_BQ]);
            mo.r++;
        }
        /* DC payback: idle after a burst (nothing queued within reach), hold the line at -BAL until the charge is
         * paid, then back to 0. A queued byte always starts MO_LAT after its time, past these edges */
        if (mo.ew - mo.er < MO_TQ - 2u && (int32_t)(mo.free_q8 - ahead) <= 0 &&
            (mo.r == mo.w || (int32_t)(mo.t[mo.r % MO_BQ] - ahead) > (int32_t)(4u << 8))) {
            if (mo.cur >= 0 && mo.charge > (MO_ON << 2))
                mo_edge(ahead, -MO_BAL);
            else if (mo.cur < 0 && mo.charge <= 0)
                mo_edge(ahead, 0);
        }
        /* edges fully behind this sample join the base */
        while (mo.er != mo.ew && (int32_t)(s - mo.et[mo.er % MO_TQ]) >= (int32_t)(TK_KL << 8)) {
            mo.base += mo.ed[mo.er % MO_TQ];
            mo.er++;
        }
        acc = mo.base * 64;                         /* Q8 level -> Q14 */
        for (e = mo.er; e != mo.ew; e++) {
            int32_t x = (int32_t)(s - mo.et[e % MO_TQ]) + (int32_t)(TK_KL << 8);
            if (x < 0)
                break;                              /* later edges are further away still */
            acc += (mo.ed[e % MO_TQ] * TK_KERN[x]) >> 8;
        }
        mo.charge += acc >> 6;                      /* the level drawn, Q8, integrated */
        v = mo.phones ? (acc * (mo.amp >> 8)) >> 6 : 0;            /* (|acc| <= 2^14.2, amp >> 8 <= 2^15) */
        out[2u * i] = mo.pol ? v : -v;              /* LEFT  = tip  = pin 5 (A) */
        out[2u * i + 1u] = mo.pol ? -v : v;         /* RIGHT = ring = pin 4 (A) */
    }
}

/* nothing queued or drawing, charge paid: the line rests at 0 */
static int mo_idle(void) { return mo.r == mo.w && mo.er == mo.ew && mo.cur == 0 && mo.base == 0; }
