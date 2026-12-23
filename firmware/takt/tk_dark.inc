/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: 2026 */
/* ------------------------------------------------------------------ no major chords, ever
 * Each part is minor by itself, but parts add up: an A flat in the bass under a C minor chord is A flat major 7. So
 * before a synth's note goes out it is heard against what sounds or still rings on the other two (a chord counts for
 * a bar: it hangs in the delays), in every combination, since any of them may end first. A note that would make the
 * whole major moves: the bass to the chord's root or fifth, SYN A to its nearest neighbour in the scale, its second
 * voice to a seventh, a fifth or the octave; a bass note already sounding under a new chord ends as the chord comes.
 * tests/takt/major_test.c listens to the MIDI TAKT sends and names every chord in it. */
static uint32_t sq_nts_note(uint32_t n1);
static void sq_mel_release(uint32_t lane, uint32_t t, int slide);
static void sq_end_others(uint32_t l, uint32_t t);
typedef struct { uint16_t pc; uint8_t lo; } dk_t;   /* pitch classes, the lowest note (255: nothing) */
static uint32_t dk_up(uint32_t pc, uint32_t k) { return ((pc >> k) | (pc << (12u - k))) & 0xFFFu; }   /* bit r: r + k is in */
/* a major triad (alone, or with its root in the bass), or a major third over the bass with nothing minor about it */
static int dk_major(uint32_t pc, uint32_t lo)
{
    uint32_t tri = pc & dk_up(pc, 4) & dk_up(pc, 7), six = dk_up(pc, 9), b = 1u << (lo % 12u);
    return (tri & (~six | b)) || (b & dk_up(pc, 4) & ~dk_up(pc, 3) & ~six);
}
static void dk_add(dk_t *d, uint32_t n)
{
    d->pc |= (uint16_t)(1u << (n % 12u));
    if (n < d->lo)
        d->lo = (uint8_t)n;
}
/* three parts, 0 SYN A, 1 SYN B, 2 the NTS-1: is any of them, or any together, major? */
static int dk_any(const dk_t p[3], uint32_t drop)
{
    uint32_t m, i;
    for (m = 1; m < 8u; m++) {
        uint32_t pc = 0, lo = 255;
        for (i = 0; i < 3u; i++)
            if ((m >> i) & 1u) {
                uint32_t l = i == 2u && p[2].lo != 255u ? p[2].lo - drop : p[i].lo;
                pc |= p[i].pc;
                if (l < lo)
                    lo = l;
            }
        if (lo != 255u && dk_major(pc, lo))
            return 1;
        if ((m & 2u) && p[1].lo != 255u && dk_major(pc, p[1].lo))   /* (the bass, whatever its octave: the NTS-1 ALONE
                                                     * plays it lower) */
            return 1;
    }
    return 0;
}
static int dk_bad(const dk_t p[3], uint32_t ty)
{
    uint32_t n = 0, i, top = 0;
    if (dk_any(p, 0))
        return 1;
    if (p[2].lo == 255u)
        return 0;
    for (i = 0; i < 4u && TK_CW_CHORDS[ty][i] != 99; i++)   /* the DROP voicing: its third voice lies lowest */
        n++;
    if (n < 3u)
        return 0;
    top = (uint32_t)TK_CW_CHORDS[ty][n - 2u];
    return top < 12u && dk_any(p, 12u - top);
}
static dk_t dk_chord(uint32_t n, uint32_t ty)
{
    dk_t d = {0, 255};
    uint32_t i;
    for (i = 0; i < 4u && TK_CW_CHORDS[ty % CW_NCH][i] != 99; i++)
        dk_add(&d, n + (uint32_t)TK_CW_CHORDS[ty % CW_NCH][i]);
    return d;
}
/* what sounds, or still rings, at t */
static void dk_now(dk_t p[3], uint32_t t)
{
    uint32_t l, bar = sq_tick_q8() * SQ_TPQ * 4u;
    for (l = 0; l < TK_NL; l++) {
        p[l].pc = 0, p[l].lo = 255;
        if (!sq.dk_n[l][0] || !(sq.held_slide[l] || (int32_t)(sq.m_end[l] - t) > 0 ||
                                (sq.dk_n[l][1] && t - sq.dk_t[l] < bar)))
            continue;
        dk_add(&p[l], sq.dk_n[l][0]);
        if (sq.dk_n[l][1])
            dk_add(&p[l], sq.dk_n[l][1]);
    }
    p[2].pc = 0, p[2].lo = 255;
    if (sq.dk_c && sq_nts_on() && (t - sq.dk_ct < bar || (int32_t)(sq.dk_ce - t) > 0))
        p[2] = dk_chord(sq.dk_c, sq.dk_ty);
}
static void dk_note(uint32_t l, uint32_t n1, uint32_t n2, uint32_t t)
{
    sq.dk_n[l][0] = (uint8_t)n1, sq.dk_n[l][1] = (uint8_t)n2, sq.dk_t[l] = t;
}
static int dk_with(const dk_t p0[3], uint32_t l, uint32_t n1, uint32_t n2)
{
    dk_t p[3];
    p[0] = p0[0], p[1] = p0[1], p[2] = p0[2];
    p[l].pc = 0, p[l].lo = 255;
    dk_add(&p[l], n1);
    if (n2)
        dk_add(&p[l], n2);
    return dk_bad(p, sq.dk_ty % CW_NCH);
}
static int dk_clash(uint32_t l, uint32_t n1, uint32_t n2, uint32_t t)
{
    dk_t p[3];
    dk_now(p, t);
    return dk_with(p, l, n1, n2);
}
static uint32_t dk_scale(void)                      /* the pitch classes the pattern may use */
{
    const uint8_t *sc = tk_cell_of(&sq.pat);
    uint32_t i, m = 0;
    if (!sc)
        sc = TK_SCALES[sq.k.scale % TK_NSCALE];
    for (i = 0; i < 7u; i++)
        m |= 1u << ((sc[i] + sq.k.root) % 12u);
    return m;
}
static uint32_t dk_near(uint32_t n, uint32_t pc)    /* the note of that pitch class nearest to n */
{
    uint32_t up = (pc + 12u - n % 12u) % 12u;
    return up <= 6u ? (n + up > 127u ? n + up - 12u : n + up) : (n + up < 24u ? n + up : n + up - 12u);
}
static uint32_t dk_move(const dk_t p[3], uint32_t l, uint32_t n, uint32_t n2)   /* the nearest dark note of the scale */
{
    uint32_t i, sc = dk_scale();
    for (i = 2; i < 14u; i++) {
        uint32_t c = (i & 1u) ? n + i / 2u : n - i / 2u;   /* one down, one up, two down .. */
        if (c >= 12u && c < 128u && ((sc >> (c % 12u)) & 1u) && !dk_with(p, l, c, n2))
            return c;
    }
    return 0;
}
/* a bass note as it may sound at t */
static uint32_t dk_bass(uint32_t n, uint32_t t)
{
    dk_t p[3];
    uint32_t r, a, b, sc = dk_scale();
    dk_now(p, t);
    if (!dk_with(p, 1, n, 0))
        return n;
    r = p[2].lo != 255u ? sq.dk_c : p[0].lo != 255u ? sq.dk_n[0][0] : sq.k.root;
    a = dk_near(n, r % 12u), b = dk_near(n, (r + 7u) % 12u);
    if (!dk_with(p, 1, a, 0))
        return a;
    if (((sc >> (b % 12u)) & 1u) && !dk_with(p, 1, b, 0))
        return b;
    b = dk_move(p, 1, n, 0);
    return b ? b : a;
}
/* SYN A's note or two at t; nts: a new chord starts on the NTS-1 with it, which takes the place of the last one */
static void dk_lead(uint32_t *n1, uint32_t *n2, const tk_mstep_t *m, uint32_t t, int nts)
{
    static const uint8_t UP[6] = {10, 7, 5, 3, 15, 12};
    uint8_t ty = sq.dk_ty;
    uint32_t i, sc = dk_scale();
    dk_t p[3], q[3];
    dk_now(p, t);
    if (nts) {
        const tk_mstep_t c = sq_nts_step(m);
        sq.dk_ty = (uint8_t)sq_nts_type(&c, sq.tick / 6u);   /* (sq_nts_chord, right after this, sets the same) */
        p[2] = dk_chord(sq_nts_note(c.deg == m->deg ? *n1 : sq_note_of(0, &c, 0, 0)), sq.dk_ty);
    }
    q[0] = p[0], q[2] = p[2], q[1].pc = 0, q[1].lo = 255;   /* without the bass: a bass note that is in the way ends */
    if (dk_with(q, 0, *n1, 0)) {
        uint32_t c = dk_move(q, 0, *n1, 0);
        if (c)
            *n1 = c;
    }
    if (*n2 && dk_with(q, 0, *n1, *n2)) {
        for (i = 0; i < 6u; i++)
            if (((sc >> ((*n1 + UP[i]) % 12u)) & 1u) && *n1 + UP[i] < 128u && !dk_with(q, 0, *n1, *n1 + UP[i]))
                break;
        *n2 = i < 6u ? *n1 + UP[i] : 0u;
    }
    if (p[1].lo != 255u && dk_with(p, 0, *n1, *n2)) {
        sq_end_others(1, t);
        sq_mel_release(1, t, 0);
        sq.held_slide[1] = 0;
        sq.dk_n[1][0] = 0;
        sq.m_end[1] = t;
    }
    if (nts)
        sq.dk_ty = ty;
}
