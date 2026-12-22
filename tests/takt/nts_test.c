/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: NTS-1 CHORDS, through the simulator's build (the real panel code, sequencer, generators, MIDI out).
 *   - TAKT's chord table and CC numbers match the NTS-1 oscillator CHORDWAVE's
 *   - every chord TAKT picks is in key, in every scale, degree, hint and style
 *   - OFF by default: nothing on the NTS-1's channel
 *   - ON: each chord step = CC 55 (the chord) right before the root; one note at a time; every note ends
 *   - the octave setting; STOP leaves nothing hanging; the power-on sweep covers the NTS-1
 *   - the GLO row skips channels the other synths or the drums use; a taken channel sends nothing
 *   - SYNTH LEARN: NTS-1 gets only minor 7ths on its channel
 *   - the setting survives SAVE; the MIDI queue stays short with it on
 *   gcc -O1 -w -fno-builtin -I../../firmware/src -I../../firmware/takt -I../../build/gen -I../../web/takt \
 *       -o /tmp/nts_test nts_test.c && /tmp/nts_test */
#include "../../web/takt/takt_sim.c"
#define CW_W0(n, f) 0.f
#include "../../nts1/chordwave/chordwave_core.h"
int printf(const char *, ...);
int fprintf(void *, const char *, ...);
void *fopen(const char *, const char *);
int fclose(void *);
static void *rec;                                   /* FILE *: the busiest traffic with the NTS-1, for mout_test FILE= */

static uint32_t fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

/* what reached the NTS-1's channel */
static uint32_t n_fx, n_fxhigh, n_moves, n_jump, last_sh = 255;
static uint32_t n_on, n_cc, n_cc_bad, n_cc_late, n_overlap, n_other, sounding, root_off_ok, root_off_n, a_chords;
static uint32_t alt = 255u, alt_wrong, cc_gap_max, last_cc_ds;
static uint32_t types[CW_NCH];
static int32_t oct_want;
static void scan(uint32_t ch)
{
    uint32_t i, j;
    for (i = 0; i < ev_n; i++) {
        uint32_t st = (ev_p[i] >> 8) & 0xFFu, d1 = (ev_p[i] >> 16) & 0xFFu, d2 = ev_p[i] >> 24, c = st & 15u;
        uint32_t ty = st & 0xF0u;
        if (ty == 0xF0u)
            continue;
        if (ty == 0x90u && d2 && c == 0u) {         /* SYN A note-on: its chord (two at once) is a chord step */
            for (j = i + 1u; j < ev_n && ev_t[j] == ev_t[i]; j++)
                if (((ev_p[j] >> 8) & 0xFFu) == st && (ev_p[j] >> 24))
                    a_chords++;
        }
        if (c != ch)
            continue;
        if (ty == 0xB0u) {
            if (d1 == 55u) {
                uint32_t k, ok = 0;
                n_cc++;
                alt = d2;
                if (sq.playing && sq.ds - last_cc_ds > cc_gap_max && last_cc_ds)
                    cc_gap_max = sq.ds - last_cc_ds;
                last_cc_ds = sq.ds;
                for (k = 0; k < CW_NCH; k++)
                    if (d2 == TK_CW_CC(k))
                        ok = 1, types[k]++;
                n_cc_bad += !ok;
            } else if (d1 == 54u || d1 == 43u) {    /* NTS-1 MOVES: SHAPE, CUTOFF, a step at a time */
                n_moves++;
                if (d1 == 54u && last_sh < 128u && (d2 > last_sh + 1u || d2 + 1u < last_sh))
                    n_jump++;
                if (d1 == 54u)
                    last_sh = d2;
            } else if (d1 == 31u || d1 == 33u || d1 == 36u) {   /* the delay's feedback and mix, the reverb's mix */
                n_fx++;
                n_fxhigh += d2 > (d1 == 31u ? 84u : 60u);
            } else if (d1 != 123u)
                n_other++;
        } else if (ty == 0x90u && d2) {
            n_on++;
            if (sounding)
                n_overlap++;                         /* two notes at once on a mono synth */
            sounding = d1;
            /* the NTS-1's ALT holds the chord TAKT means (sent now or before) */
            if (alt != TK_CW_CC(sq.nts_last))
                alt_wrong++;
            /* the octave: SYN A's root at the same moment, moved by oct_want */
            for (j = 0; j < ev_n; j++)
                if (ev_t[j] == ev_t[i] && ((ev_p[j] >> 8) & 0xFFu) == 0x90u && (ev_p[j] >> 24)) {
                    int32_t a = (int32_t)((ev_p[j] >> 16) & 0xFFu), want = a + 12 * oct_want;
                    while (want < 12)
                        want += 12;
                    while (want > 115)
                        want -= 12;
                    root_off_n++;
                    root_off_ok += (int32_t)d1 == want;
                    break;
                }
        } else if (ty == 0x90u || ty == 0x80u) {
            if (d1 == sounding)
                sounding = 0;
        } else
            n_other++;
    }
    ev_n = 0;
}
static void reset_counts(void)
{
    uint32_t k;
    n_on = n_cc = n_cc_bad = n_cc_late = n_overlap = n_other = root_off_ok = root_off_n = a_chords = 0;
    alt_wrong = cc_gap_max = last_cc_ds = 0;
    for (k = 0; k < CW_NCH; k++)
        types[k] = 0;
}
static void play_bars(uint32_t bars, uint32_t ch)
{
    uint32_t blocks = bars * 4u * 60u * 44100u / 132u / 256u, n;
    for (n = 0; n < blocks; n++) {
        sim_block();
        if (rec) {
            uint32_t j;
            for (j = 0; j < ev_n; j++)
                fprintf(rec, "%u %u %u %u\n", ev_t[j], (ev_p[j] >> 8) & 0xFFu, (ev_p[j] >> 16) & 0xFFu, ev_p[j] >> 24);
        }
        scan(ch);
        if ((n & 3u) == 0u)
            sim_ui(sim_ms += 23);
    }
}
static uint32_t in_key(uint32_t scale, uint32_t deg, uint32_t type)
{
    const uint8_t *sc = TK_SCALES[scale];
    uint32_t mask = 0, i, v;
    for (i = 0; i < 7u; i++)
        mask |= 1u << sc[i];
    for (v = 0; v < 4u; v++) {
        int32_t iv = TK_CW_CHORDS[type][v];
        if (iv != 99 && !((mask >> ((sc[deg % 7u] + (uint32_t)iv) % 12u)) & 1u))
            return 0;
    }
    return 1;
}

int main(void)
{
    static const uint8_t CHORDY[] = {ST_DEEP, ST_DUB, ST_GROOVE, ST_HOUSE, ST_TRIP};
    uint32_t i, k, s;
    char b[32];

    /* 1. the same chords and CC numbers as the oscillator */
    CHECK(CW_NCH == CW_CHORDS, "chord count %u vs oscillator %u", CW_NCH, CW_CHORDS);
    for (k = 0; k < CW_NCH; k++) {
        for (i = 0; i < 4u; i++)
            CHECK(TK_CW_CHORDS[k][i] == cw_chords[k][i], "chord %u voice %u differs", k, i);
        CHECK(TK_CW_CC(k) == (uint32_t)cw_cc_for_chord((int)k), "CC for chord %u", k);
        CHECK(cw_chord_of((uint16_t)(TK_CW_CC(k) << 3)) == (int)k, "CC %u lands on chord %u", TK_CW_CC(k), k);
    }

    sim_init(4242);

    /* 2. in key: every scale, degree, hint, style */
    {
        uint32_t tot = 0, root_only = 0, seen[CW_NCH] = {0};
        static const uint8_t HINTS[] = {2, 4, 6, 8};
        for (s = 0; s < TK_NSCALE; s++)
            for (i = 0; i < 14u; i++)
                for (k = 0; k < sizeof HINTS; k++) {
                    uint32_t st;
                    for (st = 0; st < TK_NSTYLE; st++) {
                        tk_mstep_t m = {0};
                        uint32_t ty;
                        m.on = 1, m.deg = (uint8_t)i, m.chord = HINTS[k];
                        sq.k.scale = (uint8_t)s;
                        sq.pat.style = (uint8_t)st;
                        sq.pat.var = 0;                 /* (the scale; the pitch cells are checked below) */
                        ty = sq_nts_type(&m);
                        tot++;
                        seen[ty]++;
                        root_only += ty == CW_ROOT;
                        /* no major colours anywhere; DUB, DEEP, HOUSE, GROOVE: one shape moved in parallel (the dub
                         * stab), the rest in key */
                        CHECK(ty != CW_MAJOR && ty != CW_MAJ7 && ty != CW_DOM7, "style %u: a major chord (%s)", st,
                              TK_CW_NAME[ty % CW_NCH]);
                        if (st == ST_DUB)
                            CHECK(ty == CW_DUB, "DUB: always the dub shape (%s)", TK_CW_NAME[ty % CW_NCH]);
                        else if (st == ST_DEEP)
                            CHECK(ty == CW_MIN9, "DEEP: always the minor 9th shape (%s)", TK_CW_NAME[ty % CW_NCH]);
                        else if (st == ST_HOUSE || st == ST_GROOVE)
                            CHECK(ty == CW_MIN7, "HOUSE / GROOVE: always the minor 7th shape (%s)", TK_CW_NAME[ty % CW_NCH]);
                        else {
                            CHECK(ty < CW_NCH && in_key(s, i, ty), "scale %u deg %u hint %u style %u: %s out of key", s,
                                  i, HINTS[k], st, TK_CW_NAME[ty % CW_NCH]);
                            if (s == 0u || s == 1u || s == 2u || s == 6u || s == 11u || s == 12u || s == 13u)
                                CHECK(ty != CW_ROOT, "%s degree %u: a chord, not the root alone", TK_SCALE_NAME[s], i % 7u);
                        }
                    }
                }
        printf("chords picked over %u cases:", tot);
        for (k = 0; k < CW_NCH; k++)
            printf(" %s %u", TK_CW_NAME[k], seen[k]);
        printf("\n");
        CHECK(root_only * 5u < tot, "the root alone only on the exotic scales' odd degrees (%u of %u)", root_only, tot);
        sq.k.scale = 0;
    }

    /* 2b. a pitch cell: the NTS-1 holds the bare tone (an open fifth on ROOT + FIFTH), never a scale chord; from 35 % energy the cell's own
     * dissonant chord on its root */
    {
        static const uint8_t CS[] = {ST_HYPNO, ST_PEAK, ST_MINIMAL, ST_GROOVE};
        uint32_t c, d, colour = 0;
        for (k = 0; k < sizeof CS; k++)
            for (c = 1; c <= TK_NCELL; c++)
                for (d = 0; d < 7u; d++) {
                    tk_mstep_t m = {0};
                    uint32_t ty;
                    m.on = 1, m.deg = (uint8_t)d, m.chord = 2;
                    sq.pat.style = CS[k], sq.pat.var = (uint8_t)(c << 4);
                    sq.k.l[0].energy = 20;
                    ty = sq_nts_type(&m);
                    CHECK(ty == (c == 2u ? CW_FIFTH : CW_ROOT), "cell %s, low energy: %s on the NTS-1",
                          TK_CELL_NAME[c - 1u], TK_CW_NAME[ty % CW_NCH]);
                    sq.k.l[0].energy = 60;
                    ty = sq_nts_type(&m);
                    if (c != 2u) {                  /* every voice a tone of the cell */
                        uint32_t vv, q, mask = 0;
                        for (q = 0; q < 7u; q++)
                            mask |= 1u << TK_CELLS[c - 1u][q];
                        for (vv = 0; vv < 4u; vv++)
                            if (TK_CW_CHORDS[ty][vv] != 99)
                                CHECK((mask >> ((TK_CELLS[c - 1u][d] + (uint32_t)TK_CW_CHORDS[ty][vv]) % 12u)) & 1u,
                                      "cell %s deg %u: %s leaves the cell", TK_CELL_NAME[c - 1u], d, TK_CW_NAME[ty]);
                        colour += ty != CW_ROOT;
                    }
                }
        CHECK(colour > 0u, "the dissonant chords come up");
        sq.pat.var = 0;
    }

    /* 3. OFF by default: nothing on channel 3 */
    CHECK(ui_nts_ch() == 0u && sq.nts_ch == 0u, "NTS-1 CHORDS is OFF by default");
    reset_counts();
    sq.req_start = 1;
    for (i = 0; i < sizeof CHORDY; i++) {
        ui_style(CHORDY[i]);
        sq.k.l[0].energy = sq.k.l[1].energy = 100;
        play_bars(4, 2);
    }
    CHECK(n_on == 0u && n_cc == 0u, "OFF: nothing on channel 3 (%u notes)", n_on);

    /* 4. the GLO row: from OFF up skips SYN A (1) and SYN B (2), lands on 3; 9 -> 11 skips the drums (10) */
    ui_glo_change(G_NTS, 1);
    CHECK(ui_nts_ch() == 3u && sq.nts_ch == 3u, "OFF + 1 = CH 3 (%u)", ui_nts_ch());
    ui_glo_value(G_NTS, b);
    CHECK(b[0] == 'C' && b[3] == '3' && !b[4], "shows CH 3 (%s)", b);
    ui_nts_set(9, 0);
    ui_glo_change(G_NTS, 1);
    CHECK(ui_nts_ch() == 11u, "CH 9 + 1 = CH 11, the drums' 10 skipped (%u)", ui_nts_ch());
    ui_nts_set(16, 0);
    ui_glo_change(G_NTS, 1);
    CHECK(ui_nts_ch() == 16u, "CH 16 stays");
    ui_nts_set(3, 0);
    ui_glo_change(G_NTS, -1);
    CHECK(ui_nts_ch() == 0u, "CH 3 - 1 = OFF (1 and 2 taken)");
    ui_glo_change(G_NTSOCT, -1);
    ui_glo_value(G_NTSOCT, b);
    CHECK(ui_nts_oct() == -1 && b[0] == '-' && b[1] == '1', "octave -1 (%s)", b);
    ui_glo_change(G_NTSOCT, 5);
    CHECK(ui_nts_oct() == 2, "octave stops at +2");
    ui_nts_set(0, 0);
    CHECK(ui.gig.spare[1] == 0u, "OFF, octave 0 is the stored 0");

    /* 5. ON (channel 3): every chord step reaches the NTS-1, CC right before the root, one note at a time */
    for (k = 0; k < 3u; k++) {
        static const int8_t OCTS[3] = {0, -1, 1};
        ui_nts_set(3, OCTS[k]);
        oct_want = OCTS[k];
        reset_counts();
        for (i = 0; i < sizeof CHORDY; i++) {
            ui_style(CHORDY[i]);
            sq.k.l[0].energy = sq.k.l[1].energy = 100;
            play_bars(8, 2);
        }
        printf("NTS-1 octave %+d: %u chords (SYN A played %u), CC 55 %u; types:", OCTS[k], n_on, a_chords, n_cc);
        for (i = 0; i < CW_NCH; i++)
            if (types[i])
                printf(" %s %u", TK_CW_NAME[i], types[i]);
        printf("\n");
        CHECK(n_on > 20u, "the NTS-1 plays chords (%u)", n_on);
        CHECK(n_on >= a_chords, "every chord step the Nyx plays as a chord reaches the NTS-1 (%u of %u)", n_on, a_chords);
        CHECK(alt_wrong == 0u, "the NTS-1's ALT holds the right chord at every root (%u wrong)", alt_wrong);
        CHECK(n_cc < n_on, "CC 55 only when the chord changes (%u CC for %u chords)", n_cc, n_on);
        CHECK(n_cc_bad == 0u && n_other == 0u, "only CC 55 values TAKT knows (%u bad, %u other)", n_cc_bad, n_other);
        CHECK(n_fx > 0u && n_fxhigh == 0u, "NTS-1 MOVES: the effects drift, never too wet (%u, %u high)", n_fx, n_fxhigh);
        CHECK(n_moves > 0u && n_jump == 0u, "NTS-1 MOVES: SHAPE glides a step at a time (%u moves, %u jumps)", n_moves,
              n_jump);
        CHECK(n_overlap == 0u, "one note at a time (%u overlaps)", n_overlap);
        CHECK(root_off_ok == root_off_n && root_off_n > 0u, "octave %+d from SYN A (%u of %u)", OCTS[k], root_off_ok,
              root_off_n);
    }
    oct_want = 0;
    ui_nts_set(3, 0);

    /* 6. STOP leaves nothing on */
    sq.req_stop = 1;
    play_bars(2, 2);
    CHECK(sounding == 0u && sq.nts_held == 0u, "STOP: the NTS-1's note ends (%u)", sounding);

    /* 7. a taken channel sends nothing (SYN A moved onto 3) */
    sq.k.l[0].ch = 3;
    ui_glo_value(G_NTS, b);
    CHECK(b[4] == ' ' && b[5] == 'T', "shows CH 3 TAKEN (%s)", b);
    reset_counts();
    sq.req_start = 1;
    ui_style(ST_DUB);
    play_bars(8, 2);
    CHECK(n_cc == 0u, "TAKEN: no chord CC lands on SYN A's channel (%u)", n_cc);
    sq.req_stop = 1;
    play_bars(1, 2);
    sq.k.l[0].ch = 1;

    /* 8. the power-on sweep covers channel 3 */
    {
        uint32_t offs = 0, cc123 = 0, n;
        sq.panic = 1;
        for (n = 0; n < 200u && sq.panic; n++) {
            uint32_t j;
            sim_block();
            for (j = 0; j < ev_n; j++) {
                uint32_t st = (ev_p[j] >> 8) & 0xFFu;
                if (st == 0x92u && !(ev_p[j] >> 24))
                    offs++;
                if (st == 0xB2u && ((ev_p[j] >> 16) & 0xFFu) == 123u)
                    cc123++;
            }
            ev_n = 0;
        }
        CHECK(offs == 128u && cc123 == 1u, "the sweep: 128 note-offs + All Notes Off on channel 3 (%u, %u)", offs, cc123);
        ui_nts_set(0, 0);
        sq.panic = 1;
        offs = 0;
        for (n = 0; n < 200u && sq.panic; n++) {
            uint32_t j;
            sim_block();
            for (j = 0; j < ev_n; j++)
                if ((((ev_p[j] >> 8) & 0xFFu) & 15u) == 2u)
                    offs++;
            ev_n = 0;
        }
        CHECK(offs == 0u, "OFF: the sweep leaves channel 3 alone (%u)", offs);
        ui_nts_set(3, 0);
    }

    /* 9. SYNTH LEARN: NTS-1 = only minor 7ths on channel 3 */
    ui_glo_change(G_SLEARN, 3);
    CHECK(sq.slearn == 3u, "SYNTH LEARN reaches NTS-1 (%u)", sq.slearn);
    ui_glo_value(G_SLEARN, b);
    CHECK(b[0] == 'N' && b[1] == 'T', "shows NTS-1 CH 3 (%s)", b);
    reset_counts();
    {
        uint32_t n, others = 0;
        for (n = 0; n < 1000u; n++) {
            uint32_t j;
            sim_block();
            for (j = 0; j < ev_n; j++) {
                uint32_t st = (ev_p[j] >> 8) & 0xFFu;
                if (st < 0xF0u && (st & 15u) != 2u)
                    others++;
            }
            scan(2);
            if ((n & 3u) == 0u)
                sim_ui(sim_ms += 23);
        }
        CHECK(n_on >= 10u && others == 0u && types[CW_MIN7] == n_cc && n_cc == n_on && alt == TK_CW_CC(CW_MIN7),
              "SYNTH LEARN NTS-1: %u minor 7ths, nothing else (%u other)", n_on, others);
    }
    ui_glo_change(G_SLEARN, -3);
    CHECK(sq.slearn == 0u, "SYNTH LEARN off");

    /* 10. SAVE keeps it */
    ui_nts_set(5, -2);
    CHECK(ui_save() == 0, "save");
    ui_nts_set(0, 0);
    CHECK(ui_load() == 0 && ui_nts_ch() == 5u && ui_nts_oct() == -2, "NTS-1 CH 5, octave -2 kept through SAVE (%u %d)",
          ui_nts_ch(), (int)ui_nts_oct());
    ui_nts_set(0, 0);
    ui_save();

    /* 11. the busiest line with the NTS-1 on: the MIDI queue stays short */
    ui_nts_set(3, 0);
    ui.nyxf = 1;
    sq.k.clock = 1;
    mo.peak_q = 0;
    mo.drops = 0;
    sq.req_start = 1;
    rec = fopen("/tmp/takt_busy_nts.txt", "w");
    for (k = 0; k < 2u; k++)
        for (i = 0; i < sizeof CHORDY; i++) {
            ui_style(CHORDY[i]);
            sq.k.l[0].energy = sq.k.l[1].energy = 100;
            sq.k.denergy = 100;
            play_bars(8, 2);
        }
    if (rec)
        fclose(rec), rec = 0;
    printf("busiest with NTS-1: MIDI queue peak %u bytes, drops %u\n", mo.peak_q, mo.drops);
    CHECK(mo.peak_q <= 30u && mo.drops == 0u, "the MIDI queue stays short (%u)", mo.peak_q);

    printf(fails ? "nts_test: %u FAILED\n" : "nts_test: all passed\n", fails);
    return fails != 0;
}
