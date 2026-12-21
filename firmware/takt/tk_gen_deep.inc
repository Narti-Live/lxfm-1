/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: 2026 */
/* ------------------------------------------------------------------ DEEP: the second room
 * Underground deep house, microhouse, dubby minimal, minimal tech-house and leftfield house: the music of Panorama
 * Bar and Säule rather than the main floor (Margaret Dygas, Ryan Elliott, nd_baumecker, Soundstream, DJ Dustin, Gerd
 * Janson, Ogazón, Konduku, Efdemin, Shonky, Leafar Legov, Marylou, Steffi). Techniques, not records:
 *   - 120-126 BPM, an MPC-style 16th swing (58), the kick four to the floor and soft enough to leave room;
 *   - house's hats: the off-beat hat that drives, ghost hats under it, the hat on the 10th 16th softer for the
 *     shuffle, a 16th shaker whose velocity never sits still;
 *   - claps on 2 and 4, with a syncopated extra one that changes between bar 1 and bar 2;
 *   - the percussion short and clean: bongo, conga, 909 tom, an afro hit, a rim; nothing overlaps;
 *   - microhouse: clicks and rims in the space between the hits, loops of their own length (3, 5, 7) so the bar
 *     drifts, a ghost kick now and then;
 *   - dub: a hit and its echoes (a dotted 8th later, quieter, then quieter again), as a delay throw would;
 *   - leftfield: 3 + 3 + 2 groupings over the 4/4, a clap a 16th late;
 *   - the layers come in with K1 (as in HYPNO and GROOVE): the core alone under 20 %, the percussion from 20 %,
 *     the build from 40 %, the peak layer from 70 %.
 * Five ways a pattern can lean (the flavour, kept for the pattern so a re-rolled drum stays in its world):
 *   DEEP HOUSE, MICROHOUSE, DUB MINIMAL, MINIMAL TECH-HOUSE, LEFTFIELD. */

#define DP_CORE(r) (18u + tk_rr(r))                 /* plays from 0-20 % */
#define DP_EXP(r) (72u + tk_rr(r))                  /* from 20-40 % */
#define DP_BLD(r) (120u + tk_rr(r))                 /* from 40-70 % */
#define DP_PEAK(r) (188u + tk_rr(r))                /* from 70 % */
enum { DF_DEEP, DF_MICRO, DF_DUB, DF_TECH, DF_LEFT, DF_N };
static const char *const DP_FLAVOUR[DF_N] = {"DEEP HOUSE", "MICROHOUSE", "DUB MINIMAL", "TECH-HOUSE", "LEFTFIELD"};
static uint8_t dp_flav;                             /* the flavour of the pattern being made */
static uint8_t dp_plan = 0xFF;                      /* the flavour every take of this press is made in */
/* the next press's flavour: deep house most, never the same twice running (the set keeps moving) */
static uint8_t dp_choose(uint8_t last)
{
    static const uint8_t W[20] = {0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4};
    uint8_t f;
    do
        f = W[tk_rr(20u)];
    while (f == last);
    return f;
}

/* a hit and its dub echoes: a dotted 8th (3 16ths) later at about half, again at a quarter */
static void dp_echo(tk_dtrk_t *t, uint32_t s, uint32_t vel, uint32_t prio, uint32_t n)
{
    uint32_t i;
    tk_hit(t, s % TK_DMAX, vel, prio, 240u, 0);
    for (i = 1; i <= n; i++) {
        uint32_t p = prio + 45u * i;
        vel = vel * 11u / 20u;
        if (vel < 18u || p > 250u)
            break;
        tk_hit(t, (s + 3u * i) % TK_DMAX, vel, p, 225u, 0);
    }
}
/* a short loop of len 16ths repeated over the 4 bars (microhouse: it drifts against the bar) */
static void dp_loop(tk_dtrk_t *t, uint32_t len, uint32_t n, uint32_t vel, uint32_t prio_lo, uint32_t prio_r)
{
    uint8_t a[16];
    uint32_t i, s;
    n = hy_urn(a, len, n);
    for (s = 0; s < TK_DMAX; s += len)
        for (i = 0; i < n; i++)
            if (s + a[i] < TK_DMAX)
                tk_hit(t, s + a[i], HV(vel, 18u), i ? prio_lo + 30u + tk_rr(prio_r) : prio_lo + tk_rr(prio_r / 2u + 1u),
                       235u, 0);
}

static void dp_voice(tk_pat_t *p, uint32_t v, tk_dtrk_t *t)
{
    uint32_t s, b, f = dp_flav;
    (void)p;
    tk_clear(t);
    switch (v) {
    case V_KICK:                                    /* four to the floor, rounder than techno; microhouse: a ghost kick */
        for (s = 0; s < TK_DMAX; s += 4u)
            tk_hit(t, s, (s & 15u) == 0u ? 118u : HV(104u, 8u), (s & 15u) == 0u ? 0u : (s & 15u) == 8u ? 64u : 128u, 255u, 0);
        if ((f == DF_MICRO || f == DF_LEFT) && tk_chance(60)) {
            uint32_t g = tk_pick((const uint8_t[]){15, 7, 14, 11}, 4u);
            for (b = 0; b < 4u; b++)
                if (tk_chance(70))
                    tk_hit(t, b * 16u + g, HV(52u, 14u), DP_BLD(50u), 220u, 0);
        }
        break;
    case V_HH1:                                     /* the off-beat hat that drives, the ghosts under it */
        for (s = 0; s < TK_DMAX; s++) {
            uint32_t q = s & 3u;
            if (q == 2u)                            /* the off-beat: open in deep and tech house, closed and tight else */
                tk_hit(t, s, HV(f == DF_MICRO ? 70u : 90u, 10u), DP_CORE(40u), 255u,
                       (f == DF_DEEP || f == DF_TECH) ? DF_OPEN : 0u);
            else if (f == DF_TECH && q)             /* rolling 16ths, the 10th softer for the shuffle */
                tk_hit(t, s, (s & 15u) == 9u ? HV(30u, 8u) : HV(46u, 14u), DP_BLD(60u), 235u, 0);
            else if (q == 3u && tk_chance(f == DF_MICRO ? 45 : 60))
                tk_hit(t, s, HV(38u, 14u), DP_BLD(60u), 230u, 0);   /* ghost hats bring out the swing */
            else if (q == 1u && tk_chance(25))
                tk_hit(t, s, HV(32u, 12u), DP_PEAK(50u), 225u, 0);
        }
        break;
    case V_HH2:
        if (f == DF_DUB || (f == DF_LEFT && tk_chance(50))) {   /* a ride, sparse, the bell on the off-beat */
            for (s = 2; s < TK_DMAX; s += 4u)
                if (tk_chance(75))
                    tk_hit(t, s, HV(58u, 12u), DP_BLD(60u), 235u, DF_OPEN);
        } else {                                    /* the 16th shaker: velocity never still, accents moving */
            uint32_t rot = tk_rr(4u);
            for (s = 0; s < TK_DMAX; s++)
                tk_hit(t, s, (s & 3u) == 2u ? HV(74u, 12u) : ((s + rot) & 3u) == 1u ? HV(52u, 14u) : HV(32u, 16u),
                       (s & 3u) == 2u ? DP_BLD(30u) : DP_PEAK(50u), 240u, 0);
        }
        break;
    case V_CLAP: {                                  /* 2 and 4, an extra that changes between the bars */
        static const uint8_t EX[4][2] = {{15, 7}, {7, 15}, {11, 3}, {14, 10}};
        uint32_t e = tk_rr(4u), late = f == DF_LEFT && tk_chance(60);
        for (b = 0; b < 4u; b++) {
            if (f != DF_MICRO || (b & 1u) || tk_chance(60)) {
                tk_hit(t, b * 16u + 4u + late, HV(78u, 12u), DP_CORE(40u), 255u, 0);   /* soft, behind the kick */
                tk_hit(t, b * 16u + 12u + late, HV(82u, 12u), DP_CORE(40u), 255u, 0);
            } else
                tk_hit(t, b * 16u + 12u, HV(88u, 10u), DP_CORE(40u), 255u, 0);   /* microhouse: one clap in a bar */
            if (tk_chance(65))
                tk_hit(t, b * 16u + EX[e][b & 1u], HV(56u, 14u), DP_BLD(60u), 225u, 0);
        }
        break;
    }
    case V_SNARE:                                   /* the rim / snare: clicks between the hits, or the faintest ghosts */
        if (f == DF_MICRO || f == DF_DUB)
            dp_loop(t, tk_pick((const uint8_t[]){5, 7, 6}, 3u), 1u + tk_rr(2u), 54u, 90u, 90u);
        else {
            static const uint8_t G[3][3] = {{3, 10, 14}, {6, 9, 15}, {2, 7, 13}};
            uint32_t g = tk_rr(3u), i;
            for (b = 0; b < 4u; b++)
                for (i = 0; i < 3u; i++)
                    if (tk_chance(70))
                        tk_hit(t, b * 16u + G[g][i], HV(30u, 12u), DP_PEAK(60u), 215u, 0);
        }
        break;
    case V_DRUM1:                                   /* the low drum: conga / 909 tom, short, rolling in tech house */
        if (f == DF_TECH) {
            static const uint8_t R[3][4] = {{3, 6, 11, 14}, {2, 7, 10, 15}, {3, 7, 11, 13}};
            uint32_t r = tk_rr(3u), i;
            for (b = 0; b < 4u; b++)
                for (i = 0; i < 4u; i++)
                    if (i < 2u || (b & 1u))
                        tk_hit(t, b * 16u + R[r][i], HV(78u, 14u), i ? DP_BLD(50u) : DP_EXP(40u), 235u, 0);
        } else if (f == DF_DUB)                     /* one tom thrown into the echo, once in two bars */
            for (b = 0; b < 4u; b += 2u)
                dp_echo(t, b * 16u + tk_pick((const uint8_t[]){6, 10, 14, 7}, 4u), 92u, DP_EXP(30u), 3u);
        else if (f == DF_LEFT) {                    /* 3 + 3 + 2 over the bar */
            for (b = 0; b < 4u; b++) {
                tk_hit(t, b * 16u + 0u, HV(66u, 10u), DP_EXP(40u), 230u, 0);
                tk_hit(t, b * 16u + 6u, HV(80u, 10u), DP_EXP(40u), 235u, 0);
                tk_hit(t, b * 16u + 12u, HV(70u, 10u), DP_BLD(40u), 230u, 0);
            }
        } else {                                    /* deep house / microhouse: a bongo answer in bar 2 */
            uint32_t a = tk_pick((const uint8_t[]){7, 10, 14, 3}, 4u), c = tk_pick((const uint8_t[]){11, 13, 6, 15}, 4u);
            for (b = 0; b < 4u; b++) {
                tk_hit(t, b * 16u + a, HV(74u, 12u), DP_EXP(40u), 235u, 0);
                if (b & 1u)
                    tk_hit(t, b * 16u + c, HV(64u, 12u), DP_BLD(50u), 230u, 0);
            }
        }
        break;
    case V_DRUM2:                                   /* the high drum: conga / afro hit / echo */
        if (f == DF_MICRO || f == DF_LEFT)
            dp_loop(t, tk_pick((const uint8_t[]){5, 7, 6}, 3u), 2u, 66u, 100u, 60u);
        else if (f == DF_DUB)
            dp_echo(t, 16u + tk_pick((const uint8_t[]){3, 11, 14}, 3u), 84u, DP_BLD(30u), 3u),
            dp_echo(t, 48u + tk_pick((const uint8_t[]){6, 9}, 2u), 80u, DP_BLD(40u), 2u);
        else {
            static const uint8_t C[4][3] = {{2, 5, 11}, {3, 6, 13}, {5, 10, 15}, {1, 6, 9}};
            uint32_t c = tk_rr(4u), i;
            for (s = 0; s < TK_DMAX; s += 16u)
                for (i = 0; i < 3u; i++)
                    if (i < 2u || tk_chance(60))
                        tk_hit(t, s + C[c][i], HV(68u, 14u), i ? DP_BLD(60u) : DP_EXP(40u), 235u, 0);
        }
        break;
    default:                                        /* MULTI: clicks and texture between it all */
        if (f == DF_MICRO)
            dp_loop(t, tk_pick((const uint8_t[]){7, 11}, 2u), 2u, 48u, 130u, 80u);
        else if (f == DF_DUB)
            dp_echo(t, tk_pick((const uint8_t[]){2, 10, 14}, 3u) + 32u, 70u, DP_PEAK(30u), 3u);
        else {
            uint8_t a[16];
            uint32_t n = hy_urn(a, 16u, 2u + tk_rr(2u)), i;
            for (b = 0; b < 4u; b++)
                for (i = 0; i < n; i++)
                    if ((a[i] & 3u) && tk_chance(80))
                        tk_hit(t, b * 16u + a[i], HV(46u, 18u), DP_PEAK(60u), 225u, 0);
        }
        break;
    }
}

static void dp_drums(tk_pat_t *p)
{
    uint32_t v;
    dp_flav = dp_plan < DF_N ? dp_plan : (uint8_t)tk_rr(DF_N);
    for (v = 0; v < TK_NV; v++)
        dp_voice(p, v, &p->d[v]);
    if (tk_chance(30))                              /* space is the point: one part rests */
        tk_clear(&p->d[tk_pick((const uint8_t[]){V_MULTI, V_DRUM2, V_SNARE, V_HH2}, 4u)]);
}
