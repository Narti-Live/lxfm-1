/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: 2026 */
/* ------------------------------------------------------------------ HOUSE: the house room
 * Underground house for the same people who dance to the techno room: Chicago jack, Detroit and New York deep house,
 * dub house and the hypnotic house of the Berlin clubs. Techniques, not records:
 *   - 120-126 BPM, an MPC 16th swing (AUTO: 60), the kick four to the floor, round;
 *   - THE OFF-BEAT OPEN HAT drives it, softer closed "feel" hats on the e and the a under it, a shaker whose
 *     velocity never sits still, a ride on the 8ths only at peak;
 *   - the clap on 2 and 4 (house's own, not techno's cheese), laid back a few ms (tk_seq.c), a syncopated extra
 *     one in bar 2; snare ghosts: one in bar 1, three in bar 2;
 *   - rimshots and claves off the beat, congas and bongos in call and response (high asks in bar 1, low answers in
 *     bar 2);
 *   - the bass and the chords move together on a progression of 1, 2 or 4 chords (tk_gen_mel.inc: hs_bass,
 *     hs_lead); the chords are minor 7ths and 9ths, the same shape moved (the NTS-1 too);
 *   - space: one part rests in some patterns; the layers come in with K1 so a 60 % opening is a whole groove and
 *     80-100 % adds the ride, the ghosts, the extra claps and kicks:
 *       under 20 %  kick, the off-beat open hat
 *       20-40 %     the clap, the feel hats, the first conga and rim hits
 *       40-70 %     the shaker, the rest of the percussion, a snare ghost
 *       from 70 %   the ride, the extra clap, the push kick, the bongo answers
 * Four ways a pattern leans (kept for the pattern; the synth lines play in it too): JACK (Chicago: 909 rims, organ
 * stabs in 3-3-2), DEEP (Detroit / New York: minor 9ths held, congas, a clave), DUB (one stab and its echoes, long
 * bass notes, rims thrown into the delay), HYPNOTIC (one chord, a rolling bass, percussion loops of 5 and 7). */

#define HS_CORE(r) (10u + tk_rr(r))                 /* plays from 0-20 % */
#define HS_EXP(r) (74u + tk_rr(r))                  /* from 20-40 % */
#define HS_BLD(r) (120u + tk_rr(r))                 /* from 40-70 % */
#define HS_PEAK(r) (190u + tk_rr(r))                /* from 70 % */
enum { HF_JACK, HF_DEEP, HF_DUB, HF_HYPNO, HF_N };
static const char *const HS_FLAVOUR[HF_N] = {"JACK HOUSE", "DEEP HOUSE", "DUB HOUSE", "HYPNOTIC HOUSE"};
static uint8_t hs_flav;                             /* the flavour of the pattern being made */
static uint8_t hs_plan = 0xFF;                      /* the flavour every take of this press is made in */
static uint8_t hs_choose(uint8_t last)
{
    static const uint8_t W[16] = {0, 0, 0, 0, 1, 1, 1, 1, 1, 2, 2, 2, 3, 3, 3, 3};
    uint8_t f;
    do
        f = W[tk_rr(16u)];
    while (f == last);
    return f;
}
static uint32_t hs_flav_of(const tk_pat_t *p) { return (p->var >> 4) % HF_N; }

static void hs_voice(tk_pat_t *p, uint32_t v, tk_dtrk_t *t)
{
    uint32_t s, b, i, f = hs_flav_of(p);
    tk_clear(t);
    switch (v) {
    case V_KICK:                                    /* four to the floor; JACK: a push kick into bar 3 and the one;
                                                     * DUB: a ghost kick that the delay would have made */
        for (s = 0; s < TK_DMAX; s += 4u)
            tk_hit(t, s, (s & 15u) == 0u ? 118u : HV(108u, 8u), 0u, 255u, 0);
        if (f == HF_JACK && tk_chance(45))
            for (b = 1; b < 4u; b += 2u)
                tk_hit(t, b * 16u + 15u, HV(82u, 10u), HS_PEAK(40u), 230u, 0);
        if (f == HF_DUB && tk_chance(35))
            tk_hit(t, 3u * 16u + 14u, HV(58u, 10u), HS_PEAK(40u), 220u, 0);
        break;
    case V_HH1:                                     /* the off-beat open hat; the feel hats under it */
        if (f == HF_HYPNO && tk_chance(50)) {       /* (hypnotic: closed 16ths, the off-beat the loud one) */
            for (s = 0; s < TK_DMAX; s++)
                tk_hit(t, s, (s & 3u) == 2u ? HV(88u, 10u) : (s & 3u) == 0u ? HV(54u, 12u) : HV(38u, 16u),
                       (s & 3u) == 2u ? HS_CORE(30u) : (s & 1u) ? HS_EXP(40u) : HS_BLD(50u), 255u,
                       (s & 3u) == 2u && tk_chance(30) ? DF_OPEN : 0u);
            break;
        }
        for (s = 2; s < TK_DMAX; s += 4u)
            tk_hit(t, s, HV(90u, 10u), HS_CORE(30u), 255u, DF_OPEN);
        {
            uint32_t feel = f == HF_JACK ? 85u : f == HF_DEEP ? 55u : 35u, onq = tk_chance(30);
            for (s = 0; s < TK_DMAX; s++) {
                uint32_t q = s & 3u;
                if (q == 2u)
                    continue;
                if (q == 0u) {                      /* a closed hat with the kick: presence */
                    if (onq)
                        tk_hit(t, s, HV(46u, 10u), HS_BLD(60u), 240u, 0);
                } else if (tk_chance(feel))
                    tk_hit(t, s, q == 3u ? HV(44u, 14u) : HV(32u, 14u), q == 3u ? HS_EXP(40u) : HS_BLD(60u), 235u, 0);
            }
        }
        break;
    case V_HH2:                                     /* a shaker in 16ths whose velocity breathes over the bar, or
                                                     * (JACK, DEEP) a ride on the 8ths at peak */
        if ((f == HF_JACK || f == HF_DEEP) && tk_chance(45)) {
            for (s = 0; s < TK_DMAX; s += 2u)
                tk_hit(t, s, (s & 3u) == 2u ? HV(70u, 10u) : HV(52u, 10u), HS_PEAK(50u), 245u, DF_OPEN);
        } else if (f != HF_DUB || tk_chance(60)) {
            static const uint8_t W[16] = {30, 18, 46, 22, 34, 20, 50, 26, 32, 18, 48, 24, 38, 22, 54, 30};
            uint32_t sh = tk_rr(4u);
            for (s = 0; s < TK_DMAX; s++)
                tk_hit(t, s, W[(s + sh) & 15u] + tk_rr(10u), (s & 3u) == 2u ? HS_BLD(30u) : HS_BLD(64u), 240u, 0);
        }
        break;
    case V_CLAP:                                    /* 2 and 4; an extra one in bar 2 (and 4) */
        for (s = 4; s < TK_DMAX; s += 8u)
            tk_hit(t, s, f == HF_DUB ? HV(84u, 8u) : HV(100u, 8u), f == HF_HYPNO && (s & 15u) == 4u ? HS_EXP(30u) : 60u,
                   255u, 0);
        if (f != HF_HYPNO && tk_chance(f == HF_JACK ? 70 : 45)) {
            uint32_t x = tk_pick((const uint8_t[]){15, 11, 14, 7}, 4u);
            for (b = 1; b < 4u; b += 2u)
                tk_hit(t, b * 16u + x, HV(78u, 12u), HS_PEAK(50u), 220u, 0);
        }
        if (f == HF_DUB)                            /* the clap thrown into the delay at the end of the phrase */
            dp_echo(t, 3u * 16u + 12u, 84u, 200u, 2u);
        break;
    case V_SNARE: {                                 /* ghosts: one in bar 1, three in bar 2 */
        static const uint8_t G1[3] = {7, 13, 15}, G2[3][3] = {{3, 9, 14}, {6, 11, 15}, {2, 9, 13}};
        uint32_t g = tk_rr(3u);
        if (f == HF_HYPNO && tk_chance(60))
            break;
        for (b = 0; b < 4u; b += 2u) {
            tk_hit(t, b * 16u + G1[tk_rr(3u)], HV(40u, 16u), HS_BLD(70u), 215u, 0);
            for (i = 0; i < 3u; i++)
                tk_hit(t, (b + 1u) * 16u + G2[g][i], HV(36u, 18u), i ? HS_PEAK(55u) : HS_BLD(70u), 210u, 0);
        }
        break;
    }
    case V_MULTI:
        if (f == HF_JACK) {                         /* 909 rimshots off the beat */
            static const uint8_t R[4][4] = {{3, 6, 11, 14}, {3, 10, 14, 255}, {6, 11, 255, 255}, {2, 7, 13, 255}};
            const uint8_t *r = R[tk_rr(4u)];
            for (i = 0; i < 4u && r[i] != 255u; i++)
                tk_bars(t, &r[i], 1, HV(66u, 18u), i ? HS_BLD(60u) : HS_EXP(40u), 230u, 0);
        } else if (f == HF_DEEP) {                  /* the clave, 3-2 or 2-3 */
            static const uint8_t CL[2][5] = {{0, 3, 6, 10, 12}, {2, 4, 8, 11, 14}};
            const uint8_t *c = CL[tk_rr(2u)];
            for (i = 0; i < 5u; i++)
                tk_bars(t, &c[i], 1, HV(70u, 16u), i < 3u ? HS_EXP(40u) : HS_BLD(60u), 235u, 0);
        } else if (f == HF_DUB) {                   /* a rim and its echoes, bars 1 and 3 */
            uint32_t x = tk_pick((const uint8_t[]){3, 11, 6}, 3u);
            for (b = 0; b < 4u; b += 2u)
                dp_echo(t, b * 16u + x, 72u, HS_EXP(30u), 3u);
        } else                                      /* hypnotic: a loop of 5 or 7 over the four */
            dp_loop(t, tk_chance(50) ? 5u : 7u, 2u, 64u, HS_EXP(10u), 90u);
        break;
    case V_DRUM1:                                   /* the low conga answers in bar 2; hypnotic: the low-tom groove */
    case V_DRUM2: {                                 /* the high conga / bongo asks in bar 1 */
        static const uint8_t LO[3][3] = {{7, 10, 15}, {6, 14, 255}, {3, 10, 11}};
        static const uint8_t HI[3][5] = {{3, 6, 11, 12, 14}, {2, 5, 9, 13, 255}, {1, 6, 8, 14, 15}};
        uint32_t lo = v == V_DRUM1;
        if (f == HF_HYPNO && lo) {
            static const uint8_t TG[3][4] = {{3, 6, 11, 14}, {2, 7, 10, 15}, {3, 9, 14, 255}};
            const uint8_t *g = TG[tk_rr(3u)];
            for (i = 0; i < 4u && g[i] != 255u; i++)
                tk_bars(t, &g[i], 1, HV(58u, 20u), i ? HS_BLD(60u) : HS_EXP(40u), 235u, 0);
            break;
        }
        if (f == HF_DUB && tk_chance(50)) {         /* a tom thrown into the delay */
            dp_echo(t, (lo ? 16u : 0u) + tk_pick((const uint8_t[]){6, 10, 14}, 3u), 70u, HS_BLD(40u), 2u);
            dp_echo(t, (lo ? 48u : 32u) + tk_pick((const uint8_t[]){6, 10, 14}, 3u), 64u, HS_PEAK(40u), 2u);
            break;
        }
        for (b = lo ? 1u : 0u; b < 4u; b += 2u) {   /* call (high, bars 1 and 3) and response (low, bars 2 and 4) */
            const uint8_t *a = lo ? LO[tk_rr(3u)] : HI[tk_rr(3u)];
            uint32_t n = lo ? 3u : 5u;
            for (i = 0; i < n; i++)
                if (a[i] != 255u && (i < 2u || tk_chance(75)))
                    tk_hit(t, b * 16u + a[i], HV(74u, 30u), i == 0u ? HS_EXP(40u) : i < 3u ? HS_BLD(60u) : HS_PEAK(50u),
                           228u, 0);
        }
        if (f == HF_JACK || tk_chance(40))          /* the other bars: a lighter echo of the call, at peak */
            for (b = lo ? 0u : 1u; b < 4u; b += 2u)
                tk_hit(t, b * 16u + (lo ? 10u : 6u), HV(56u, 16u), HS_PEAK(50u), 220u, 0);
        break;
    }
    default: break;
    }
}
static void hs_drums(tk_pat_t *p)
{
    uint32_t v;
    hs_flav = hs_plan < HF_N ? hs_plan : (uint8_t)tk_rr(HF_N);
    p->var = (uint8_t)((p->var & 15u) | hs_flav << 4);
    for (v = 0; v < TK_NV; v++)
        hs_voice(p, v, &p->d[v]);
    if (tk_chance(25))                              /* space: one part rests */
        tk_clear(&p->d[tk_pick((const uint8_t[]){V_MULTI, V_DRUM2, V_SNARE, V_HH2}, 4u)]);
}
