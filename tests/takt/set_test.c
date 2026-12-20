/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: a three-hour set. One style, NEW DRUMS + a new line for both synths every 4 minutes = 45 patterns.
 * Measures how different each pattern is from EVERY earlier one in the set (not just the last). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define MO_USB(P_) 0
#include "../../firmware/takt/tk_core.h"
#include "../../firmware/takt/tk_mout.c"
#include "../../firmware/takt/tk_gen.c"
#include "../../firmware/takt/tk_seq.c"

#define NSET 45u                                    /* 180 min / 4 min */
static uint32_t dm[NSET][TK_NV][4];                 /* drum hits, 4 bars, per voice: 16 bits per bar used */
static uint32_t bb[NSET];                           /* hash of the backbone: kick, snare, clap, closed/open hat, bar 1-2 */
static uint32_t ml[NSET][2][4];                     /* melody: note-on positions per lane, 4 bars */
static uint8_t mp[NSET][2][64];                     /* melody: pitches */

static uint32_t pop(uint32_t x) { uint32_t n = 0; while (x) n += x & 1u, x >>= 1; return n; }

static void snap(const tk_pat_t *p, uint32_t i)
{
    uint32_t v, s, l, h = 2166136261u;
    memset(dm[i], 0, sizeof dm[i]);
    for (v = 0; v < TK_NV; v++)
        for (s = 0; s < 64u; s++)
            if (p->d[v].s[s].vel)
                dm[i][v][s >> 4] |= 1u << (s & 15u);
    for (v = 0; v < TK_NV; v++)
        if (v == V_KICK || v == V_SNARE || v == V_CLAP || v == V_HH1)
            for (s = 0; s < 32u; s++) {
                uint32_t x = p->d[v].s[s].vel ? 1u + (p->d[v].s[s].flag & DF_OPEN ? 1u : 0u) : 0u;
                h = (h ^ (x + v * 4u)) * 16777619u;
            }
    bb[i] = h;
    memset(ml[i], 0, sizeof ml[i]);
    for (l = 0; l < 2u; l++)
        for (s = 0; s < 64u; s++) {
            mp[i][l][s] = p->m[l][s].on ? (uint8_t)(p->m[l][s].deg + 8u * (uint8_t)(p->m[l][s].oct + 2)) : 0u;
            if (p->m[l][s].on)
                ml[i][l][s >> 4] |= 1u << (s & 15u);
        }
}
/* hits that differ, all voices, all four bars */
static uint32_t ddist(uint32_t a, uint32_t b)
{
    uint32_t v, k, d = 0;
    for (v = 0; v < TK_NV; v++)
        for (k = 0; k < 4u; k++)
            d += pop(dm[a][v][k] ^ dm[b][v][k]);
    return d;
}
static uint32_t mdist(uint32_t a, uint32_t b, uint32_t l)
{
    uint32_t s, d = 0;
    for (s = 0; s < 64u; s++)
        d += (mp[a][l][s] != mp[b][l][s]);
    return d;
}

int main(int argc, char **argv)
{
    uint32_t base = argc > 1 ? (uint32_t)atoi(argv[1]) : 12345u;
    uint32_t st, i, j, fails = 0;
    printf("three-hour set: %u patterns per style (a new one every 4 minutes)\n", NSET);
    printf("%-8s %9s %9s %9s %9s %10s %10s %9s\n", "style", "backbone", "minDrum", "avgDrum", "near-dup", "minSynA", "minSynB",
           "grids");
    printf("(straight = kick on exactly the four beats in all four bars)\n");
    for (st = 0; st < TK_NSTYLE; st++) {
        uint32_t straight = 0, seed = base + st * 777u, mind = 999, sumd = 0, nd = 0, near = 0, nbb = 0, mina = 99, minb = 99, ng = 0;
        tk_pat_t p;
        memset(&p, 0, sizeof p);
        p.style = (uint8_t)st;
        for (i = 0; i < NSET; i++) {
            seed = seed * 1664525u + 1013904223u + i * 4001u;
            tk_gen_drums(&p, seed);
            ng += tk_groove_last >= 0;
            tk_gen_melody(&p, 0, seed ^ 0x5151u);
            tk_gen_melody(&p, 1, seed ^ 0x7777u);
            snap(&p, i);
            straight += dm[i][V_KICK][0] == 0x1111u && dm[i][V_KICK][1] == 0x1111u && dm[i][V_KICK][2] == 0x1111u &&
                        dm[i][V_KICK][3] == 0x1111u;
            for (j = 0; j < i; j++) {
                uint32_t d = ddist(i, j), a = mdist(i, j, 0), b = mdist(i, j, 1);
                if (d < mind) mind = d;
                if (a < mina) mina = a;
                if (b < minb) minb = b;
                sumd += d, nd++;
                if (d < 20u) near++;
            }
            for (j = 0; j < i && bb[j] != bb[i]; j++) {}
            nbb += j == i;
        }
        printf("%-8s %6u/45 %9u %9u %9u %10u %10u %6u/45\n", TK_STYLE_NAME[st], nbb, mind, sumd / nd, near, mina, minb, ng);
        printf("         straight 4/4 kick: %u/45\n", straight);
        if ((st == ST_HYPNO || st == ST_PEAK || st == ST_DUB || st == ST_MINIMAL) && straight * 10u < 45u * 9u) fails++;
        if (nbb < (st == ST_HYPNO || st == ST_PEAK || st == ST_DUB || st == ST_MINIMAL ? 36u : 40u) || mind < 20u || near || mina < 5u || minb < 4u) fails++;
    }
    printf("backbone = distinct kick+snare+clap+hat figures; minDrum = fewest differing drum hits between ANY two of the\n"
           "45 (4 bars, 8 voices); near-dup = pairs under 20 hits apart; minSyn = fewest differing steps between two lines\n");
    printf(fails ? "%u styles FAIL\n" : "all passed\n", fails);
    return fails != 0;
}
