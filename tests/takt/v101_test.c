/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT 1.0.1: what 1.0 got wrong, and what is new, through the simulator's build.
 *   - SWING: a synth note and a drum on the same odd 16th start together, in every style, at 50, 60 and 66 %
 *   - SELECT, TRIPLETS and back: a line's step 1 stays on the bar's one
 *   - a synth moved to another channel while its note is held: the note-off goes to the old channel
 *   - TENSION: builds and lets go by itself; the bass thins to its anchors, the kick never changes
 *   - SLOW EVOLVE: changes every 16 bars, only in the parts it may touch, and comes home
 *   gcc -O1 -w -fno-builtin -I../../firmware/src -I../../firmware/takt -I../../build/gen -I../../web/takt */
#include "../../web/takt/takt_sim.c"
int printf(const char *, ...);
static uint32_t fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)
#define ST_(i) ((ev_p[i] >> 8) & 255u)
#define D1_(i) ((ev_p[i] >> 16) & 255u)
#define D2_(i) (ev_p[i] >> 24)
static void ui_(uint32_t n) { if (!(n & 3u)) sim_ui(sim_ms += 23); }
static uint32_t bars(uint32_t b) { return (uint32_t)((uint64_t)b * 240u * 44100u / sq.k.bpm / 256u); }
static void run(uint32_t b) { uint32_t n; for (n = 0; n < bars(b); n++) sim_block(), ev_n = 0, ui_(n); }

int main(void)
{
    static const uint8_t SW[3] = {50, 60, 66};
    uint32_t st, w, n, i;
    sim_init(31337);
    while (sq.panic)
        sim_block();
    ui.slowev = 0;
    sq.req_start = 1;
    for (w = 0; w < 3u; w++) {                      /* ---- swing */
        double worst = 0;
        uint32_t odd = 0;
        sq.k.swing = SW[w];
        for (st = 0; st < TK_NSTYLE; st++) {
            ui_style(st);
            for (n = 0; n < bars(9); n++) {
                sim_block();
                for (i = 0; i < ev_n; i++) {
                    double tq = sq_tick_q8(), rel, best = 1e9;
                    int32_t k;
                    if ((ST_(i) & 0xF0u) != 0x90u || !D2_(i) || (ST_(i) & 15u) > 1u)
                        continue;
                    rel = sq.tick - (double)(int32_t)(sq.next_q8 + (MO_LAT << 8) - ev_t[i]) / tq;   /* where it is, in ticks */
                    for (k = -2; k <= 2; k++) {     /* the nearest place a drum could be: even 16ths straight, odd swung */
                        int32_t s = (int32_t)(rel / 6.0) + k;
                        double at = s * 6.0 + ((s & 1) ? 6.0 * (SW[w] - 50) / 50.0 : 0.0), d = rel > at ? rel - at : at - rel;
                        if (d < best)
                            best = d, odd += 0;
                    }
                    odd += ((uint32_t)(rel / 6.0 + 0.001) & 1u);
                    if (best * tq / 256.0 / 44.1 > worst)
                        worst = best * tq / 256.0 / 44.1;
                }
                ev_n = 0;
                ui_(n);
            }
        }
        printf("swing %u: %u synth notes on odd 16ths, the furthest from the drums' grid %.2f ms\n", SW[w], odd, worst);
        CHECK(worst < 0.2, "the synths swing with the drums (%.1f ms apart at %u %%)", worst, SW[w]);
    }
    sq.k.swing = 49;
    {                                               /* ---- the one stays the one */
        uint32_t bad = 0;
        ui_style(ST_HYPNO);
        run(2);
        for (i = 0; i < 40u; i++) {
            sq.k.l[0].div = (uint8_t)(i % TK_NDIV), sq.k.trip = i & 1u;
            for (n = 0; n < 97u + i * 13u; n++) sim_block(), ev_n = 0;
            sq.k.l[0].div = 2, sq.k.trip = 0;
            for (n = 0; n < 300u; n++) sim_block(), ev_n = 0;
            bad += sq.ms[0] != (sq.tick - 1u) / 6u;
        }
        CHECK(!bad, "SELECT and TRIPLETS leave the line on the bar (%u of 40 moved it)", bad);
    }
    {                                               /* ---- the old channel gets its note-off */
        uint32_t note, off = 0;
        sq.k.l[0].gate = 3;
        run(2);
        while (!sq.held[0][0]) sim_block();
        while (sq.nev) { uint32_t k = 0; for (i = 0; i < sq.nev; i++) k += sq.ev[i].kind == EV_MSG; if (!k) break; sim_block(); }
        ev_n = 0;
        note = sq.held[0][0];
        sq.k.l[0].ch = 7;
        for (n = 0; n < bars(4); n++) {
            sim_block();
            for (i = 0; i < ev_n; i++)
                off |= ST_(i) == 0x90u && D1_(i) == note && !D2_(i);
            ev_n = 0;
        }
        CHECK(off, "a held note ends on the channel it started on");
        sq.k.l[0].ch = 1, sq.k.l[0].gate = 1;
    }
    {                                               /* ---- tension */
        uint32_t p, kick[3] = {0}, bass[3] = {0}, lead[3] = {0}, open[3] = {0}, k;
        for (k = 0; k < 12u; k++) {
            static const uint8_t TS[4] = {ST_PEAK, ST_HYPNO, ST_MINIMAL, ST_GROOVE};
            ui_style(TS[k % 4u]);
            sq.k.denergy = 70, sq.k.l[0].energy = sq.k.l[1].energy = 70;
            sq.ten_t = 0;
            run(9);
            for (p = 0; p < 3u; p++) {
                sq.ten_t = p == 1u ? 100u : 0u;
                if (p == 1u) {
                    run(8);
                    CHECK(sq_ten() > 40u && sq_ten() < 60u, "half way after 8 bars (%u %%)", sq_ten());
                    run(9);
                    CHECK(sq_ten() == 100u, "full after 16 (%u %%)", sq_ten());
                } else if (p == 2u) {
                    run(9);
                    CHECK(sq_ten() == 0u, "gone after 8 (%u %%)", sq_ten());
                }
                for (n = 0; n < bars(8); n++) {
                    sim_block();
                    for (i = 0; i < ev_n; i++)
                        if ((ST_(i) & 0xF0u) == 0x90u && D2_(i)) {
                            uint32_t c = ST_(i) & 15u;
                            kick[p] += c == 9u && D1_(i) == 36u;
                            open[p] += c == 9u && D1_(i) == 46u;
                            bass[p] += c == 1u, lead[p] += c == 0u;
                        }
                    ev_n = 0, ui_(n);
                }
            }
        }
        printf("tension 0 / 100 / 0: kick %u %u %u, open hats %u %u %u, bass %u %u %u, SYN A %u %u %u\n", kick[0], kick[1],
               kick[2], open[0], open[1], open[2], bass[0], bass[1], bass[2], lead[0], lead[1], lead[2]);
        CHECK(kick[1] + 4u >= kick[0] && kick[1] <= kick[0] + 4u, "TENSION never touches the kick");
        CHECK(bass[1] * 10u < bass[0] * 8u, "TENSION holds the bass back");
        CHECK(open[1] == 0u, "TENSION closes the hats");
        CHECK(lead[1] >= lead[0], "SYN A fills in");
        CHECK(bass[2] * 10u > bass[0] * 9u, "and the bass comes back");
    }
    {                                               /* ---- slow evolve */
        uint32_t k, changed = 0, home = 0, total = 0, bad = 0, v, s, hits = 0;
        ui.slowev = 1;
        for (k = 0; k < TK_NSTYLE; k++) {
            static tk_pat_t h, last;
            uint32_t b, left = 0;
            ui_style(k);
            h = last = ui.cur;                      /* (at once: a detail may change within the next two bars) */
            run(2);
            for (b = 0; b < 144u; b += 16u) {
                run(16);
                total++;
                changed += memcmp(&last, &ui.cur, sizeof last) != 0;
                last = ui.cur;
                left += memcmp(&h, &ui.cur, sizeof h) != 0;
                home += b > 0u && !memcmp(&h, &ui.cur, sizeof h);
                for (s = 0; s < TK_DMAX; s++) {
                    for (v = 0; v < TK_NV; v++)
                        if (v == V_KICK || v == V_SNARE || v == V_CLAP)
                            bad += memcmp(&h.d[v].s[s], &ui.cur.d[v].s[s], sizeof(tk_dstep_t)) != 0;
                        else
                            hits += (h.d[v].s[s].vel != 0u) != (ui.cur.d[v].s[s].vel != 0u);
                    for (v = 0; v < TK_NL; v++)
                        bad += ui.cur.m[v][s].on && (!h.m[v][s].on || h.m[v][s].deg != ui.cur.m[v][s].deg);
                }
            }
            CHECK(left >= 5u, "%s: it moves away (%u)", TK_STYLE_NAME[k], left);
        }
        printf("slow evolve: %u of %u 16-bar turns changed something, home again %u times in 10 styles\n", changed, total, home);
        CHECK(changed * 10u >= total * 9u, "SLOW EVOLVE: something every 16 bars (%u of %u)", changed, total);
        CHECK(home >= 8u, "SLOW EVOLVE: it comes home (%u)", home);
        CHECK(!bad, "SLOW EVOLVE: never the kick, snare, clap or a pitch (%u)", bad);
    }
    printf(fails ? "v101_test: %u FAILED\n" : "v101_test: all passed\n", fails);
    return fails != 0;
}
