/* ------------------------------------------------------------------ the drums, genre by genre
 * What the generators follow (Attack Magazine's Beat Dissected series, Future Music, MusicRadar, the records):
 *   HYPNO    (Hypnus, Semantica, Donato Dozzy / Voices From The Lake, Rrose, Polegroup): four to the floor, a closed
 *            and an open hat layered as a 16th roll with an open hat on every off-beat, percussion on loops of
 *            other lengths (3 against 4, 5, 7) so the bar never quite repeats; almost no clap.
 *   PEAK     (Berghain / Ostgut Ton: Klock, Dettmann, DVS1; Tresor: Jeff Mills, Surgeon): four to the floor with
 *            ghost kicks in the second bar (the rumble), the clap on 2 and 4 with a subtle snare answering it, an
 *            8th-note ride with every second hit quieter, filtered toms rolling in 16ths.
 *   DUB      (Basic Channel, Chain Reaction, Deepchord, Echospace): four to the floor and the off-beat hat, a soft
 *            layered snare, the groove left to the receiver's delays, not to swing; percussion thrown, sparse.
 *   MINIMAL  (Robert Hood, Perlon, Villalobos, Zip): a click, one hat, space; the groove in velocity and in a few
 *            notes that land late; ghosts, nothing more.
 *   ELECTRO  (Drexciya, DJ Stingray, Cybotron, Dopplereffekt): no four to the floor: the kick moves (the one, the
 *            7th and 11th 16ths), the snare stays on 2 and 4, an extra snare on the bar's last 16th; machine-flat
 *            velocities with an accent, skittering 16th hats.
 *   HOUSE    (Chicago, Detroit, Panorama Bar, Perlon, Rawax): four to the floor, the open hat on every off-beat,
 *            a 16th shaker, the clap on 2 and 4, congas and a clave, an off-beat kick pushing bar two; swing.
 *   BREAKS   (breakbeat techno: Special Request, Pugilist, broken UK techno): the breaks (Amen, Funky Drummer,
 *            half-time, 1-and-3.5 broken), ghost snares with dynamics, a ride on the 8ths, a little swing.
 * Attack Magazine's Beat Dissected details used below: Phase Fatale's hypnotic beat (claps on all four beats, a
 * snare on the 5th, 8th, 10th, 13th and 16th 16ths, hats calling and congas answering); dark Berlin techno (the clap
 * on the second kick only with a turnaround, a filtered low tom as a second kick on the 7th and 15th 16ths, a noise
 * stab on the third kick); dark techno rumble (closed hats around the off-beat no louder than 70%, the ride's second
 * hit quieter); Basic Channel dub techno (808 snare + clap on 2 and 4, a four-hit percussion loop with hits on
 * off-beat 16ths, a sub bass on the root and the fourth); sub-zero minimal techno (a brushy ghost hat on the 8th
 * division, a ghost snare just before each bar); minimal house (glitch percussion mirroring the off-beat hat);
 * Belleville / Detroit (a double hit in bar two); rolling deep house (a softer hat on the 10th division); deep tech
 * house (a second snare as low ghosts in odd places); breakbeat techno (the kick on the one and the bar's last
 * off-beat, an open hat on each snare); skippy broken techno (2-step kicks, the snare on beat 2 with sticks around
 * it); DJ Seinfeld's electro breaks (32nd hat fills in bar four).
 * Each voice has several figures per genre; a new pattern is made ten times and the one furthest from the
 * pattern playing kept (tk_gen_voice), so every press is a new idea, not a mutation. */

#define HV(b, r) ((b) + tk_rr((r) + 1u))           /* a velocity with life in it */

static const uint8_t BEATS[4] = {0, 4, 8, 12}, BACK[2] = {4, 12};

static void four_floor(tk_dtrk_t *t)
{
    uint32_t b, i;
    for (b = 0; b < 2u; b++)
        for (i = 0; i < 4u; i++)                    /* ENERGY below 12 o'clock: beat 1 stays, then 3, then 2 and 4 */
            tk_hit(t, b * 16u + BEATS[i], i ? 114u : 124u, i == 0 ? 0u : i == 2 ? 64u : 128u, 255u, 0);
}

/* ELECTRO and BREAKS: the kick and the snare are one figure (bar one, bar two) */
typedef struct {
    uint8_t k[2][6], s[2][6], g[2][4];              /* kick, main snare, ghost snares (255 ends) */
} kfig_t;
static const kfig_t ELECTRO_FIG[5] = {
    {{{0, 6, 10, 255}, {0, 6, 10, 13, 255}}, {{4, 12, 255}, {4, 12, 15, 255}}, {{255}, {255}}},     /* Future Music's */
    {{{0, 3, 10, 255}, {0, 3, 7, 10, 255}}, {{4, 12, 255}, {4, 12, 255}}, {{14, 255}, {255}}},
    {{{0, 7, 10, 255}, {0, 7, 11, 14, 255}}, {{4, 12, 255}, {4, 12, 15, 255}}, {{255}, {255}}},
    {{{0, 6, 11, 255}, {0, 2, 6, 11, 255}}, {{4, 12, 255}, {4, 12, 255}}, {{9, 255}, {9, 15, 255}}},
    {{{0, 10, 13, 255}, {0, 3, 10, 255}}, {{4, 12, 255}, {4, 12, 14, 255}}, {{255}, {7, 255}}},
};
static const kfig_t BREAK_FIG[8] = {
    {{{0, 2, 10, 11, 255}, {0, 2, 10, 255}}, {{4, 12, 255}, {4, 12, 255}}, {{7, 9, 15, 255}, {7, 9, 14, 255}}},   /* Amen */
    {{{0, 2, 10, 13, 255}, {0, 2, 6, 10, 13}}, {{4, 12, 255}, {4, 12, 255}}, {{7, 9, 15, 255}, {7, 11, 15, 255}}},/* Funky Drummer */
    {{{0, 10, 255}, {0, 10, 255}}, {{4, 12, 255}, {4, 12, 255}}, {{6, 14, 255}, {6, 11, 14, 255}}},              /* broken: 1 and 3.5 */
    {{{0, 7, 10, 255}, {0, 7, 255}}, {{8, 255}, {8, 255}}, {{3, 13, 15, 255}, {3, 11, 14, 255}}},               /* half-time */
    {{{0, 6, 10, 255}, {0, 3, 6, 10, 255}}, {{4, 12, 255}, {4, 12, 15, 255}}, {{9, 255}, {9, 255}}},             /* hot pants-ish */
    {{{0, 3, 8, 11, 255}, {0, 3, 8, 255}}, {{4, 12, 255}, {4, 14, 255}}, {{7, 10, 255}, {6, 10, 255}}},         /* rolling breaks */
    {{{0, 14, 255}, {0, 10, 14, 255}}, {{4, 12, 255}, {4, 12, 255}}, {{7, 9, 255}, {9, 11, 15, 255}}},          /* breakbeat techno: 1 and the last off-beat */
    {{{0, 7, 10, 255}, {0, 10, 11, 255}}, {{4, 255}, {4, 255}}, {{3, 5, 255}, {5, 13, 255}}},                   /* skippy 2-step: snare on 2, sticks round it */
};
static const kfig_t *fig_of(const tk_pat_t *p)
{
    return p->style == ST_ELECTRO ? &ELECTRO_FIG[p->var % 5u] : &BREAK_FIG[p->var % 8u];
}

static void gen_kick(const tk_pat_t *p, tk_dtrk_t *t, uint32_t st)
{
    uint32_t b, i;
    tk_clear(t);
    if (st == ST_ELECTRO || st == ST_BREAKS) {
        const kfig_t *f = fig_of(p);
        for (b = 0; b < 2u; b++)
            for (i = 0; i < 6u && f->k[b][i] != 255u; i++) {
                uint32_t s = f->k[b][i];
                tk_hit(t, b * 16u + s, st == ST_ELECTRO ? (s ? HV(98u, 18u) : HV(116u, 11u)) : (s ? HV(96u, 20u) : 124u),
                       s == 0u ? 0u : i == 1u ? 64u : 120u + i * 25u, 255u, 0);
            }
        return;
    }
    four_floor(t);
    switch (st) {
    case ST_PEAK:                                   /* the rumble: ghost kicks pushing bar two */
        switch (tk_rr(4u)) {
        case 0: tk_hit(t, 23, 52, 190, 230, 0); tk_hit(t, 30, 60, 200, 230, 0); break;
        case 1: tk_hit(t, 18, 48, 190, 230, 0); tk_hit(t, 27, 56, 200, 230, 0); break;
        case 2: tk_hit(t, 31, 64, 180, 255, 0); break;
        default: tk_hit(t, 14, 44, 210, 200, 0); tk_hit(t, 26, 52, 200, 220, 0); break;
        }
        break;
    case ST_HYPNO:
        if (tk_chance(45)) tk_hit(t, tk_chance(50) ? 31u : 15u, 50, 215, 220, 0);
        break;
    case ST_DUB:
        if (tk_chance(25)) tk_hit(t, 30, 46, 220, 200, 0);
        break;
    case ST_MINIMAL:                                /* a late ghost or two: where minimal gets its swing */
        if (tk_chance(60)) tk_hit(t, tk_pick((const uint8_t[]){3, 7, 11, 19, 27}, 5u), 40u + tk_rr(15u), 200, 200, 0);
        break;
    case ST_HOUSE:                                  /* the off-beat kick that pushes bar two (New York / New Jersey) */
        if (tk_chance(65)) tk_hit(t, tk_pick((const uint8_t[]){30, 22, 26}, 3u), 92, 170, 230, 0);
        break;
    default: break;
    }
}

/* HATS: a small grammar, so a new pattern is a new idea: where the closed hats go (all 16ths, the "e" and the "a",
 * only the "a", dotted 8ths, around the off-beat, none), where the open hat goes (every off-beat, the "a" of 2 and
 * 4, the bar's last 16th, none), and how it accents. Each genre allows its own choices */
enum { HC_ALL, HC_EA, HC_A, HC_E, HC_DOT, HC_NOOFF, HC_NONE };
enum { HO_OFF, HO_NONE, HO_A24, HO_END };
static int hc_on(uint32_t m, uint32_t s)
{
    uint32_t q = s & 3u;
    switch (m) {
    case HC_ALL: return 1;
    case HC_EA: return q == 1u || q == 3u;
    case HC_A: return q == 3u;
    case HC_E: return q == 1u;
    case HC_DOT: return (s % 3u) == 0u;
    case HC_NOOFF: return q != 2u;
    default: return 0;
    }
}
static int ho_on(uint32_t m, uint32_t s)
{
    switch (m) {
    case HO_OFF: return (s & 3u) == 2u;
    case HO_A24: return (s & 7u) == 7u;
    case HO_END: return (s & 15u) == 15u || (s & 15u) == 10u;
    default: return 0;
    }
}
static void gen_hh1(const tk_pat_t *p, tk_dtrk_t *t, uint32_t st)
{
    static const uint8_t C[TK_NSTYLE][4] = {
        {HC_ALL, HC_EA, HC_DOT, HC_NOOFF}, {HC_ALL, HC_EA, HC_A, HC_NONE}, {HC_NONE, HC_E, HC_A, HC_NONE},
        {HC_NONE, HC_A, HC_E, HC_DOT}, {HC_ALL, HC_ALL, HC_DOT, HC_NOOFF}, {HC_A, HC_EA, HC_E, HC_NOOFF},
        {HC_ALL, HC_NOOFF, HC_EA, HC_ALL}, {HC_A, HC_EA, HC_A, HC_NOOFF}};
    static const uint8_t O[TK_NSTYLE][3] = {
        {HO_OFF, HO_OFF, HO_A24}, {HO_OFF, HO_OFF, HO_END}, {HO_NONE, HO_OFF, HO_NONE}, {HO_OFF, HO_NONE, HO_A24},
        {HO_NONE, HO_END, HO_NONE}, {HO_OFF, HO_OFF, HO_OFF}, {HO_NONE, HO_A24, HO_END}, {HO_OFF, HO_OFF, HO_OFF}};
    uint32_t s, cm = C[st][tk_rr(4u)], om = O[st][tk_rr(3u)], acc = tk_rr(3u);
    int machine = st == ST_ELECTRO, soft = st == ST_DUB || st == ST_MINIMAL;
    tk_clear(t);
    for (s = 0; s < TK_DMAX; s++) {
        uint32_t q = s & 3u, off8 = q == 2u;
        if (ho_on(om, s))
            tk_hit(t, s, machine ? HV(96u, 20u) : soft ? HV(80u, 18u) : HV(100u, 16u), off8 ? 0u : 70u, 255u, DF_OPEN);
        else if (om == HO_NONE && off8 && st != ST_ELECTRO && st != ST_BREAKS)
            tk_hit(t, s, soft ? HV(80u, 16u) : HV(96u, 14u), 0u, 255u, 0u);   /* no open hat: the off-beat closed */
        else if (hc_on(cm, s)) {
            uint32_t accented = acc == 0u ? off8 : acc == 1u ? q == 0u : (s % 3u) == 0u, v;
            if (machine)
                v = accented ? HV(100u, 18u) : HV(58u, 22u);   /* the 808's accent, with the hand on the fader */
            else
                v = accented ? HV(74u, 16u) : soft ? HV(30u, 14u) : HV(42u, 24u);
            tk_hit(t, s, v, accented ? 60u : q == 0u ? 150u : 110u + tk_rr(90u), soft ? 200u : 255u, 0u);
        }
    }
    switch (st) {                                   /* each genre's own touch on top */
    case ST_PEAK:                                   /* dark techno rumble: closed hats around the off-beat, <= 70% */
        if (cm == HC_NONE)
            for (s = 0; s < TK_DMAX; s++)
                if ((s & 3u) == 1u || (s & 3u) == 3u)
                    tk_hit(t, s, HV(56u, 30u), 120u + tk_rr(60u), 230u, 0u);
        break;
    case ST_HOUSE:                                  /* a softer hat on the 10th division; a double hit in bar two */
        tk_hit(t, 9, 40, 130, 230, 0), tk_hit(t, 25, 44, 130, 230, 0);
        if (tk_chance(60))
            tk_hit(t, 27, HV(84u, 12u), 140, 240, DF_OPEN);
        break;
    case ST_BREAKS:                                 /* an open hat on each snare, softer, a couple more */
        if (om == HO_NONE)
            for (s = 0; s < 32u; s++)
                if (p->d[V_SNARE].s[s].vel && p->d[V_SNARE].s[s].prio < 100u)
                    tk_hit(t, s, HV(54u, 10u), 70u, 240u, DF_OPEN);
        break;
    default: break;
    }
}

/* HAT 2 (closed 49 / open 51): the ride, the shaker, the cymbal layer, from its own grammar */
enum { R_RIDE8, R_RIDEOFF, R_SHAKE_EA, R_SHAKE_SOFT, R_CLICKS, R_CRASH, R_TAMB, R_NONE, R_BRUSH };
static void gen_hh2(tk_dtrk_t *t, uint32_t st)
{
    static const uint8_t K[TK_NSTYLE][4] = {
        {R_SHAKE_EA, R_SHAKE_SOFT, R_RIDEOFF, R_CLICKS}, {R_RIDE8, R_RIDEOFF, R_TAMB, R_CLICKS},
        {R_SHAKE_SOFT, R_NONE, R_RIDEOFF, R_SHAKE_SOFT}, {R_CLICKS, R_BRUSH, R_RIDEOFF, R_BRUSH},
        {R_CRASH, R_RIDEOFF, R_NONE, R_CLICKS}, {R_SHAKE_EA, R_TAMB, R_SHAKE_SOFT, R_SHAKE_EA},
        {R_RIDE8, R_RIDEOFF, R_CRASH, R_TAMB}, {R_SHAKE_EA, R_TAMB, R_RIDE8, R_SHAKE_EA}};
    uint32_t s, k = K[st][tk_rr(4u)];
    tk_clear(t);
    switch (k) {
    case R_RIDE8:                                   /* 8ths, every second hit shorter and quieter */
        for (s = 0; s < TK_DMAX; s += 2u)
            tk_hit(t, s, (s & 2u) ? HV(96u, 12u) : HV(56u, 12u), (s & 2u) ? 80u : 150u, 255u, (s & 2u) ? DF_OPEN : 0u);
        break;
    case R_RIDEOFF:
        for (s = 2; s < TK_DMAX; s += 4u)
            tk_hit(t, s, HV(76u, 16u), 90u, 255u, DF_OPEN);
        break;
    case R_SHAKE_EA:                                /* 16ths, the "e" and the "a" pushed */
        for (s = 0; s < TK_DMAX; s++)
            tk_hit(t, s, (s & 1u) ? HV(64u, 16u) : HV(34u, 12u), (s & 1u) ? 70u : 150u + tk_rr(40u), 255u, 0u);
        break;
    case R_SHAKE_SOFT:
        for (s = 0; s < TK_DMAX; s++)
            tk_hit(t, s, (s & 1u) ? HV(30u, 8u) : HV(44u, 10u), (s & 1u) ? 170u : 110u, 255u, 0u);
        break;
    case R_CLICKS:                                  /* 3, 5 or 7 over 16 */
        tk_euclid(t, tk_pick((const uint8_t[]){3, 5, 7}, 3u), 16u, tk_rr(16u), 64u, 90u);
        break;
    case R_CRASH: tk_hit(t, 0, 100, 90, 255, DF_OPEN); break;
    case R_BRUSH:                                   /* sub-zero: a brushy ghost on the 8th division, a soft off-beat */
        for (s = 0; s < TK_DMAX; s++)
            if ((s & 15u) == 7u) tk_hit(t, s, HV(40u, 10u), 120u, 240u, 0u);
            else if ((s & 3u) == 2u && tk_chance(40)) tk_hit(t, s, HV(30u, 10u), 190u, 200u, 0u);
        break;
    case R_TAMB:                                    /* the off-beat 8ths with ghost 16ths */
        for (s = 0; s < TK_DMAX; s++)
            if ((s & 3u) == 2u) tk_hit(t, s, HV(70u, 16u), 100u, 240u, 0u);
            else if ((s & 1u) && tk_chance(50)) tk_hit(t, s, HV(34u, 12u), 190u, 200u, 0u);
        break;
    default: break;
    }
}

static void gen_clap(const tk_pat_t *p, tk_dtrk_t *t, uint32_t st)
{
    uint32_t fig = tk_rr(3u);
    tk_clear(t);
    switch (st) {
    case ST_HYPNO:                                  /* rare: the 4 of bar two, off-beat dry ones, or on every beat */
        if (fig == 0u) tk_hit(t, 28, 84, 120, 220, 0);
        else if (fig == 1u) tk_hit(t, 14, 70, 160, 200, 0), tk_hit(t, 30, 74, 160, 200, 0);
        else tk_bars(t, BEATS, 4, HV(62u, 12u), 110, 230, 0);       /* Phase Fatale: a soft clap on all four */
        break;
    case ST_PEAK:                                   /* no bright clap on every 2 and 4 (the EDM tell): */
        if (fig == 0u) {                            /* dark Berlin: the second kick only, a turnaround at the end */
            tk_hit(t, 4, HV(88u, 12u), 40, 255, 0);
            tk_hit(t, 20, HV(80u, 12u), 60, 255, 0);
            tk_hit(t, 30, HV(58u, 10u), 170, 220, 0);
        } else if (fig == 1u) {                     /* one clap, on bar two's fourth beat, under the kick */
            tk_hit(t, 28, HV(80u, 12u), 70, 255, 0);
            tk_hit(t, 13, HV(44u, 12u), 190, 200, 0);
        } else                                      /* the backbeat as a dull layer under the kick, it comes late */
            tk_bars(t, BACK, 2, HV(64u, 12u), 110, 240, 0);
        break;
    case ST_DUB: tk_bars(t, BACK, 2, HV(66u, 12u), 40, 240, 0); break;
    case ST_MINIMAL:
        if (fig == 2u) tk_hit(t, 12, 70, 60, 240, 0), tk_hit(t, 28, 70, 60, 240, 0);
        else tk_bars(t, BACK, 2, HV(76u, 14u), 50, 240, 0);
        break;
    case ST_ELECTRO: tk_bars(t, BACK, 2, HV(86u, 20u), 30, 255, 0); break;   /* the 808 clap under the snare */
    case ST_HOUSE:
        tk_bars(t, BACK, 2, HV(108u, 12u), 10, 255, 0);
        if (fig != 2u) tk_hit(t, fig ? 31u : 15u, 60, 170, 200, 0);
        break;
    default: {                                      /* BREAKS: the clap doubles a main snare */
        const kfig_t *f = fig_of(p);
        tk_hit(t, 16u + f->s[1][f->s[1][1] != 255u ? 1u : 0u], 96, 60, 230, 0);
        break;
    }
    }
}

static void gen_snare(const tk_pat_t *p, tk_dtrk_t *t, uint32_t st)
{
    uint32_t i, b, fig = tk_rr(3u);
    tk_clear(t);
    switch (st) {
    case ST_ELECTRO:
    case ST_BREAKS: {
        const kfig_t *f = fig_of(p);
        for (b = 0; b < 2u; b++) {
            for (i = 0; i < 6u && f->s[b][i] != 255u; i++)
                tk_hit(t, b * 16u + f->s[b][i], st == ST_ELECTRO ? HV(104u, 18u) : HV(112u, 14u), i < 2u ? 0u : 90u, 255u, 0);
            for (i = 0; i < 4u && f->g[b][i] != 255u; i++)
                tk_hit(t, b * 16u + f->g[b][i], st == ST_ELECTRO ? HV(56u, 26u) : HV(40u, 34u), 110u + i * 35u,
                       st == ST_ELECTRO ? 255u : 200u, 0);
        }
        if (st == ST_BREAKS && fig == 0u)           /* a roll into the one */
            tk_hit(t, 30, 64, 170, 220, 1), tk_hit(t, 31, 80, 180, 220, 1);
        return;
    }
    case ST_PEAK:                                   /* a subtle snare answering the clap, or sticks: ghosts in odd
                                                     * places, never a build-up roll */
        if (fig == 0u) {
            static const uint8_t SK[5] = {7, 13, 19, 26, 31};
            for (i = 0; i < 5u; i++)
                if (i < 2u || tk_chance(60))
                    tk_hit(t, SK[i], HV(34u, 22u), 130u + i * 25u, 200u, 0);
        } else
            tk_hit(t, 28, 62, 120, 230, 0), tk_hit(t, fig == 1u ? 7u : 23u, 44, 190, 200, 0);
        return;
    case ST_DUB: tk_bars(t, BACK, 2, HV(54u, 10u), 60, 230, 0); return;   /* the 808 snare the clap doubles */
    case ST_HOUSE: {                                /* a rim answering the clap off the beats */
        static const uint8_t R[3][3] = {{3, 10, 14}, {6, 11, 255}, {7, 14, 255}};
        const uint8_t *r = R[fig];
        for (i = 0; i < 3u && r[i] != 255u; i++)
            tk_bars(t, &r[i], 1, HV(58u, 24u), 90u + i * 35u, 210u, 0);
        return;
    }
    case ST_HYPNO:
        if (fig == 0u) {                            /* Phase Fatale: the 5th, 8th, 10th, 13th and 16th 16ths */
            static const uint8_t PF[5] = {4, 7, 9, 12, 15};
            for (i = 0; i < 5u; i++)
                tk_bars(t, &PF[i], 1, i == 0u || i == 3u ? HV(70u, 12u) : HV(46u, 16u), 90u + i * 30u, 230u, 0);
            return;
        }
        break;
    case ST_MINIMAL:
        if (fig == 0u) {                            /* sub-zero: the 808 on 2 and 4, a ghost just before each bar */
            tk_bars(t, BACK, 2, HV(80u, 12u), 40, 250, 0);
            tk_hit(t, 15, 40, 170, 220, 0), tk_hit(t, 31, 44, 170, 220, 0);
            return;
        }
        break;
    default:
        break;
    }
    {                                               /* HYPNO, MINIMAL otherwise: a rimshot ghost or two, late */
        static const uint8_t GH[5] = {7, 15, 9, 14, 11};
        for (i = 0; i < 1u + tk_rr(3u); i++)
            tk_hit(t, (i & 1u) * 16u + GH[tk_rr(5u)], HV(40u, 30u), 140u + tk_rr(90u), 150u + tk_rr(80u), 0);
    }
}

/* DRUM 1 (low), DRUM 2 (high), MULTI (metal / cowbell / clave): the percussion that makes the genre */
static void gen_perc(const tk_pat_t *p, tk_dtrk_t *t, uint32_t v, uint32_t st)
{
    uint32_t i, k, n, fig = tk_rr(3u);
    tk_clear(t);
    switch (st) {
    case ST_HYPNO: {                                /* polymeter: its own loop length, euclid on it */
        if (v == V_DRUM2 && fig == 0u && p->d[V_DRUM1].len == TK_DMAX) {
            for (i = 0; i < 16u; i++)               /* the conga answers: bar 1's low hits, a 16th later in bar 2 */
                if (p->d[V_DRUM1].s[i].vel)
                    tk_hit(t, 16u + ((i + 1u) & 15u), HV(84u, 24u), 70u + i * 8u, 230u, 0);
            for (i = 16u; i < 32u; i++)
                if (t->s[i].vel)
                    return;
        }
        static const uint8_t LENS[8] = {12, 6, 5, 7, 9, 10, 14, 3};
        n = tk_pick(LENS, 8u);
        k = 1u + tk_rr(n / 2u + 1u);
        tk_euclid(t, k, n, tk_rr(n), v == V_MULTI ? 84u : 98u, v == V_DRUM1 ? 70u : 50u);
        break;
    }
    case ST_PEAK:                                   /* toms rolling in 16ths (filtered), a metal hit on the "a" */
        if (fig == 0u && v == V_DRUM1) {            /* dark Berlin: the low tom as a second kick, 7th and 15th */
            tk_bars(t, (const uint8_t[]){6u}, 1, HV(96u, 14u), 60u, 255u, 0);
            tk_bars(t, (const uint8_t[]){14u}, 1, HV(90u, 14u), 90u, 255u, 0);
            tk_hit(t, 30, 100, 150, 230, 0);        /* the end of the loop varies it */
            break;
        }
        if (fig == 0u && v == V_MULTI) {            /* the noise stab: the third kick, before the fourth every other bar */
            tk_bars(t, (const uint8_t[]){8u}, 1, HV(88u, 16u), 50u, 255u, 0);
            tk_hit(t, 27, 74, 140, 230, 0);
            break;
        }
        if (v == V_MULTI) {
            tk_bars(t, (const uint8_t[]){fig == 0u ? 3u : fig == 1u ? 7u : 11u}, 1, HV(80u, 20u), 60u, 230u, 0);
            if (fig) tk_bars(t, (const uint8_t[]){15u}, 1, HV(64u, 16u), 150u, 200u, 0);
        } else
            for (i = 0; i < TK_DMAX; i++)
                if (((i + (v == V_DRUM2 ? 2u : 0u)) % (fig == 0u ? 3u : fig == 1u ? 5u : 6u)) == 0u)
                    tk_hit(t, i, HV(60u, 30u), 80u + tk_rr(150u), 220u, 0);
        break;
    case ST_DUB: {                                  /* a few hits for the delays to throw */
        static const uint8_t D[6] = {3, 6, 10, 11, 14, 7};
        if (fig == 0u && v == V_MULTI) {            /* the four-hit loop, two on off-beat 16ths */
            static const uint8_t L4[3][4] = {{0, 3, 6, 11}, {2, 5, 8, 13}, {1, 4, 10, 14}};
            const uint8_t *l = L4[tk_rr(3u)];
            for (i = 0; i < 4u; i++)
                tk_bars(t, &l[i], 1, HV(74u, 20u), 40u + i * 35u, 235u, 0);
            break;
        }
        for (i = 0; i < 1u + tk_rr(3u); i++)
            tk_hit(t, (tk_rr(2u) ? 16u : 0u) + tk_pick(D, 6u), HV(80u, 30u), i ? 90u + i * 30u : 30u, 230u, 0);
        break;
    }
    case ST_MINIMAL:                                /* clicks: euclid 3 / 5 over 16, or a single late blip */
        if (v == V_MULTI && fig == 1u) {            /* minimal house: glitch percussion mirroring the off-beat hat */
            for (i = 2; i < 32u; i += 4u)
                tk_hit(t, i, HV(60u, 24u), 60u + (i & 8u) * 10u, 220u, 0);
            break;
        }
        if (fig == 2u)
            tk_bars(t, (const uint8_t[]){(uint8_t)(3u + tk_rr(12u))}, 1, 80u, 60u, 230u, 0);
        else
            tk_euclid(t, fig ? 5u : 3u, 16u, tk_rr(16u), 86u, 80u);
        break;
    case ST_ELECTRO: {                              /* 808 congas and the cowbell, syncopated, machine-flat */
        static const uint8_t C[8] = {2, 3, 6, 9, 11, 13, 14, 7};
        for (i = 0; i < 2u + tk_rr(3u); i++)
            tk_bars(t, &C[tk_rr(8u)], 1, v == V_MULTI ? HV(84u, 26u) : HV(90u, 24u), 40u + i * 30u, 240u, 0);
        break;
    }
    case ST_HOUSE:                                  /* congas low / high, a clave (3-2 or 2-3) on MULTI */
        if (v == V_MULTI) {
            static const uint8_t CL[2][5] = {{0, 3, 6, 10, 12}, {2, 4, 8, 11, 14}};
            const uint8_t *c = CL[fig & 1u];
            for (i = 0; i < 5u; i++)
                if (i < 3u || tk_chance(70))
                    tk_bars(t, &c[i], 1, HV(80u, 20u), 70u + i * 30u, 230u, 0);
        } else {
            static const uint8_t LO[3][3] = {{7, 10, 15}, {6, 14, 255}, {3, 10, 11}};
            static const uint8_t HI[3][5] = {{3, 6, 11, 12, 14}, {2, 5, 9, 13, 255}, {1, 6, 8, 14, 15}};
            const uint8_t *a = v == V_DRUM1 ? LO[fig] : HI[tk_rr(3u)];
            n = v == V_DRUM1 ? 3u : 5u;
            for (i = 0; i < n; i++)
                if (a[i] != 255u && (i < 2u || tk_chance(75)))
                    tk_bars(t, &a[i], 1, HV(78u, 36u), (v == V_DRUM1 ? 60u : 80u) + i * 28u, 225u, 0);
        }
        break;
    default:                                        /* BREAKS: skippy off-beat percussion, a tom run into the phrase */
        if (v == V_MULTI) {
            static const uint8_t SK[3][3] = {{3, 11, 255}, {6, 14, 255}, {2, 7, 13}};
            for (i = 0; i < 3u && SK[fig][i] != 255u; i++)
                tk_bars(t, &SK[fig][i], 1, HV(80u, 26u), 90u + i * 40u, 220u, 0);
        } else {
            static const uint8_t TM[5] = {5, 8, 11, 13, 14};
            for (i = 0; i < 1u + tk_rr(3u); i++)
                tk_hit(t, 16u + TM[tk_rr(5u)] - (v == V_DRUM2 ? 1u : 0u), HV(92u, 26u), 80u + i * 40u, 220u, 0);
            if (fig == 0u)
                tk_hit(t, v == V_DRUM2 ? 28u : 30u, 110, 150, 255, 0), tk_hit(t, v == V_DRUM2 ? 29u : 31u, 104, 160, 255, 0);
        }
        break;
    }
}

/* how different two tracks are: hits in one but not the other count most, velocity a little */
static uint32_t trk_dist(const tk_dtrk_t *a, const tk_dtrk_t *b)
{
    uint32_t s, d = 0;
    for (s = 0; s < TK_DMAX; s++) {
        uint32_t x = a->s[s].vel ? 1u : 0u, y = b->s[s].vel ? 1u : 0u;
        if (x != y)
            d += 8u;
        else if (x)
            d += (uint32_t)(a->s[s].vel > b->s[s].vel ? a->s[s].vel - b->s[s].vel : b->s[s].vel - a->s[s].vel) / 24u +
                 ((a->s[s].flag ^ b->s[s].flag) ? 3u : 0u);
    }
    if (a->len != b->len)
        d += 20u;
    return d;
}

static void gen_one(tk_pat_t *p, uint32_t v, tk_dtrk_t *t)
{
    uint32_t st = p->style;
    switch (v) {
    case V_KICK: gen_kick(p, t, st); break;
    case V_HH1: gen_hh1(p, t, st); break;
    case V_HH2: gen_hh2(t, st); break;
    case V_CLAP: gen_clap(p, t, st); break;
    case V_SNARE: gen_snare(p, t, st); break;
    default: gen_perc(p, t, v, st); break;
    }
}

/* bars 3 and 4 (64 steps): the phrase's answer. The core (priority up to 100) repeats; what decorates it comes from
 * a second take, so the four bars say one thing and answer it, as a track's phrase does */
static void phrase_answer(tk_dtrk_t *t, const tk_dtrk_t *alt)
{
    uint32_t s;
    if (t->len < TK_DMAX)
        return;                                     /* (a polymeter loop: its own length rules) */
    for (s = 32u; s < TK_DMAX; s++) {
        const tk_dstep_t *a = &t->s[s - 32u], *b = &alt->s[s - 32u];
        if (a->vel && a->prio <= 100u)
            t->s[s] = *a;
        else if (b->vel && b->prio > 100u)
            t->s[s] = *b;
        else
            t->s[s].vel = t->s[s].prio = t->s[s].prob = t->s[s].flag = 0;
    }
}

/* ------------------------------------------------------------------ the groove library
 * grooves.txt: 50 two-bar grids transcribed from Attack Magazine's Beat Dissected articles (the step-sequencer
 * pictures, read one by one), mapped to the DRM1's voices. A groove gives some voices; the generator makes the rest.
 * What the grids taught, and how a groove is laid:
 *   - bar 2 is bar 1 with one to three hits moved or added (the answer): those hits get a priority above 100, so
 *     ENERGY brings them in after the core;
 *   - ghosts sit the 16th before or after a main hit: soft, and the last thing ENERGY adds;
 *   - bars 3 and 4 repeat bars 1 and 2, and the last beat of bar 4 takes a fill from a second take (fills grow
 *     over the phrase, as in the Silent Servant and dark Berlin grids). */
#include "tk_lib.inc"

static int tk_groove_last = -1;                     /* the groove the last NEW DRUMS laid whole (-1: generated) */
static int8_t lib_recent[4] = {-1, -1, -1, -1};      /* the last grooves laid: none of them comes back too soon */
static uint8_t lib_ri;
static int lib_trio_last = -1;                      /* electro/breaks: the last kick-snare-clap groove */

static int lib_fits(uint32_t g, uint32_t st) { return (TK_GROOVE[g].styles >> st) & 1u; }
static int lib_has(uint32_t g, uint32_t v)
{
    uint32_t i;
    for (i = 0; i < TK_GROOVE[g].n; i++)
        if (TK_LENT[TK_GROOVE[g].first + i].v == v)
            return 1;
    return 0;
}
/* a random groove of this style with voice v (any voice if v >= TK_NV), none of those in `ex`; -1 if none */
#define LIB_BIT(g) ((uint64_t)1u << (g))
static int lib_ok(uint32_t g, uint32_t st, uint32_t v, uint64_t ex)
{
    return lib_fits(g, st) && (v >= TK_NV || lib_has(g, v)) && !(ex & LIB_BIT(g));
}
static int lib_pick(uint32_t st, uint32_t v, uint64_t ex)
{
    uint32_t g, n = 0, k;
    for (g = 0; g < TK_NGROOVE; g++)
        n += (uint32_t)lib_ok(g, st, v, ex);
    if (!n)
        return -1;
    k = tk_rr(n);
    for (g = 0; g < TK_NGROOVE; g++)
        if (lib_ok(g, st, v, ex) && !k--)
            return (int)g;
    return -1;
}
static uint32_t lib_st;                             /* the style the grooves are laid for */
static void lib_voice(uint32_t g, uint32_t v, tk_dtrk_t *t)
{
    const tk_groove_t *gr = &TK_GROOVE[g];
    uint32_t i, b, s, u[2] = {0, 0};
    tk_clear(t);
    for (i = 0; i < gr->n; i++) {
        const tk_lent_t *e = &TK_LENT[gr->first + i];
        if (e->v == v)
            u[0] |= e->b[0], u[1] |= e->b[1];
    }
    for (s = 0; s < 16u; s++)                       /* in time order, so the first hits are the core */
        for (b = 0; b < 2u; b++)
            for (i = 0; i < gr->n; i++) {
                const tk_lent_t *e = &TK_LENT[gr->first + i];
                uint32_t vel, prio, prob, both, fl = 0;
                if (e->v != v || !((e->b[b] >> s) & 1u))
                    continue;
                both = (u[b ^ 1u] >> s) & 1u;
                if (e->fl & LF_GHOST) {
                    vel = HV(40u, 22u);
                    prio = 150u + (s * 7u) % 90u;
                    prob = 190u + tk_rr(50u);
                } else {
                    vel = v == V_HH1 || v == V_HH2 ? ((s & 3u) == 2u ? HV(100u, 14u) : HV(86u, 14u)) :
                          v == V_KICK ? (s == 0u ? 124u : (s & 3u) ? HV(104u, 12u) : HV(114u, 8u)) : HV(102u, 16u);
                    if (v == V_KICK && s == 0u)
                        prio = 0;                   /* the one: the last thing ENERGY takes away */
                    else if (v == V_KICK && (s & 3u) == 0u && both)
                        prio = s == 8u ? 64u : 128u;    /* as four_floor: beat 3 next, then 2 and 4 */
                    else
                        prio = both ? 12u + (s * 5u) % 84u : 108u + (s * 9u) % 40u;
                    prob = both ? 255u : 236u;
                }
                if (e->fl & LF_OPEN)
                    fl |= DF_OPEN;
                if (e->fl & LF_RAT)
                    fl |= 1u;
                if ((v == V_CLAP || v == V_SNARE) && !(e->fl & LF_GHOST) && (s == 4u || s == 12u) &&
                    (lib_st == ST_PEAK || lib_st == ST_HYPNO || lib_st == ST_MINIMAL || lib_st == ST_DUB ||
                     lib_st == ST_GROOVE || lib_st == ST_DEEP)) {
                    /* techno: the backbeat is a dull layer under the kick, never the bright clap on 2 and 4 of
                     * commercial techno, and it comes in late with ENERGY */
                    if (lib_st == ST_GROOVE || lib_st == ST_DEEP)
                        vel = HV(78u, 14u);         /* (groove and deep keep their backbeat, softer) */
                    else
                        vel = HV(66u, 14u), prio = prio < 96u ? 96u + (s * 3u) % 30u : prio;
                }
                tk_hit(t, b * 16u + s, vel, prio, prob, fl);
            }
}
/* bars 3 and 4: bars 1 and 2 again, and the last beat of bar 4 a fill from the second take */
static void lib_phrase(tk_dtrk_t *t, const tk_dtrk_t *alt)
{
    uint32_t s;
    for (s = 0; s < 32u; s++)
        t->s[32u + s] = t->s[s];
    for (s = 60u; s < 64u; s++)
        if (alt->s[s].vel && alt->s[s].prio > 100u && !t->s[s].vel)
            t->s[s] = alt->s[s];
}

/* a new figure for voice v: made ten times, the one furthest from what plays now kept. In electro and breaks the
 * kick and the snare are one figure: a new one of either is a new figure for both (the clap follows), and bar 4
 * takes a second figure's bar (a break's 4-bar phrase) */
/* HYPNO, PEAK, DUB, MINIMAL: the kick is a straight four to the floor, all four bars, nothing between (19 times in
 * 20); the twentieth may keep its ghost kicks or a groove's turnaround kick. Broken kicks belong to electro, breaks
 * and house. The beats keep the groove's velocities and ENERGY order (beat 1, then 3, then 2 and 4). */
static int tk_straight_style(uint32_t st) { return st == ST_HYPNO || st == ST_PEAK || st == ST_DUB || st == ST_MINIMAL || st == ST_GROOVE || st == ST_DEEP; }
static void kick_rule(tk_pat_t *p)
{
    tk_dtrk_t *t = &p->d[V_KICK];
    uint32_t s;
    if (!tk_straight_style(p->style) || (p->style != ST_HYPNO && tk_chance(2)))
        return;                                     /* (HYPNO: always: the pulse is the anchor; the others one time
                                                     * in fifty a kick of their own) */
    for (s = 0; s < TK_DMAX; s++) {
        tk_dstep_t *d = &t->s[s];
        if (s & 3u) {
            d->vel = 0;
            continue;
        }
        if (d->vel < 100u)
            d->vel = (s & 15u) == 0u ? 124u : 114u;
        d->prio = (uint8_t)((s & 15u) == 0u ? 0u : (s & 15u) == 8u ? 64u : 128u);
        d->prob = 255u;
        d->flag = 0;
    }
}

#include "tk_gen_hypno.inc"
#include "tk_gen_groove.inc"
#include "tk_gen_deep.inc"
#include "tk_gen_house.inc"
#include "tk_gen_trip.inc"

static void tk_gen_voice(tk_pat_t *p, uint32_t v, uint32_t seed)
{
    static tk_dtrk_t cand, alt, best;
    uint32_t c, bd = 0, st = p->style;
    tk_seed(seed ^ (v * 0x45D9F3Bu));
    lib_st = st;
    if (st == ST_HYPNO) {                           /* HYPNO: its own loops, the furthest of ten */
        for (c = 0; c < 10u; c++) {
            uint32_t d;
            hy_voice(p, v, &cand);
            d = trk_dist(&cand, &p->d[v]) + tk_rr(8u);
            if (!c || d > bd)
                bd = d, best = cand;
        }
        p->d[v] = best;
        return;
    }
    if (st == ST_TRIP) {                            /* TRIP: its own grammar, the pattern's flavour and loop kept */
        tr_len = p->d[V_KICK].len == 32u ? 32u : 64u;
        for (c = 0; c < 10u; c++) {
            uint32_t d;
            tr_voice(p, v, &cand);
            d = trk_dist(&cand, &p->d[v]) + tk_rr(8u);
            if (!c || d > bd)
                bd = d, best = cand;
        }
        p->d[v] = best;
        return;
    }
    if (st == ST_DEEP) {                            /* DEEP: its own grammar, the pattern's flavour kept */
        for (c = 0; c < 10u; c++) {
            uint32_t d;
            dp_voice(p, v, &cand);
            d = trk_dist(&cand, &p->d[v]) + tk_rr(8u);
            if (!c || d > bd)
                bd = d, best = cand;
        }
        p->d[v] = best;
        return;
    }
    if (st == ST_HOUSE) {                           /* HOUSE: its own grammar, the pattern's flavour kept */
        for (c = 0; c < 10u; c++) {
            uint32_t d;
            hs_voice(p, v, &cand);
            d = trk_dist(&cand, &p->d[v]) + tk_rr(8u);
            if (!c || d > bd)
                bd = d, best = cand;
        }
        p->d[v] = best;
        return;
    }
    if (st == ST_GROOVE) {                          /* GROOVE: its own grammar, the furthest of ten */
        for (c = 0; c < 10u; c++) {
            uint32_t d;
            gr_cell = (uint8_t)tk_rr(6u);
            gr_voice(p, v, &cand);
            d = trk_dist(&cand, &p->d[v]) + tk_rr(8u);
            if (!c || d > bd)
                bd = d, best = cand;
        }
        p->d[v] = best;
        return;
    }
    if ((st == ST_ELECTRO || st == ST_BREAKS) && (v == V_KICK || v == V_SNARE)) {
        static const uint8_t VS[3] = {V_KICK, V_SNARE, V_CLAP};
        static tk_dtrk_t second[3];
        uint32_t n = st == ST_ELECTRO ? 5u : 8u, nv = (p->var + 1u + tk_rr(n - 1u)) % n, k, i;
        int g1 = tk_chance(55) ? lib_pick(st, V_KICK, lib_trio_last >= 0 ? LIB_BIT(lib_trio_last) : 0) : -1;
        int g2 = g1 >= 0 ? lib_pick(st, V_KICK, LIB_BIT(g1)) : -1;
        p->var = (uint8_t)((nv + 1u + tk_rr(n - 1u)) % n);   /* the answer's figure, then the main one */
        for (k = 0; k < 3u; k++)
            if (g2 >= 0 && lib_has((uint32_t)g2, VS[k]))
                lib_voice((uint32_t)g2, VS[k], &second[k]);
            else
                gen_one(p, VS[k], &second[k]);
        p->var = (uint8_t)nv;
        for (k = 0; k < 3u; k++)                    /* a transcribed figure (Cybotron, Miami bass, Bicep ...) or ours */
            if (g1 >= 0 && lib_has((uint32_t)g1, VS[k]))
                lib_voice((uint32_t)g1, VS[k], &p->d[VS[k]]);
            else
                gen_one(p, VS[k], &p->d[VS[k]]);
        if (g1 >= 0)
            lib_trio_last = g1;
        for (k = 0; k < 3u; k++)
            for (i = 0; i < 16u; i++) {
                p->d[VS[k]].s[32u + i] = p->d[VS[k]].s[i];            /* bar 3: bar 1 again */
                p->d[VS[k]].s[48u + i] = second[k].s[16u + i];        /* bar 4: the other figure's turn */
            }
        return;
    }
    for (c = 0; c < 10u; c++) {                    /* ten tries, the furthest kept: half from the groove library */
        uint32_t d;
        int g = (c & 1u) ? lib_pick(st, v, 0) : -1;
        if (g >= 0) {
            lib_voice((uint32_t)g, v, &cand);
            gen_one(p, v, &alt);
            lib_phrase(&cand, &alt);
        } else {
            gen_one(p, v, &cand);
            gen_one(p, v, &alt);
            phrase_answer(&cand, &alt);
        }
        d = trk_dist(&cand, &p->d[v]) + tk_rr(6u);
        if (!c || d > bd)
            bd = d, best = cand;
    }
    if (v == V_HH1 && (st == ST_ELECTRO || st == ST_BREAKS)) {   /* bar four: 32nd-note hat fills */
        uint32_t a = 56u + tk_rr(4u), b = 60u + tk_rr(3u);
        tk_hit(&best, a, 90, 120, 230, 1);
        tk_hit(&best, b, 96, 120, 230, 1);
    }
    p->d[v] = best;
    if (v == V_KICK)
        kick_rule(p);
}
/* NEW DRUMS: often a whole transcribed groove (the voices it gives, as one idea; the generator fills the rest),
 * otherwise each voice on its own. Of four grooves the one furthest from what plays is laid */
static int lib_whole(tk_pat_t *p, uint32_t seed)
{
    static tk_dtrk_t cand, alt;
    uint32_t c, v, bd = 0, n = 0;
    uint64_t ex = 0;
    int g, best = -1, hats;
    tk_seed(seed ^ 0xA77Au);
    if (!tk_chance(60))
        return -1;
    for (g = 0; g < (int)TK_NGROOVE; g++)
        n += (uint32_t)lib_fits((uint32_t)g, p->style);
    for (c = 0; c < 4u && c + 1u < n; c++)          /* (a style with few grooves keeps fewer back) */
        if (lib_recent[(lib_ri + 3u - c) & 3u] >= 0)
            ex |= LIB_BIT(lib_recent[(lib_ri + 3u - c) & 3u]);
    if (tk_groove_last >= 0)
        ex |= LIB_BIT(tk_groove_last);
    for (c = 0; c < 3u; c++) {
        uint32_t d = 0;
        if ((g = lib_pick(p->style, TK_NV, ex)) < 0)
            return -1;
        for (v = 0; v < TK_NV; v++)
            if (lib_has((uint32_t)g, v)) {
                lib_voice((uint32_t)g, v, &cand);
                d += trk_dist(&cand, &p->d[v]);
            }
        if (best < 0 || d > bd)
            bd = d, best = g;
    }
    /* the groove is a starting point, not a loop to repeat: its backbone (kick, snare, clap, closed/open hat) stays,
     * each percussion part stays two times in three (otherwise generated), and one time in three the hats come
     * from another groove of the style */
    hats = tk_chance(35) ? lib_pick(p->style, V_HH1, LIB_BIT(best)) : -1;
    for (v = 0; v < TK_NV; v++) {
        uint32_t src = (uint32_t)best;
        if ((v == V_HH1 || v == V_HH2) && hats >= 0 && lib_has((uint32_t)hats, v))
            src = (uint32_t)hats;
        if (lib_has(src, v) && (v == V_KICK || v == V_SNARE || v == V_CLAP || v == V_HH1 || tk_chance(65))) {
            lib_voice(src, v, &p->d[v]);
            gen_one(p, v, &alt);
            lib_phrase(&p->d[v], &alt);
        } else if ((p->style == ST_ELECTRO || p->style == ST_BREAKS) && (v == V_KICK || v == V_SNARE)) {
            gen_one(p, v, &p->d[v]);                /* (tk_gen_voice would remake the groove's kick with it) */
            gen_one(p, v, &alt);
            phrase_answer(&p->d[v], &alt);
        } else
            tk_gen_voice(p, v, seed + v * 7919u);
    }
    if (p->style == ST_ELECTRO || p->style == ST_BREAKS) /* bar four: 32nd-note hat fills, as the breaks have */
        tk_hit(&p->d[V_HH1], 60u + tk_rr(3u), 92, 120, 230, 1);
    lib_recent[lib_ri++ & 3u] = (int8_t)best;
    lib_ri &= 3u;
    return tk_groove_last = best;
}
static void drums_once0(tk_pat_t *p, uint32_t seed)
{
    uint32_t v;
    lib_st = p->style;
    if (p->style == ST_HYPNO) {                     /* HYPNO: polymetric loops over a steady kick (tk_gen_hypno.inc) */
        tk_seed(seed ^ 0x4859u);
        tk_groove_last = -1;
        hy_drums(p);
        return;
    }
    if (p->style == ST_TRIP) {                      /* TRIP: always its own (tk_gen_trip.inc) */
        tk_seed(seed ^ 0x54524950u);
        tk_groove_last = -1;
        tr_drums(p);
        return;
    }
    if (p->style == ST_DEEP && tk_chance(60)) {     /* DEEP: its own grammar (tk_gen_deep.inc); sometimes a groove */
        tk_seed(seed ^ 0x44454550u);
        tk_groove_last = -1;
        dp_drums(p);
        return;
    }
    if (p->style == ST_HOUSE && tk_chance(90)) {    /* HOUSE: its own grammar (tk_gen_house.inc); sometimes a grid */
        tk_seed(seed ^ 0x484F55u);
        tk_groove_last = -1;
        hs_drums(p);
        return;
    }
    if (p->style == ST_GROOVE && tk_chance(94)) {   /* GROOVE: its own grammar (tk_gen_groove.inc); sometimes a groove */
        tk_seed(seed ^ 0x4752u);
        tk_groove_last = -1;
        gr_drums(p);
        return;
    }
    if (lib_whole(p, seed) >= 0) {
        kick_rule(p);
        return;
    }
    tk_groove_last = -1;
    tk_seed(seed);
    if (p->style == ST_ELECTRO || p->style == ST_BREAKS)
        tk_gen_voice(p, V_KICK, seed);              /* (makes the snare and the clap with it) */
    for (v = 0; v < TK_NV; v++)
        if (!((p->style == ST_ELECTRO || p->style == ST_BREAKS) && (v == V_KICK || v == V_SNARE || v == V_CLAP)))
            tk_gen_voice(p, v, seed + v * 7919u);
    kick_rule(p);
}

static uint32_t tk_pop16(uint32_t x) { uint32_t n = 0; while (x) n += x & 1u, x >>= 1; return n; }
static int tk_hypno_family(uint32_t st) { return st == ST_HYPNO || st == ST_PEAK || st == ST_DUB || st == ST_MINIMAL; }
/* TECHNO LAYERS (PEAK, MINIMAL): what the underground builds a groove from instead of more sounds:
 *   - a Euclidean loop of 3, 5 or 7 16ths on the metal / rim voice over the four: its accent lands somewhere new
 *     every bar, forward motion with nothing added;
 *   - the filtered low-tom groove of Tresor and hypnotic techno: DRUM 1 soft on syncopated 16ths (the e and the a),
 *     rubbery, between the kicks (tune it low and close its decay on the DRM1). */
static void tk_euclid_loop(tk_dtrk_t *t, uint32_t k, uint32_t n, uint32_t rot, uint32_t vel, uint32_t prio0, uint32_t prio)
{
    tk_dtrk_t c;
    uint32_t i, s, first = 1;
    tk_clear(&c);
    for (i = 0; i < n; i++)
        if (((i * k) % n) < k) {                    /* Bjorklund's spacing, the hits as even as n allows */
            uint32_t at = (i + rot) % n;
            tk_hit(&c, at, first ? HV(vel, 12u) : HV(vel - 22u, 16u), first ? prio0 : prio + tk_rr(40u), 235u, 0);
            first = 0;
        }
    tk_clear(t);
    for (s = 0; s < TK_DMAX; s++)
        t->s[s] = c.s[s % n];
    t->len = (uint8_t)n;
}
static void techno_layers(tk_pat_t *p)
{
    uint32_t s;
    if (p->style != ST_PEAK && p->style != ST_MINIMAL)
        return;
    if (tk_chance(55)) {
        static const uint8_t N[4] = {5, 7, 3, 7}, K[4] = {2, 3, 1, 2};
        uint32_t i = tk_rr(4u);
        tk_euclid_loop(&p->d[V_MULTI], K[i], N[i], tk_rr(N[i]), 74u, 60u + tk_rr(40u), 120u);
    }
    if (tk_chance(p->style == ST_PEAK ? 45 : 35)) {
        static const uint8_t TG[4][4] = {{3, 6, 11, 14}, {2, 7, 10, 15}, {3, 9, 14, 99}, {1, 6, 11, 99}};
        uint32_t g = tk_rr(4u), b, i;
        tk_clear(&p->d[V_DRUM1]);
        for (b = 0; b < 4u; b++)
            for (i = 0; i < 4u && TG[g][i] != 99u; i++) {
                s = b * 16u + TG[g][i];
                if (i == 0u || (b & 1u) == 0u || tk_chance(80))
                    tk_hit(&p->d[V_DRUM1], s, HV(58u, 22u), i ? 110u + tk_rr(70u) : 70u + tk_rr(30u), 235u, 0);
            }
    }
}
/* DEEP TECHNO DRUMS (HYPNO, PEAK, MINIMAL, DUB): fewer parts, each with a reason to be there.
 *   - the second kick: DRUM 1 low, one, two or three hits a bar in the gaps before the four (the and or the a of 2
 *     and 4, a push into the one): the kick seems to roll without a rumble under it;
 *   - one part on a loop that is not a bar: 5, 7, 9, 11 or 13 16ths over the four, so the groove takes minutes to
 *     come round;
 *   - then the parts are counted: MINIMAL keeps two or three, the others three, of percussion, second hat, snare and clap. The
 *     low drum and the odd loop stay first, the rest go by lot */
static void techno_deep(tk_pat_t *p)
{
    static const uint8_t LO[8][3] = {{6, 14, 99}, {7, 15, 99}, {14, 99, 99}, {3, 14, 99}, {7, 10, 99}, {6, 11, 14},
                                     {10, 99, 99}, {2, 7, 15}};
    static const uint8_t ODD[5] = {5, 7, 9, 11, 13};
    static const uint8_t PART[6] = {V_DRUM1, V_DRUM2, V_MULTI, V_HH2, V_SNARE, V_CLAP};
    uint32_t st = p->style, keep = st == ST_MINIMAL ? 2u + tk_rr(2u) : 3u, stay = 0, live = 0, i, b, s, n;
    if (!tk_hypno_family(st))
        return;
    if (tk_chance(st == ST_HYPNO ? 35 : 50)) {      /* the second kick */
        const uint8_t *g = LO[tk_rr(8u)];
        uint32_t vel = 76u + tk_rr(18u);
        tk_clear(&p->d[V_DRUM1]);
        for (b = 0; b < 4u; b++)
            for (i = 0; i < 3u && g[i] != 99u; i++)
                tk_hit(&p->d[V_DRUM1], b * 16u + g[i], vel - i * 9u, i ? 80u + i * 35u : 45u, 250u, 0);
        stay |= 1u << V_DRUM1;
    }
    n = 0;                                          /* is there an odd loop already? */
    for (i = 1; i < 4u; i++) {
        const tk_dtrk_t *t = &p->d[PART[i]];
        if (t->len && t->len < 16u && t->len % 4u) {
            for (s = 0; s < t->len; s++)
                n += t->s[s].vel != 0u;
            if (n) {
                stay |= 1u << PART[i];
                break;
            }
        }
    }
    if (!n) {                                       /* no: the high drum or the metal gets one */
        uint32_t v = tk_chance(50) ? V_DRUM2 : V_MULTI, len = ODD[tk_rr(5u)];
        tk_euclid_loop(&p->d[v], 1u + tk_rr(len > 7u ? 3u : 2u), len, tk_rr(len), 74u, 60u + tk_rr(40u), 115u);
        stay |= 1u << v;
    }
    for (i = 0; i < 6u; i++) {
        for (s = 0; s < TK_DMAX && !p->d[PART[i]].s[s].vel; s++)
            ;
        live |= (uint32_t)(s < TK_DMAX) << PART[i];
    }
    while (tk_pop16(live) > keep) {
        i = PART[tk_rr(6u)];
        if (!((live >> i) & 1u) || ((stay >> i) & 1u))
            continue;
        tk_clear(&p->d[i]);
        live &= ~(1u << i);
    }
}
/* IRON (PEAK, HYPNO, now and then MINIMAL): over 70 % energy a voice that rests so far strikes every 16th, hard on a 3, 5
 * or 7 step turn, soft between: the press-shop drive of Tresor and Birmingham. Below that it is not there at all */
static void techno_iron(tk_pat_t *p)
{
    static const uint8_t V[3] = {V_MULTI, V_DRUM2, V_HH2}, CY[4] = {3, 3, 5, 7};
    uint32_t st = p->style, i, s, cy = CY[tk_rr(4u)], off = tk_rr(3u);
    if (!tk_chance(st == ST_PEAK ? 65 : st == ST_HYPNO ? 45 : st == ST_MINIMAL ? 20 : 0))
        return;
    for (i = 0; i < 3u; i++) {
        tk_dtrk_t *t = &p->d[V[i]];
        for (s = 0; s < TK_DMAX && !t->s[s].vel; s++)
            ;
        if (s < TK_DMAX)
            continue;
        tk_clear(t);
        for (s = 0; s < TK_DMAX; s++) {
            uint32_t hard = (s + off) % cy == 0u;
            if (hard || (s & 1u) || cy == 3u)
                tk_hit(t, s, hard ? HV(106u, 16u) : HV(48u, 16u), hard ? 188u + tk_rr(20u) : 214u + tk_rr(36u), 240u, 0);
        }
        return;
    }
}
/* HANDS (HYPNO, now and then PEAK and DUB): the ritual, tribal side of Hypnus (Feral), the bubbling one (Luigi Tozzi): the two
 * drums as two hands on one skin. The low one leans on a half-time figure over the four, the high one answers in its
 * gaps, soft 16ths between; the figure is 12 or 16 long, so against the kick it turns or it stays */
static void techno_hands(tk_pat_t *p)
{
    static const uint16_t LOW[6] = {0x0449u, 0x0491u, 0x0889u, 0x0412u, 0x2449u, 0x1092u};   /* bit s: a low hit on 16th s */
    uint32_t st = p->style, len = tk_chance(45) ? 12u : 16u, f = tk_rr(6u), s, k = 0, h = 0;
    tk_dtrk_t *lo = &p->d[V_DRUM1], *hi = &p->d[V_DRUM2];
    if (!tk_chance(st == ST_HYPNO ? 34 : st == ST_PEAK ? 14 : st == ST_DUB ? 14 : 0))
        return;
    tk_clear(lo), tk_clear(hi);
    tk_clear(&p->d[tk_chance(50) ? V_MULTI : V_HH2]);   /* (two hands take the room of two parts) */
    for (s = 0; s < len; s++) {
        if ((LOW[f] >> s) & 1u) {
            tk_hit(lo, s, (k ? HV(70u, 14u) : HV(88u, 12u)), k ? 60u + k * 22u : 12u, 245u, 0);
            k++;
        } else if (!((LOW[f] >> ((s + 1u) % len)) & 1u) || tk_chance(35)) {   /* (a breath before each low hit) */
            uint32_t loud = h % 3u == 0u;
            tk_hit(hi, s, loud ? HV(72u, 16u) : HV(38u, 16u), loud ? 72u + h * 8u : 128u + tk_rr(70u), 225u, 0);
            h++;
        }
    }
    for (s = len; s < TK_DMAX; s++)
        lo->s[s] = lo->s[s - len], hi->s[s] = hi->s[s - len];
    lo->len = hi->len = (uint8_t)len;
}
static void drums_once(tk_pat_t *p, uint32_t seed)
{
    drums_once0(p, seed);
    if (tk_hypno_family(p->style)) {
        tk_seed(seed ^ 0x7E4Cu);
        techno_layers(p);
        techno_deep(p);
        techno_hands(p);
        techno_iron(p);
    }
}

/* ------------------------------------------------------------------ the set memory
 * A DJ set is hours, not one change: the last TK_HIST patterns (drums, and each synth line) are remembered, and a
 * new one is made twelve times and the take furthest from ALL of them is kept, so in three hours of a pattern every
 * four minutes nothing comes back (tests/takt/set_test.c checks it, style by style). */
#define TK_HIST 48u
typedef struct { uint16_t m[TK_NV][4]; } tk_dfp_t;  /* drum hits per voice, per bar */
static TK_BIG struct {
    tk_dfp_t d[TK_HIST];
    uint8_t mel[2][TK_HIST][TK_MMAX];              /* each line: per step 0 = rest, else pitch code */
    uint8_t dn, di, mn[2], mi[2];
    tk_pat_t cand, best;
} tk_set;

static void dfp_of(const tk_pat_t *p, tk_dfp_t *f)
{
    uint32_t v, s;
    for (v = 0; v < TK_NV; v++)
        for (s = 0; s < 4u; s++)
            f->m[v][s] = 0;
    for (v = 0; v < TK_NV; v++)
        for (s = 0; s < TK_DMAX; s++)
            if (p->d[v].s[s].vel)
                f->m[v][s >> 4] |= (uint16_t)(1u << (s & 15u));
}
/* differing hits; the backbone (kick, snare, clap, hat) counts double: that is what the dancefloor hears first */
static uint32_t dfp_dist(const tk_dfp_t *a, const tk_dfp_t *b)
{
    uint32_t v, k, d = 0;
    for (v = 0; v < TK_NV; v++)
        for (k = 0; k < 4u; k++)
            d += tk_pop16((uint32_t)(a->m[v][k] ^ b->m[v][k])) *
                 (v == V_KICK || v == V_SNARE || v == V_CLAP || v == V_HH1 ? 2u : 1u);
    return d;
}
/* the same kick, snare, clap and hat in bars 1-2 (the figure people dance to) */
static int dfp_samebone(const tk_dfp_t *a, const tk_dfp_t *b)
{
    static const uint8_t BV[4] = {V_KICK, V_SNARE, V_CLAP, V_HH1};
    uint32_t i;
    for (i = 0; i < 4u; i++)
        if (a->m[BV[i]][0] != b->m[BV[i]][0] || a->m[BV[i]][1] != b->m[BV[i]][1])
            return 0;
    return 1;
}
static void tk_gen_drums(tk_pat_t *p, uint32_t seed)
{
    static int8_t s_recent[4], b_recent[4];
    static tk_dfp_t f, cur;
    uint32_t c, h, best = 0, n = tk_set.dn;
    uint8_t s_ri = lib_ri, b_ri = lib_ri;
    int s_trio = lib_trio_last, b_trio = lib_trio_last, b_last = tk_groove_last, s_last = tk_groove_last;
    uint8_t b_flav = dp_flav;                       /* DEEP: the flavour of the take kept */
    uint8_t b_tflav = tr_flav, b_hflav = hs_flav;
    if (p->style == ST_DEEP)
        dp_plan = dp_choose(dp_flav);               /* one flavour for all the takes of this press */
    if (p->style == ST_TRIP)
        tr_plan = tr_choose(tr_flav);
    if (p->style == ST_HOUSE)
        hs_plan = hs_choose(hs_flav);
    for (h = 0; h < 4u; h++)
        s_recent[h] = b_recent[h] = lib_recent[h];
    dfp_of(p, &cur);
    for (c = 0; c < 48u && (c < 12u || best < 40u); c++) {   /* up to 48 when all twelve sound like the set */
        uint32_t m, d, bone = 0;
        for (h = 0; h < 4u; h++)
            lib_recent[h] = s_recent[h];
        lib_ri = s_ri, lib_trio_last = s_trio, tk_groove_last = s_last;
        tk_set.cand = *p;
        drums_once(&tk_set.cand, seed + c * 0x9E3779B9u);
        dfp_of(&tk_set.cand, &f);
        m = dfp_dist(&f, &cur);
        for (h = 0; h < n; h++) {
            if ((d = dfp_dist(&f, &tk_set.d[h])) < m)
                m = d;
            bone |= (uint32_t)dfp_samebone(&f, &tk_set.d[h]);
        }
        if (bone)                                   /* a backbone heard before in the set: only if nothing else */
            m /= 3u;
        if (tk_groove_last >= 0 && m >= 40u && p->style != ST_HOUSE)   /* the transcribed grooves first, when they
                                                                         * are new enough (HOUSE: its own grammar) */
            m += 20u;
        m = taste_mark(m, taste_drums(&tk_set.cand));   /* (tk_gen_taste.inc) */
        if (!c || m > best) {
            best = m;
            tk_set.best = tk_set.cand;
            for (h = 0; h < 4u; h++)
                b_recent[h] = lib_recent[h];
            b_ri = lib_ri, b_trio = lib_trio_last, b_last = tk_groove_last;
            b_flav = dp_flav;
            b_tflav = tr_flav;
            b_hflav = hs_flav;
        }
    }
    dp_flav = b_flav;
    dp_plan = 0xFF;
    tr_flav = b_tflav;
    tr_plan = 0xFF;
    hs_flav = b_hflav;
    hs_plan = 0xFF;
    for (h = 0; h < 4u; h++)
        lib_recent[h] = b_recent[h];
    lib_ri = b_ri, lib_trio_last = b_trio, tk_groove_last = b_last;
    for (h = 0; h < TK_NV; h++)
        p->d[h] = tk_set.best.d[h];
    p->var = tk_set.best.var;
    dfp_of(p, &tk_set.d[tk_set.di]);
    tk_set.di = (uint8_t)((tk_set.di + 1u) % TK_HIST);
    if (tk_set.dn < TK_HIST)
        tk_set.dn++;
}
