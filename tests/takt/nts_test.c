/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: NTS-1 CHORDS, through the simulator's build (the real panel code, sequencer, generators, MIDI out).
 *   - TAKT's chord table and CC numbers match the NTS-1 oscillator CHORDWAVE's
 *   - every chord TAKT picks is in key, in every scale, degree, hint and style
 *   - OFF by default: nothing on the NTS-1's channel
 *   - ON: the real CHORDWAVE 2 hears the stream: at every note it has the chord TAKT means (told ahead, or within
 *     30 ms of it), its sound, voicing and sub, and its knob B never moves; one note at a time; every note ends
 *   - ALONE: chords, single notes and bass, for hours, in every genre
 *   - the octave setting; STOP leaves nothing hanging; the power-on sweep covers the NTS-1
 *   - the GLO row skips channels the other synths or the drums use; a taken channel sends nothing
 *   - SYNTH LEARN: NTS-1 gets only minor 7ths on its channel
 *   - the setting survives SAVE; the MIDI queue stays short with it on
 *   gcc -O1 -w -fno-builtin -I../../firmware/src -I../../firmware/takt -I../../build/gen -I../../web/takt \
 *       -o /tmp/nts_test nts_test.c && /tmp/nts_test */
#include "../../web/takt/takt_sim.c"
#define CW_W0(n, f) (.0001f * (float)((n) + 1))
#include "../../nts1/chordwave/chordwave_core.h"
int printf(const char *, ...);
int fprintf(void *, const char *, ...);
void *fopen(const char *, const char *);
int fclose(void *);
#define WIRE(n) ((n) >= 45 && (n) <= 62 ? (n) + 64 : (n))   /* as TAKT sends it (sq_wire) */
static void *rec;                                   /* FILE *: the busiest traffic with the NTS-1, for mout_test FILE= */

static uint32_t fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

/* what reached the NTS-1's channel */
static uint32_t n_fx, n_fxhigh, n_moves, n_jump, last_sh = 255;
static uint32_t n_on, n_cc, n_cc_bad, n_cc_late, n_overlap, n_other, sounding, root_off_ok, root_off_n, a_chords;
static uint32_t alt = 255u, alt_wrong, cc_gap_max, last_cc_ds;
static uint32_t types[CW_NCH];
static int32_t oct_want;
/* the oscillator itself, told what the line carries */
static uint32_t n_kick, n_duck, duck_late, kick_t;
static cw_t osc;
static uint32_t osc_t, want_n, want_ty, want_t, n_lead, n_bass, n_single, n_knob, n_snd[8], min_gap = ~0u, last55;
static float osc_buf[CW_CHUNK];
static void osc_to(uint32_t t)
{
    while ((int32_t)(t - osc_t) > 0) {
        osc.s[0].stage = osc.s[1].stage = 0;          /* (its ears only: no sound to make) */
        cw_render(&osc, WIRE(osc.s[osc.cur].note), 0, 0.f, osc_buf, CW_CHUNK);
        osc_t += CW_CHUNK * 256u * 441u / 480u;        /* (ev_t: 44.1 kHz samples, Q8) */
        if (want_n && osc_t - want_t > 44u * 256u * 20u) {
            if (!osc.s[osc.cur].bass) {
                alt_wrong += osc.s[osc.cur].chord != (int)want_ty;
                types[osc.s[osc.cur].chord]++;
            }
            n_snd[osc.sound < 0 ? (uint32_t)((osc.scene + 1.5f) * 2.f + .5f) : 7u]++;
            want_n = 0;
        }
    }
    n_knob += osc.envk != .5f;
}
static void scan(uint32_t ch)
{
    uint32_t i, j;
    for (i = 0; i < ev_n; i++) {
        uint32_t st = (ev_p[i] >> 8) & 0xFFu, d1 = (ev_p[i] >> 16) & 0xFFu, d2 = ev_p[i] >> 24, c = st & 15u;
        if (c == 2u && (st & 0xE0u) == 0x80u) {     /* TAKT's notes are never the NTS-1's own keys (45-62) */
            CHECK(d1 < 45u || d1 > 62u, "note %u could be the NTS-1's own key", d1);
            if (d1 >= 109u) d1 -= 64u;
        }
        uint32_t ty = st & 0xF0u;
        if (ty == 0xF0u)
            continue;
        if (ty == 0x90u && d2 && c == 0u) {         /* SYN A note-on: its chord (two at once) is a chord step */
            for (j = i + 1u; j < ev_n && ev_t[j] == ev_t[i]; j++)
                if (((ev_p[j] >> 8) & 0xFFu) == st && (ev_p[j] >> 24))
                    a_chords++;
        }
        if (ty == 0x90u && d2 && c == 9u && d1 == TK_NOTE[V_KICK])
            n_kick++, kick_t = ev_t[i];
        if (c != ch)
            continue;
        if (ty == 0xB0u) {
            osc_to(ev_t[i]);
            if (d1 == 55u) {
                n_cc++;
                if (n_cc > 1u && ev_t[i] - last55 < min_gap)
                    min_gap = ev_t[i] - last55;
                last55 = ev_t[i];
                osc.dk_n = 0;
                cw_alt(&osc, (d2 << 3) | (d2 >> 4));
                if (osc.dk_n) {                     /* a kick heard: whose, and how long after it */
                    uint32_t late = ev_t[i] - kick_t;
                    n_duck++;
                    if (late > duck_late)
                        duck_late = late;
                }
            } else if (d1 == 54u)
                n_cc_bad++;                         /* the WAVE knob is the player's */
            else if (d1 == 43u) {                   /* NTS-1 MOVES: CUTOFF, a step at a time */
                n_moves++;
                if (last_sh < 128u && (d2 > last_sh + 1u || d2 + 1u < last_sh))
                    n_jump++;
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
            osc_to(ev_t[i]);
            if (want_n)                             /* (a note right after: judged now) */
                alt_wrong += !osc.s[osc.cur].bass && osc.s[osc.cur].chord != (int)want_ty;
            cw_note_on(&osc, WIRE((int)d1), 0);
            want_n = d1, want_ty = d1 < CW_BASS_BELOW ? 0u : sq.slearn == 3u ? CW_MIN7 : sq.nts_last, want_t = ev_t[i];
            n_bass += d1 < CW_BASS_BELOW, n_single += d1 >= CW_BASS_BELOW && sq.nts_last == CW_ROOT;
            /* the octave: SYN A's root at the same moment, moved by oct_want */
            for (j = 0; j < ev_n; j++)
                if (!sq.nts_thin && ev_t[j] == ev_t[i] && ((ev_p[j] >> 8) & 0xFFu) == 0x90u && (ev_p[j] >> 24)) {   /* (thin: its
                                                     * long chord lies on the track's root, SYN A moves over it) */
                    int32_t a = (int32_t)((ev_p[j] >> 16) & 0xFFu), want = a + 12 * oct_want;
                    while (want > 103)
                        want -= 12;
                    while (want < 40)
                        want += 12;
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
    n_kick = n_duck = duck_late = 0, n_knob = n_bass = n_single = want_n = 0, min_gap = ~0u;
    for (k = 0; k < 8u; k++)
        n_snd[k] = 0;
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
    cw_init(&osc), osc.envk = .5f, osc_t = 0;
    static const uint8_t CHORDY[] = {ST_DEEP, ST_DUB, ST_GROOVE, ST_HOUSE, ST_TRIP};
    uint32_t i, k, s;
    char b[32];

    /* 1. the same chords and CC numbers as the oscillator */
    CHECK(CW_NCH == CW_CHORDS, "chord count %u vs oscillator %u", CW_NCH, CW_CHORDS);
    for (k = 0; k < CW_NCH; k++) {
        for (i = 0; i < 4u; i++)
            CHECK(TK_CW_CHORDS[k][i] == cw_chords[k][i], "chord %u voice %u differs", k, i);
        CHECK(TK_CW_CC(k) == (uint32_t)cw_cc_for_chord((int)k), "CC for chord %u", k);
        CHECK(cw_near(TK_CW_CC(k) << 3, cw_cc, CW_CHORDS) == (int)k, "CC %u lands on chord %u", TK_CW_CC(k), k);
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
                        uint32_t n3;
                        ty = sq_nts_type(&m, 0);
                        tot++;
                        seen[ty]++;
                        root_only += ty == CW_ROOT;
                        /* no major colours anywhere; DUB, DEEP, HOUSE, GROOVE: one shape moved in parallel (the dub
                         * stab), the rest in key */
                        for (n3 = 0; n3 < 4u; n3++)
                            CHECK(TK_CW_CHORDS[ty % CW_NCH][n3] % 12 != 4, "style %u: a major third (%s)", st, TK_CW_NAME[ty % CW_NCH]);
                        if (st == ST_DUB)
                            CHECK(ty == CW_DUB, "DUB: always the dub shape (%s)", TK_CW_NAME[ty % CW_NCH]);
                        else if (st == ST_DEEP)
                            CHECK(ty == CW_MIN9, "DEEP: always the minor 9th shape (%s)", TK_CW_NAME[ty % CW_NCH]);
                        else if (st == ST_HOUSE || st == ST_GROOVE)
                            CHECK(ty == CW_MIN7, "HOUSE / GROOVE: always the minor 7th shape (%s)", TK_CW_NAME[ty % CW_NCH]);
                        else {
                            CHECK(ty < CW_NCH && in_key(s, i, ty), "scale %u deg %u hint %u style %u: %s out of key", s,
                                  i, HINTS[k], st, TK_CW_NAME[ty % CW_NCH]);
                            if (s == 0u || s == 1u || s == 2u || s == 6u)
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
                    ty = sq_nts_type(&m, 0);
                    CHECK(ty == (c == 2u ? CW_FIFTH : CW_ROOT), "cell %s, low energy: %s on the NTS-1",
                          TK_CELL_NAME[c - 1u], TK_CW_NAME[ty % CW_NCH]);
                    sq.k.l[0].energy = 60;
                    ty = sq_nts_type(&m, 0);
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
        CHECK(n_knob == 0u, "knob B stays the player's (moved %u times)", n_knob);
        CHECK(min_gap >= 44u * 256u * 5u, "the code's values come 6 ms apart (%u samples)", min_gap);
        CHECK(n_cc_bad == 0u && n_other == 0u, "no SHAPE, nothing unknown (%u, %u)", n_cc_bad, n_other);
        CHECK(n_fx > 0u && n_fxhigh == 0u, "NTS-1 MOVES: the effects drift, never too wet (%u, %u high)", n_fx, n_fxhigh);
        CHECK(n_moves > 0u && n_jump == 0u, "NTS-1 MOVES: CUTOFF glides a step at a time (%u moves, %u jumps)", n_moves,
              n_jump);
        CHECK(n_overlap == 0u, "one note at a time (%u overlaps)", n_overlap);
        CHECK(root_off_ok == root_off_n && root_off_n > 0u, "octave %+d from SYN A (%u of %u)", OCTS[k], root_off_ok,
              root_off_n);
    }
    oct_want = 0;
    ui_nts_set(3, 0);

    /* 5a. with the Nyx, in every genre it has a part */
    for (k = 0; k < TK_NSTYLE; k++) {
        uint32_t g = 0, wr = 0, least = 999;
        for (i = 0; i < 8u; i++) {
            reset_counts();
            ui_style(k);
            sq.k.l[0].energy = 55;
            play_bars(16, 2);
            g += n_on, wr += alt_wrong, least = n_on < least ? n_on : least;
        }
        printf("WITH NYX %-9s %4.2f chords a bar, the emptiest 16 bars %u\n", TK_STYLE_NAME[k], g / 128., least);
        CHECK(least >= 2u && wr <= g / 100u, "%s: the NTS-1 has a part (%u in 16 bars, %u wrong)", TK_STYLE_NAME[k], least, wr);
    }
    /* 5b. ALONE: chords, single notes and bass from both lines; every sound of AUTO comes up; the sound set by hand */
    {
        uint32_t tot[8] = {0}, sn = 0;
        sq.nts_alone = 1;
        for (k = 0; k < TK_NSTYLE; k++) {
            uint32_t g = 0, b0 = 0, s0 = 0, c0 = 0, wr = 0, kn = 0, ov = 0;
            for (i = 0; i < 8u; i++) {
                reset_counts();
                ui_style(k);
                sq.k.l[0].energy = sq.k.l[1].energy = 70;
                play_bars(16, 2);
                g += n_on, b0 += n_bass, s0 += n_single, wr += alt_wrong, kn += n_knob, ov += n_overlap;
                for (c0 = 0; c0 < 8u; c0++)
                    tot[c0] += n_snd[c0];
            }
            printf("ALONE %-9s %5.1f notes a bar: chords %4.1f, single %4.1f, bass %4.1f\n", TK_STYLE_NAME[k], g / 128.,
                   (g - b0 - s0) / 128., s0 / 128., b0 / 128.);
            CHECK(g >= 128u && b0 > 20u, "ALONE %s: enough to carry a set (%u notes, %u bass)", TK_STYLE_NAME[k], g, b0);
            CHECK(wr <= g / 200u && kn == 0u && ov == 0u, "ALONE %s: %u wrong chords, knob %u, overlaps %u", TK_STYLE_NAME[k], wr, kn, ov);
        }
        printf("MORPH, darker to brighter:");
        for (i = 0; i < 8u; i++) {
            printf(" %u", tot[i]);
            CHECK((tot[i] > 0u) == (i < 7u), "MORPH: every track its own place round the knob");
        }
        printf("\n");
        sq.nts_alone = 0, sq.nts_snd = 6;
        reset_counts();
        play_bars(8, 2);
        for (i = 0; i < 8u; i++)
            sn += n_snd[i];
        CHECK(osc.sound == 5, "NTS-1 SOUND WAVE arrives (%d)", osc.sound);
        sq.nts_snd = 0;
    }

    /* 5c. NTS-1 SIDECHAIN: every kick the DRM1 plays, and only those, 6 ms after it */
    {
        static const float DB[4] = {3.5f, 0.f, 6.f, 10.f};
        uint32_t a = 0, b = 0, late = 0;
        CHECK(sq.nts_sc == 0u, "LIGHT by default");
        for (k = 0; k < TK_NSTYLE; k++) {
            reset_counts();
            ui_style(k);
            play_bars(16, 2);
            a += n_kick, b += n_duck, late = duck_late > late ? duck_late : late;
        }
        printf("sidechain: %u kicks, %u heard by the NTS-1, at most %.1f ms after the kick\n", a, b, late / 256. / 44.1);
        CHECK(b <= a && b + a / 50u >= a && late <= 256u * 44u * 8u, "the duck follows the kick (%u of %u, %.1f ms)", b, a, late / 256. / 44.1);
        for (k = 0; k < 4u; k++) {
            sq.nts_sc = (uint8_t)k;
            sq.nts_c[2] = 255;
            reset_counts();
            play_bars(8, 2);
            CHECK(osc.duck_db == DB[k] && (n_duck == 0u) == (k == 1u), "depth %u: %.1f dB, %u ducks", k, osc.duck_db, n_duck);
        }
        sq.nts_sc = 0;
        sq.k.mutes |= 1u << V_KICK;
        play_bars(1, 2);
        reset_counts();
        play_bars(8, 2);
        CHECK(n_duck == 0u && n_kick == 0u, "a muted kick ducks nothing (%u)", n_duck);
        sq.k.mutes &= ~(1u << V_KICK);
    }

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
        CHECK(n_on >= 10u && others == 0u && types[CW_MIN7] + 1u >= n_on && alt_wrong == 0u,
              "SYNTH LEARN NTS-1: %u minor 7ths, nothing else (%u other)", n_on, others);
    }
    ui_glo_change(G_SLEARN, -3);
    CHECK(sq.slearn == 0u, "SYNTH LEARN off");

    /* 10. SAVE keeps it */
    ui_nts_set(5, -2);
    sq.nts_alone = 1, sq.nts_snd = 8, sq.nts_sc = 3;
    CHECK(ui_save() == 0, "save");
    sq.nts_alone = 0, sq.nts_snd = 0, sq.nts_sc = 0;
    ui_nts_set(0, 0);
    CHECK(ui_load() == 0 && ui_nts_ch() == 5u && ui_nts_oct() == -2, "NTS-1 CH 5, octave -2 kept through SAVE (%u %d)",
          ui_nts_ch(), (int)ui_nts_oct());
    CHECK(sq.nts_alone == 1u && sq.nts_snd == 8u && sq.nts_sc == 3u, "PART, SOUND and SIDECHAIN kept");
    sq.nts_alone = 0, sq.nts_snd = 0, sq.nts_sc = 0;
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
    CHECK(mo.peak_q <= 36u && mo.drops == 0u, "the MIDI queue stays short (%u)", mo.peak_q);

    /* 12. REC: the NTS-1's own track, new lines and chords from the keys: each note has its chord */
    sq.req_stop = 1;
    play_bars(1, 2);
    rc_enter();
    for (k = 0, i = 0; k < 40u; k++) {
        if (k % 4u == 0u) {
            rc.gstyle = (uint8_t)(k / 4u);
            rc_gen_line(RL_NTS);
        }
        if (k == 1u)
            sq.req_start = 1;
        if (k % 4u == 2u) {                         /* a key: the note sounds now, its chord code goes with it */
            uint32_t f = plat_lock();
            rc_live_on(RL_NTS, sq.now_q8, 50u + k % 7u, 0, 100, 0, k % CW_NCH);
            plat_unlock(f);
            play_bars(1, 2);
            rc_live_off(RL_NTS, sq.now_q8);
        }
        reset_counts();
        play_bars(3, 2);
        i += n_on;
        CHECK(alt_wrong == 0u && n_knob == 0u && n_overlap == 0u, "REC line %u: %u wrong chords, knob %u, overlaps %u", k,
              alt_wrong, n_knob, n_overlap);
    }
    printf("REC: %u notes on the NTS-1's own track\n", i);
    CHECK(i > 40u, "REC: the NTS-1 plays");

    printf(fails ? "nts_test: %u FAILED\n" : "nts_test: all passed\n", fails);
    return fails != 0;
}
