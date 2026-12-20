/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: 2026 */
/* ------------------------------------------------------------------ TRIP: trip-hop
 * The slow, dark, sample-built Bristol sound and its relatives (Massive Attack, Portishead, Tricky, Lamb, Laika):
 * hip-hop drums slowed and dubbed. Techniques, not records:
 *   - 80-92 BPM, the 16ths swung (an MPC feel, 58), the drums a "break": kick and snare as a boom-bap figure,
 *     ghost kicks and snares that fill it out, hats on the 8ths with softer 16ths between;
 *   - the loop is as long as it needs to be: two or four bars, its own last bar turning it round (a fill, a pick-up
 *     kick), and percussion that may run on a loop of its own length against it;
 *   - five ways a pattern can lean, named on screen when NEW DRUMS makes it:
 *       BRISTOL  dub-hop: a heavy boom-bap, the snare and clap together, a 16th shaker, a dub tom thrown into echo
 *       DARK     slow and heavy, sparse: the kick and the snare with room around them, the hats few, the ride
 *       BROKEN   half-time and murky: the snare on beat 3, kicks off the grid, a rim knocking on its own cycle
 *       JUNGLE   a breakbeat at double time over the slow tempo: rolling ghost snares, 16th hats, the kick skipping
 *       JAZZ     a brushed, live feel: the ride's spang-a-lang, rim clicks, toms answering, a percussion polymeter
 *   - the synths (tk_gen_mel.inc): the Nyx plays a minor progression (strings held a bar each, Rhodes-like stabs,
 *     or a slow gliding theremin-like line), the T-8 a big bass that follows it (a hypnotic dub figure, a
 *     descending walk with passing notes, a sub on the chord roots, or a 303 line), its last beat turning the
 *     loop round. The progression lives in the pattern (var), so both synths agree. */

#define TR_CORE(r) (16u + tk_rr(r))                 /* plays from 0-20 % */
#define TR_EXP(r) (72u + tk_rr(r))                  /* from 20-40 % */
#define TR_BLD(r) (120u + tk_rr(r))                 /* from 40-70 % */
#define TR_PEAK(r) (188u + tk_rr(r))                /* from 70 % */
enum { TF_BRISTOL, TF_DARK, TF_BROKEN, TF_JUNGLE, TF_JAZZ, TF_N };
static const char *const TR_FLAVOUR[TF_N] = {"BRISTOL", "DARK", "BROKEN", "JUNGLE", "JAZZ"};
static uint8_t tr_flav, tr_len = 64;               /* the pattern being made: its flavour, its loop (32 or 64) */
static uint8_t tr_plan = 0xFF;

/* the minor progressions, a chord a bar (scale degrees of their roots); a 2-bar loop uses the first two */
#define TR_NPROG 10u
static const uint8_t TR_PROG[TR_NPROG][4] = {
    {0, 5, 3, 4},                                   /* i  VI iv v */
    {0, 6, 5, 6},                                   /* i  VII VI VII: the descent */
    {0, 3, 0, 4},                                   /* i  iv i  v */
    {0, 0, 5, 5},                                   /* i  i  VI VI: slow */
    {0, 5, 2, 6},                                   /* i  VI III VII */
    {0, 3, 5, 4},                                   /* i  iv VI v */
    {0, 6, 3, 4},                                   /* i  VII iv v */
    {0, 2, 5, 6},                                   /* i  III VI VII */
    {0, 4, 5, 3},                                   /* i  v  VI iv */
    {0, 5, 0, 6}};                                  /* i  VI i  VII */

static uint8_t tr_choose(uint8_t last)
{
    static const uint8_t W[16] = {0, 0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4, 4};
    uint8_t f;
    do
        f = W[tk_rr(16u)];
    while (f == last);
    return f;
}

static void tr_voice(tk_pat_t *p, uint32_t v, tk_dtrk_t *t)
{
    uint32_t s, b, f = tr_flav, L = tr_len, nb = L / 16u, last = nb - 1u;
    (void)p;
    tk_clear(t);
    t->len = (uint8_t)L;
    switch (v) {
    case V_KICK: {                                  /* boom-bap figures, a bar each; the loop's last bar turns round */
        static const uint8_t KF[5][4] = {{0, 10, 255, 255}, {0, 7, 10, 255}, {0, 11, 255, 255}, {0, 3, 10, 255},
                                         {0, 6, 10, 13}};
        uint32_t k = f == TF_DARK ? 2u : f == TF_BROKEN ? 3u : f == TF_JUNGLE ? (tk_chance(50) ? 0u : 4u) : tk_rr(3u), i;
        for (b = 0; b < nb; b++)
            for (i = 0; i < 4u && KF[k][i] != 255u; i++) {
                uint32_t at = b * 16u + KF[k][i];
                if (b == last && KF[k][i] >= 10u && tk_chance(50))
                    at = b * 16u + 11u + tk_rr(2u); /* the turnaround: the second kick moves */
                tk_hit(t, at, i == 0u ? 122u : HV(106u, 12u), i == 0u ? 0u : TR_CORE(30u), 255u, 0);
            }
        if (f != TF_DARK)                           /* soft ghost kicks that fill the groove */
            for (b = 0; b < nb; b++)
                if (tk_chance(55))
                    tk_hit(t, b * 16u + tk_pick((const uint8_t[]){8, 15, 14}, 3u), HV(58u, 14u), TR_EXP(50u), 225u, 0);
        break;
    }
    case V_SNARE: {                                 /* the backbeat (beat 3 when BROKEN: half-time), ghost notes */
        uint32_t half = f == TF_BROKEN;
        for (b = 0; b < nb; b++) {
            if (half)
                tk_hit(t, b * 16u + 8u, HV(112u, 10u), 0u, 255u, 0);
            else {
                tk_hit(t, b * 16u + 4u, HV(110u, 10u), 0u, 255u, 0);
                tk_hit(t, b * 16u + 12u, HV(114u, 8u), 0u, 255u, 0);
            }
        }
        {   /* ghosts: a few in most flavours, a rolling break in JUNGLE */
            static const uint8_t G[3][4] = {{7, 9, 15, 255}, {2, 7, 10, 15}, {6, 9, 14, 255}};
            uint32_t g = tk_rr(3u), i, n = f == TF_JUNGLE ? 4u : f == TF_DARK ? 1u : 2u;
            for (b = 0; b < nb; b++)
                for (i = 0; i < 4u && G[g][i] != 255u; i++)
                    if ((i < n || tk_chance(35)) && !(half && G[g][i] == 8u))
                        tk_hit(t, b * 16u + G[g][i], HV(f == TF_JUNGLE ? 50u : 36u, 14u),
                               f == TF_JUNGLE && i < 2u ? TR_EXP(40u) : TR_BLD(70u), 220u, 0);
        }
        if (tk_chance(60))                          /* the last bar's fill: a short roll into the one */
            for (s = 13u; s < 16u; s++)
                tk_hit(t, last * 16u + s, HV(44u + (s - 13u) * 16u, 8u), TR_PEAK(40u), 230u, 0);
        break;
    }
    case V_CLAP:                                    /* BRISTOL: the clap layered on the snare; else a rare accent */
        for (b = 0; b < nb; b++) {
            if (f == TF_BRISTOL) {
                tk_hit(t, b * 16u + 4u, HV(86u, 10u), TR_EXP(30u), 250u, 0);
                tk_hit(t, b * 16u + 12u, HV(90u, 10u), TR_EXP(30u), 250u, 0);
            } else if (b == last && tk_chance(50))
                tk_hit(t, b * 16u + 12u, HV(80u, 10u), TR_BLD(40u), 235u, 0);
        }
        break;
    case V_HH1:                                     /* closed hats: the 8ths, softer 16ths between, an open one */
        for (s = 0; s < L; s++) {
            uint32_t q = s & 3u;
            if (f == TF_DARK && (s & 1u))
                continue;
            if (f == TF_JUNGLE)                     /* rolling 16ths, the accents shuffled */
                tk_hit(t, s, (q == 0u || q == 2u) ? HV(70u, 14u) : HV(42u, 18u), (q & 1u) ? TR_EXP(80u) : TR_CORE(40u),
                       240u, 0);
            else if (!(s & 1u))
                tk_hit(t, s, q == 0u ? HV(78u, 10u) : HV(62u, 12u), f == TF_DARK && q ? TR_EXP(40u) : TR_CORE(40u),
                       250u, 0);
            else if (tk_chance(f == TF_JAZZ ? 20 : 45))
                tk_hit(t, s, HV(34u, 12u), TR_BLD(70u), 225u, 0);
        }
        for (b = 0; b < nb; b++)                    /* the open hat at the end of a bar or two */
            if ((b & 1u) || b == last)
                if (tk_chance(65))
                    tk_hit(t, b * 16u + 14u, HV(70u, 12u), TR_EXP(40u), 240u, DF_OPEN);
        break;
    case V_HH2:                                     /* the ride (DARK, JAZZ: spang-a-lang) or a 16th shaker */
        if (f == TF_JAZZ || f == TF_DARK) {
            static const uint8_t RD[6] = {0, 4, 6, 8, 12, 14};
            uint32_t i;
            for (b = 0; b < nb; b++)
                for (i = 0; i < 6u; i++)
                    if (f == TF_JAZZ || (i & 1u) == 0u)
                        tk_hit(t, b * 16u + RD[i], (RD[i] & 3u) ? HV(46u, 10u) : HV(64u, 10u),
                               (RD[i] & 3u) ? TR_BLD(50u) : TR_EXP(40u), 240u, DF_OPEN);
        } else if (f == TF_BRISTOL || tk_chance(40)) {
            for (s = 0; s < L; s++)
                tk_hit(t, s, (s & 3u) == 2u ? HV(60u, 12u) : HV(30u, 16u), (s & 3u) == 2u ? TR_BLD(40u) : TR_PEAK(50u),
                       235u, 0);
        }
        break;
    case V_DRUM1:                                   /* a low tom: thrown into a dub echo, or answering */
        if (f == TF_BRISTOL || f == TF_DARK) {
            for (b = 1; b < nb; b += 2u)
                dp_echo(t, b * 16u + tk_pick((const uint8_t[]){6, 10, 14}, 3u), 90u, TR_EXP(30u), 3u);
        } else if (f == TF_JAZZ) {
            for (b = 0; b < nb; b++)
                if (b & 1u)
                    tk_hit(t, b * 16u + tk_pick((const uint8_t[]){7, 11, 13}, 3u), HV(74u, 12u), TR_BLD(50u), 230u, 0);
        } else if (tk_chance(60))
            tk_hit(t, last * 16u + tk_pick((const uint8_t[]){10, 13}, 2u), HV(84u, 10u), TR_BLD(40u), 235u, 0);
        break;
    case V_DRUM2:                                   /* hand percussion on a cycle of its own (Laika's polymeters) */
        if (f == TF_JAZZ || f == TF_BROKEN || tk_chance(35)) {
            uint32_t cyc = tk_pick((const uint8_t[]){5, 6, 7, 10, 12}, 5u);
            dp_loop(t, cyc, 2u, 62u, 120u, 60u);
            t->len = (uint8_t)(L - L % cyc);        /* the loop ends where its cycle does (a length of its own) */
        }
        break;
    default:                                        /* MULTI: a rim knocking, a tambourine, or nothing */
        if (f == TF_BROKEN) {
            dp_loop(t, tk_pick((const uint8_t[]){3, 5, 7}, 3u), 1u, 58u, TR_EXP(30u), 60u);
            t->len = (uint8_t)(L == 64u ? 48u : L); /* a 3-bar cycle under the 4 */
        } else if (f == TF_JAZZ)
            for (b = 0; b < nb; b++)
                tk_hit(t, b * 16u + tk_pick((const uint8_t[]){3, 7, 11, 14}, 4u), HV(54u, 14u), TR_BLD(60u), 230u, 0);
        else if (tk_chance(50))
            for (b = 0; b < nb; b++)
                tk_hit(t, b * 16u + 12u, HV(64u, 10u), TR_PEAK(40u), 230u, 0);   /* the tambourine on the 4 */
        break;
    }
}

static void tr_drums(tk_pat_t *p)
{
    uint32_t v;
    tr_flav = tr_plan < TF_N ? tr_plan : (uint8_t)tk_rr(TF_N);
    tr_len = tk_chance(65) ? 64u : 32u;             /* four bars most, two sometimes */
    for (v = 0; v < TK_NV; v++)
        tr_voice(p, v, &p->d[v]);
}
