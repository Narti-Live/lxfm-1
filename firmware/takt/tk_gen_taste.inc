/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: 2026 */
/* ------------------------------------------------------------------ TASTE: a pattern is judged before it is heard
 * Every NEW DRUMS and every new line is made many times; until 1.0 the take kept was only the one furthest from the
 * rest of the set. Now each take is also marked down for what makes a loop weak or cheesy, and the best of both wins:
 *   drums   too much going on (a crowd of percussion, three voices on one step), percussion stiff on the beat, a
 *           snare or clap roll, ratchets all over, a loud backbeat doubled by the snare, or nothing between the kicks;
 *   lines   a tune instead of a motif (notes climbing or falling in a row, more than three pitches in techno), a
 *           crowded SYN A, an empty or one-note-a-loop bass.
 * 0 = nothing to say against it */
#define TASTE_MID 186u                              /* what plays up to about 70 % energy */

static uint32_t taste_drums(const tk_pat_t *p)
{
    uint32_t v, s, bad = 0, perc = 0, onbeat = 0, low = 0, crowd = 0, rat = 0, run = 0, roll = 0, back = 0, between = 0;
    int techno = tk_cell_style(p->style) && p->style != ST_GROOVE;   /* (GROOVE lives on its percussion) */
    for (s = 0; s < TK_DMAX; s++) {
        uint32_t here = 0, sc = 0, loudc = 0, snare = 0;
        for (v = 0; v < TK_NV; v++) {
            uint32_t len = p->d[v].len ? p->d[v].len : TK_DMAX;
            const tk_dstep_t *h = &p->d[v].s[s % len];
            if (!h->vel || h->prio > TASTE_MID)
                continue;
            rat += (h->flag & DF_RAT) != 0u;
            if (v == V_KICK)
                continue;
            here++;
            if ((s & 3u) && h->prio <= 140u)
                between++;
            if (v == V_SNARE || v == V_CLAP)
                sc = 1;
            if (v == V_CLAP && (s & 7u) == 4u && h->vel >= 90u)
                loudc = 1;
            if (v == V_SNARE && (s & 7u) == 4u && h->vel >= 80u)
                snare = 1;
            if (v == V_DRUM1 || v == V_DRUM2 || v == V_MULTI || v == V_HH2 || v == V_SNARE)
                perc++;
            if (v == V_DRUM1 || v == V_DRUM2 || v == V_MULTI)
                low++, onbeat += (s & 3u) == 0u;
        }
        crowd += here >= 3u;
        run = sc ? run + 1u : 0u;
        roll += run == 4u;
        back += loudc && snare;
    }
    bad += roll ? 3u : 0u;
    bad += rat > 6u;
    if (techno) {                                   /* (counts over the four bars) */
        bad += perc > 48u ? 1u : 0u;
        bad += perc > 72u ? 2u : 0u;
        bad += crowd > 12u ? 1u : 0u;
        bad += crowd > 24u ? 1u : 0u;
        bad += low >= 8u && onbeat * 5u > low * 2u;
        bad += back >= 4u ? 2u : 0u;
        bad += between < 8u ? 2u : 0u;
    } else {
        bad += perc > (p->style == ST_DEEP ? 60u : 96u) ? 1u : 0u;   /* (DEEP leaves room) */
        bad += crowd > 32u ? 1u : 0u;
        bad += between < 4u ? 1u : 0u;
    }
    return bad;
}

static uint32_t taste_line(const tk_mstep_t *M, const tk_pat_t *p, uint32_t lane)
{
    const uint8_t *cell = tk_cell_of(p);
    uint32_t s, bad = 0, n = 0, pcs = 0, npc = 0, up = 0, down = 0, tune = 0;
    int32_t last = -99;
    int techno = tk_cell_style(p->style);
    if (p->style == ST_TRIP)
        return 0;                                   /* (its own harmony) */
    for (s = 0; s < TK_MMAX; s++) {
        int32_t d;
        if (!M[s].on || M[s].prio > TASTE_MID)
            continue;
        n++;
        d = (int32_t)(M[s].deg % 7u);
        pcs |= 1u << (cell ? cell[d] : (uint32_t)d + 12u);
        d = (cell ? (int32_t)cell[d] : d * 2) + 12 * ((int32_t)M[s].deg / 7 + M[s].oct);
        if (last != -99) {                          /* three moves the same way in a row: a tune */
            up = d > last ? up + 1u : 0u;
            down = d < last ? down + 1u : 0u;
            tune += up == 3u || down == 3u;
        }
        last = d;
    }
    while (pcs)
        npc += pcs & 1u, pcs >>= 1;
    if (!n)
        return 5u;
    if (techno) {
        bad += npc > 3u ? 2u : 0u;
        bad += tune ? 2u : 0u;
        if (lane)
            bad += n < 4u ? 2u : 0u;
        else
            bad += n > 24u ? 1u : 0u;               /* (six a bar) */
    } else {
        bad += tune > 4u ? 1u : 0u;
        bad += npc > 6u ? 1u : 0u;
    }
    return bad;
}
/* the distance from the set, marked down by the taste */
static uint32_t taste_mark(uint32_t dist, uint32_t bad) { return dist * 4u / (4u + 3u * bad); }
