/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: 2026 */
/* ------------------------------------------------------------------ GROOVE: today's groovy techno
 * The sound of Chlär, Alarico, Funk Assault, BAUGRUPPE90, Lars Huismann, Marcal, Bailey Ibbs, Chontane, ANNĒ, Alberto
 * Tolo, Ferdinger, Kenji Hina, Seigg, Regent, Portex, Juri Heidemann and their peers (Primal Instinct, HARD Recs,
 * Mutual Rytm, Fame Game ...): 140-148 BPM techno that hits in the hips, the funk and percussive swing of '90s
 * hardgroove made tougher and faster. What its producers and the tutorials on it describe, built here:
 *   - a tough kick on every quarter, a kick repeat at the end of the phrase;
 *   - a loose open hat on the off-beat 8ths between the kicks, the spine;
 *   - a conga figure that repeats every two quarter notes, its second half cut short, the low and high drum
 *     talking to each other;
 *   - a 16th shaker with its velocity moving and every other 16th swung (the style's swing);
 *   - Latin percussion in call and response: two loops trading bars, a third with the backbeat clap;
 *   - a ride on quarters or 8ths instead of the shaker now and then;
 *   - an extra tom hit every other bar, clap bursts as mini fills, hip-hop ghost snares at the peak;
 *   - energy kept up: the layers come in with K1, the loop never stops driving.
 * The bass stays simple and locked to the kick and percussion, with funk variations; melodies stay minimal:
 * extended-chord stabs. */

#define GR_CORE(r) (20u + tk_rr(r))                 /* plays from 0-20 % */
#define GR_EXP(r) (75u + tk_rr(r))                  /* from 20-40 % */
#define GR_BLD(r) (122u + tk_rr(r))                 /* from 40-70 % */
#define GR_PEAK(r) (190u + tk_rr(r))                /* from 70 % */

static uint8_t gr_cell;                              /* the conga cell of the pattern being made */

static void gr_voice(tk_pat_t *p, uint32_t v, tk_dtrk_t *t)
{
    uint32_t s, b;
    (void)p;
    tk_clear(t);
    switch (v) {
    case V_KICK:                                    /* every quarter; the repeat into the next phrase at the peak */
        for (s = 0; s < TK_DMAX; s += 4u)
            tk_hit(t, s, (s & 15u) == 0u ? 124u : HV(114u, 8u), (s & 15u) == 0u ? 0u : (s & 15u) == 8u ? 64u : 128u,
                   255u, 0);
        if (tk_chance(70))
            tk_hit(t, tk_chance(60) ? 63u : 62u, HV(96u, 12u), GR_PEAK(40u), 235u, 0);
        break;
    case V_HH1: {                                   /* the off-beat open hat, the spine, in one of four cuts */
        uint32_t m = tk_rr(4u);
        for (s = 0; s < TK_DMAX; s++) {
            uint32_t q = s & 3u;
            if (q == 2u && (m != 1u || (s & 16u)))
                tk_hit(t, s, HV(96u, 10u), GR_CORE(40u), 255u, DF_OPEN);
            else if (q == 2u)                       /* cut 1: closed on bars 1 and 3, open on 2 and 4: call, answer */
                tk_hit(t, s, HV(88u, 10u), GR_CORE(40u), 255u, 0);
            else if (q && m == 2u)                  /* cut 2: tight 16ths around it from the build */
                tk_hit(t, s, q == 1u ? HV(40u, 14u) : HV(54u, 14u), GR_BLD(60u), 235u, 0);
            else if (q == 3u && m == 3u)            /* cut 3: the "a" pushes into the next kick */
                tk_hit(t, s, HV(58u, 14u), GR_EXP(40u), 240u, 0);
            else if (q && tk_chance(50))            /* the rest: closed 16ths at the peak */
                tk_hit(t, s, HV(46u, 18u), GR_PEAK(55u), 230u, 0);
        }
        if (m == 3u && tk_chance(50))
            tk_hit(t, 63u, HV(90u, 10u), GR_BLD(40u), 240u, DF_OPEN);
        break;
    }
    case V_HH2:
        if (tk_chance(65)) {                        /* the 16th shaker: a loud off-beat, the rest moving */
            uint32_t rot = tk_rr(4u);
            for (s = 0; s < TK_DMAX; s++)
                tk_hit(t, s, (s & 3u) == 2u ? HV(84u, 10u) : ((s + rot) & 3u) == 1u ? HV(56u, 14u) : HV(38u, 16u),
                       (s & 3u) == 2u ? GR_EXP(40u) : GR_BLD(60u), 240u, 0);
        } else {                                    /* the ride on quarters (or 8ths), pumping with the kick */
            uint32_t eighth = tk_chance(40);
            for (s = 0; s < TK_DMAX; s += eighth ? 2u : 4u)
                tk_hit(t, s, (s & 3u) ? HV(60u, 10u) : HV(80u, 10u), GR_BLD(50u), 245u, DF_OPEN);
        }
        break;
    case V_DRUM1:                                   /* conga low + an extra tom every other bar */
    case V_DRUM2: {                                 /* conga high */
        static const uint8_t CELLS[6][4] = {         /* within 2 quarters: positions, the top bit = the high drum */
            {2, 0x83, 6, 0xFF}, {1, 0x83, 0x86, 0xFF}, {2, 0x85, 7, 0xFF},
            {0, 3, 0x85, 0xFF}, {0x83, 6, 0x87, 0xFF}, {2, 0x84, 0x86, 7}};
        uint32_t i, hi = v == V_DRUM2, cell = gr_cell;   /* both drums of one pattern share their cell */
        for (s = 0; s < TK_DMAX; s += 8u)
            for (i = 0; i < 4u; i++) {
                uint32_t c = CELLS[cell % 6u][i];
                if (c == 0xFFu || ((c >> 7) & 1u) != hi)
                    continue;
                if ((s & 8u) && i == 3u)
                    continue;                       /* the second half cut short */
                tk_hit(t, s + (c & 7u), HV(hi ? 80u : 88u, 14u), i == 0u ? GR_EXP(35u) : GR_BLD(50u), 240u, 0);
            }
        if (!hi)                                    /* an extra tom hit every other bar */
            for (b = 1; b < 4u; b += 2u)
                tk_hit(t, b * 16u + tk_pick((const uint8_t[]){11, 14, 15}, 3u), HV(100u, 10u), GR_BLD(40u), 230u, 0);
        break;
    }
    case V_MULTI: {                                 /* Latin percussion */
        uint8_t a[16], bb[16];
        uint32_t na = 2u + tk_rr(3u), nb = 2u + tk_rr(3u), i;
        if (tk_chance(35)) {                        /* a short loop every two quarters, chopped and repeated */
            na = hy_urn(a, 8u, 2u + tk_rr(3u));
            for (s = 0; s < TK_DMAX; s += 8u)
                for (i = 0; i < na; i++)
                    if (a[i] & 3u)
                        tk_hit(t, s + a[i], HV(66u, 22u), i ? GR_BLD(60u) : GR_EXP(40u), 235u, 0);
            break;
        }
        hy_urn(a, 16u, na);                         /* loop A and loop B trade bars: call and response */
        hy_urn(bb, 16u, nb);
        for (b = 0; b < 4u; b++)
            for (i = 0; i < ((b & 1u) ? nb : na); i++) {
                uint32_t st = (b & 1u) ? bb[i] : a[i];
                if (!(st & 3u) && tk_chance(70))
                    continue;                       /* off the kick */
                tk_hit(t, b * 16u + st, HV(70u, 25u), (b & 1u) ? GR_BLD(60u) : GR_EXP(40u), 235u,
                       tk_chance(12) ? 1u : 0u);
            }
        break;
    }
    case V_CLAP: {                                  /* the backbeat in one of four cuts, clap bursts as mini fills */
        static const uint8_t CUT[4][4] = {{4, 12, 99, 99}, {4, 12, 15, 99}, {4, 7, 12, 99}, {4, 10, 12, 99}};
        uint32_t m = tk_rr(5u), i;
        for (b = 0; b < 4u; b++)
            for (i = 0; i < 4u; i++) {
                uint32_t at = CUT[m & 3u][i];
                if (at == 99u)
                    break;
                if (m == 4u && at == 4u && !(b & 1u))
                    continue;                       /* cut 4: the 2 only in the answer bars */
                tk_hit(t, b * 16u + at, at == 4u || at == 12u ? HV(82u, 12u) : HV(62u, 16u),   /* under the kick */
                       at == 4u || at == 12u ? GR_CORE(45u) : GR_BLD(60u), at == 4u || at == 12u ? 255u : 225u, 0);
            }
        if (tk_chance(60)) {
            uint32_t eighth = tk_chance(50), bar = tk_chance(50) ? 1u : 3u;
            for (s = 8u; s < 16u; s += eighth ? 2u : 1u)
                if (s != 12u)
                    tk_hit(t, bar * 16u + s, HV(46u, 26u), GR_PEAK(50u), 200u, 0);   /* scattered, no crescendo */
        }
        break;
    }
    default: {                                      /* SNARE: hip-hop ghosts at the peak, sometimes none */
        static const uint8_t G[4][3] = {{7, 10, 15}, {6, 9, 14}, {3, 11, 14}, {7, 9, 15}};
        uint32_t g = tk_rr(5u), i;
        if (g == 4u)
            break;
        for (b = 0; b < 4u; b++)
            for (i = 0; i < 3u; i++)
                if (tk_chance(80))
                    tk_hit(t, b * 16u + G[g][i], HV(42u, 18u), GR_PEAK(60u), 220u, 0);
        break;
    }
    }
}

static void gr_drums(tk_pat_t *p)
{
    uint32_t v;
    gr_cell = (uint8_t)tk_rr(6u);
    for (v = 0; v < TK_NV; v++)
        gr_voice(p, v, &p->d[v]);
    if (tk_chance(25))                              /* now and then a sparser loop: one percussion part out */
        tk_clear(&p->d[tk_pick((const uint8_t[]){V_MULTI, V_DRUM2, V_SNARE}, 3u)]);
}
