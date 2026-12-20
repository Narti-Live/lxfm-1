/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: 2026 */
/* The tuner (REC). The synth's audio output goes into the FM-1's MIDI IN jack (3.5 mm, a MONO cable): the jack's
 * optocoupler lights on the signal's negative swings, so its pin (PH8) falls once a cycle. TIMER5 looks at the pin
 * 10 000 times a second and keeps the falling edges' times (tt_edge). Here, a note at a time:
 *   - which note was sent is known (the lane in focus: its note-on and when it reached the jack), so the measure
 *     knows what period to expect;
 *   - the edges while it sounded (its first 30 ms left out: attack, glide) give the period: the shortest period
 *     the edges repeat at (an octave up or down shows as such, a double crossing per cycle does not fool it),
 *     then a least-squares line through them (the 100 us steps average out over many cycles);
 *   - cents from the sent note, the semitone it really is, a smoothed deviation, how it drifted over time and how
 *     it tracks across octaves.
 * Plain C, integers only: the firmware, the web page (WebAssembly) and a host test share it. Time is "ticks",
 * 24 MHz (the FM-1's TIMER4); the platform gives tt_plat_now() and tt_plat_ticks_of_sample(). */

#ifndef TK_BIG
#define TK_BIG
#endif
#define TT_RING 4096u                               /* edges kept: 2 s of a 2 kHz note */
#define TT_MS 24000u                                /* ticks a millisecond */
#define TT_SKIP (30u * TT_MS)                       /* the note's start left out */
#define TT_HIST 96u

static uint32_t tt_plat_now(void);
static uint32_t tt_plat_ticks_of_sample(uint32_t s);
static uint32_t plat_ms(void);

static struct {
    uint32_t e[TT_RING];
    volatile uint32_t w;
} tt_in TK_BIG;
static uint32_t tt_a4 = 440;                        /* the reference: A4 in Hz (GLO TUNER A4) */
/* the period of MIDI note n at the reference pitch, ticks Q8 */
static uint32_t tt_ref_q8(uint32_t n);

/* TIMER5 (10 kHz): the pin's level and the time it was read. 0 = the opto lit (the signal's negative swing) */
static void tt_sample(uint32_t level, uint32_t now)
{
    static uint32_t last_l = 1, last_t;
    if (!level && last_l) {
        tt_in.e[tt_in.w % TT_RING] = last_t + ((now - last_t) >> 1);   /* somewhere since the last look */
        tt_in.w++;
    }
    last_l = level;
    last_t = now;
}
static void tt_edge(uint32_t t)                     /* (the web page hands its edges in here) */
{
    tt_in.e[tt_in.w % TT_RING] = t;
    tt_in.w++;
}

static int64_t llabs_(int64_t v) { return v < 0 ? -v : v; }

/* the period of MIDI note n in ticks, Q8 */
static uint32_t tt_period_q8(uint32_t n)
{
    static const uint32_t P0[12] = {751486193u, 709308514u, 669498086u, 631922046u, 596454986u, 562978540u,
                                    531380983u, 501556860u, 473406636u, 446836364u, 421757366u, 398085944u};
    return P0[n % 12u] >> (n / 12u);
}

static uint32_t tt_ref_q8(uint32_t n) { return (uint32_t)((uint64_t)tt_period_q8(n) * 440u / tt_a4); }

/* 12000 * log2(a / b): tenths of a cent */
static int32_t tt_cents10(uint32_t a, uint32_t b)
{
    uint64_t x;
    int32_t ip = 0, fr = 0, i;
    int64_t l;
    if (!a || !b)
        return 0;
    x = ((uint64_t)a << 28) / b;
    while (x >= (2ull << 28))
        x >>= 1, ip++;
    while (x < (1ull << 28))
        x <<= 1, ip--;
    for (i = 15; i >= 0; i--) {
        x = (x * x) >> 28;
        if (x >= (2ull << 28)) {
            x >>= 1;
            fr |= 1 << i;
        }
    }
    l = (int64_t)ip * 65536 + fr;
    return (int32_t)((l * 12000 + (l >= 0 ? 32768 : -32768)) / 65536);
}

/* how often the edges repeat after P (ticks): 0..256 */
static uint32_t tt_score(const uint32_t *e, uint32_t n, uint32_t P, uint32_t tol, uint32_t *cnt)
{
    uint32_t i, j = 0, hits = 0, c = 0, last = e[n - 1u];
    for (i = 0; i < n; i++) {
        uint32_t want = e[i] - e[0] + P;
        if (want + tol > last - e[0])
            break;
        if (j <= i)
            j = i + 1u;
        while (j < n && e[j] - e[0] + tol < want)
            j++;
        c++;
        if (j < n && e[j] - e[0] <= want + tol)
            hits++;
    }
    *cnt = c;
    return c ? hits * 256u / c : 0u;
}

/* least squares: e_i = a + P m_i over the edges that fall on the grid of P (Q8 ticks), m counted from the anchor
 * edge. The span grows from a few cycles around the anchor, the period refined each time, so a first guess a
 * semitone off never lands an edge on the wrong cycle. Returns the Q8 period, 0 if too few edges fit */
static uint32_t tt_fit(const uint32_t *e, uint32_t n, uint32_t P_q8, uint32_t tol, uint32_t anchor, uint32_t *used)
{
    int64_t a_q8 = 0;                               /* the line's offset from e[anchor], Q8 */
    int32_t span = 6, mlo = 0, mhi = 0;
    uint32_t i, k = 0;
    for (;;) {
        int64_t sx = 0, sy = 0, sxy = 0, sxx = 0;
        int32_t m, nlo = 0, nhi = 0;
        sx = sy = 0;
        k = 0;
        for (i = 0; i < n; i++) {
            int64_t d = ((int64_t)(int32_t)(e[i] - e[anchor]) << 8) - a_q8;
            m = (int32_t)((d + (d >= 0 ? (int64_t)P_q8 / 2 : -(int64_t)P_q8 / 2)) / (int64_t)P_q8);
            if (m > span || m < -span || llabs_(d - (int64_t)m * P_q8) > ((int64_t)tol << 8))
                continue;
            sx += m;
            sy += (int32_t)(e[i] - e[anchor]);
            k++;
        }
        if (k < 4u)
            return 0;
        for (i = 0; i < n; i++) {                   /* exact sums: n Sxy - Sx Sy over n Sxx - Sx^2 */
            int64_t d = ((int64_t)(int32_t)(e[i] - e[anchor]) << 8) - a_q8;
            m = (int32_t)((d + (d >= 0 ? (int64_t)P_q8 / 2 : -(int64_t)P_q8 / 2)) / (int64_t)P_q8);
            if (m > span || m < -span || llabs_(d - (int64_t)m * P_q8) > ((int64_t)tol << 8))
                continue;
            if (m < nlo) nlo = m;
            if (m > nhi) nhi = m;
            sxy += (int64_t)m * (int32_t)(e[i] - e[anchor]);
            sxx += (int64_t)m * m;
        }
        {
            int64_t num = (int64_t)k * sxy - sx * sy, den = (int64_t)k * sxx - sx * sx, q, r;
            if (den <= 0 || num <= 0)
                return 0;
            q = num / den;
            r = num - q * den;
            P_q8 = (uint32_t)(q * 256 + (r * 256 + den / 2) / den);
        }
        a_q8 = (sy * 256 - sx * (int64_t)P_q8) / (int64_t)k;   /* the line through the centre (exact mean) */
        if (nlo == mlo && nhi == mhi && span > 6)   /* it reached no further: done */
            break;
        mlo = nlo;
        mhi = nhi;
        span *= 2;
        if (span > 1 << 16)
            break;
    }
    *used = k;
    return P_q8;
}

/* the period of the edges e[0..n), near the expected one (Q8 ticks); 0: none found */
static uint32_t tt_measure(const uint32_t *e, uint32_t n, uint32_t exp_q8, uint32_t *quality)
{
    uint32_t P = (exp_q8 >> 8) * 10u / 43u, best = 0, bestP = 0, i, cnt;
    uint32_t sc[160], pp[160], np = 0, pick = 0, tol, anchor = 0, used = 0, r;
    *quality = 0;
    if (n < 6u)
        return 0;
    for (i = 0; i < 160u && P < (exp_q8 >> 8) * 22u / 10u; i++) {   /* -1 .. +2 octaves, 25 cent steps */
        tol = P / 25u > 2700u ? P / 25u : 2700u;
        sc[np] = tt_score(e, n, P, tol, &cnt);
        if (cnt < 4u)
            sc[np] = 0;
        pp[np++] = P;
        if (sc[np - 1u] > best)
            best = sc[np - 1u], bestP = P;
        P = (uint32_t)(((uint64_t)P * 66489u) >> 16);   /* x 2^(1/48) */
    }
    if (best < 150u)
        return 0;
    for (i = 0; i < np; i++)                        /* the shortest period that repeats nearly as well */
        if (sc[i] * 10u >= best * 9u) {
            pick = i;
            break;
        }
    for (i = pick; i + 1u < np && sc[i + 1u] * 10u >= best * 9u; i++)
        ;                                           /* its run of near-best candidates: the middle of it */
    P = pp[(pick + i) / 2u];
    (void)bestP;
    tol = P / 6u > 2700u ? P / 6u : 2700u;
    for (i = n / 2u; i + 1u < n; i++) {             /* an anchor in the middle that has its next cycle */
        uint32_t j;
        for (j = i + 1u; j < n && e[j] - e[i] < P + tol; j++)
            if (e[j] - e[i] + tol >= P) {
                anchor = i;
                goto found;
            }
    }
    return 0;
found:
    r = tt_fit(e, n, P << 8, tol, anchor, &used);
    *quality = r ? used * best / n : 0u;
    return r;
}

/* ------------------------------------------------------------------ the tuner's state, a note at a time */
typedef struct {
    uint8_t note;                                   /* the note being measured (sent), 0 none */
    uint32_t seq, t_on, t_last_meas;
    uint32_t meas_n;                                /* measurements so far */
    /* the last measurement */
    uint8_t valid, sent;                            /* sent: the note it was measured against */
    int32_t cents10;                                /* from the nearest semitone */
    int32_t semi;                                   /* semitones off the sent note (0: the same note) */
    uint32_t hz10;
    uint32_t at_ms;
    int32_t ema10;
    uint8_t ema_ok;
    int8_t last_step;                               /* the last reading's move against the smoothed one: -1 0 +1 */
    int8_t pull;                                    /* the last 0.3 s against the long window: -1 0 +1 */
    /* history (drift, tracking) */
    int16_t h_c[TT_HIST];
    int8_t h_s[TT_HIST];                            /* its semitones off the sent note */
    uint8_t h_n[TT_HIST];
    uint32_t h_t[TT_HIST];
    uint32_t hw;
    uint32_t last_edges, sig_ms;
    uint32_t stable_t;                              /* since when the readings agree (the window grows from here) */
    uint32_t win_ms;                                /* the window of the last measurement */
} tt_t;
static tt_t tt;

static void tt_reset(void)
{
    uint32_t w = tt_in.w;
    tt_t z = {0};
    tt = z;
    tt.last_edges = w;
}

/* one measurement over [t0, t1) for note n */
/* the edges of [t0, t1) measured against note n: cents from it (tenths, + sharp) and the period; 0: none */
static int tt_win(uint32_t n, uint32_t t0, uint32_t t1, int32_t *c, uint32_t *P)
{
    static uint32_t buf[TT_RING] TK_BIG;
    uint32_t w = tt_in.w, k, cnt = 0, start, q, P_q8, exp_q8;
    if ((int32_t)(t1 - t0) < (int32_t)(40u * TT_MS))
        return 0;
    k = w > TT_RING - 8u ? TT_RING - 8u : w;       /* (the newest edges are at w - 1) */
    for (start = w - k; start != w; start++)       /* the oldest edge in the window */
        if ((int32_t)(tt_in.e[start % TT_RING] - t0) >= 0)
            break;
    for (; start != w && cnt < TT_RING; start++) {
        uint32_t t = tt_in.e[start % TT_RING];
        if ((int32_t)(t - t1) >= 0)
            break;
        buf[cnt++] = t;
    }
    exp_q8 = tt_ref_q8(n);
    if (cnt < 6u || (uint64_t)(t1 - t0) << 8 < (uint64_t)exp_q8 * 4u)
        return 0;
    for (k = cnt; k-- > 0;)                         /* relative to the first: the math stays in 32 bits */
        buf[k] -= buf[0];
    P_q8 = tt_measure(buf, cnt, exp_q8, &q);
    if (!P_q8)
        return 0;
    *c = tt_cents10(exp_q8, P_q8);
    *P = P_q8;
    return 1;
}

/* one measurement over [t0, t1) for note n */
static void tt_take(uint32_t n, uint32_t t0, uint32_t t1)
{
    uint32_t P_q8, Ps;
    int32_t c, cs;
    if (!tt_win(n, t0, t1, &c, &P_q8))
        return;
    /* a long window lags a knob turned slowly: the last 0.3 s against it; pulled away more than 3 cents the same
     * way twice running, the hand is moving: the short reading is taken and the window starts again from it */
    if ((int32_t)(t1 - t0) > (int32_t)(600u * TT_MS) && tt_win(n, t1 - 300u * TT_MS, t1, &cs, &Ps)) {
        int32_t d = cs - c, sg = d > 30 ? 1 : d < -30 ? -1 : 0;
        if (d < 400 && d > -400 && sg && sg == tt.pull) {
            c = cs, P_q8 = Ps;
            t0 = t1 - 300u * TT_MS;
            tt.stable_t = t0;
            tt.ema_ok = 0;
            sg = 0;
        }
        tt.pull = (int8_t)sg;
    } else
        tt.pull = 0;
    tt.semi = (c >= 0 ? c + 500 : c - 500) / 1000;
    tt.cents10 = c - tt.semi * 1000;
    tt.hz10 = (uint32_t)(61440000000ull / P_q8);
    tt.sent = (uint8_t)n;
    tt.valid = 1;
    tt.at_ms = plat_ms();
    tt.meas_n++;
    tt.win_ms = (t1 - t0) / TT_MS;
    /* the reading: a long window is already precise (it is shown as it is); a short one is smoothed; a reading
     * that jumps from the last (someone turning the tuning knob) restarts the window short, so the needle follows
     * the hand at once and then settles to a long, precise window again */
    {   /* a knob turning moves the readings one way, again and again; noise (a reverb tail, a low note) moves them
         * either way: a jump over 6 cents, or a second one over 1.5 the same way, restarts the window */
        int32_t d = tt.cents10 - tt.ema10, big = d > 60 || d < -60, step = d > 15 ? 1 : d < -15 ? -1 : 0;
        int moved = big || (step && step == tt.last_step);
        tt.last_step = (int8_t)step;
        if (!tt.ema_ok || moved) {
            tt.ema10 = tt.cents10, tt.ema_ok = 1;
            if (tt.meas_n > 1u)
                tt.stable_t = t1;
            tt.last_step = 0;
            goto kept;
        }
    }
    if (tt.win_ms >= 1000u)
        tt.ema10 = tt.cents10;
    else
        tt.ema10 += (tt.cents10 - tt.ema10) / 2;
kept:
    tt.h_c[tt.hw % TT_HIST] = (int16_t)tt.cents10;
    tt.h_s[tt.hw % TT_HIST] = (int8_t)(tt.semi < -127 ? -127 : tt.semi > 127 ? 127 : tt.semi);
    tt.h_n[tt.hw % TT_HIST] = (uint8_t)n;
    tt.h_t[tt.hw % TT_HIST] = plat_ms();
    tt.hw++;
}

/* the main loop, often: lane = the lane in focus, its note now (0 none), its note-on count and time (samples) */
static void tt_poll(uint32_t note, uint32_t seq, uint32_t t_on_sample)
{
    uint32_t now = tt_plat_now(), w = tt_in.w;
    if (w != tt.last_edges) {
        uint32_t t = tt_in.e[(w - 1u) % TT_RING];
        if ((int32_t)(now - t) < (int32_t)(300u * TT_MS))
            tt.sig_ms = plat_ms();
        tt.last_edges = w;
    }
    if (seq != tt.seq || note != tt.note) {         /* the note changed: measure the one that ended */
        if (tt.note && (int32_t)(tt.t_last_meas - tt.t_on) < (int32_t)(TT_SKIP + 40u * TT_MS))
            tt_take(tt.note, tt.t_on + TT_SKIP, now - 2u * TT_MS);
        tt.note = (uint8_t)note;
        tt.seq = seq;
        tt.t_on = note ? tt_plat_ticks_of_sample(t_on_sample) : now;
        tt.t_last_meas = tt.t_on;
        tt.stable_t = tt.t_on;
        return;
    }
    if (note && (int32_t)(now - tt.t_on) > (int32_t)(TT_SKIP + 300u * TT_MS) &&
        (int32_t)(now - tt.t_last_meas) > (int32_t)(120u * TT_MS)) {
        /* a held note (REC while stopped, or a long note): every 120 ms, over the time the readings have agreed,
         * 0.3 s to 2 s. Over 2 s the 100 us looks average out to about a tenth of a cent (tests/takt/tune_test.c) */
        uint32_t w = now - tt.stable_t, t0;
        if ((int32_t)(tt.stable_t - tt.t_on) < 0)
            w = now - tt.t_on;
        if (w < 300u * TT_MS)
            w = 300u * TT_MS;
        if (w > 2000u * TT_MS)
            w = 2000u * TT_MS;
        t0 = now - w;
        if ((int32_t)(t0 - (tt.t_on + TT_SKIP)) < 0)
            t0 = tt.t_on + TT_SKIP;
        tt_take(note, t0, now);
        tt.t_last_meas = now;
    }
}
static int tt_signal(void) { return tt.sig_ms && plat_ms() - tt.sig_ms < 400u; }

/* drift: tenths of a cent per minute over the last 90 s (0 = not enough yet) */
static int tt_drift(int32_t *per_min10)
{
    int64_t sx = 0, sy = 0, sxy = 0, sxx = 0;
    uint32_t i, k = 0, now = plat_ms(), tmin = 0xFFFFFFFFu, tmax = 0;
    for (i = 0; i < TT_HIST && i < tt.hw; i++) {
        uint32_t t = tt.h_t[i];
        if (now - t > 90000u)
            continue;
        sx += (int32_t)(now - t);
        sy += tt.h_c[i];
        k++;
        if (now - t < tmin) tmin = now - t;
        if (now - t > tmax) tmax = now - t;
    }
    if (k < 6u || tmax - tmin < 15000u)
        return 0;
    {
        int64_t cx = sx / (int64_t)k, cy = sy / (int64_t)k;
        for (i = 0; i < TT_HIST && i < tt.hw; i++) {
            int64_t x, y;
            if (now - tt.h_t[i] > 90000u)
                continue;
            x = (int64_t)(int32_t)(now - tt.h_t[i]) - cx;
            y = tt.h_c[i] - cy;
            sxy += x * y;
            sxx += x * x;
        }
        if (sxx <= 0)
            return 0;
        *per_min10 = (int32_t)(-(sxy * 60000) / sxx);   /* (x is "ms ago": the slope's sign turns) */
    }
    return 1;
}
/* tracking: tenths of a cent per octave (how the pitch drifts going up the keyboard); 0 = not enough spread */
static int tt_tracking(int32_t *per_oct10)
{
    int64_t sx = 0, sy = 0, sxy = 0, sxx = 0;
    uint32_t i, k = 0, now = plat_ms(), lo = 127, hi = 0;
    for (i = 0; i < TT_HIST && i < tt.hw; i++) {
        if (now - tt.h_t[i] > 90000u)
            continue;
        sx += tt.h_n[i];
        sy += tt.h_c[i];
        k++;
        if (tt.h_n[i] < lo) lo = tt.h_n[i];
        if (tt.h_n[i] > hi) hi = tt.h_n[i];
    }
    if (k < 6u || hi - lo < 7u)
        return 0;
    {
        int64_t cx = sx / (int64_t)k, cy = sy / (int64_t)k;
        for (i = 0; i < TT_HIST && i < tt.hw; i++) {
            int64_t x, y;
            if (now - tt.h_t[i] > 90000u)
                continue;
            x = (int64_t)tt.h_n[i] - cx;
            y = tt.h_c[i] - cy;
            sxy += x * y;
            sxx += x * x;
        }
        if (sxx <= 0)
            return 0;
        *per_oct10 = (int32_t)(sxy * 12 / sxx);
    }
    return 1;
}

/* ------------------------------------------------------------------ the verdict the screen shows
 * The octave a synth plays in is the patch's choice (the Nyx's 32 / 16 / 8 switches, the second oscillator an
 * octave up), so a reading an octave or two off the sent note is the right note: it is tuned by its cents, and the
 * octave is only mentioned. A note in another pitch class is a wrong note: how far, folded to -6 .. +5 semitones,
 * so the needle moves steadily while the tuning knob turns. Readings of the last 1.5 s that disagree by more than
 * 10 cents (or name two notes, or the same note in two octaves 3 cents apart) are unsteady: two oscillators against each other (the Nyx's DTN off its octave),
 * vibrato, a reverb tail; the screen says what to turn down. */
enum { TT_NONE, TT_OK, TT_WRONG, TT_UNSTEADY };
typedef struct {
    uint8_t state;
    int8_t oct;                                     /* octaves the heard note is off (TT_OK) */
    int8_t semi;                                    /* folded semitones off, -6 .. +5 (TT_WRONG) */
    int32_t total10;                                /* semi * 1000 + cents, tenths of a cent */
    int32_t spread10;                               /* how far the last readings disagree */
} tt_verdict_t;
static int32_t tt_fold(int32_t semi) { int32_t f = ((semi % 12) + 12) % 12; return f >= 6 ? f - 12 : f; }
static int32_t tt_oct_of(int32_t semi) { int32_t f = tt_fold(semi); return (semi - f) / 12; }
static void tt_verdict(tt_verdict_t *v)
{
    uint32_t i, k = 0, now = plat_ms();
    int32_t xs[8], ys[8], last_f = 0, last_s = 0, f, g0 = 0, g1 = 0, n0 = 0, n1 = 0, s0 = 0;
    int flip = 0, oflip = 0;
    v->state = TT_NONE, v->oct = 0, v->semi = 0, v->total10 = 0, v->spread10 = 0;
    if (!tt.valid)
        return;
    for (i = 0; i < TT_HIST && i < tt.hw; i++) {    /* the last 1.5 s, the newest 8 */
        uint32_t j = (tt.hw - 1u - i) % TT_HIST;
        if (now - tt.h_t[j] > 1500u || k >= 8u)
            break;
        f = tt_fold(tt.h_s[j]);
        if (k && f != last_f)
            flip = 1;
        else if (k && tt.h_s[j] != last_s)
            oflip = 1;                              /* the same note, octaves apart: two oscillators */
        last_f = f;
        last_s = tt.h_s[j];
        if (!k)
            s0 = tt.h_s[j];
        if (tt.h_s[j] == s0)                        /* the newest reading's octave against the others' */
            g0 += tt.h_c[j], n0++;
        else
            g1 += tt.h_c[j], n1++;
        xs[k] = -(int32_t)(now - tt.h_t[j]);
        ys[k] = f * 1000 + tt.h_c[j];
        k++;
    }
    if (k >= 3u) {                                  /* how far the readings stray from a line through them: a knob */
        int64_t sx = 0, sy = 0, sxx = 0, sxy = 0, den;   /* turned steadily is a line, two oscillators are not */
        int32_t lo = 0x7FFFFFFF, hi = -0x7FFFFFFF;
        for (i = 0; i < k; i++)
            sx += xs[i], sy += ys[i];
        for (i = 0; i < k; i++) {
            int64_t dx = (int64_t)xs[i] * k - sx;
            sxx += dx * dx;
            sxy += dx * ((int64_t)ys[i] * k - sy);
        }
        den = sxx ? sxx : 1;
        for (i = 0; i < k; i++) {
            int64_t fit = sy * den + sxy * ((int64_t)xs[i] * k - sx);   /* (k * k * den) times the line's value */
            int32_t r = (int32_t)(((int64_t)ys[i] * k * den - fit) / ((int64_t)k * den));
            if (r < lo) lo = r;
            if (r > hi) hi = r;
        }
        v->spread10 = hi - lo;
    }
    f = tt_fold(tt.semi);
    v->semi = (int8_t)f;
    v->oct = (int8_t)tt_oct_of(tt.semi);
    v->total10 = f * 1000 + (tt.ema_ok ? tt.ema10 : tt.cents10);
    if (oflip && n0 && n1) {                        /* two oscillators an octave apart, tuned differently */
        int32_t d = g0 / n0 - g1 / n1;
        oflip = d > 30 || d < -30;
    } else
        oflip = 0;
    if (!tt.note || (int32_t)(tt_plat_now() - tt.t_on) < (int32_t)(1500u * TT_MS))
        k = 0;                                      /* a note's first 1.5 s (its attack, the reverb filling) never */
    if (k >= 3u && (flip || v->spread10 > 100 || oflip))
        v->state = TT_UNSTEADY;
    else
        v->state = f ? TT_WRONG : TT_OK;
}
