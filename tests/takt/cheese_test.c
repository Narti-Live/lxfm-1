/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: the clichés of the Underground Club Production Guide, counted in the MIDI TAKT sends (simulator build).
 * For each style, 12 new patterns, 8 bars each at full energy (drums and synths 100):
 *   clap24   loud claps (vel >= 96) on beats 2 and 4, per bar
 *   roll     snare runs of 4+ consecutive 16ths (a snare build-up), per 8 bars
 *   boct     bass octave leaps (12+ semitones between consecutive notes), per bar
 *   lrange   the synth lead's pitch span within one bar, semitones (narrative melodies span wide)
 *   b13      bars 1 and 3 of the lead differ (a 4-bar "answer" phrase): share of patterns
 *   major    major chords sent to the NTS-1 (MAJOR / MAJ7 / DOM7), share of its chords
 *   gridhat  hats exactly on the 16th grid (no micro-timing), share
 *   bk       bass notes starting on the same 16th as a kick, per bar (sub against sub)
 *   flatvel  ELECTRO: distinct drum velocities per voice in a pattern (0.99.7: 2.7, two fixed levels)
 * Prints a table; with STRICT=1 fails if the techno styles keep the clichés.
 *   gcc -O1 -w -fno-builtin -I../../firmware/src -I../../firmware/takt -I../../build/gen -I../../web/takt \
 *       -o /tmp/cheese_test cheese_test.c && /tmp/cheese_test */
#include "../../web/takt/takt_sim.c"
int printf(const char *, ...);
char *getenv(const char *);

static uint32_t fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

typedef struct { uint32_t t, st, d1, d2; } ev_t_;
static ev_t_ E[60000];
static uint32_t En;
static void grab(void)
{
    uint32_t i;
    for (i = 0; i < ev_n && En < 60000u; i++) {
        E[En].t = ev_t[i], E[En].st = (ev_p[i] >> 8) & 0xFFu, E[En].d1 = (ev_p[i] >> 16) & 0xFFu;
        E[En].d2 = ev_p[i] >> 24;
        En++;
    }
    ev_n = 0;
}

int main(void)
{
    uint32_t st, sd, strict = getenv("STRICT") != 0;
    sim_init(31337);
    while (sq.panic)
        sim_block();
    ev_n = 0;
    ui_nts_set(3, 0);
    printf("style      clap24/bar  rolls/8b  bassoct/bar  leadspan  ans(b1!=b3)  ntsMajor  hatsOnGrid  velLevels  bass+kick/bar bass/bar\n");
    for (st = 0; st < TK_NSTYLE; st++) {
        double clap = 0, roll = 0, boct = 0, span = 0, ans = 0, gridh = 0, nh = 0, vlev = 0, bk = 0, bn = 0;
        uint32_t nmaj = 0, nch = 0, bars = 0, pats = 0;
        for (sd = 0; sd < 12u; sd++) {
            uint32_t n, i, bar0 = 0, s16 = 44100u * 60u * 256u / 132u / 4u;
            uint32_t t0 = 0, have0 = 0, lastb = 0, haveb = 0;
            uint8_t lead[8][16];
            uint32_t lmin[8], lmax[8], vel_seen[8] = {0};
            uint8_t vmask[8][128] = {{0}}, kick16[128] = {0}, bass16[128] = {0};
            sq.k.bpm = 132;
            ui_style(st);
            sq.k.denergy = 100;
            sq.k.l[0].energy = sq.k.l[1].energy = 100;
            sq.k.l[0].prob = sq.k.l[1].prob = 100;
            sq.k.dprob = 100;
            sq.k.trip = 0;
            sq.k.cr = 0;                            /* (call and response rests SYN A in B's bars: not the line's own) */
            sq.k.swing = 50;                        /* (straight, so "on the grid" is measurable) */
            sq.req_start = 1;
            En = 0;
            for (n = 0; n < 9u * 4u * 60u * 44100u / 132u / 256u; n++) {
                sim_block();
                grab();
                if ((n & 3u) == 0u)
                    sim_ui(sim_ms += 23);
            }
            sq.req_stop = 1;
            for (n = 0; n < 200u; n++)
                sim_block();
            ev_n = 0;
            for (i = 0; i < 8u; i++)
                lmin[i] = 255u, lmax[i] = 0u;
            for (i = 0; i < 8u; i++)
                for (n = 0; n < 16u; n++)
                    lead[i][n] = 0;
            /* the first kick on the one is the time base */
            for (i = 0; i < En; i++)
                if (E[i].st == 0x99u && E[i].d1 == 36u && E[i].d2) {
                    t0 = E[i].t, have0 = 1;
                    break;
                }
            if (!have0)
                for (i = 0; i < En; i++)
                    if (E[i].st == 0xF8u || ((E[i].st & 0xF0u) == 0x90u && E[i].d2)) {
                        t0 = E[i].t, have0 = 1;
                        break;
                    }
            for (i = 0; i < En; i++) {
                uint32_t rel = E[i].t - t0, s = (rel + s16 / 2u) / s16, b = s / 16u, q = s & 15u;
                int32_t off = (int32_t)rel - (int32_t)(s * s16);
                if ((E[i].st & 0xF0u) != 0x90u || !E[i].d2 || (int32_t)rel < -(int32_t)s16)
                    continue;
                if (b >= 8u)
                    continue;
                if (E[i].st == 0x99u && E[i].d1 == 36u)
                    kick16[b * 16u + q] = 1;
                if (E[i].st == 0x91u)
                    bass16[b * 16u + q] = 1;
                if (E[i].st == 0x99u) {                         /* drums */
                    if (E[i].d1 == 39u && (q == 4u || q == 12u) && E[i].d2 >= 96u)
                        clap += 1;
                    if (E[i].d1 == 44u || E[i].d1 == 46u || E[i].d1 == 49u || E[i].d1 == 51u) {
                        nh += 1;
                        if (off > -64 * 256 / 100 && off < 64 * 256 / 100)
                            gridh += 1;                          /* within 0.64 sample of the grid */
                    }
                    {
                        uint32_t v = E[i].d1 == 36u ? 0u : E[i].d1 == 38u ? 1u : E[i].d1 == 39u ? 2u :
                                     E[i].d1 == 44u ? 3u : 7u;
                        if (!vmask[v][E[i].d2])
                            vmask[v][E[i].d2] = 1, vel_seen[v]++;
                    }
                } else if (E[i].st == 0x91u) {                  /* SYN B (bass) */
                    if (haveb && (E[i].d1 > lastb + 11u || lastb > E[i].d1 + 11u))
                        boct += 1;
                    lastb = E[i].d1, haveb = 1;
                } else if (E[i].st == 0x90u) {                  /* SYN A (lead): the lowest note of each step */
                    if (!lead[b][q] || E[i].d1 < lead[b][q])
                        lead[b][q] = (uint8_t)E[i].d1;
                    if (E[i].d1 < lmin[b]) lmin[b] = E[i].d1;
                    if (E[i].d1 > lmax[b]) lmax[b] = E[i].d1;
                }
            }
            /* snare rolls: 4+ consecutive 16ths */
            {
                uint8_t sn[128] = {0};
                uint32_t run = 0;
                for (i = 0; i < En; i++)
                    if (E[i].st == 0x99u && E[i].d1 == 38u && E[i].d2) {
                        uint32_t rel = E[i].t - t0, s = (rel + s16 / 2u) / s16;
                        if (s < 128u)
                            sn[s] = 1;
                    }
                for (i = 0; i < 128u; i++) {
                    run = sn[i] ? run + 1u : 0u;
                    if (run == 4u)
                        roll += 1;
                }
            }
            {
                uint32_t b, w = 0, sp = 0, nb = 0;
                for (b = 0; b < 8u; b++)
                    if (lmax[b] >= lmin[b] && lmax[b])
                        sp += lmax[b] - lmin[b], nb++;
                span += nb ? (double)sp / nb : 0;
                uint32_t p, per = 0;
                for (n = 0; n < 16u; n++)
                    w += lead[0][n] != lead[2][n];
                for (p = 1; p <= 16u && !per; p++) {    /* a cycle of its own (3, 5, 7 ...): a loop, not an answer
                                                         * (the pattern's 4-bar seam may cut a cycle once) */
                    uint32_t bad = 0;
                    for (n = 0; n + p < 64u; n++)
                        bad += lead[n / 16u][n % 16u] != lead[(n + p) / 16u][(n + p) % 16u];
                    per = bad <= p ? p : 0u;
                }
                ans += w > 2u && !per;
            }
            {   /* the NTS-1's chords: CC 55 values */
                uint32_t k, c1 = 255, c2 = 255, was;
                for (i = 0; i < En; i++)
                    if (E[i].st == 0xB2u && E[i].d1 == 55u && (was = c2 == 0u && c1 == 127u, c2 = c1, c1 = E[i].d2, was))
                        for (k = 0; k < CW_NCH; k++)   /* (0, 127, then the chord; the rest are commands and kicks) */
                            if (E[i].d2 == TK_CW_CC(k)) {
                                nch++;
                                nmaj += k == CW_MAJOR || k == CW_MAJ7 || k == CW_DOM7 || k == CW_MAJ9;
                            }
            }
            for (i = 0; i < 128u; i++)
                bk += kick16[i] && bass16[i], bn += bass16[i];
            vlev += (vel_seen[0] + vel_seen[1] + vel_seen[2] + vel_seen[3]) / 4.0;
            if (getenv("VLEV") && st == ST_ELECTRO)
                printf("  electro velocity levels: kick %u snare %u clap %u hat %u\n", vel_seen[0], vel_seen[1],
                       vel_seen[2], vel_seen[3]);
            bars += 8u;
            pats++;
        }
        printf("%-9s  %8.2f  %8.2f  %11.2f  %8.1f  %10.0f%%  %7.0f%%  %9.0f%%  %8.1f  %12.2f %8.2f\n", TK_STYLE_NAME[st],
               clap / bars, roll / pats, boct / bars, span / pats, 100.0 * ans / pats,
               nch ? 100.0 * nmaj / nch : 0.0, nh ? 100.0 * gridh / nh : 0.0, vlev / pats, bk / bars, bn / bars);
        if (strict && (st == ST_HYPNO || st == ST_PEAK || st == ST_MINIMAL || st == ST_DUB)) {
            CHECK(clap / bars < 0.6, "%s: loud claps on 2 and 4 (%.2f a bar)", TK_STYLE_NAME[st], clap / bars);
            CHECK(roll == 0, "%s: snare build-ups (%.0f)", TK_STYLE_NAME[st], roll);
            CHECK(boct / bars < 0.35, "%s: bass octave bouncing (%.2f a bar)", TK_STYLE_NAME[st], boct / bars);
            CHECK(100.0 * ans / pats <= 10.0, "%s: 4-bar answer phrases (%.0f%%)", TK_STYLE_NAME[st], 100.0 * ans / pats);
            CHECK(nch == 0 || 100.0 * nmaj / nch <= 5.0, "%s: major chords on the NTS-1", TK_STYLE_NAME[st]);
            CHECK(nh == 0 || 100.0 * gridh / nh < 60.0, "%s: hats dead on the grid", TK_STYLE_NAME[st]);
            CHECK(bk == 0, "%s: the bass starts on the kick (%.2f a bar)", TK_STYLE_NAME[st], bk / bars);
        }
        if (strict && st == ST_ELECTRO)
            CHECK(vlev / pats >= 3.0, "ELECTRO: machine-flat velocities (%.1f levels)", vlev / pats);
    }
    printf(fails ? "cheese_test: %u FAILED\n" : "cheese_test: done\n", fails);
    return fails != 0;
}
