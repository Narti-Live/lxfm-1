/* ------------------------------------------------------------------ the synths, genre by genre
 * SYN B is the bass (the T-8: one voice, accent, slide); SYN A the part above it (the Nyx: two voices).
 *   HYPNO    bass rolls the 16ths after the kick on the root; the lead is a short motif (3 or 5 steps) turning
 *            against the bar.
 *   PEAK     driving off-beat bass or acid (Tresor's 303 lineage); dark stabs on the off-beat 8ths.
 *   DUB      a deep sub, long notes; minor-7 chord stabs on syncopated steps, repeated, for the delays.
 *   MINIMAL  one repeating note, space; a few high pings.
 *   ELECTRO  an arpeggiated 303 bass locked to the moving kick, octave leaps; cold minor-7 stabs / a sparse
 *            16th figure.
 *   HOUSE    the off-beat bass with pick-ups; a chord stab on the first off-beat of each bar (the deep house way).
 *   BREAKS   long bass notes on the break's kicks (a reese's job); syncopated rave stabs in fifths.
 *   GROOVE   a simple bass locked to the kick and congas, funk octave pops; one 7th or 9th chord chopped short
 *            on the syncopations (hardgroove keeps melody minimal).
 * Like the drums, each line is made several times and the one furthest from the line playing kept. */

/* the techno styles (HYPNO, PEAK, DUB, MINIMAL): motifs turn, they do not tell a story */
static int tk_hypnotic_style(uint32_t st) { return st == ST_HYPNO || st == ST_PEAK || st == ST_DUB || st == ST_MINIMAL; }

static void tk_note(tk_mstep_t *m, uint32_t deg, int32_t oct, uint32_t gate, uint32_t prio, uint32_t prob)
{
    m->on = 1;
    m->deg = (uint8_t)(deg > 13u ? 13u : deg);
    m->oct = (int8_t)oct;
    m->gate = (uint8_t)gate;
    m->prio = (uint8_t)(prio > 255u ? 255u : prio);
    m->prob = (uint8_t)(prob > 255u ? 255u : prob);
    m->acc = (uint8_t)(55u + tk_rr(200u));          /* accents arrive as energy rises */
    m->sld = (uint8_t)(70u + tk_rr(185u));
    m->jmp = 255u;                                  /* no octave jump unless a line asks for one (bouncing octaves
                                                     * are the cheese the underground avoids) */
    m->chord = 0;
}
/* degrees the dark way: the root most, then the minor third (2), the fifth (4), the flat 6th (5), the seventh (6), the 2nd
 * rarely (the scale decides what they are: G minor by default) */
static uint32_t tk_deg(void)
{
    static const uint8_t W[16] = {0, 0, 0, 0, 0, 4, 4, 2, 2, 2, 6, 6, 7, 1, 5, 5};
    return tk_pick(W, 16u);
}
static void stab(tk_mstep_t *m, uint32_t deg, uint32_t chord, uint32_t gate, uint32_t prio)
{
    tk_note(m, deg, 0, gate, prio, 235u);
    m->chord = (uint8_t)chord;
    m->sld = 255u;                                  /* chords never slide */
}

/* The cell engine, after the Max for Live sequencer you gave me (Sting 2): no figures taken from records. A line is a
 * cell of 16 steps (in HYPNO a short cell of 3, 5, 6 or 7 steps that turns against the bar) built the way that
 * device builds one:
 *   - a small POOL of notes from the scale (the root counted twice, one to three other degrees);
 *   - DENSITY: how many steps sound, their places drawn without repeats (an urn), each filled with a note drawn
 *     from the pool (the scramble);
 *   - GATES from a few lengths (short, mid, long, tied), OCTAVE jumps, ACCENTS on their own urn, SLIDES;
 * and then TAKT's own layer: the first places drawn are the core, the rest come in as melody ENERGY (K3) rises;
 * accents, slides and octave jumps arrive with energy too. The cell repeats over the four bars, and bars 3-4 are
 * the line's answer (not in HYPNO, where it just turns). */
typedef struct {
    uint8_t pal[6];                                 /* degrees the pool is drawn from (the root added twice) */
    uint8_t extra_lo, extra_hi;                     /* other degrees in the pool */
    uint8_t dens_lo, dens_hi;                       /* sounding steps of 16 */
    uint8_t jump, slide;                            /* % of notes that may jump an octave / slide */
    uint8_t gate_lo, gate_hi;                       /* quarter steps */
    uint8_t chord;                                  /* % of notes played as a chord (the Nyx's second voice) */
} sting_t;
static const sting_t STING_LEAD[TK_NSTYLE] = {
    {{4, 5, 2, 6, 2, 9}, 1, 1, 2, 3, 5, 5, 2, 4, 0},      /* HYPNO: a tiny pool, a short cell */
    {{1, 4, 5, 2, 1, 6}, 1, 2, 4, 6, 8, 10, 1, 3, 10},     /* PEAK */
    {{4, 6, 5, 2, 6, 2}, 1, 2, 2, 4, 5, 0, 6, 12, 60},     /* DUB: few, long, chords */
    {{4, 5, 6, 9, 2, 4}, 1, 2, 2, 4, 20, 0, 4, 10, 0},    /* MINIMAL: pings */
    {{2, 4, 6, 9, 5, 1}, 2, 3, 5, 7, 18, 10, 1, 2, 15},    /* ELECTRO */
    {{2, 4, 5, 6, 3, 4}, 1, 3, 3, 6, 10, 5, 1, 4, 45},     /* HOUSE */
    {{4, 6, 3, 2, 7, 4}, 1, 2, 4, 6, 12, 10, 1, 3, 20},    /* BREAKS */
    {{6, 4, 2, 8, 3, 6}, 1, 2, 2, 4, 15, 0, 1, 2, 70},     /* GROOVE: a few short stabs, 7ths and 9ths */
    {{2, 4, 6, 8, 5, 3}, 1, 2, 2, 4, 5, 5, 2, 8, 65},      /* DEEP: few notes, warm 7th / 9th chords, some long */
    {{2, 4, 6, 3, 5, 4}, 1, 2, 2, 3, 0, 20, 8, 16, 50},    /* (TRIP has its own: tr_lead) */
};
static const sting_t STING_BASS[TK_NSTYLE] = {
    {{4, 6, 3, 4, 6, 7}, 0, 1, 6, 9, 0, 15, 1, 2, 0},      /* HYPNO: the root rolling, now and then a fifth */
    {{1, 4, 6, 3, 4, 2}, 1, 2, 7, 11, 2, 30, 1, 2, 0},     /* PEAK: acid (slides and accents, not octaves) */
    {{3, 4, 6, 3, 4, 6}, 1, 1, 3, 5, 0, 10, 6, 12, 0},     /* DUB */
    {{4, 6, 3, 4, 7, 6}, 0, 1, 4, 7, 0, 15, 1, 3, 0},      /* MINIMAL */
    {{4, 6, 3, 2, 4, 6}, 1, 2, 5, 8, 20, 20, 1, 2, 0},     /* (ELECTRO and BREAKS keep their bass on the kick) */
    {{4, 6, 3, 5, 4, 2}, 1, 2, 5, 8, 8, 20, 1, 3, 0},      /* HOUSE */
    {{4, 6, 3, 2, 4, 6}, 1, 2, 5, 8, 15, 20, 1, 2, 0},
    {{4, 6, 3, 4, 6, 2}, 0, 1, 4, 7, 4, 10, 1, 2, 0},      /* GROOVE: the root locked to the drums, a rare octave */
    {{4, 6, 3, 2, 5, 4}, 1, 2, 3, 6, 6, 20, 2, 6, 0},      /* DEEP: a round, unhurried bass that glides */
    {{4, 6, 3, 2, 5, 4}, 1, 2, 2, 4, 0, 20, 6, 12, 0},     /* (TRIP has its own: tr_bass) */
};
/* n places of 0..len-1 without repeats, in the order drawn (the urn); the bass of the four-floor styles keeps
 * off the kick's beats most of the time */
static uint32_t sting_urn(uint8_t *out, uint32_t len, uint32_t n, int avoid_beats)
{
    uint8_t u[16];
    uint32_t i, k = 0;
    for (i = 0; i < len; i++)
        u[i] = (uint8_t)i;
    for (i = len; i > 1u; i--) {                    /* shuffle */
        uint32_t j = tk_rr(i);
        uint8_t x = u[i - 1u];
        u[i - 1u] = u[j], u[j] = x;
    }
    for (i = 0; i < len && k < n; i++)
        if (!avoid_beats || (u[i] & 3u) || tk_chance(15))
            out[k++] = u[i];
    return k;
}
static void gen_sting(tk_mstep_t *M, uint32_t st, uint32_t lane)
{
    const sting_t *P = lane ? &STING_BASS[st % TK_NSTYLE] : &STING_LEAD[st % TK_NSTYLE];
    uint8_t pool[5], at[16], acc[16];
    uint32_t np = 0, i, s, len, n, na;
    static const uint8_t HCELL[8] = {3, 5, 6, 7, 9, 10, 11, 13};
    pool[np++] = 0, pool[np++] = 0;                 /* the root, twice */
    n = P->extra_lo + tk_rr(P->extra_hi - P->extra_lo + 1u);
    for (i = 0; i < n; i++)
        pool[np++] = P->pal[tk_rr(6u)];
    len = (st == ST_HYPNO && !lane) ? HCELL[tk_rr(8u)] : 16u;
    if (!lane && (st == ST_PEAK || st == ST_MINIMAL) && tk_chance(40))
        len = tk_pick((const uint8_t[]){3, 5, 7, 5}, 4u);   /* a 3, 5 or 7 step motif turning against the 4/4 */
    if (st == ST_HYPNO && lane && tk_chance(35))    /* the bass on a long odd cycle too: it phases against the kick */
        len = tk_pick((const uint8_t[]){10, 12, 14, 7}, 4u);
    n = P->dens_lo + tk_rr(P->dens_hi - P->dens_lo + 1u);
    if (len < 16u)
        n = n > len - 1u ? len - 1u : n;
    n = sting_urn(at, len, n, lane && tk_straight_style(st));
    na = sting_urn(acc, n, 1u + n / 3u, 0);         /* which of the notes get accents */
    {
        tk_mstep_t cell[16];
        for (s = 0; s < 16u; s++)
            cell[s].on = 0;
        for (i = 0; i < n; i++) {
            tk_mstep_t *m = &cell[at[i]];
            uint32_t g = P->gate_lo + tk_rr(P->gate_hi - P->gate_lo + 1u), k;
            {   /* HYPNO: one note through the breakdown, the loop at the opening, the rest towards the peak */
                static const uint8_t HP[6] = {10, 60, 95, 140, 175, 210};
                uint32_t pr = st == ST_HYPNO ? HP[i < 6u ? i : 5u] : i * 2u < n + 1u ? 10u + i * 14u : 110u + i * 9u;
                tk_note(m, pool[tk_rr(np)], lane ? -1 : 0, g, pr, pr <= 100u ? 245u : 215u);
            }
            m->acc = 255u;
            for (k = 0; k < na; k++)
                if (acc[k] == i)
                    m->acc = (uint8_t)(40u + tk_rr(110u));
            m->sld = tk_chance(P->slide) ? (uint8_t)(60u + tk_rr(150u)) : 255u;
            m->jmp = tk_chance(P->jump) ? (uint8_t)(st == ST_HYPNO ? 170u + tk_rr(80u) : 70u + tk_rr(160u)) : 255u;
            if (tk_chance(P->chord)) {
                m->chord = (uint8_t)(tk_chance(60) ? 6u : 4u);   /* a seventh or a fifth on top */
                m->sld = 255u;
            }
        }
        for (s = 0; s < TK_MMAX; s++)               /* the cell over the four bars */
            M[s] = cell[s % len];
    }
}

static void gen_bass(tk_mstep_t *M, uint32_t st, const tk_pat_t *p)
{
    uint32_t s, fig = tk_rr(3u);
    if (st != ST_ELECTRO && st != ST_BREAKS && tk_chance(65)) {   /* the cell engine; electro and breaks keep the bass on the kick */
        gen_sting(M, st, 1);
        return;
    }
    for (s = 0; s < TK_MMAX; s++) {
        uint32_t q = s & 3u, b16 = s & 15u;
        tk_mstep_t *m = &M[s];
        switch (st) {
        case ST_HYPNO:                              /* rolling 16ths after the kick, on the root */
            if (q && (fig != 1u || q != 1u))
                tk_note(m, q == 2u || tk_chance(75) ? 0u : tk_deg(), 0, 2u, q == 2u ? 0u : 60u + tk_rr(150u), 240u);
            break;
        case ST_PEAK:
            if (fig == 0u) {                        /* acid: busy 16ths, accents, slides, jumps */
                if (q == 2u || tk_chance(65))
                    tk_note(m, tk_pick((const uint8_t[]){0, 0, 0, 1, 2, 3, 4, 6}, 8u), 0, 2u + tk_rr(3u),
                            q == 2u ? 0u : 30u + tk_rr(220u), 230u);   /* (within the octave: no bouncing) */
            } else if (q == 2u || (q == 3u && fig == 2u))   /* driving off-beat, a 16th pushing it */
                tk_note(m, q == 2u && tk_chance(85) ? 0u : tk_deg(), 0, q == 2u ? 2u : 1u, q == 2u ? 0u : 120u, 240u);
            break;
        case ST_DUB:                                /* the sub: long, on the off-beat or the one; root and fourth */
            if (fig == 0u ? q == 2u : b16 == 0u || b16 == (fig == 1u ? 10u : 6u))
                tk_note(m, (s & 16u) && b16 >= 8u ? 3u : tk_chance(85) ? 0u : 4u, -1, 6u + tk_rr(6u),
                        b16 == 2u || b16 == 0u ? 0u : 60u + tk_rr(120u), 240u);
            break;
        case ST_MINIMAL: {                          /* one repeating note in a place of its own */
            static const uint8_t PL[3][3] = {{3, 11, 255}, {2, 10, 13}, {6, 14, 255}};
            uint32_t i;
            for (i = 0; i < 3u && PL[fig][i] != 255u; i++)
                if (b16 == PL[fig][i])
                    tk_note(m, i == 2u ? 4u : 0u, 0, 1u + tk_rr(2u), i ? 90u : 0u, 230u);   /* (a fifth, not an octave) */
            break;
        }
        case ST_ELECTRO:                            /* arpeggiated 303 locked to the kick: on its hits, then around */
            if (p->d[V_KICK].s[s].vel)
                tk_note(m, 0, 0, 1u + tk_rr(2u), 0u, 250u);
            else if (tk_chance(q == 2u ? 45 : 20))   /* (space between the notes: electro swings on it) */
                tk_note(m, tk_pick((const uint8_t[]){0, 2, 4, 6, 7}, 5u), tk_chance(20) ? 1 : 0, 1u,
                        40u + tk_rr(200u), 225u);
            break;
        case ST_HOUSE:                              /* the off-beat bass, a pick-up 16th, an octave now and then */
            if (q == 2u)
                tk_note(m, tk_chance(75) ? 0u : tk_pick((const uint8_t[]){4, 6, 3}, 3u), tk_chance(8) ? 1 : 0,
                        2u + tk_rr(2u), (s & 7u) == 2u ? 0u : 40u + tk_rr(120u), 240u);
            else if (q == 3u && tk_chance(fig == 0u ? 15 : 40))
                tk_note(m, tk_pick((const uint8_t[]){0, 6, 4}, 3u), 0, 1u, 120u + tk_rr(120u), 220u);
            break;
        case ST_GROOVE: {                           /* simple, locked to the kick and the congas, funk octaves */
            static const uint8_t FK[3][5] = {{2, 3, 10, 14, 255}, {2, 6, 10, 11, 255}, {3, 6, 10, 13, 15}};
            uint32_t i;
            for (i = 0; i < 5u && FK[fig][i] != 255u; i++)
                if (b16 == FK[fig][i])
                    tk_note(m, i == 0u || tk_chance(70) ? 0u : tk_pick((const uint8_t[]){6, 4, 2}, 3u),
                            i && tk_chance(6) ? 1 : 0, (b16 & 1u) ? 1u : 2u, i == 0u ? 0u : 30u + i * 35u, 240u);
            break;
        }
        case ST_DEEP: {                             /* deep house bass: off the kick, round, a passing note, a glide */
            static const uint8_t DB[4][5] = {{2, 7, 10, 14, 255}, {3, 6, 10, 255, 255}, {2, 10, 11, 255, 255},
                                             {0, 3, 8, 11, 14}};
            uint32_t i;
            for (i = 0; i < 5u && DB[fig & 3u][i] != 255u; i++)
                if (b16 == DB[fig & 3u][i]) {
                    uint32_t deg = i == 0u ? 0u : tk_pick((const uint8_t[]){0, 0, 4, 6, 3, 2}, 6u);
                    if ((s & 16u) && i == 0u && tk_chance(50))
                        deg = tk_pick((const uint8_t[]){3, 5, 6}, 3u);   /* bar 2 moves with the chords */
                    tk_note(m, deg, tk_chance(12) ? 1 : 0, i == 0u ? 3u + tk_rr(3u) : 1u + tk_rr(3u),
                            i == 0u ? 0u : 40u + i * 40u, 235u);
                    if (tk_chance(25))
                        m->sld = (uint8_t)(60u + tk_rr(120u));   /* the glide into it */
                }
            break;
        }
        default:                                    /* BREAKS: long notes on the break's kicks */
            if (p->d[V_KICK].s[s].vel && p->d[V_KICK].s[s].prio < 150u)
                tk_note(m, b16 == 0u ? 0u : tk_pick((const uint8_t[]){0, 4, 6, 2}, 4u), b16 ? 0 : -1,
                        4u + tk_rr(5u), b16 ? 50u + tk_rr(120u) : 0u, 245u);
            break;
        }
    }
    if (st == ST_BREAKS) {                          /* and, as the cell engine would, a few pick-ups between the kicks */
        uint32_t k, n = 2u + tk_rr(4u);
        for (k = 0; k < n; k++) {
            s = tk_rr(32u);
            if (!M[s].on && !p->d[V_KICK].s[s].vel) {
                tk_note(&M[s], tk_pick((const uint8_t[]){0, 3, 4, 6, 7}, 5u), -1, 1u + tk_rr(2u),
                        110u + tk_rr(120u), 215u);
                M[s + 32u] = M[s];
            }
        }
    }
}

static void gen_lead(tk_mstep_t *M, uint32_t st)
{
    uint32_t s, k, n, fig = tk_rr(3u);
    if ((st == ST_HYPNO || st == ST_PEAK || st == ST_MINIMAL) && tk_chance(22)) {
        /* TENSION: the root and the second above it, back and forth on a 3, 5 or 7 step cycle (in PHRYGIAN or
         * LOCRIAN the second is the half step: the claustrophobic minor second of dark techno), no resolution */
        uint32_t per = tk_pick((const uint8_t[]){3, 5, 7, 4}, 4u), up = tk_rr(per - 1u) + 1u;
        for (s = 0; s < TK_MMAX; s++) {
            k = s % per;
            if (k == 0u || k == up || (k == per - 1u && per > 4u && tk_chance(40)))
                tk_note(&M[s], k == up ? 1u : 0u, 0, k == 0u ? 2u : 1u, k == 0u ? (s ? 30u : 0u) : 60u + tk_rr(120u),
                        240u);
        }
        return;
    }
    if (tk_chance(65)) {                          /* the cell engine, otherwise the style's own figure */
        gen_sting(M, st, 0);
        return;
    }
    switch (st) {
    case ST_HYPNO: {                                /* a motif of 3 or 5 steps turning against the bar */
        uint32_t per = fig == 0u ? 3u : fig == 1u ? 5u : 6u, hits = 1u + tk_rr(per - 1u);
        uint8_t deg[6], on[6];
        for (k = 0; k < per; k++) {
            deg[k] = (uint8_t)(k ? tk_pick((const uint8_t[]){0, 2, 4, 4, 6, 7, 9, 11}, 8u) : 0u);
            on[k] = (uint8_t)(k == 0u || k < hits || tk_chance(35));
        }
        for (s = 0; s < TK_MMAX; s++)
            if (on[s % per])
                tk_note(&M[s], deg[s % per], 0, 2u + tk_rr(2u), s % per ? 40u + tk_rr(180u) : 0u, 235u);
        break;
    }
    case ST_PEAK:                                   /* dark stabs on the off-beat 8ths, fifths or minor thirds */
        for (s = 2; s < TK_MMAX; s += 4u)
            if (s % (fig == 2u ? 16u : 8u) == 2u || tk_chance(fig == 0u ? 55 : 25))
                stab(&M[s], tk_chance(70) ? 0u : tk_pick((const uint8_t[]){2, 4, 5}, 3u), tk_chance(60) ? 4u : 2u,
                     1u + tk_rr(2u), s % 8u == 2u ? 0u : 80u + tk_rr(150u));
        break;
    case ST_DUB: {                                  /* minor-7 stabs on syncopated steps, the same each bar */
        static const uint8_t R[3][4] = {{3, 10, 255, 255}, {2, 7, 12, 255}, {3, 6, 11, 14}};
        uint32_t ch = tk_chance(60) ? 6u : 4u;
        for (k = 0; k < 4u && R[fig][k] != 255u; k++)
            for (n = 0; n < 2u; n++)
                stab(&M[n * 16u + R[fig][k]], n && k == 0u && tk_chance(40) ? 3u : 0u, ch, 6u + tk_rr(6u),
                     k == 0u ? 0u : 90u + tk_rr(120u));
        break;
    }
    case ST_MINIMAL:                                /* a few pings a bar, high, long */
        n = 2u + tk_rr(3u);
        for (k = 0; k < n * 2u; k++) {
            s = tk_rr(TK_MMAX);
            if (!M[s].on)
                tk_note(&M[s], tk_pick((const uint8_t[]){0, 4, 6, 7, 9, 11}, 6u), 0, 4u + tk_rr(8u),
                        k < 2u ? 0u : 60u + tk_rr(190u), 220u);
        }
        break;
    case ST_ELECTRO:
        if (fig == 0u) {                            /* minor-7 stabs on the syncopations */
            static const uint8_t SY[4] = {3, 6, 10, 13};
            for (k = 0; k < 4u; k++)
                if (k == 0u || tk_chance(55))
                    for (n = 0; n < 2u; n++)
                        stab(&M[n * 16u + SY[k]], 0, 6, 1u + tk_rr(2u), k ? 80u + tk_rr(150u) : 0u);
        } else {                                    /* a cold sparse 16th figure (euclid), octave leaps */
            uint32_t hits = 3u + tk_rr(3u), rot = tk_rr(16u);
            static const uint8_t pal[4] = {0, 6, 2, 9};
            for (s = 0; s < TK_MMAX; s++)
                if (((((s & 15u) + rot) * hits) % 16u) < hits)
                    tk_note(&M[s], pal[tk_rr(4u)], tk_chance(12) ? 1 : 0, 1u + tk_rr(3u),
                            (s & 15u) == ((16u - rot) & 15u) ? 0u : 50u + tk_rr(190u), 235u);
        }
        break;
    case ST_HOUSE: {                                /* the stab on the first off-beat of the bar, its figure after */
        static const uint8_t FIG[4][4] = {{2, 255, 255, 255}, {2, 6, 10, 255}, {2, 7, 10, 13}, {2, 11, 255, 255}};
        const uint8_t *f = FIG[tk_rr(4u)];
        uint32_t deg2 = tk_pick((const uint8_t[]){0, 5, 3, 0}, 4u), lng = tk_chance(40);
        for (k = 0; k < 4u && f[k] != 255u; k++)
            for (n = 0; n < 2u; n++)
                stab(&M[n * 16u + f[k]], n && k == 0u ? deg2 : 0u, tk_chance(60) ? 6u : 2u,
                     lng && k == 0u ? 8u : 1u + tk_rr(2u), k == 0u ? 0u : 50u + tk_rr(170u));
        break;
    }
    case ST_GROOVE: {                               /* minimal: one extended chord (7th / 9th), chopped on the 16ths */
        static const uint8_t R[4][4] = {{3, 255, 255, 255}, {2, 7, 255, 255}, {6, 11, 255, 255}, {3, 10, 14, 255}};
        uint32_t ch = tk_chance(55) ? 6u : 8u, deg2 = tk_pick((const uint8_t[]){0, 3, 5, 0}, 4u);
        k = tk_rr(4u);
        for (n = 0; n < 4u && R[k][n] != 255u; n++)
            for (s = 0; s < 2u; s++)
                stab(&M[s * 16u + R[k][n]], s && n == 0u ? deg2 : 0u, ch, 1u + tk_rr(2u), n == 0u ? 0u : 70u + tk_rr(150u));
        break;
    }
    case ST_DEEP: {                                 /* deep house chords: a minor 7th / 9th on the first off-beat of
                                                     * the bar, a progression in bar 2, busier figures with energy,
                                                     * a dub throw (the stab echoed a dotted 8th later, softer), or
                                                     * an atmospheric chord held through the bar */
        static const uint8_t FG[4][4] = {{2, 255, 255, 255}, {2, 7, 255, 255}, {2, 10, 13, 255}, {3, 11, 255, 255}};
        uint32_t ch = tk_chance(55) ? 6u : 8u, deg2 = tk_pick((const uint8_t[]){3, 5, 6, 4, 0}, 5u);
        uint32_t mode = tk_rr(4u);                  /* 0-1 stabs, 2 dub throws, 3 a held chord */
        k = tk_rr(4u);
        if (mode == 3u) {
            for (s = 0; s < 2u; s++)
                stab(&M[s * 16u], s ? deg2 : 0u, ch, 48u, 0u);
            stab(&M[10], 0, ch, 2u, 120u + tk_rr(80u));
        } else
            for (n = 0; n < 4u && FG[k][n] != 255u; n++)
                for (s = 0; s < 2u; s++) {
                    uint32_t at = s * 16u + FG[k][n], d = s && n == 0u ? deg2 : 0u, pr = n == 0u ? 0u : 70u + tk_rr(150u);
                    stab(&M[at], d, ch, n == 0u ? 2u + tk_rr(2u) : 1u, pr);
                    if (mode == 2u && n == 0u) {    /* the throw: two echoes, quieter, thinner at low energy */
                        if (!M[at + 3u].on)
                            stab(&M[at + 3u], d, ch, 1u, 110u + tk_rr(40u)), M[at + 3u].acc = 255u;
                        if (!M[at + 6u].on)
                            stab(&M[at + 6u], d, ch, 1u, 170u + tk_rr(50u)), M[at + 6u].acc = 255u;
                    }
                }
        break;
    }
    default: {                                      /* BREAKS: rave stabs in fifths on the syncopations */
        static const uint8_t SY[3][3] = {{3, 10, 255}, {6, 14, 255}, {0, 7, 11}};
        for (k = 0; k < 3u && SY[fig][k] != 255u; k++)
            for (n = 0; n < 2u; n++)
                if (!n || tk_chance(70))
                    stab(&M[n * 16u + SY[fig][k]], n && tk_chance(30) ? 4u : 0u, 4, 2u + tk_rr(3u),
                         k ? 70u + tk_rr(150u) : 0u);
        break;
    }
    }
}

/* THE SIGH: two long notes, the second lower, gliding, round and round every bar or two: the flat 6th to the fifth, the
 * minor 3rd to the 2nd, the octave to the seventh. All the grief a techno loop needs, and it never becomes a tune. As
 * the energy rises the note that sounds is struck again and again, and the sigh turns into an alarm */
static void gen_sigh(tk_mstep_t *M)
{
    static const uint8_t F[8][2] = {{5, 4}, {5, 4}, {2, 1}, {2, 1}, {7, 6}, {4, 2}, {2, 0}, {9, 8}};
    static const uint8_t AT[4][2] = {{0, 16}, {0, 10}, {6, 22}, {3, 16}};   /* (0, 10: a one-bar sigh) */
    const uint8_t *f = F[tk_rr(8u)], *at = AT[tk_rr(4u)];
    uint32_t s, i, len = at[1] < 16u ? 16u : 32u, per = tk_pick((const uint8_t[]){3, 4, 4, 6, 5, 3}, 6u), off = 1u + tk_rr(per - 1u);
    for (s = 0; s < TK_MMAX; s++)
        M[s].on = 0;
    for (i = 0; i < 2u; i++) {
        uint32_t n = (at[(i + 1u) & 1u] + len - at[i]) % len;
        tk_note(&M[at[i]], f[i], 0, n * 4u > 60u ? 60u : n * 4u, 0, 255u);
        M[at[i]].acc = 255u;
        M[at[i]].sld = i ? 255u : 40u;              /* (it falls into the second, and starts afresh) */
    }
    for (s = 0; s < len; s++)
        if (!M[s].on && s % per == off) {
            i = (s + len - at[0]) % len < (at[1] + len - at[0]) % len ? 0u : 1u;
            tk_note(&M[s], f[i], 0, 1u + tk_rr(2u), 150u + tk_rr(85u), 235u);
            M[s].sld = 255u;
        }
    for (s = len; s < TK_MMAX; s++)
        M[s] = M[s - len];
}

/* THE CHURN (Northern Electronics: Anthony Linell, also as Abdulla Rashim): one narrow minor arpeggio in 16ths on a cycle
 * of its own, never varied: what moves is the light on it (the Nyx's filter, the WAVE knob). Three or four pitches, the
 * accent on another cycle, so it turns inside itself. A pulse at the opening, all of it from two thirds of the energy */
static void gen_churn(tk_mstep_t *M)
{
    static const uint8_t P[7][4] = {{0, 2, 4, 7}, {0, 2, 4, 5}, {0, 1, 2, 4}, {0, 4, 6, 2}, {0, 2, 1, 4}, {0, 4, 5, 4}, {0, 2, 0, 6}};
    static const uint8_t CY[8] = {3, 5, 6, 7, 12, 16, 10, 14};
    const uint8_t *q = P[tk_rr(7u)];
    uint8_t at[16];
    tk_mstep_t cell[16];
    uint32_t len = CY[tk_rr(8u)], k = tk_pick((const uint8_t[]){3, 4, 4}, 3u), turn = tk_rr(3u), s, rests = len > 6u ? 1u + tk_rr(3u) : 0u,
             ac = tk_pick((const uint8_t[]){3, 5, 7, 3}, 4u), n = sting_urn(at, len, len, 0);
    for (s = 0; s < len; s++) {
        uint32_t i = turn == 0u ? s % k : turn == 1u ? (s % (2u * k - 2u) < k ? s % (2u * k - 2u) : 2u * k - 2u - s % (2u * k - 2u)) : tk_rr(k);
        cell[s].on = 0;
        tk_note(&cell[s], s ? q[i] : 0u, 0, 1u + tk_rr(2u), 0, 250u);
        cell[s].sld = 255u, cell[s].acc = 255u;
    }
    for (s = 0; s < n; s++)                         /* the order they come in */
        cell[at[s]].prio = (uint8_t)(s < rests ? 215u + tk_rr(35u) : 50u + (s - rests) * 120u / (n > rests + 1u ? n - rests : 1u));
    cell[0].prio = 0;
    for (s = 0; s < TK_MMAX; s++) {
        M[s] = cell[s % len];
        if (s % ac == 0u)
            M[s].acc = (uint8_t)(110u + tk_rr(60u));
    }
}

static uint32_t mel_dist(const tk_mstep_t *a, const tk_mstep_t *b)
{
    uint32_t s, d = 0;
    for (s = 0; s < TK_MMAX; s++)
        if (a[s].on != b[s].on)
            d += 8u;
        else if (a[s].on)
            d += (a[s].deg != b[s].deg ? 3u : 0u) + (a[s].oct != b[s].oct ? 2u : 0u) + (a[s].chord != b[s].chord ? 2u : 0u);
    return d;
}

/* ---- TRIP: the Nyx on a minor progression, the T-8 under it (the progression is the pattern's var, both agree).
 * The loop is the drums' length: 2 or 4 bars; a 2-bar loop takes the progression's first two chords. */
static uint32_t tr_loop(const tk_pat_t *p)
{
    uint32_t L = p->d[V_KICK].len;
    return L == 32u ? 32u : 64u;
}
/* a degree that may lie below the root: -6 .. 13 */
static void tr_n(tk_mstep_t *m, int32_t x, int32_t oct, uint32_t gate, uint32_t prio, uint32_t prob)
{
    while (x < 0)
        x += 7, oct--;
    tk_note(m, (uint32_t)x, oct, gate, prio, prob);
}
static void tr_lead(tk_mstep_t *M, const tk_pat_t *p)
{
    const uint8_t *P = TR_PROG[p->var % TR_NPROG];
    uint32_t L = tr_loop(p), nb = L / 16u, b, s, mode = tk_rr(4u);
    uint32_t ch = tk_pick((const uint8_t[]){2, 4, 6, 2}, 4u);   /* the Nyx's second voice: third, fifth or seventh */
    int32_t oct = tk_chance(35) ? 1 : 0;           /* the voicing: low and dark, or an octave up */
    uint32_t push = tk_chance(40), split = tk_rr(3u), fig = tk_rr(6u);
    uint8_t ord[4] = {0, 4, 2, 7};
    for (s = 0; s < 4u; s++) {                      /* the picked figure's order of chord tones */
        uint32_t j = tk_rr(4u), t = ord[s];
        ord[s] = ord[j], ord[j] = (uint8_t)t;
    }
    for (b = 0; b < nb; b++) {
        uint32_t c = P[b & 3u], o = b * 16u;
        switch (mode) {
        case 0: {                                   /* strings: the chord held through the bar (pushed in early, or
                                                     * re-bowed on beat 3 or 4) */
            uint32_t at = push && b ? o - 2u : o, g = split == 1u ? 44u : split == 2u ? 30u : 62u;
            tr_n(&M[at], (int32_t)c, oct, g, 0u, 250u);
            M[at].chord = (uint8_t)ch, M[at].acc = 255u, M[at].sld = 255u, M[at].jmp = 255u;
            if (split) {
                uint32_t at2 = o + (split == 1u ? 12u : 8u);
                tr_n(&M[at2], (int32_t)c, oct, split == 1u ? 14u : 28u, 90u, 240u);
                M[at2].chord = (uint8_t)ch, M[at2].acc = 255u, M[at2].sld = 255u, M[at2].jmp = 255u;
            }
            break;
        }
        case 1: {                                   /* Rhodes-like: the chord, then pushes on the off-beats */
            static const uint8_t AT[6][3] = {{0, 6, 10}, {0, 7, 11}, {0, 3, 10}, {0, 10, 14}, {2, 6, 11}, {0, 5, 13}};
            uint32_t i;
            for (i = 0; i < 3u; i++) {
                tk_mstep_t *m = &M[o + AT[fig][i]];
                tr_n(m, (int32_t)c, oct, i ? 5u + tk_rr(4u) : 14u, i ? 60u + i * 50u : 0u, 240u);
                m->chord = (uint8_t)(ch == 4u ? 6u : ch), m->sld = 255u, m->jmp = 255u;
            }
            break;
        }
        case 2: {                                   /* a theremin-like line: a long note on a chord tone, gliding */
            uint32_t t = c + tk_pick((const uint8_t[]){0, 2, 4, 4, 7}, 5u);
            tr_n(&M[o], (int32_t)t, 1, 36u + tk_rr(20u), 0u, 245u);
            M[o].sld = (uint8_t)(30u + tk_rr(60u));   /* slides in from the last one at most energies */
            if (tk_chance(60)) {
                uint32_t at = o + tk_pick((const uint8_t[]){8, 10, 12, 6}, 4u);
                tr_n(&M[at], (int32_t)(c + tk_pick((const uint8_t[]){2, 4, 6, 1}, 4u)), 1, 16u + tk_rr(12u), 90u, 230u);
                M[at].sld = (uint8_t)(40u + tk_rr(80u));
            }
            break;
        }
        default: {                                  /* a sparse picked figure on the chord's tones */
            static const uint8_t AT[6][4] = {{0, 3, 6, 10}, {0, 4, 7, 11}, {2, 6, 9, 14}, {0, 6, 8, 12}, {0, 3, 8, 11},
                                             {0, 5, 10, 13}};
            uint32_t i;
            for (i = 0; i < 4u; i++)
                tr_n(&M[o + AT[fig][i]], (int32_t)(c + ord[(i + b) & 3u]), oct, 6u + tk_rr(6u), i ? 50u + i * 45u : 0u,
                     235u);
            break;
        }
        }
    }
    for (s = L; s < TK_MMAX; s++)                   /* (a 2-bar loop: the same two bars again) */
        M[s] = M[s - L];
}
static void tr_bass(tk_mstep_t *M, const tk_pat_t *p)
{
    const uint8_t *P = TR_PROG[p->var % TR_NPROG];
    uint32_t L = tr_loop(p), nb = L / 16u, b, s, mode = tk_rr(4u);
    for (b = 0; b < nb; b++) {
        int32_t c = P[b & 3u], n = P[(b + 1u) % nb & 3u];
        uint32_t o = b * 16u;
        switch (mode) {
        case 0:                                     /* dub: the root long, a pick-up, a muted dead note */
            tr_n(&M[o], c, 0, 22u + tk_rr(8u), 0u, 250u);
            tr_n(&M[o + tk_pick((const uint8_t[]){10, 11, 7}, 3u)], c, 0, 6u, 40u + tk_rr(40u), 240u);
            if (tk_chance(60))
                tr_n(&M[o + 14u], c, 0, 1u, 110u + tk_rr(60u), 220u);   /* the dead note: a click of a bass */
            break;
        case 1:                                     /* the walk: the root, a step down, a note leading to the next */
            tr_n(&M[o], c, 0, 26u, 0u, 250u);
            tr_n(&M[o + 8u], c - 1, 0, 10u, 60u, 240u);
            tr_n(&M[o + 12u], n > c ? n - 1 : n + 1, 0, 8u, 90u + tk_rr(40u), 235u);
            break;
        case 2:                                     /* the sub: one long note a bar, an octave pop */
            tr_n(&M[o], c, -1, 58u, 0u, 250u);
            if (tk_chance(65))                      /* (the pop moves around the bar: no two sub lines alike) */
                tr_n(&M[o + tk_pick((const uint8_t[]){14, 11, 7, 10}, 4u)], c, tk_chance(50) ? 0 : -1, 3u,
                     150u + tk_rr(60u), 225u);
            break;
        default: {                                  /* the T-8 as a 303: a slow acid line on the chord's root */
            static const uint8_t AT[3][7] = {{0, 3, 6, 8, 10, 13, 14}, {0, 2, 6, 7, 10, 11, 14}, {0, 4, 6, 9, 11, 12, 15}};
            uint32_t f = tk_rr(3u), i;
            for (i = 0; i < 7u; i++) {
                tk_mstep_t *m = &M[o + AT[f][i]];
                tr_n(m, c + (int32_t)(i ? tk_pick((const uint8_t[]){0, 0, 2, 4, 6, 7}, 6u) : 0u), 0, 2u + tk_rr(3u),
                     i ? 30u + i * 30u : 0u, 235u);
                m->acc = (uint8_t)(tk_chance(35) ? 40u + tk_rr(110u) : 255u);
                m->sld = (uint8_t)(tk_chance(35) ? 50u + tk_rr(130u) : 255u);
                m->jmp = (uint8_t)(tk_chance(15) ? 120u + tk_rr(120u) : 255u);
            }
            break;
        }
        }
    }
    if (mode != 3u) {                               /* the turnaround: 16ths across the loop's last beat, down to the one */
        int32_t c0 = P[0], c = P[(nb - 1u) & 3u];
        uint32_t o = (nb - 1u) * 16u, i;
        for (i = 12u; i < 16u; i++)
            M[o + i].on = 0;
        for (i = 0; i < 4u; i++)
            tr_n(&M[o + 12u + i], c0 + 3 - (int32_t)i, 0, 2u, 100u + i * 20u, 230u);   /* down to the one */
        (void)c;
    }
    for (s = L; s < TK_MMAX; s++)
        M[s] = M[s - L];
}

/* ------------------------------------------------------------------ HOUSE: the chords and the bass, one band
 * A progression of 1, 2 or 4 chords (scale degrees of their roots, a chord a bar), both lines built as one bar's
 * figure laid over each bar on its chord, so a line is exactly as long as its harmony: a vamp loops every bar, a
 * two-chord progression every 2 bars (DRUM LOOP / ALGORITHM AUTO play them so). The figure leans the pattern's way
 * (tk_gen_house.inc: JACK, DEEP, DUB, HYPNOTIC). */
#define HS_NPROG 8u
static const uint8_t HS_PROG[HS_NPROG][4] = {
    {0, 0, 0, 0},                                   /* i: the vamp (hypnotic, dub) */
    {0, 3, 0, 3},                                   /* i iv: the deep house sway */
    {0, 0, 3, 3},                                   /* i i iv iv */
    {0, 6, 5, 6},                                   /* i VII VI VII */
    {0, 5, 0, 5},                                   /* i VI */
    {1, 0, 1, 0},                                   /* ii i: the dorian lift */
    {0, 4, 3, 4},                                   /* i v iv v */
    {0, 0, 5, 6}};                                  /* i i VI VII */
static uint32_t hs_pick_prog(uint32_t flav, uint32_t last)
{
    static const uint8_t ALLOW[HF_N][4] = {{0, 1, 3, 2}, {1, 2, 4, 5}, {0, 0, 4, 2}, {0, 0, 2, 1}};
    static const uint8_t DEEPX[4] = {3, 6, 7, 1};
    uint32_t pr, n = 0;
    do
        pr = flav == HF_DEEP && tk_chance(40) ? DEEPX[tk_rr(4u)] : ALLOW[flav % HF_N][tk_rr(4u)];
    while (pr == last && ++n < 8u);
    return pr;
}
/* lay a bar's figure T (degrees relative to the chord) over the four bars; a step marked push (T[s].prob 254) takes
 * the next bar's chord: the anticipation of deep house */
static void hs_lay(tk_mstep_t *M, const tk_mstep_t *T, const tk_pat_t *p)
{
    const uint8_t *P = HS_PROG[(p->var & 15u) % HS_NPROG];
    uint32_t b, s;
    static tk_mstep_t U[16];
    for (s = 0; s < 16u; s++)
        U[s] = T[s];
    for (s = 0; s < 16u && !U[s].on; s++)
        ;
    if (s < 16u)
        U[s].prio = 0;                              /* the bar's first note is the core, in every bar alike */
    T = U;
    for (b = 0; b < 4u; b++)
        for (s = 0; s < 16u; s++) {
            tk_mstep_t *m = &M[b * 16u + s];
            *m = T[s];
            if (m->on) {
                uint32_t root = P[(b + (T[s].prob == 254u ? 1u : 0u)) & 3u];
                m->deg = (uint8_t)(m->deg + root);
                m->prob = 240u;
            }
        }
}
/* n stab places from a pool, none closer than a 16th apart, ascending */
static uint32_t hs_pick(uint8_t *out, const uint8_t *pool, uint32_t np, uint32_t n)
{
    uint32_t used = 0, k = 0, tries = 0, a, b;
    while (k < n && tries++ < 40u) {
        uint32_t x = pool[tk_rr(np)];
        if ((used >> x) & 1u || (x && ((used >> (x - 1u)) & 1u)) || ((used >> (x + 1u)) & 1u))
            continue;
        used |= 1u << x;
        out[k++] = (uint8_t)x;
    }
    for (a = 0; a < k; a++)
        for (b = a + 1u; b < k; b++)
            if (out[b] < out[a]) {
                uint8_t t = out[a];
                out[a] = out[b], out[b] = t;
            }
    return k;
}
static void hs_lead(tk_mstep_t *M, const tk_pat_t *p)
{
    static tk_mstep_t T[16];
    uint8_t x[4];
    uint32_t f = hs_flav_of(p), s, k, n, ch = f == HF_DEEP ? (tk_chance(65) ? 8u : 6u) : tk_chance(75) ? 6u : 8u;
    int32_t oct = tk_chance(30) ? 1 : 0;           /* the voicing: in the middle, or up an octave */
    uint32_t deg = tk_chance(25) ? 2u : 0u;         /* the stab built on the chord's root, or on its third */
    for (s = 0; s < 16u; s++)
        T[s].on = 0;
    switch (f) {
    case HF_JACK: {                                 /* organ stabs off the beat, short (3-3-2 and its cousins) */
        static const uint8_t POOL[9] = {2, 3, 5, 6, 7, 10, 11, 13, 14};
        n = hs_pick(x, POOL, 9u, 2u + tk_rr(3u));
        for (k = 0; k < n; k++)
            stab(&T[x[k]], deg, ch, 1u + tk_rr(2u), k ? 60u + tk_rr(140u) : 0u), T[x[k]].oct = (int8_t)oct;
        break;
    }
    case HF_DEEP: {
        uint32_t mode = tk_rr(3u);
        if (mode == 0u) {                           /* the chord on an off-beat, held; a short one or two after */
            static const uint8_t POOL[6] = {9, 10, 11, 13, 14, 7};
            uint32_t a = tk_pick((const uint8_t[]){2, 3, 2}, 3u);
            stab(&T[a], deg, ch, 5u + tk_rr(6u), 0u);
            n = hs_pick(x, POOL, 6u, tk_rr(3u));
            for (k = 0; k < n; k++)
                stab(&T[x[k]], deg, ch, 1u + tk_rr(2u), 80u + tk_rr(120u));
        } else if (mode == 1u) {                    /* the push: the next chord a 16th early, then short ones */
            static const uint8_t POOL[6] = {3, 6, 7, 10, 11, 13};
            stab(&T[15], deg, ch, 3u + tk_rr(3u), 0u), T[15].prob = 254u;
            n = hs_pick(x, POOL, 6u, 1u + tk_rr(2u));
            for (k = 0; k < n; k++)
                stab(&T[x[k]], deg, ch, 1u + tk_rr(2u), 70u + tk_rr(130u));
        } else {                                    /* the pad: held through the bar, perhaps re-struck */
            stab(&T[0], deg, ch, 12u + tk_rr(3u), 0u);
            if (tk_chance(50))
                stab(&T[tk_pick((const uint8_t[]){8, 10, 11}, 3u)], deg, ch, 3u + tk_rr(3u), 150u + tk_rr(80u));
        }
        for (s = 0; s < 16u; s++)
            if (T[s].on)
                T[s].oct = (int8_t)oct;
        break;
    }
    case HF_DUB: {                                  /* one stab (sometimes two) and its echoes, quieter and later */
        uint32_t a = tk_pick((const uint8_t[]){2, 3, 6, 1}, 4u), ne = 2u + tk_rr(2u);
        stab(&T[a], deg, ch, 1u + tk_rr(2u), 0u);
        for (k = 1; k <= ne && a + 3u * k < 16u; k++)
            stab(&T[a + 3u * k], deg, ch, 1u, 100u + k * (40u + tk_rr(20u))), T[a + 3u * k].acc = 255u;
        if (tk_chance(35) && !T[14].on && !T[13].on)
            stab(&T[14], deg, ch, 1u, 190u + tk_rr(40u));
        for (s = 0; s < 16u; s++)
            if (T[s].on)
                T[s].oct = (int8_t)oct;
        break;
    }
    default: {                                      /* hypnotic: the same few short stabs every bar */
        static const uint8_t POOL[8] = {1, 2, 3, 6, 7, 10, 11, 13};
        n = hs_pick(x, POOL, 8u, 2u + tk_rr(2u));
        for (k = 0; k < n; k++)
            stab(&T[x[k]], deg, ch, 1u, k ? 70u + tk_rr(120u) : 0u), T[x[k]].oct = (int8_t)oct;
        break;
    }
    }
    hs_lay(M, T, p);
}
static void hs_bass(tk_mstep_t *M, const tk_pat_t *p)
{
    static tk_mstep_t T[16];
    uint32_t f = hs_flav_of(p), s, k;
    for (s = 0; s < 16u; s++)
        T[s].on = 0;
    switch (f) {
    case HF_JACK: {                                 /* the off-beat bass, a fifth or a 7th now and then, a ghost
                                                     * 16th after it, a pick-up 16th into the next chord */
        uint32_t other = tk_rr(4u), at = tk_pick((const uint8_t[]){10, 14, 6}, 3u), pick = tk_chance(50);
        uint32_t ghost = tk_rr(4u), g = 1u + tk_rr(2u);
        for (s = 2; s < 16u; s += 4u)
            tk_note(&T[s], s == at && other ? (other == 1u ? 4u : other == 2u ? 6u : 2u) : 0u, 0, g, s == 2u ? 0u : 30u + tk_rr(60u),
                    245u);
        if (ghost)                                  /* a soft repeat on the a after one of the off-beats */
            tk_note(&T[ghost * 4u - 1u], 0, 0, 1u, 120u + tk_rr(70u), 225u), T[ghost * 4u - 1u].acc = 255u;
        if (pick && !T[15].on)
            tk_note(&T[15], 0, 0, 1u, 140u + tk_rr(60u), 230u), T[15].prob = 254u;
        break;
    }
    case HF_DEEP: {                                 /* chunky and syncopated, a passing note, a glide */
        static const uint8_t F[3][4] = {{2, 7, 10, 14}, {3, 6, 10, 11}, {2, 10, 11, 14}};
        const uint8_t *x = F[tk_rr(3u)];
        uint32_t pass = tk_pick((const uint8_t[]){4, 6, 2}, 3u), at = 1u + tk_rr(3u);
        for (k = 0; k < 4u; k++) {
            tk_note(&T[x[k]], k == at ? pass : 0u, 0, k == 0u ? 3u : 1u + tk_rr(2u), k == 0u ? 0u : 40u + k * 40u, 245u);
            if (k == at)
                T[x[k]].sld = 90u;                  /* (it glides there from about a third of the energy) */
        }
        break;
    }
    case HF_DUB: {                                  /* long and round: the root held, an answer later */
        uint32_t a = tk_pick((const uint8_t[]){2, 3, 2}, 3u), b2 = tk_pick((const uint8_t[]){10, 11, 14, 7}, 4u);
        tk_note(&T[a], 0, 0, 4u + tk_rr(4u), 0u, 250u);
        tk_note(&T[b2], tk_pick((const uint8_t[]){0, 0, 4, 6, 2}, 5u), b2 == 14u ? -1 : 0, 2u + tk_rr(2u), 60u + tk_rr(60u),
                240u);
        T[b2].sld = 70u;
        if (tk_chance(35) && b2 != 14u)
            tk_note(&T[15], 0, -1, 1u, 170u + tk_rr(50u), 225u), T[15].prob = 254u;
        break;
    }
    default: {                                      /* hypnotic: rolling between the kicks, the off-beat pushed;
                                                     * which 16ths roll changes, and where its one other note sits */
        static const uint8_t ROLL[4] = {0xE, 0x6, 0xC, 0xA};   /* bits 1-3: the e, the and, the a of each beat */
        uint32_t r = ROLL[tk_rr(4u)], skip = tk_rr(5u), pass = tk_rr(4u);
        for (s = 0; s < 16u; s++) {
            uint32_t q = s & 3u;
            if (!((r >> q) & 1u) || (skip && s == skip * 3u + 1u))
                continue;
            tk_note(&T[s], 0, 0, 1u, q == 2u ? 0u : q == 3u ? 70u + tk_rr(40u) : 130u + tk_rr(60u), 245u);
            T[s].acc = q == 2u ? 50u : 255u;
            T[s].sld = 255u;
        }
        if (pass) {                                 /* the 7th, the 5th or the 3rd once a bar */
            s = tk_pick((const uint8_t[]){15, 11, 7, 14}, 4u);
            if (T[s].on)
                T[s].deg = (uint8_t)(pass == 1u ? 6u : pass == 2u ? 4u : 2u);
        }
        break;
    }
    }
    for (s = 0; s < 16u; s++)                       /* a round house bass, not an acid line: the glides written
                                                     * above stay, no others; accents only now and then */
        if (T[s].on) {
            if (T[s].sld > 100u)
                T[s].sld = 255u;
            if (T[s].acc != 255u && T[s].acc != 50u)
                T[s].acc = (uint8_t)(140u + tk_rr(115u));
        }
    hs_lay(M, T, p);
}

/* LOW END (techno): the bass never starts with the four-to-the-floor kick. A note on a beat moves to the off-beat
 * 8th after it (the classic), else to the next free 16th, else it goes; the sequencer keeps the rule for a kick
 * off the beats */
static void bass_off_beats(tk_mstep_t *M)
{
    static const uint8_t TO[3] = {2, 1, 3};
    uint32_t s, k;
    for (s = 0; s < TK_MMAX; s += 4u)
        if (M[s].on) {
            for (k = 0; k < 3u; k++)
                if (!M[s + TO[k]].on) {
                    M[s + TO[k]] = M[s];
                    if (M[s + TO[k]].gate > 1u && TO[k] > 1u)
                        M[s + TO[k]].gate = (uint8_t)(M[s + TO[k]].gate - 1u);
                    break;
                }
            M[s].on = 0;
        }
}
static void mel_once(tk_pat_t *p, uint32_t lane, uint32_t seed)
{
    static tk_mstep_t cand[TK_MMAX], best[TK_MMAX];
    uint32_t s, c, bd = 0;
    tk_mstep_t *M = p->m[lane & 1u];
    tk_seed(seed ^ (lane ? 0xA5A5A5u : 0x5A5A5Au));
    for (c = 0; c < 5u; c++) {
        uint32_t d;
        for (s = 0; s < TK_MMAX; s++) {
            tk_mstep_t *m = &cand[s];
            m->on = m->deg = m->prio = m->prob = m->gate = m->acc = m->sld = m->jmp = m->chord = 0;
            m->oct = 0;
        }
        if (p->style == ST_TRIP)
            lane ? tr_bass(cand, p) : tr_lead(cand, p);
        else if (p->style == ST_HOUSE)
            lane ? hs_bass(cand, p) : hs_lead(cand, p);
        else if (lane)
            gen_bass(cand, p->style, p);
        else
            gen_lead(cand, p->style);
        if (lane && (p->style == ST_HYPNO || p->style == ST_PEAK || p->style == ST_MINIMAL || p->style == ST_GROOVE ||
                     p->style == ST_DUB))
            bass_off_beats(cand);
        for (s = 0; s < TK_MMAX; s++)               /* the first note, if any, is always there */
            if (cand[s].on) {
                cand[s].prio = 0;
                break;
            }
        d = mel_dist(cand, M) + tk_rr(6u);
        if (!c || d > bd) {
            bd = d;
            for (s = 0; s < TK_MMAX; s++)
                best[s] = cand[s];
        }
    }
    if (p->style != ST_TRIP && p->style != ST_HOUSE) {   /* bars 3 and 4: the core again, the rest from another take: the line's answer
                                  * (TRIP: the progression runs through all four bars as it is) */
        uint32_t keep = s = 0;
        for (s = 0; s < TK_MMAX; s++) {
            tk_mstep_t *m = &cand[s];
            m->on = m->deg = m->prio = m->prob = m->gate = m->acc = m->sld = m->jmp = m->chord = 0;
            m->oct = 0;
        }
        if (lane)
            gen_bass(cand, p->style, p);
        else
            gen_lead(cand, p->style);
        for (s = 32u; s < TK_MMAX; s++) {
            const tk_mstep_t *a = &best[s - 32u], *b = &cand[s - 32u];
            if (tk_hypnotic_style(p->style))        /* techno: no answer, the motif just keeps turning (rhythm
                                                     * dictates melody: no narrative phrases) */
                continue;
            if (a->on && a->prio <= 100u)
                best[s] = *a;
            else if (b->on && b->prio > 100u)
                best[s] = *b;
            else
                best[s].on = 0;
        }
        (void)keep;
    }
    for (s = 0; s < TK_MMAX; s++)
        M[s] = best[s];
}

/* Variations on a line, so a three-hour set never runs out of new ones in one style (each is a thing producers do
 * to a riff between sections): move the whole line one to six 16ths later (the same riff, a new syncopation);
 * recolour the notes after the first with one other degree (the riff on the minor third, the fifth, the seventh);
 * move the line's centre up a fourth, fifth or sixth (the break of a track); answer notes two or three 16ths after
 * (the delay a dub engineer would add). The bass of electro and breaks stays on its kick. */
/* the line's own cycle: the shortest p (1-16) it repeats with from its first step to its last but one cycle
 * (a rotation's seam allowed), 16 if none */
static uint32_t mel_period(const tk_mstep_t *M)
{
    uint32_t p, s;
    for (p = 1; p < 16u; p++) {
        uint32_t bad = 0;
        for (s = 0; s + p < TK_MMAX; s++)
            bad += M[s].on != M[s + p].on || (M[s].on && M[s].deg != M[s + p].deg);
        if (bad <= p)
            return p;
    }
    return 16u;
}
static void mel_vary(tk_mstep_t *M, uint32_t st, uint32_t lane)
{
    static tk_mstep_t t[TK_MMAX];
    uint32_t s, k, what = 1u + tk_rr(15u);
    if (st == ST_TRIP || st == ST_HOUSE)
        what &= 8u;                                 /* TRIP, HOUSE: only the dub echo; the harmony stays as written */
    if ((what & 1u) && !(lane && (st == ST_ELECTRO || st == ST_BREAKS))) {
        static const uint8_t R[6] = {1, 2, 3, 4, 6, 10};
        uint32_t r = R[tk_rr(6u)];
        for (s = 0; s < TK_MMAX; s++)
            t[(s + r) % TK_MMAX] = M[s];
        for (s = 0; s < TK_MMAX; s++)
            M[s] = t[s];
    }
    if (tk_hypnotic_style(st))
        what &= 1u | 2u;                            /* techno: a new syncopation or a new colour, never the line
                                                     * moved up a fourth (the "break of the track" narrative) */
    if (what & 2u) {
        uint32_t c = lane ? tk_pick((const uint8_t[]){2, 3, 4, 6}, 4u) : tk_pick((const uint8_t[]){1, 2, 4, 6, 7}, 5u);
        if (tk_hypnotic_style(st)) {                /* techno: the same places in every turn of the loop take the
                                                     * colour, so it stays a loop (the 16 steps, or its own cycle) */
            uint32_t per = mel_period(M), pick = 0;
            for (k = 1; k < per; k++)
                pick |= (uint32_t)tk_chance(45) << k;
            for (s = 0; s < TK_MMAX; s++)
                if (M[s].on && ((pick >> (s % per)) & 1u))
                    M[s].deg = (uint8_t)c;
        } else
            for (s = 0, k = 0; s < TK_MMAX; s++)
                if (M[s].on && k++ && tk_chance(45))
                    M[s].deg = (uint8_t)c;
    }
    if (what & 4u) {
        uint32_t o = tk_pick((const uint8_t[]){3, 4, 5}, 3u);
        for (s = 0; s < TK_MMAX; s++)
            if (M[s].on) {
                uint32_t d = M[s].deg + o;
                M[s].deg = (uint8_t)(d > 13u ? d - 7u : d);
            }
    }
    if ((what & 8u) && st != ST_ELECTRO && st != ST_BREAKS && st != ST_HYPNO) {
        uint32_t e = 2u + tk_rr(2u);
        for (s = 0; s + e < TK_MMAX; s++)
            if (M[s].on && M[s].prio <= 100u && !M[s + e].on && (s + e) % 16u != 0u && tk_chance(50)) {
                M[s + e] = M[s];
                M[s + e].prio = (uint8_t)(140u + tk_rr(100u));
                M[s + e].prob = 200u;
                s += e;
            }
    }
    for (s = 0; s < TK_MMAX; s++)                   /* the first note stays the core */
        if (M[s].on) {
            M[s].prio = 0;
            break;
        }
}

/* a new line, made eight times: the take furthest from every line this lane played in the set (tk_set) is kept */
static void mfp_of(const tk_mstep_t *M, uint8_t *f)
{
    uint32_t s;
    for (s = 0; s < TK_MMAX; s++)
        f[s] = M[s].on ? (uint8_t)(1u + M[s].deg + 16u * (uint8_t)(M[s].oct + 1)) : 0u;
}
static uint32_t mfp_dist(const uint8_t *a, const uint8_t *b)
{
    uint32_t s, d = 0;
    for (s = 0; s < TK_MMAX; s++)
        d += a[s] != b[s] ? ((!a[s]) != (!b[s]) ? 2u : 1u) : 0u;
    return d;
}
/* SPACE (Berghain, Tresor): the tension comes from rhythm and sound, not from a busy line or an acid squelch.
 *   SYN B (the T-8) is a dark bass: an accent only now and then (more of them as the energy rises), a slide only
 *   near full energy;
 *   SYN A plays at most 3 core hits a bar; the rest of its line waits for the energy (72-95 %), and a third of the
 *   time the line is one hit in two bars, an event, not a riff */
static void mel_space(tk_mstep_t *M, uint32_t lane, uint32_t style)
{
    uint32_t s, b, n;
    if (lane) {
        for (s = 0; s < TK_MMAX; s++)
            if (M[s].on) {
                if (M[s].acc < 255u)
                    M[s].acc = (uint8_t)(130u + tk_rr(125u));   /* (accents from about half the energy) */
                M[s].sld = (uint8_t)(style == ST_DUB ? 255u : 215u + tk_rr(40u));
            }
        return;
    }
    if (style != ST_DUB && tk_chance(33)) {         /* an event: the line's first hit, once in two bars */
        tk_mstep_t first = {0};
        for (s = 0; s < TK_MMAX && !M[s].on; s++)
            ;
        if (s < TK_MMAX)
            first = M[s];
        for (s = 0; s < TK_MMAX; s++)
            M[s].on = 0;
        if (first.on) {
            uint32_t at = tk_pick((const uint8_t[]){2, 3, 6, 10}, 4u);
            first.prio = 0, first.gate = (uint8_t)(first.gate < 2u ? 2u : first.gate);
            M[at] = first, M[32u + at] = first;
        }
        return;
    }
    for (b = 0; b < 4u; b++)
        for (s = b * 16u, n = 0; s < b * 16u + 16u; s++)
            if (M[s].on && M[s].prio < 160u && ++n > 3u)
                M[s].prio = (uint8_t)(190u + tk_rr(55u));   /* (the rest of the line comes in from 72 %) */
}
static void mel_lock(tk_mstep_t *best, uint32_t style)
{
    uint32_t s;
    if (tk_hypnotic_style(style) || style == ST_GROOVE) {
        /* techno: a loop is a loop. Its own cycle (a bar, or 3, 5, 7 steps) made exact over the four bars, so AUTO
         * plays it at its true length (odd cycles turn against the bar, never reset at bar 4) */
        static const uint8_t CYC[8] = {3, 4, 5, 6, 7, 8, 12, 16};   /* the cycles the generators make */
        uint32_t per = 0, i, notes = 0;
        for (s = 0; s < TK_MMAX; s++)
            notes += best[s].on;
        for (i = 0; i < 8u && !per; i++) {
            uint32_t p2 = CYC[i], bad = 0;
            if (notes * p2 < TK_MMAX / 2u)          /* (too few notes for so short a cycle: not one) */
                continue;
            for (s = 0; s + p2 < TK_MMAX; s++)
                bad += best[s].on != best[s + p2].on || (best[s].on && best[s].deg != best[s + p2].deg);
            if (bad <= (p2 < 4u ? p2 : 4u))         /* (a rotation's one seam allowed) */
                per = p2;
        }
        if (per)
            for (s = per; s < TK_MMAX; s++)
                best[s] = best[s - per];
    }
}
static uint8_t tk_hold_var;                         /* 1: the line keeps the pattern's harmony (var), REC */
static void tk_gen_melody(tk_pat_t *p, uint32_t lane, uint32_t seed)
{
    static tk_mstep_t keep[TK_MMAX], best[TK_MMAX];
    static uint8_t f[TK_MMAX], cur[TK_MMAX];
    uint32_t c, h, s, bd = 0, n, sad = 0;
    lane &= 1u;
    if (lane == 0u && (tk_hypnotic_style(p->style) || p->style == ST_BREAKS || p->style == ST_ELECTRO)) {
        tk_seed(seed ^ 0x5349u);
        s = tk_rr(100u);                            /* 1 the sigh, 2 the churn */
        n = p->style == ST_HYPNO ? 24u : p->style == ST_PEAK ? 16u : p->style == ST_DUB || p->style == ST_MINIMAL ? 6u : 10u;
        sad = s < n ? 2u : s < n + (tk_hypnotic_style(p->style) ? 26u : 16u) ? 1u : 0u;
    }
    if (p->style == ST_HOUSE && lane == 0u && !tk_hold_var) {       /* HOUSE: a new chord line brings a new progression too */
        tk_seed(seed ^ 0x484F5553u);
        p->var = (uint8_t)((p->var & 0xF0u) | hs_pick_prog(hs_flav_of(p), p->var & 15u));
    }
    if (tk_cell_style(p->style) && lane == 0u && !tk_hold_var) {   /* techno: a new SYN A line chooses its pitches: the scale, or a
                                                     * cell (both lines play it) */
        static const uint8_t PCT[TK_NSTYLE] = {60, 50, 35, 60, 0, 0, 0, 40, 0, 0};
        static const uint8_t W[TK_NSTYLE][TK_NCELL] = {   /* each style's cells: weights */
            {1, 1, 4, 4, 2, 3, 2, 3, 5, 4}, {1, 1, 4, 4, 3, 2, 4, 3, 4, 2}, {1, 4, 1, 0, 0, 3, 0, 2, 3, 4},
            {3, 3, 3, 3, 1, 1, 1, 2, 3, 3}, {0}, {0}, {0}, {1, 3, 2, 0, 0, 3, 0, 3, 1, 3}, {0}, {0}};
        uint32_t c = 0, i, tot = 0, r;
        tk_seed(seed ^ 0x43454C4Cu);
        if (tk_chance(PCT[p->style])) {
            for (i = 0; i < TK_NCELL; i++)
                tot += W[p->style][i];
            r = tk_rr(tot);
            for (i = 0; i < TK_NCELL && r >= W[p->style][i]; i++)
                r -= W[p->style][i];
            c = i + 1u;
        }
        if (sad)                                    /* (both need pitches to move through) */
            c = tk_pick((const uint8_t[]){0, 0, 9, 9, 10, 8}, 6u);
        p->var = (uint8_t)((p->var & 15u) | (c << 4));
    }
    if (p->style == ST_TRIP && lane == 0u && !tk_hold_var) {        /* a new Nyx line brings a new progression (the bass follows it) */
        uint32_t pr;
        tk_seed(seed ^ 0x54524950u);
        do
            pr = tk_rr(TR_NPROG);
        while (pr == p->var % TR_NPROG);
        p->var = (uint8_t)pr;
    }
    n = tk_set.mn[lane];
    for (s = 0; s < TK_MMAX; s++)
        keep[s] = p->m[lane][s];
    mfp_of(keep, cur);
    for (c = 0; c < 8u || (bd < 16u && c < 24u); c++) {   /* (a line too close to one of the set: more takes) */
        uint32_t m, d;
        for (s = 0; s < TK_MMAX; s++)
            p->m[lane][s] = keep[s];
        mel_once(p, lane, seed + c * 0x632BE5ABu);
        if (sad == 1u)
            gen_sigh(p->m[0]);
        else if (sad)
            gen_churn(p->m[0]);
        else if (p->style != ST_TRIP && p->style != ST_HOUSE && (c >= 2u || tk_chance(40)))   /* (TRIP, HOUSE keep their
                                                                                     * harmony as written) */
            mel_vary(p->m[lane], p->style, lane);
        if (lane && tk_hypnotic_style(p->style))   /* techno bass: within the octave, never root - octave - root */
            for (s = 0; s < TK_MMAX; s++)
                if (p->m[1][s].on) {
                    if (p->m[1][s].deg >= 7u)
                        p->m[1][s].deg = (uint8_t)(p->m[1][s].deg - 7u);
                    p->m[1][s].jmp = 255u;          /* (no jump up as the energy rises, either) */
                }
        if (!sad && (tk_hypnotic_style(p->style) || p->style == ST_GROOVE))
            mel_space(p->m[lane], lane, p->style);
        if (!sad)
            mel_lock(p->m[lane], p->style);
        mfp_of(p->m[lane], f);
        m = mfp_dist(f, cur);
        for (h = 0; h < n; h++)
            if ((d = mfp_dist(f, tk_set.mel[lane][h])) < m)
                m = d;
        m = taste_mark(m * 4u, taste_line(p->m[lane], p, lane));   /* (times 4: a mark is finer than a step) */
        if (!c || m > bd) {
            bd = m;
            for (s = 0; s < TK_MMAX; s++)
                best[s] = p->m[lane][s];
        }
    }
    for (s = 0; s < TK_MMAX; s++)
        p->m[lane][s] = best[s];
    mfp_of(best, tk_set.mel[lane][tk_set.mi[lane]]);
    tk_set.mi[lane] = (uint8_t)((tk_set.mi[lane] + 1u) % TK_HIST);
    if (tk_set.mn[lane] < TK_HIST)
        tk_set.mn[lane]++;
}
