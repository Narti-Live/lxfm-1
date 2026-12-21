/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: HIGH ENERGY (black key 11) and MIDI CLOCK ONLY, through the simulator's build.
 *   - key 11 toggles HIGH ENERGY, its LED follows; OFF at power-on
 *   - ON: the T-8 bass plays (nearly) every 16th, the Nyx fills on 8ths, closed hats on every 16th
 *   - every fill note is in key, one note at a time on the T-8, every note ends (STOP too)
 *   - a breakdown, BASS KILL, a mute and triplets keep their silence
 *   - CLOCK ONLY: clock bytes, no start / stop; ON: start and stop as before
 *   - the MIDI queue stays short; traffic written for mout_test FILE=
 *   gcc -O1 -w -fno-builtin -I../../firmware/src -I../../firmware/takt -I../../build/gen -I../../web/takt \
 *       -o /tmp/drive_test drive_test.c && /tmp/drive_test */
#include "../../web/takt/takt_sim.c"
int printf(const char *, ...);
int fprintf(void *, const char *, ...);
void *fopen(const char *, const char *);
int fclose(void *);

static uint32_t fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static void press(uint32_t id) { sim_button(id, 1); sim_ui(sim_ms += 5); sim_button(id, 0); sim_ui(sim_ms += 5); }
static void key(uint32_t k) { sim_key(k); sim_ui(sim_ms += 5); sim_ui(sim_ms += 5); }

/* counts over a run: note-ons per channel, closed hats, overlaps on the T-8, notes out of key, sounding notes */
static uint32_t on_a, on_b, hats, b_overlap, off_key, fa, fc, f8;
static uint8_t sounding[16][128];
static void *rec;
static uint32_t in_key(uint32_t n)
{
    const uint8_t *sc = tk_cell_of(&sq.pat) ? tk_cell_of(&sq.pat) : TK_SCALES[sq.k.scale % TK_NSCALE];
    uint32_t i, pc = (n + 12u - sq.k.root % 12u) % 12u;
    for (i = 0; i < 7u; i++)
        if (sc[i] == pc)
            return 1;
    return 0;
}
static void scan(void)
{
    uint32_t i;
    for (i = 0; i < ev_n; i++) {
        uint32_t st = (ev_p[i] >> 8) & 0xFFu, d1 = (ev_p[i] >> 16) & 0xFFu, d2 = ev_p[i] >> 24, c = st & 15u;
        if (rec)
            fprintf(rec, "%u %u %u %u\n", ev_t[i], st, d1, d2);
        if (st == 0xFAu) fa++;
        if (st == 0xFCu) fc++;
        if (st == 0xF8u) f8++;
        if ((st & 0xF0u) == 0x90u && d2) {
            if (c == (sq.k.l[1].ch - 1u) % 16u) {
                on_b++;
                off_key += !in_key(d1);
            }
            if (c == (sq.k.l[0].ch - 1u) % 16u) {
                on_a++;
                off_key += !in_key(d1);
            }
            if (c == (sq.k.dch - 1u) % 16u && (d1 == 44u || d1 == 46u))
                hats++;
            sounding[c][d1] = 1;
        } else if ((st & 0xF0u) == 0x90u || (st & 0xF0u) == 0x80u)
            sounding[c][d1] = 0;
    }
    {   /* after the block: more than one note held on the T-8 is a hung overlap (a slide resolves within it) */
        uint32_t k, n = 0, c = (sq.k.l[1].ch - 1u) % 16u;
        for (k = 0; k < 128u; k++)
            n += sounding[c][k];
        /* (a slide's old note ends a quarter sample after the new one: one block may end between the two, so only
         * two blocks in a row count as hung) */
        static uint32_t prev;
        b_overlap += n > 1u && prev > 1u;
        prev = n;
    }
    ev_n = 0;
}
static uint32_t still_on(void)
{
    uint32_t c, n, k = 0;
    for (c = 0; c < 16u; c++)
        if (c != (sq.k.dch - 1u) % 16u)             /* (the drums send no note-offs) */
            for (n = 0; n < 128u; n++)
                k += sounding[c][n];
    return k;
}
static void zero(void) { on_a = on_b = hats = b_overlap = off_key = fa = fc = f8 = 0; }
static uint32_t bar_blocks(void) { return (uint32_t)(4u * 60u * 44100u / sq.k.bpm / 256u); }
static void play(uint32_t bars)
{
    uint32_t n, b = bars * bar_blocks();
    for (n = 0; n < b; n++) {
        sim_block();
        scan();
        if ((n & 3u) == 0u)
            sim_ui(sim_ms += 23);
    }
}
static void stop(void)
{
    sq.req_stop = 1;
    play(1);
}

int main(void)
{
    static const uint8_t STYLES[] = {ST_PEAK, ST_HYPNO, ST_MINIMAL, ST_ELECTRO, ST_DUB, ST_HOUSE, ST_BREAKS,
                                     ST_GROOVE, ST_DEEP};
    uint32_t i, k;
    sim_init(777);
    while (sq.panic)
        sim_block();
    ev_n = 0;

    /* 1. key 11 */
    CHECK(sq.drive == 0u, "HIGH ENERGY is off at power-on");
    key(BLACK[10]);
    CHECK(sq.drive == 1u && ((leds >> (14u + BLACK[10])) & 1u), "key 11: HIGH ENERGY on, its LED lit");
    key(BLACK[10]);
    CHECK(sq.drive == 0u && !((leds >> (14u + BLACK[10])) & 1u), "key 11 again: off");

    /* 2. full energy, each style: off, then on */
    printf("per bar (energy 100):       T-8 notes   Nyx notes   closed hats\n");
    for (i = 0; i < sizeof STYLES; i++) {
        uint32_t ob, oa, oh, db, da, dh, oo;
        ui_style(STYLES[i]);
        sq.k.trip = 0;
        sq.k.denergy = 100;
        sq.k.l[0].energy = sq.k.l[1].energy = 100;
        sq.k.l[0].prob = sq.k.l[1].prob = 100;
        sq.req_start = 1;
        play(1);
        zero();
        play(8);
        ob = on_b, oa = on_a, oh = hats, oo = b_overlap;
        CHECK(off_key == 0u, "%s: notes out of key without HIGH ENERGY (%u)", TK_STYLE_NAME[STYLES[i]], off_key);
        key(BLACK[10]);
        play(1);
        zero();
        play(8);
        db = on_b, da = on_a, dh = hats;
        printf("  %-9s  off %5.1f -> on %5.1f   %5.1f -> %5.1f   %5.1f -> %5.1f\n", TK_STYLE_NAME[STYLES[i]],
               ob / 8.0, db / 8.0, oa / 8.0, da / 8.0, oh / 8.0, dh / 8.0);
        {   /* (techno: the bass rolls between the kicks, kick - bass - bass - bass: 12 of 16 at most) */
            uint32_t st = STYLES[i], off_kick = st == ST_HYPNO || st == ST_PEAK || st == ST_MINIMAL || st == ST_GROOVE ||
                                                st == ST_DUB || st == ST_HOUSE;
            CHECK(db >= 8u * (off_kick ? 11u : 12u), "%s: the T-8 rolls (%u notes in 8 bars)", TK_STYLE_NAME[st], db);
        }
        CHECK(db > ob, "%s: more bass than without", TK_STYLE_NAME[STYLES[i]]);
        CHECK(da * 20u >= oa * 19u, "%s: the Nyx no thinner", TK_STYLE_NAME[STYLES[i]]);   /* (a dense Nyx cycle
                                                     * has nowhere to fill: the same within its random 5 %) */
        CHECK(dh >= 8u * 16u, "%s: a closed hat on every 16th (%u)", TK_STYLE_NAME[STYLES[i]], dh);
        CHECK(off_key == 0u, "%s: fills in key (%u out)", TK_STYLE_NAME[STYLES[i]], off_key);
        CHECK(b_overlap == 0u && oo == 0u, "%s: one note at a time on the T-8 (%u blocks with two, %u without)",
              TK_STYLE_NAME[STYLES[i]], b_overlap, oo);
        key(BLACK[10]);
        stop();
        play(1);
        CHECK(still_on() == 0u, "%s: STOP leaves nothing sounding (%u)", TK_STYLE_NAME[STYLES[i]], still_on());
    }

    /* 3. silences win */
    ui_style(ST_PEAK);
    sq.k.l[0].energy = sq.k.l[1].energy = 100;
    key(BLACK[10]);
    sq.req_start = 1;
    play(1);
    sq.gig_kick_off = 1;                            /* a GIG breakdown */
    play(1);
    {
        uint32_t f0 = sq.drive_n[0] + sq.drive_n[1], dn = sq.k.denergy;
        uint32_t h_off;
        sq.k.denergy = 20;
        sq.drive = 0;                               /* the pattern's own hats in the breakdown, without HIGH ENERGY */
        zero();
        play(4);
        h_off = hats;
        sq.drive = 1;
        zero();
        play(4);
        CHECK(sq.drive_n[0] + sq.drive_n[1] == f0, "breakdown: no synth fills");
        CHECK(hats <= h_off + 4u, "breakdown: no added hats (%u, %u without)", hats, h_off);
        sq.k.denergy = (uint8_t)dn;
    }
    sq.gig_kick_off = 0;
    sq.k.l[0].energy = sq.k.l[1].energy = 100;
    sq.bkill = 1;
    play(1);
    zero();
    play(4);
    CHECK(on_b == 0u, "BASS KILL: no T-8 notes (%u)", on_b);
    {
        uint32_t f1 = sq.drive_n[1];
        play(2);
        CHECK(sq.drive_n[1] == f1, "BASS KILL: no bass fills");
    }
    sq.bkill = 0;
    sq.k.l[1].mute = 1;
    play(1);
    zero();
    play(4);
    CHECK(on_b == 0u, "SYN B muted: no T-8 notes (%u)", on_b);
    sq.k.l[1].mute = 0;
    sq.k.mutes = (uint8_t)(1u << V_HH1);
    zero();
    play(4);
    CHECK(hats == 0u, "HAT 1 muted: no added hats (%u)", hats);
    sq.k.mutes = 0;
    sq.k.trip = 1;
    play(2);
    {
        uint32_t f = sq.drive_n[0] + sq.drive_n[1];
        play(4);
        CHECK(sq.drive_n[0] + sq.drive_n[1] == f, "triplets: no 16th fills");
        sq.k.trip = 0;
        key(BLACK[10]);                             /* off */
    }
    stop();
    play(1);
    CHECK(still_on() == 0u, "all notes end (%u)", still_on());

    /* 4. MIDI CLOCK */
    sq.k.clock = 2;
    zero();
    sq.req_start = 1;
    play(2);
    stop();
    CHECK(f8 > 100u && fa == 0u && fc == 0u, "CLOCK ONLY: clock (%u), no start (%u) or stop (%u)", f8, fa, fc);
    sq.k.clock = 1;
    zero();
    sq.req_start = 1;
    play(2);
    stop();
    CHECK(f8 > 100u && fa == 1u && fc == 1u, "ON: clock, start and stop (%u %u %u)", f8, fa, fc);
    ui_glo_change(G_CLOCK, 5);
    CHECK(sq.k.clock == 2u, "GLO CLOCK OUT goes to CLOCK ONLY (%u)", sq.k.clock);
    {
        char b[20];
        ui_glo_value(G_CLOCK, b);
        CHECK(b[0] == 'C' && b[6] == 'O', "shows CLOCK ONLY (%s)", b);
    }

    /* 5. busiest: HIGH ENERGY + clock + NYX FILTER + NTS-1, every chordy and hard style */
    ui_nts_set(3, 0);
    ui.nyxf = 1;
    sq.k.clock = 2;
    sq.sc_ch = 11;                                  /* T-8 SIDECHAIN too */
    key(BLACK[10]);
    mo.peak_q = 0;
    mo.drops = 0;
    rec = fopen("/tmp/takt_busy_drive.txt", "w");
    sq.req_start = 1;
    for (k = 0; k < sizeof STYLES; k++) {
        ui_style(STYLES[k]);
        sq.k.denergy = 100;
        sq.k.l[0].energy = sq.k.l[1].energy = 100;
        play(6);
    }
    if (rec)
        fclose(rec), rec = 0;
    stop();
    sq.sc_ch = 0;
    printf("busiest with HIGH ENERGY: MIDI queue peak %u bytes, drops %u\n", mo.peak_q, mo.drops);
    /* (36 bytes: 11.5 ms of the line at worst, at the one with everything on; the hats' micro-timing moves a byte
     * or two of the hats against the next events) */
    CHECK(mo.peak_q <= 36u && mo.drops == 0u, "the MIDI queue stays short (%u, %u drops)", mo.peak_q, mo.drops);

    /* 6. T-8 SIDECHAIN: each DRM1 kick that plays, the same moment, note 36 on the T-8's rhythm channel */
    {
        uint32_t n, kicks = 0, sc = 0, same = 0, other = 0;
        char bb[20];
        sq.k.clock = 0;
        ui_nts_set(0, 0);
        ui.nyxf = 0;
        if (sq.drive)
            key(BLACK[10]);
        CHECK(sq.sc_ch == 0u, "T-8 SIDECHAIN is off by default");
        ui_glo_change(G_T8SC, 1);                   /* 1 (SYN A) and 2 (SYN B) are taken */
        CHECK(sq.sc_ch == 3u, "the row skips the synths' channels (%u)", sq.sc_ch);
        sq.sc_ch = 11;
        ui_glo_value(G_T8SC, bb);
        CHECK(bb[3] == '1' && bb[4] == '1' && !bb[5], "shows CH 11 (%s)", bb);
        ui_style(ST_PEAK);
        sq.k.denergy = 100;
        sq.req_start = 1;
        for (n = 0; n < 8u * bar_blocks(); n++) {
            uint32_t i, j;
            sim_block();
            for (i = 0; i < ev_n; i++) {
                uint32_t st = (ev_p[i] >> 8) & 0xFFu, d1 = (ev_p[i] >> 16) & 0xFFu, d2 = ev_p[i] >> 24;
                if (st == 0x99u && d1 == 36u && d2) {
                    kicks++;
                    for (j = 0; j < ev_n; j++)
                        if (((ev_p[j] >> 8) & 0xFFu) == 0x9Au && ((ev_p[j] >> 16) & 0xFFu) == 36u && ev_t[j] == ev_t[i])
                            same++;
                }
                if (st == 0x9Au) {
                    sc++;
                    other += d1 != 36u;
                }
            }
            ev_n = 0;
            if ((n & 3u) == 0u)
                sim_ui(sim_ms += 23);
        }
        printf("T-8 SIDECHAIN: %u kicks, %u sidechain notes, %u at the same moment\n", kicks, sc, same);
        CHECK(kicks >= 32u && sc == kicks && same == kicks && other == 0u, "every kick, and only kicks, at once");
        sq.k.mutes = (uint8_t)(1u << V_KICK);
        sc = 0;
        for (n = 0; n < 2u * bar_blocks(); n++) {
            uint32_t i;
            sim_block();
            for (i = 0; i < ev_n; i++)
                sc += ((ev_p[i] >> 8) & 0xFFu) == 0x9Au;
            ev_n = 0;
        }
        CHECK(sc == 0u, "kick muted: no ducking (%u)", sc);
        sq.k.mutes = 0;
        sq.k.l[1].ch = 11;                          /* the T-8's bass moved onto it: TAKEN, nothing sent there */
        ui_glo_value(G_T8SC, bb);
        CHECK(bb[5] == ' ' && bb[6] == 'T', "TAKEN shown (%s)", bb);
        CHECK(sq_sc_on() == 0u, "a taken channel sends nothing");
        sq.k.l[1].ch = 2;
        stop();
        CHECK(ui_save() == 0, "save");
        sq.sc_ch = 0;
        CHECK(ui_load() == 0 && sq.sc_ch == 11u, "SAVE keeps T-8 SIDECHAIN (%u)", sq.sc_ch);
        {   /* a version 7 save (before T-8 SIDECHAIN) still loads, the sidechain off */
            tk_save0_t *s0 = &ui_sv.s0;
            s0->ver = 7;
            CHECK(ts_save(0, s0, sizeof *s0 - sizeof s0->x) == 0, "write a version 7 save");
            sq.sc_ch = 9;
            sq.k.bpm = 99;
            CHECK(ui_load() == 0 && sq.sc_ch == 0u && sq.k.bpm != 99u, "version 7 loads (sidechain off, %u)", sq.sc_ch);
        }
        sq.sc_ch = 0;
        ui_save();
    }

    printf(fails ? "drive_test: %u FAILED\n" : "drive_test: all passed\n", fails);
    return fails != 0;
}
