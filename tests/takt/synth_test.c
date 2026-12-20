/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: what the synths receive, through the simulator's build (the real panel code, sequencer, generators, MIDI
 * out). The USB copy of every message is watched (the jack draws the same bytes).
 *   - SYN A NOTES 2: the chords reach the Nyx as two notes at once; NOTES 1: never two at once on its channel
 *   - SYN B (the T-8, 1 note): never two note-ons at the same moment on its channel, in any style
 *   - SYNTH LEARN: nothing but that synth's root on its channel (a synth learning in OMNI must hear nothing else)
 *   - the NOTES settings survive SAVE and a power cycle
 *   - running status: after a clock byte the next message carries its status again
 *   gcc -O1 -w -fno-builtin -I../../firmware/src -I../../firmware/takt -I../../build/gen -I../../web/takt \
 *       -o /tmp/synth_test synth_test.c && /tmp/synth_test */
#include "../../web/takt/takt_sim.c"
int printf(const char *, ...);

static uint32_t fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

/* note-ons per channel that share a time with another note-on of the same channel (a chord) */
static uint32_t chords[16], ons[16], other_ch;
static void scan(uint32_t only_ch)
{
    uint32_t i, j;
    for (i = 0; i < ev_n; i++) {
        uint32_t st = (ev_p[i] >> 8) & 0xFFu, d2 = ev_p[i] >> 24, ch = st & 15u;
        if ((st & 0xF0u) != 0x90u || !d2)
            continue;
        ons[ch]++;
        if (only_ch < 16u && ch != only_ch)
            other_ch++;
        for (j = i + 1u; j < ev_n && ev_t[j] == ev_t[i]; j++) {
            uint32_t s2 = (ev_p[j] >> 8) & 0xFFu;
            if (s2 == st && (ev_p[j] >> 24))
                chords[ch]++;
        }
    }
    ev_n = 0;
}
static void *rec;                                   /* FILE *: the busiest traffic, for mout_test FILE= */
int fprintf(void *, const char *, ...);
void *fopen(const char *, const char *);
int fclose(void *);
static void play_bars(uint32_t bars)
{
    uint32_t blocks = bars * 4u * 60u * 44100u / 132u / 256u, n;
    for (n = 0; n < blocks; n++) {
        sim_block();
        if (rec) {
            uint32_t j;
            for (j = 0; j < ev_n; j++)
                fprintf(rec, "%u %u %u %u\n", ev_t[j], (ev_p[j] >> 8) & 0xFFu, (ev_p[j] >> 16) & 0xFFu, ev_p[j] >> 24);
        }
        scan(99);
        if ((n & 3u) == 0u)
            sim_ui(sim_ms += 23);
    }
}
static void reset_counts(void)
{
    uint32_t c;
    for (c = 0; c < 16u; c++)
        chords[c] = ons[c] = 0;
    other_ch = 0;
}

int main(void)
{
    static const uint8_t CHORDY[] = {ST_DEEP, ST_DUB, ST_GROOVE, ST_HOUSE, ST_TRIP};
    uint32_t i, k;
    sim_init(777);
    CHECK(sq.voices[0] == 2u && sq.voices[1] == 1u, "defaults: SYN A 2 notes (Nyx DUO), SYN B 1 (T-8)");

    /* SYN A 2 notes: the chord styles send chords on channel 1; SYN B never */
    reset_counts();
    sq.req_start = 1;
    for (k = 0; k < 3u; k++)
        for (i = 0; i < sizeof CHORDY; i++) {
            ui_style(CHORDY[i]);
            sq.k.l[0].energy = sq.k.l[1].energy = 100;
            play_bars(8);
        }
    printf("SYN A NOTES 2: note-ons ch1 %u (in chords %u), ch2 %u (in chords %u)\n", ons[0], chords[0], ons[1], chords[1]);
    CHECK(chords[0] > 0u, "the Nyx gets its chords on NOTES 2");
    CHECK(chords[1] == 0u, "the T-8 never gets two notes at once");

    /* SYN A 1 note: no chord on channel 1 either */
    reset_counts();
    sq.voices[0] = 1;
    for (k = 0; k < 3u; k++)
        for (i = 0; i < sizeof CHORDY; i++) {
            ui_style(CHORDY[i]);
            play_bars(8);
        }
    printf("SYN A NOTES 1: note-ons ch1 %u (in chords %u), ch2 %u (in chords %u)\n", ons[0], chords[0], ons[1], chords[1]);
    CHECK(ons[0] > 50u && chords[0] == 0u, "NOTES 1: one note at a time on the Nyx");
    CHECK(chords[1] == 0u, "the T-8 still one note");

    /* every style, SYN B: one note at a time */
    reset_counts();
    for (i = 0; i < TK_NSTYLE; i++) {
        ui_style(i);
        play_bars(6);
    }
    CHECK(chords[1] == 0u, "SYN B one note in every style (%u chords)", chords[1]);
    sq.req_stop = 1;
    play_bars(1);

    /* SYNTH LEARN: stopped, only SYN A's root on channel 1, then only SYN B's on 2 */
    for (k = 1; k <= 2u; k++) {
        uint32_t want = sq.k.l[k - 1u].ch - 1u;
        ui.page = 1;
        ui.glo_row = G_SLEARN;
        sq.slearn = 0;
        ui_glo_change(G_SLEARN, (int32_t)k);
        CHECK(sq.slearn == k, "SYNTH LEARN set to SYN %c", k == 1u ? 'A' : 'B');
        ev_n = 0;
        reset_counts();
        for (i = 0; i < 2000u; i++) {               /* about 12 s */
            sim_block();
            scan(want);
            if ((i & 3u) == 0u)
                sim_ui(sim_ms += 23);
        }
        printf("SYNTH LEARN SYN %c: note-ons on ch%u %u, on other channels %u\n", k == 1u ? 'A' : 'B', want + 1u,
               ons[want], other_ch);
        CHECK(ons[want] >= 20u && other_ch == 0u, "SYNTH LEARN: only that synth's notes");
        CHECK(!sq.playing, "SYNTH LEARN plays while stopped");
    }
    ui.page = 0;
    sq.slearn = 0;

    /* the busiest the line gets: every style at full energy, both synths on chords, MIDI clock on, fills; the
     * queue must stay where mout_test decodes every byte with margin (TECHNO traffic: 20 bytes, 5.5 us) */
    {
        uint32_t f;
        sq.voices[0] = 2, sq.voices[1] = 2;
        sq.k.clock = 1;
        ui.nyxf = 1, ui.gig.spare[0] = 100;         /* (the filter CC on top) */
        sq.acid_acc = 200, sq.acid_sld = 120;
        mo.peak_q = 0;
        rec = fopen("/tmp/takt_busy.txt", "w");
        sq.req_start = 1;
        for (f = 0; f < 2u; f++)
            for (i = 0; i < TK_NSTYLE; i++) {
                ui_style(i);
                sq.k.denergy = 100, sq.k.l[0].energy = sq.k.l[1].energy = 100;
                sq.fill = (uint8_t)f;
                play_bars(4);
            }
        sq.fill = 0;
        sq.req_stop = 1;
        play_bars(1);
        if (rec)
            fclose(rec), rec = 0;
        sq.k.clock = 0;
        ui.nyxf = 0;
        sq.voices[0] = 2, sq.voices[1] = 1;
        printf("busiest line: queue max %u bytes, drops %u\n", mo.peak_q, mo.drops);
        CHECK(mo.peak_q <= 24u && mo.drops == 0u, "the MIDI queue stays short (%u)", mo.peak_q);
    }

    /* K3 / K4: both synths together, one value, whichever is in focus */
    sq.k.l[0].energy = 40, sq.k.l[1].energy = 70, ui.focus = 1;
    sim_enc(ME_K3, 5);
    sim_ui(sim_ms += 10);
    CHECK(sq.k.l[0].energy == 50u && sq.k.l[1].energy == 50u, "K3 sets both synths (%u %u)", sq.k.l[0].energy,
          sq.k.l[1].energy);
    sq.k.l[0].prob = sq.k.l[1].prob = 100;
    sim_enc(ME_K4, -10);
    sim_ui(sim_ms += 10);
    CHECK(sq.k.l[0].prob == 80u && sq.k.l[1].prob == 80u, "K4 sets both synths");
    ui.focus = 0;

    /* ARP: BASS KILL while held (kick and SYN B out), back on the next bar's one; SEQ + ARP: the focus */
    {
        uint32_t i, kicks = 0, bnotes = 0, back_ds = 0;
        sq.k.denergy = 100, sq.k.l[1].energy = 100, sq.k.mutes = 0;
        sq.req_start = 1;
        play_bars(2);
        sim_button(MB_ARP, 1);
        sim_ui(sim_ms += 10);
        for (i = 0; i < 400u; i++) {                /* about 2.3 s held */
            uint32_t j;
            sim_block();
            for (j = 0; j < ev_n; j++) {
                uint32_t st = (ev_p[j] >> 8) & 0xFFu, d1 = (ev_p[j] >> 16) & 0xFFu, d2 = ev_p[j] >> 24;
                if (st == 0x99u && d1 == 36u && d2) kicks++;
                if (st == 0x91u && d2) bnotes++;
            }
            ev_n = 0;
            if ((i & 3u) == 0u) sim_ui(sim_ms += 23);
        }
        CHECK(sq.bkill == 1u && kicks == 0u && bnotes == 0u, "BASS KILL held: no kick, no T-8 (%u kicks, %u notes)",
              kicks, bnotes);
        sim_button(MB_ARP, 0);
        sim_ui(sim_ms += 10);
        for (i = 0; i < 2000u && !back_ds; i++) {
            uint32_t j;
            sim_block();
            for (j = 0; j < ev_n; j++)
                if (((ev_p[j] >> 8) & 0xFFu) == 0x99u && ((ev_p[j] >> 16) & 0xFFu) == 36u && (ev_p[j] >> 24))
                    back_ds = sq.ds ? sq.ds : 1u;
            ev_n = 0;
        }
        CHECK(back_ds && sq.bkill == 0u && (back_ds - 1u) % 16u == 0u, "let go: the kick back on the one (step %u)",
              back_ds ? (back_ds - 1u) % 16u : 99u);
        CHECK(ui.focus == 0u, "ARP alone does not change the focus");
        sim_button(MB_SEQ, 1); sim_ui(sim_ms += 10);
        sim_button(MB_ARP, 1); sim_ui(sim_ms += 10);
        sim_button(MB_ARP, 0); sim_ui(sim_ms += 10);
        sim_button(MB_SEQ, 0); sim_ui(sim_ms += 10);
        CHECK(ui.focus == 1u && sq.bkill == 0u && !sq.k.trip, "SEQ + ARP: focus SYN B (no kill, no triplets)");
        ui.focus = 0;
        sq.req_stop = 1;
        play_bars(1);
    }

    /* SAVE and a power cycle keep the NOTES settings */
    sq.voices[0] = 1, sq.voices[1] = 2;
    CHECK(ui_save() == 0, "save");
    sq.voices[0] = sq.voices[1] = 0;
    CHECK(ui_load() == 0 && sq.voices[0] == 1u && sq.voices[1] == 2u, "NOTES kept through SAVE (%u %u)", sq.voices[0],
          sq.voices[1]);
    sq.voices[0] = 2, sq.voices[1] = 1;
    ui_save();
    sq.voices[0] = sq.voices[1] = 0;
    CHECK(ui_load() == 0 && sq.voices[0] == 2u && sq.voices[1] == 1u, "defaults kept through SAVE");

    /* running status: 90 3C 64 3D 64 F8 90 3E 64 */
    {
        static const uint8_t want[] = {0x90, 0x3C, 0x64, 0x3D, 0x64, 0xF8, 0x90, 0x3E, 0x64};
        uint32_t r0;
        mo.phones = 1;
        mo.run = 0;
        r0 = mo.w;
        mo_msg(1000u << 8, 0x90, 0x3C, 0x64, 3);
        mo_msg(1000u << 8, 0x90, 0x3D, 0x64, 3);
        mo_realtime(1000u << 8, 0xF8);
        mo_msg(1000u << 8, 0x90, 0x3E, 0x64, 3);
        CHECK(mo.w - r0 == sizeof want, "bytes queued %u", mo.w - r0);
        for (i = 0; i < sizeof want && r0 + i != mo.w; i++)
            CHECK(mo.b[(r0 + i) % MO_BQ] == want[i], "byte %u: %02X, want %02X", i, mo.b[(r0 + i) % MO_BQ], want[i]);
    }
    printf(fails ? "synth_test: %u FAILED\n" : "synth_test: all passed\n", fails);
    return fails != 0;
}
