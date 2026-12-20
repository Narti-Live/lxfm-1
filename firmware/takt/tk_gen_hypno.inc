/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: 2026 */
/* ------------------------------------------------------------------ HYPNO: hypnotic, deep, psychedelic techno
 * Taken from how the scene's artists describe and build it (Hypnus, Semantica, Prologue; Donato Dozzy, Voices From
 * The Lake, Luigi Tozzi, Claudio PRC, Rrose, Wata Igarashi, DJ Nobu, Abdulla Rashim / Anthony Linell, Evigt Mörker,
 * Polygonia, Peter Van Hoesen, Planetary Assault Systems), not from any one record:
 *   - the pulse is the anchor, everything else is fluid (Rrose): the kick is a steady four to the floor, always;
 *   - few elements, each one a loop of its own length (3, 5, 6, 7 ... 16ths) against the four: they drift apart and
 *     meet again every few bars, so it is hard to tell where the bar starts (Dozzy's "syncopation and polyrhythm",
 *     the odd-length percussion loops of minimal techno, polyrhythms kept to the secondary percussion);
 *   - tribal low drums and a rumble after the kick, a shaker or ride on its own cycle, a metallic ping;
 *   - hats in 16ths accented in groups of 3 or 5 (the accent turns against the beat), the off-beat hat as the spine;
 *   - the clap rare: none, a soft 2 and 4, or one clap on a long odd cycle;
 *   - energy builds by adding layers, not by changing the loop (Planetary Assault Systems: a hat or a pulse is
 *     enough to lift it).
 * K1 (drum energy) walks through a club night:
 *   0-10 %   breakdown: no kick, only the slow percussion loops and washes;
 *   10-20 %  ambient beat: a soft kick, the loops, a ride wash;
 *   20-40 %  opening, experimental: the full kick, more loops, a ticking off-beat, odd claps;
 *   40-70 %  building: the off-beat open hat, the rumble, the backbeat if there is one;
 *   70-100 % peak: 16th hats with their turning accents, ghost snare rolls, everything together.
 * (energy E plays a hit whose priority is at most 25 + 2.3 E: the layers are priority bands.) */

#define HY_AMB(r) (5u + tk_rr(r))                   /* 0-20 %:   priority <= 71 */
#define HY_EXP(r) (75u + tk_rr(r))                  /* 20-40 %:  <= 117 */
#define HY_BLD(r) (122u + tk_rr(r))                 /* 40-70 %:  <= 186 */
#define HY_PEAK(r) (190u + tk_rr(r))                /* 70-100 % */

static const uint8_t HY_LENS[12] = {3, 5, 6, 7, 9, 10, 11, 12, 13, 14, 15, 16};

/* n places of 0..len-1, no repeats, in the order drawn */
static uint32_t hy_urn(uint8_t *out, uint32_t len, uint32_t n)
{
    uint8_t u[16];
    uint32_t i;
    for (i = 0; i < len; i++)
        u[i] = (uint8_t)i;
    for (i = len; i > 1u; i--) {
        uint32_t j = tk_rr(i);
        uint8_t x = u[i - 1u];
        u[i - 1u] = u[j], u[j] = x;
    }
    if (n > len)
        n = len;
    for (i = 0; i < n; i++)
        out[i] = u[i];
    return n;
}
/* a loop of `len` 16ths with `n` hits, written over all 64 steps (the track plays it with its own length) */
static void hy_loop(tk_dtrk_t *t, uint32_t len, uint32_t n, uint32_t vel_lo, uint32_t vel_r, uint32_t first_prio,
                    uint32_t prio_lo, uint32_t prio_r, uint32_t flag)
{
    uint8_t at[16];
    uint32_t i, s, k = hy_urn(at, len, n);
    tk_dtrk_t c;
    tk_clear(&c);
    for (i = 0; i < k; i++)
        tk_hit(&c, at[i], HV(vel_lo, vel_r), i ? prio_lo + tk_rr(prio_r) : first_prio, 240u - tk_rr(30u), flag);
    tk_clear(t);
    for (s = 0; s < TK_DMAX; s++)
        t->s[s] = c.s[s % len];
    t->len = (uint8_t)(len < TK_DMAX ? len : 0u);
}
static uint32_t hy_len(uint32_t not1, uint32_t not2)
{
    uint32_t l, tries = 0;
    do
        l = HY_LENS[tk_rr(11u)];                    /* (16 left out: these are the odd ones) */
    while ((l == not1 || l == not2) && ++tries < 20u);
    return l;
}

static uint8_t hy_len_of[TK_NV];                     /* the loop lengths of the pattern being made */

static void hy_voice(tk_pat_t *p, uint32_t v, tk_dtrk_t *t)
{
    uint32_t s, b;
    (void)p;
    tk_clear(t);
    switch (v) {
    case V_KICK:                                    /* the pulse */
        four_floor(t);
        for (s = 32; s < 64u; s++)
            t->s[s] = t->s[s - 32u];
        break;
    case V_DRUM1:                                   /* low drum: a tribal loop, or the rumble after the kick */
        if (tk_chance(65)) {
            uint32_t l = hy_len(hy_len_of[V_DRUM2], hy_len_of[V_MULTI]);
            hy_len_of[V_DRUM1] = (uint8_t)l;
            hy_loop(t, l, 1u + tk_rr(l > 8u ? 3u : 2u), 72u, 30u, HY_AMB(50u), 75u, 40u, 0);
        } else {
            hy_len_of[V_DRUM1] = 16;
            for (s = 0; s < TK_DMAX; s++)           /* the 16ths after each kick, low and soft: the rumble */
                if ((s & 3u) == 1u || ((s & 3u) == 2u && tk_chance(60)) || ((s & 3u) == 3u && tk_chance(25)))
                    tk_hit(t, s, HV(46u, 20u), (s & 3u) == 1u ? HY_BLD(40u) : HY_BLD(60u), 230u, 0);
        }
        break;
    case V_DRUM2: {                                 /* high drum: its own loop, answering the low one */
        uint32_t l = hy_len(hy_len_of[V_DRUM1], hy_len_of[V_MULTI]);
        hy_len_of[V_DRUM2] = (uint8_t)l;
        hy_loop(t, l, 1u + tk_rr(2u), 60u, 30u, HY_EXP(40u), 122u, 50u, 0);
        break;
    }
    case V_MULTI: {                                 /* a metallic ping or a glitch on a short odd loop */
        static const uint8_t ML[4] = {3, 5, 7, 9};
        uint32_t l = ML[tk_rr(4u)];
        hy_len_of[V_MULTI] = (uint8_t)l;
        hy_loop(t, l, 1u, 55u, 30u, tk_chance(50) ? HY_AMB(60u) : HY_EXP(40u), 122u, 60u, tk_chance(25) ? 1u : 0u);
        break;
    }
    case V_HH2: {                                   /* shaker / ride on its cycle; sometimes a ride wash */
        uint32_t l = HY_LENS[tk_rr(8u)];
        hy_len_of[V_HH2] = (uint8_t)l;
        hy_loop(t, l, 1u + tk_rr(3u), 50u, 30u, HY_AMB(50u), 75u, 40u, 0);
        if (tk_chance(30))                          /* a long open wash at the start of the loop */
            for (s = 0; s < TK_DMAX; s += l)
                t->s[s].flag |= DF_OPEN;
        break;
    }
    case V_HH1: {                                   /* the off-beat spine, then 16ths whose accent turns */
        uint32_t open = tk_chance(60), grp = tk_pick((const uint8_t[]){3, 5, 6, 3}, 4u), rot = tk_rr(grp);
        for (s = 0; s < TK_DMAX; s++) {
            if ((s & 3u) == 2u)
                tk_hit(t, s, HV(84u, 14u), open ? HY_BLD(25u) : HY_EXP(35u), 250u, open ? DF_OPEN : 0u);
            else if ((s & 3u) != 0u || tk_chance(40))
                tk_hit(t, s, (s + rot) % grp == 0u ? HV(92u, 10u) : HV(44u, 16u),
                       (s + rot) % grp == 0u ? HY_PEAK(25u) : HY_PEAK(60u), 235u, 0);
        }
        hy_len_of[V_HH1] = 16;
        break;
    }
    case V_CLAP: {
        uint32_t c = tk_rr(100u);
        if (c < 35u)
            break;                                  /* none: most hypnotic techno has no clap */
        if (c < 75u) {                              /* a soft 2 and 4 */
            for (b = 0; b < 4u; b++)
                tk_hit(t, b * 16u + 4u, HV(70u, 20u), HY_BLD(40u), 245u, 0),
                tk_hit(t, b * 16u + 12u, HV(70u, 20u), HY_BLD(40u), 245u, 0);
        } else {                                    /* one clap on a long odd loop: where is the one? */
            static const uint8_t CL[3] = {7, 11, 13};
            uint32_t l = CL[tk_rr(3u)];
            hy_loop(t, l, 1u, 60u, 20u, HY_EXP(40u), 75u, 40u, 0);
        }
        break;
    }
    default: {                                      /* SNARE */
        uint32_t c = tk_rr(100u);
        if (c < 45u)
            break;
        if (c < 80u) {                              /* ghost rolls on an odd loop, at the peak */
            static const uint8_t SL[3] = {7, 9, 11};
            uint32_t l = SL[tk_rr(3u)];
            hy_loop(t, l, 2u + tk_rr(2u), 36u, 20u, HY_PEAK(40u), 190u, 60u, tk_chance(30) ? 1u : 0u);
        } else {                                    /* a broken snare over the four, at the build */
            static const uint8_t PF[5] = {4, 7, 9, 12, 15};
            for (b = 0; b < 4u; b++)
                for (s = 0; s < 5u; s++)
                    if (s == 0u || s == 3u || tk_chance(55))
                        tk_hit(t, b * 16u + PF[s], HV(60u, 25u), s == 0u || s == 3u ? HY_BLD(50u) : HY_PEAK(50u), 235u, 0);
        }
        break;
    }
    }
}

/* a whole HYPNO pattern: the kick, the hats, and only two or three of the four percussion loops */
static void hy_drums(tk_pat_t *p)
{
    static const uint8_t PERC[4] = {V_DRUM1, V_DRUM2, V_MULTI, V_HH2};
    uint32_t i, v, keep = 2u + tk_rr(2u), mask = 0;
    for (v = 0; v < TK_NV; v++)
        hy_len_of[v] = 0;
    while (keep) {
        i = tk_rr(4u);
        if (!((mask >> i) & 1u))
            mask |= 1u << i, keep--;
    }
    for (v = 0; v < TK_NV; v++)
        hy_voice(p, v, &p->d[v]);
    for (i = 0; i < 4u; i++)
        if (!((mask >> i) & 1u))
            tk_clear(&p->d[PERC[i]]);
}
