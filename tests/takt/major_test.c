/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: no major chords, ever. What the rig really sounds together (the Nyx's notes, the T-8's, the NTS-1's chord in its
 * voicing) is read back from the MIDI TAKT sends and named every 5 ms, over every genre, scale and part.
 * Major: a complete major triad among the notes that sound, unless the minor 7th's own root (a minor third under it)
 * sounds too and the triad's root is not the lowest note; or a major third over the lowest note with neither a minor
 * third nor a sixth (then it is a minor chord turned over).
 *   gcc -O1 -w -fno-builtin -I../../firmware/src -I../../firmware/takt -I../../build/gen -I../../web/takt \
 *       -o /tmp/major_test major_test.c -lm && /tmp/major_test */
#include "../../web/takt/takt_sim.c"
int printf(const char *, ...);
char *getenv(const char *);
static uint8_t on[3][128];
static int nts_n, ctype = CW_MIN7, cnext = CW_MIN7, voic, c1 = 255, c2 = 255;
static uint32_t nts_at;                            /* (the oscillator gives a chord told up to 45 ms late to its note) */
static uint32_t is_major(uint32_t pc, uint32_t bass)
{
    uint32_t r;
#define P(x) ((pc >> ((x) % 12u)) & 1u)
    for (r = 0; r < 12u; r++)
        if (P(r) && P(r + 4u) && P(r + 7u) && (!P(r + 9u) || bass == r))
            return 1;
    return P(bass + 4u) && !P(bass + 3u) && !P(bass + 9u) ? 2u : 0u;
}
static uint32_t snd(uint32_t *bass)
{
    uint32_t i, l, pc = 0, lo = 999;
    for (l = 0; l < 2u; l++)
        for (i = 0; i < 128u; i++)
            if (on[l][i]) { pc |= 1u << (i % 12u); if (i < lo) lo = i; }
    if (nts_n) {
        int o[4], n = 0, k;
        if (nts_n < 40) o[n++] = 0;
        else {
            for (k = 0; k < 4; k++) if (TK_CW_CHORDS[ctype][k] != 99) o[n++] = TK_CW_CHORDS[ctype][k];
            if (n >= 3) {
                if (voic == 1) o[1] += 12;
                if (voic == 2) o[n - 2] -= 12;
                if (voic == 3) { o[1] += 12; if (n == 4) o[3] += 12; }
            }
        }
        for (k = 0; k < n; k++) { uint32_t p = (uint32_t)(nts_n + o[k]); pc |= 1u << (p % 12u); if (p < lo) lo = p; }
    }
    *bass = lo % 12u;
    return pc;
}
int main(void)
{
    uint32_t mode, st, sc, sd, fails = 0; double all = 0, bad = 0;
    uint32_t N = getenv("SEEDS") ? 24u : 3u;
    sim_init(4242);
    while (sq.panic) sim_block();
    ev_n = 0;
    ui_nts_set(3, 0);
    for (mode = 0; mode < 3u; mode++)               /* 0 with the Nyx, 1 the NTS-1 alone, 2 no NTS-1 */
    for (st = 0; st < TK_NSTYLE; st++) {
        double ta = 0, tb = 0, tw[3] = {0}, ex_t = 0; char ex[200] = ""; uint32_t shown = 0;
        double bysc[TK_NSCALE] = {0};
        for (sc = 0; sc < TK_NSCALE; sc++) for (sd = 0; sd < N; sd++) {
            uint32_t b, i, run = 0;
            ui_nts_set(mode == 2u ? 0 : 3, 0);
            sq.nts_alone = mode == 1u;
            sq.k.scale = sc;
            sq.k.root = (sd * 5u + sc) % 12u;
            sq.k.bpm = 140;
            ui_style(st);
            sq.k.scale = sc;
            sq.k.l[0].energy = sq.k.l[1].energy = 40u + 30u * (sd % 3u);
            sq.k.cr = sd % 3u;
            sq.drive = sd % 4u == 3u;
            sq.req_start = 1;
            for (b = 0; b < 16u * 4u * 60u * 44100u / 140u / 256u; b++) {
                uint32_t pc, bass, m;
                sim_block();
                if (!(b & 3u)) sim_ui(sim_ms += 23);
                for (i = 0; i < ev_n; i++) {
                    uint32_t s = (ev_p[i] >> 8) & 255u, d1 = (ev_p[i] >> 16) & 255u, d2 = ev_p[i] >> 24, l = s & 15u;
                    if (l == 2u && (s & 0xE0u) == 0x80u && d1 >= 109u) d1 -= 64u;   /* (sq_wire) */
                    if (l < 2u && (s & 0xE0u) == 0x80u) on[l][d1] = (s & 0x10u) && d2;
                    if (l == 2u && (s & 0xE0u) == 0x80u) {
                        if ((s & 0x10u) && d2) nts_n = d1, ctype = cnext, nts_at = ev_t[i]; else if (nts_n == (int)d1) nts_n = 0;
                    }
                    if (s == 0xB2u && d1 == 55u) {
                        uint32_t k;
                        if (c2 == 0 && c1 == 127) { for (k = 0; k < CW_NCH; k++) if (d2 == TK_CW_CC(k)) { cnext = k; if (ev_t[i] - nts_at < 1980u * 256u) ctype = k; } }
                        else if (c2 == 127 && c1 == 0 && (d2 & 3u) == 2u && d2 / 4u >= 8u && d2 / 4u < 12u) voic = d2 / 4u - 8u;
                        c2 = c1, c1 = d2;
                    }
                }
                ev_n = 0;
                pc = snd(&bass);
                if (!(pc & (pc - 1u))) { run = 0; continue; }
                m = is_major(pc, bass);
                ta++;
                run = m ? run + 1u : 0u;
                if (run > 5u) {                     /* (over 30 ms: not one note's end under the next) */
                    tb++, tw[m]++, bysc[sc]++;
                    if (run == 6u && getenv("SHOW") && shown < 6u) {
                        uint32_t k; shown++;
                        printf("   %s %s m%u deg-set:", TK_STYLE_NAME[st], TK_SCALE_NAME[sc], mode);
                        printf(" nyx"); for (k = 0; k < 128u; k++) if (on[0][k]) printf(" %u", (k + 120u - sq.k.root) % 12u);
                        printf(" | t8"); for (k = 0; k < 128u; k++) if (on[1][k]) printf(" %u", (k + 120u - sq.k.root) % 12u);
                        if (nts_n) printf(" | nts %u %s v%d", (nts_n + 120u - sq.k.root) % 12u, nts_n < 40 ? "bass" : TK_CW_NAME[ctype], voic);
                        printf("  cell %u\n", tk_cell_of(&sq.pat) ? sq.pat.var >> 4 : 0);
                    }
                }
            }
            sq.req_stop = 1;
            for (b = 0; b < 200u; b++) sim_block();
            ev_n = 0; memset(on, 0, sizeof on); nts_n = 0;
        }
        all += ta, bad += tb;
        printf("%s %-9s major %.2f%% of the time two or more notes sound (triads %.2f%%, bare thirds %.2f%%)\n",
               mode == 0 ? "WITH NYX" : mode == 1 ? "ALONE   " : "NO NTS-1", TK_STYLE_NAME[st], 100 * tb / (ta + 1), 100 * tw[1] / (ta + 1),
               100 * tw[2] / (ta + 1));
        fails += tb > 0;
    }
    printf("major_test: %.3f%% major, %u of %u rows not clean\n", 100 * bad / all, fails, 3u * TK_NSTYLE);
    {   /* REC: the three lines the dice makes, in any order, together */
        uint32_t t, bad[2], n = 0, tot = 0, pats = 0;
        ui_nts_set(3, 0); sq.nts_alone = 0;
        rc_mode(1);
        for (t = 0; t < 600u; t++) {
            static const uint8_t ORD[6][3] = {{0, 1, 2}, {0, 2, 1}, {1, 0, 2}, {1, 2, 0}, {2, 0, 1}, {2, 1, 0}};
            uint32_t l, b;
            for (l = 0; l < 3u; l++) rc_clear_synth(&rc.p, l);
            rc.gstyle = (uint8_t)(t % TK_NSTYLE);
            sq.k.scale = (uint8_t)(t / TK_NSTYLE % TK_NSCALE), sq.k.root = (uint8_t)(t * 5u % 12u);
            for (l = 0; l < 3u; l++) rc_gen_line(ORD[t % 6u][l]);
            b = rc_major(&rc.p, bad);
            n += b, pats += b != 0u, tot += TK_MMAX;
        }
        printf("REC: %u of %u 16ths major, in %u of %u patterns\n", n, tot, pats, t);
        fails += pats != 0u;
    }
    return fails != 0;
}
