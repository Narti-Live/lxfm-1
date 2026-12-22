/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: 2026 */
/* ------------------------------------------------------------------ REC: your own patterns
 * The FM-1 as a drum machine you play: eight drums on 16 steps and three synth tracks (T-8, NYX, NTS-1) with their own
 * lengths, recorded by hand, quantised, over a loop that never stops. What you see is what plays: no hidden priorities,
 * no chance, no scale maps. A step keeps its pitch as semitones over the key's root. */
#pragma once
#define RC_NS 16u                                   /* drum steps */
#define RC_NL 3u                                    /* synth tracks: 0 NYX (SYN A), 1 T-8 (SYN B), 2 NTS-1 */
enum { RL_NYX, RL_T8, RL_NTS };
#define RC_N0 25                                    /* a note is stored as semitones over the root + this (1 .. 127) */
typedef struct { uint8_t vel, flag; } rc_dstep_t;   /* vel 0: empty, else 4k + 3 (5 bits in flash: rc_vel); flag:
                                                     * DF_OPEN, DF_RAT as tk_dstep_t */
static uint32_t rc_vel(uint32_t v) { return !v ? 0u : v < 7u ? 7u : v > 127u ? 127u : v | 3u; }
/* n 0: rest; gate in quarter steps 1 .. 255; fl: bit 0 accent, bit 1 slides into the next, bits 2-7: NYX its second
 * note's semitones above (0 none), NTS-1 its chord (CW_*) */
typedef struct { uint8_t n, gate, fl; } rc_sstep_t;
#define RF_ACC 1u
#define RF_SLD 2u
typedef struct {
    rc_dstep_t d[TK_NV][RC_NS];
    rc_sstep_t s[RC_NL][TK_MMAX];
    uint8_t len[RC_NL];                             /* how many steps play: 3 4 6 8 12 16 32 64 */
    uint8_t base[RC_NL];                            /* how many are written: a longer length repeats them until you
                                                     * record there (nothing is lost by turning the length either way) */
    uint8_t style;                                  /* the groove: its swing and micro-timing (TK_STYLE_SWING) */
    uint8_t var, vst;                               /* what the generated synth lines share: their pitch cell or chords
                                                     * (tk_pat_t.var), valid for style vst - 1 (0: none) */
    uint8_t rsv;
} rc_pat_t;
#define RC_NLEN 8u
static const uint8_t RC_LENS[RC_NLEN] = {3, 4, 6, 8, 12, 16, 32, 64};

/* the same pattern as the sequencer plays it: the drums and SYN A / B in a tk_pat_t, the rest here */
typedef struct {
    tk_mstep_t n[TK_MMAX];                          /* the NTS-1's track (deg as below, chord: its CW_* type) */
    uint8_t len[RC_NL];
} rc_ext_t;
#define RC_DEG0 64                                  /* in REC a tk_mstep_t's deg is semitones over the root + this */

/* pattern 00: the kick on every beat, the open hat between them, the snare on the second and fourth; no synths */
static void rc_basic_drums(rc_pat_t *p)
{
    uint32_t v, s;
    for (v = 0; v < TK_NV; v++)
        for (s = 0; s < RC_NS; s++)
            p->d[v][s].vel = p->d[v][s].flag = 0;
    for (s = 0; s < RC_NS; s += 4u) {
        p->d[V_KICK][s].vel = s ? 119u : 123u;
        p->d[V_HH1][s + 2u].vel = 99u;
        p->d[V_HH1][s + 2u].flag = DF_OPEN;
    }
    p->d[V_SNARE][4].vel = p->d[V_SNARE][12].vel = 107u;
    p->style = ST_HYPNO;                            /* (straight) */
}
static void rc_clear_synth(rc_pat_t *p, uint32_t l)
{
    uint32_t s;
    for (s = 0; s < TK_MMAX; s++)
        p->s[l][s].n = p->s[l][s].gate = p->s[l][s].fl = 0;
    p->base[l] = p->len[l];
}
static void rc_basic(rc_pat_t *p)
{
    uint32_t l;
    rc_basic_drums(p);
    for (l = 0; l < RC_NL; l++) {
        p->len[l] = 16;
        rc_clear_synth(p, l);
    }
    p->var = p->vst = p->rsv = 0;
}
static int rc_synth_empty(const rc_pat_t *p, uint32_t l)
{
    uint32_t s;
    for (s = 0; s < p->base[l] && !p->s[l][s].n; s++)
        ;
    return s >= p->base[l];
}
/* a pattern from flash is only used if it makes sense (the sequencer divides by its lengths) */
static int rc_valid(const rc_pat_t *p)
{
    uint32_t l, i, a, b;
    for (l = 0; l < RC_NL; l++) {
        a = b = 0;
        for (i = 0; i < RC_NLEN; i++)
            a |= p->len[l] == RC_LENS[i], b |= p->base[l] == RC_LENS[i];
        if (!a || !b)
            return 0;
    }
    return p->style < TK_NSTYLE;
}
/* the step a synth's step s really is: past what is written, the written part again */
static uint32_t rc_at(const rc_pat_t *p, uint32_t l, uint32_t s) { return s < p->base[l] ? s : p->base[l] ? s % p->base[l] : 0u; }

/* Everything you record plays with K1 / K3 (energy) at half or more. Turned down below that they thin the pattern out
 * by its places in the bar, the ones that carry the groove last: live, nothing is changed in it */
static uint32_t rc_dprio(uint32_t v, uint32_t s)
{
    uint32_t q = s & 3u;
    if (v == V_KICK)
        return s == 0u ? 0u : s == 8u ? 64u : q == 0u ? 128u : 190u;
    if (v == V_HH1)
        return q == 2u ? 60u : 118u;
    if (v == V_SNARE || v == V_CLAP)
        return (s & 7u) == 4u ? 75u : 126u;
    return q == 2u ? 92u : q == 0u ? 104u : 112u + (s * 5u + v * 3u) % 24u;
}
static void rc_expand(const rc_pat_t *p, tk_pat_t *o, rc_ext_t *x)
{
    uint32_t v, s, l;
    for (v = 0; v < TK_NV; v++) {
        for (s = 0; s < TK_DMAX; s++) {
            const rc_dstep_t *d = &p->d[v][s % RC_NS];
            tk_dstep_t *t = &o->d[v].s[s];
            t->vel = d->vel, t->flag = d->flag;
            t->prio = (uint8_t)rc_dprio(v, s % RC_NS);
            t->prob = 255;
        }
        o->d[v].len = RC_NS;
    }
    for (l = 0; l < RC_NL; l++) {
        uint32_t first = 1;
        x->len[l] = p->len[l];
        for (s = 0; s < TK_MMAX; s++) {
            const rc_sstep_t *a = &p->s[l][rc_at(p, l, s)];
            tk_mstep_t *m = l == RL_NTS ? &x->n[s] : &o->m[l][s];
            m->on = a->n != 0u;
            m->deg = (uint8_t)((int32_t)a->n - RC_N0 + RC_DEG0);
            m->prio = (uint8_t)(!m->on || first ? 0u : (s & 3u) == 0u ? 45u : (s & 3u) == 2u ? 75u : 100u + (s * 7u) % 30u);
            first = first && !m->on;
            m->prob = 255;
            m->oct = 0;
            m->gate = a->gate ? a->gate : 2u;
            m->acc = (a->fl & RF_ACC) ? 0u : 255u;
            m->sld = (a->fl & RF_SLD) ? 0u : 255u;
            m->jmp = 255;
            m->chord = a->fl >> 2;
        }
    }
    o->style = p->style;
    o->var = 0;
}
