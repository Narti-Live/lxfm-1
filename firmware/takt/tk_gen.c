/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: 2026 */
/* The generators. Every hit carries a priority (what drum ENERGY adds first) and a probability (what PROBABILITY
 * thins); the melody's notes likewise, plus the energy at which each gets an accent, a slide or an octave jump. So
 * the knobs reshape a pattern live without generating it again; a key generates it again.
 * Patterns are 32 steps (two bars): the second bar is the first with its turnaround, so GLO 16 plays bar one, 32 both,
 * 8 the first half bar. Percussion may loop on its own length (polymeter), as hypnotic techno does. */

static uint32_t tk_rs = 0x9E3779B9u;
static uint32_t tk_rand(void)
{
    uint32_t x = tk_rs;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return tk_rs = x ? x : 0x6D2B79F5u;
}
static uint32_t tk_rr(uint32_t n) { return n ? tk_rand() % n : 0u; }
static int tk_chance(uint32_t pct) { return tk_rr(100u) < pct; }
static void tk_seed(uint32_t s)
{
    uint32_t i;
    tk_rs = s * 2654435761u + 0x7F4A7C15u;
    for (i = 0; i < 4u; i++)
        tk_rand();
}
static uint32_t tk_pick(const uint8_t *a, uint32_t n) { return a[tk_rr(n)]; }

static void tk_hit(tk_dtrk_t *t, uint32_t s, uint32_t vel, uint32_t prio, uint32_t prob, uint32_t flag)
{
    if (s >= TK_DMAX)
        return;
    if (vel > 127u)
        vel = 127u;
    t->s[s].vel = (uint8_t)(vel ? vel : 1u);
    t->s[s].prio = (uint8_t)(prio > 255u ? 255u : prio);
    t->s[s].prob = (uint8_t)(prob > 255u ? 255u : prob);
    t->s[s].flag = (uint8_t)flag;
}
static void tk_clear(tk_dtrk_t *t)
{
    uint32_t s;
    for (s = 0; s < TK_DMAX; s++)
        t->s[s].vel = t->s[s].prio = t->s[s].prob = t->s[s].flag = 0;
    t->len = TK_DMAX;
}
/* the same figure in both bars */
static void tk_bars(tk_dtrk_t *t, const uint8_t *st, uint32_t n, uint32_t vel, uint32_t prio, uint32_t prob, uint32_t fl)
{
    uint32_t b, k;
    for (b = 0; b < 2u; b++)
        for (k = 0; k < n; k++)
            tk_hit(t, b * 16u + st[k], vel, prio, prob, fl);
}
/* Bjorklund-equivalent: k hits over n steps, rotated */
static void tk_euclid(tk_dtrk_t *t, uint32_t k, uint32_t n, uint32_t rot, uint32_t vel, uint32_t prio)
{
    uint32_t i;
    t->len = (uint8_t)n;
    for (i = 0; i < n; i++)
        if ((((i + rot) * k) % n) < k)
            tk_hit(t, i, vel - (i ? tk_rr(20u) : 0u), i ? prio + tk_rr(60u) : prio, 255u - tk_rr(40u), 0);
}

#include "tk_gen_taste.inc"
#include "tk_gen_drums.inc"
#include "tk_gen_mel.inc"

/* ------------------------------------------------------------------ vary (EDIT, black key 11, EVOLVE) */
/* small changes that keep the groove: a ghost added or removed on a percussion voice, a hat opened or closed, a
 * melody note a scale step up or down, an accent moved. Kick's core and the first melody note never change */
static void tk_vary(tk_pat_t *p, uint32_t seed, uint32_t n)
{
    uint32_t i;
    tk_seed(seed ^ 0x51u);
    for (i = 0; i < n; i++) {
        uint32_t r = tk_rr(6u);
        if (r < 3u) {
            uint32_t v = 1u + tk_rr(TK_NV - 1u), s = tk_rr(TK_DMAX);
            tk_dtrk_t *t = &p->d[v];
            if (v == V_HH1 || v == V_HH2)
                t->s[s].flag ^= DF_OPEN & (t->s[s].vel ? DF_OPEN : 0u);
            else if (t->s[s].vel && t->s[s].prio > 40u)
                t->s[s].vel = 0;
            else if (!t->s[s].vel)
                tk_hit(t, s, 50u + tk_rr(40u), 150u + tk_rr(100u), 180u, 0);
        } else if (r < 5u && p->style != ST_TRIP && p->style != ST_HOUSE && !tk_hypnotic_style(p->style)) {
            /* (TRIP's lines stay on their chords; techno automates timbre, never notes: its loop keeps its notes for
             * minutes, only accents and slides move, below) */
            uint32_t s = 1u + tk_rr(TK_MMAX - 1u);
            tk_mstep_t *m = &p->m[tk_rr(TK_NL)][s];
            if (m->on && m->deg > 0u && tk_chance(50))
                m->deg--;
            else if (m->on && m->deg < 7u)
                m->deg++;
            else if (!m->on && tk_chance(30))
                tk_note(m, tk_deg(), 0, 2u, 160u, 200u);
        } else {
            uint32_t s = tk_rr(TK_MMAX), l = tk_rr(TK_NL);
            p->m[l][s].acc = (uint8_t)(55u + tk_rr(200u));
            if (p->m[l][s].sld != 255u)             /* (chord stabs never slide) */
                p->m[l][s].sld = (uint8_t)(70u + tk_rr(185u));
        }
    }
}

/* ------------------------------------------------------------------ SLOW EVOLVE: one small detail
 * What keeps a loop alive for ten minutes in a club is not a new pattern but one thing, barely noticed: a percussion
 * hit a 16th later, a ghost that was not there, a hat that opens, a note held longer. The same change in every turn of
 * that part's own loop, so it stays a loop. Never the kick, the clap or the snare; never a pitch. thr: only what
 * plays at the energy now, so the change is heard. 1 when something changed */
static uint32_t ev_period(const tk_dtrk_t *t)      /* how soon the track repeats itself: its own length, a bar or two */
{
    uint32_t len = t->len ? t->len : TK_DMAX, p, s;
    for (p = 16u; p < len; p *= 2u) {
        for (s = 0; s + p < len && (t->s[s].vel != 0u) == (t->s[s + p].vel != 0u); s++)
            ;
        if (s + p >= len)
            return p;
    }
    return len;
}
static int tk_evolve_drum(tk_pat_t *p, uint32_t thr)
{
    static const uint8_t PV[4] = {V_DRUM1, V_DRUM2, V_MULTI, V_HH2};
    tk_dtrk_t *t = &p->d[PV[tk_rr(4u)]];
    uint32_t len = t->len ? t->len : TK_DMAX, per = ev_period(t), s, k, n = 0, at = 0, to, op = tk_rr(3u);
    for (s = 0; s < per; s++)
        if (t->s[s].vel && t->s[s].prio <= thr && !tk_rr(++n))
            at = s;                                 /* one of the hits that play, each as likely */
    if (!n)
        return 0;
    if (op == 0u) {                                 /* the hit a 16th early or late */
        to = (at + (tk_chance(60) ? 1u : per - 1u)) % per;
        if (t->s[to].vel || (len % 4u == 0u && to % 4u == 0u))
            return 0;                               /* (taken, or on the kick) */
        for (k = 0; k + per <= len; k += per)
            t->s[k + to] = t->s[k + at], t->s[k + at].vel = 0;
    } else if (op == 1u) {                          /* a ghost of it two or three 16ths after */
        to = (at + 2u + tk_rr(2u)) % per;
        if (n >= 4u || t->s[to].vel || (len % 4u == 0u && to % 4u == 0u))
            return 0;
        for (k = 0; k + per <= len; k += per)
            t->s[k + to] = t->s[k + at], t->s[k + to].vel = (uint8_t)(t->s[k + at].vel * 6u / 10u + 1u);
    } else {                                        /* one hit gone, if it leaves something */
        if (n < 2u)
            return 0;
        for (k = 0; k + per <= len; k += per)
            t->s[k + at].vel = 0;
    }
    return 1;
}
static int tk_evolve_hat(tk_pat_t *p, uint32_t thr)
{
    tk_dtrk_t *t = &p->d[V_HH1];
    uint32_t q = tk_rr(16u), b, n = 0, open = tk_chance(50) && (q & 3u) == 2u;
    if (t->len && t->len < TK_DMAX)
        return 0;
    for (b = 0; b < 4u; b++) {
        tk_dstep_t *h = &t->s[b * 16u + q];
        if (!h->vel || h->prio > thr)
            continue;
        n++;
        if (open)
            h->flag ^= DF_OPEN;                     /* that off-beat opens, or closes */
        else
            h->vel = (uint8_t)(h->vel > 80u ? h->vel - 24u : h->vel + 24u);   /* the accent moves */
    }
    return n != 0u;
}
static int tk_evolve_line(tk_pat_t *p, uint32_t thr)
{
    uint32_t l = tk_rr(TK_NL), s, per, n = 0, at = 0, k, op = tk_rr(3u);
    tk_mstep_t *M = p->m[l];
    for (per = 2; per < TK_MMAX; per = per < 16u ? per + 1u : per * 2u) {   /* the line's own loop, exact */
        for (s = 0; s + per < TK_MMAX && M[s].on == M[s + per].on && (!M[s].on || M[s].deg == M[s + per].deg); s++)
            ;
        if (s + per >= TK_MMAX)
            break;
    }
    for (s = 0; s < per; s++)
        if (M[s].on && M[s].prio && M[s].prio <= thr && !tk_rr(++n))
            at = s;                                 /* (never its first, core note) */
    if (!n)
        return 0;
    for (k = 0; k * per + at < TK_MMAX; k++) {
        tk_mstep_t *m = &M[k * per + at];
        if (!m->on)
            continue;
        if (op == 0u)
            m->gate = (uint8_t)(m->gate >= 4u ? 1u : m->gate * 2u + 1u);   /* longer, or cut short */
        else if (op == 1u)
            m->acc = (uint8_t)(m->acc > 60u ? 30u : 255u);   /* the accent comes, or goes */
        else
            m->on = 0;                              /* that note rests */
    }
    return 1;
}
static int tk_evolve_one(tk_pat_t *p, uint32_t seed, uint32_t thr)
{
    uint32_t c;
    tk_seed(seed ^ 0x45564Fu);
    for (c = 0; c < 24u; c++) {
        uint32_t r = tk_rr(100u);
        if (r < 50u ? tk_evolve_drum(p, thr) : r < 70u ? tk_evolve_hat(p, thr) : tk_evolve_line(p, thr))
            return 1;
    }
    return 0;
}
