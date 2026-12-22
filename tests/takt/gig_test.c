/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: GIG MODE over a whole set, through the simulator's build (the real panel code, sequencer, generators).
 * Runs the set as fast as it computes, watches every bar: energy, tempo, the kick in breakdowns, when patterns
 * change, the fills, the stop; and checks the screens draw. Prints a log of the set. */
#include "../../web/takt/takt_sim.c"
int printf(const char *, ...);

static uint32_t fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static uint32_t kicks_bar[2];                       /* kicks in the bar playing: [0] counting, [1] the last bar */
static uint32_t blk_kicks, blk_hats, blk_bass;      /* kicks / hats / SYN B notes the last block made */
static void run_block(void)
{
    uint32_t i;
    sim_block();
    blk_kicks = blk_hats = blk_bass = 0;
    for (i = 0; i < ev_n; i++) {
        uint32_t st = (ev_p[i] >> 8) & 0xFFu, d1 = (ev_p[i] >> 16) & 0xFFu, on = (ev_p[i] >> 24) != 0u;
        if (st == 0x99u && d1 == 36u && on)         /* (USB packets: kick note-ons, ch 10) */
            blk_kicks++;
        if (st == 0x99u && (d1 == 44u || d1 == 46u || d1 == 49u || d1 == 51u) && on)
            blk_hats++;
        if (st == (0x90u | ((sq.k.l[1].ch - 1u) & 15u)) && on)
            blk_bass++;
    }
    ev_n = 0;
}

static void press(uint32_t id) { sim_button(id, 1); sim_ui(sim_ms += 5); sim_button(id, 0); sim_ui(sim_ms += 5); }

int main(int argc, char **argv)
{
    tk_gig_t *g = &ui.gig;
    uint32_t bar = 0xFFFFFFFFu, nbars = 0, changes = 0, brk = 0, drops = 0, maxbpm = 0, minbpm = 255, lastpat = 0;
    uint32_t kick_in_brk = 0, brk_bars = 0, pat_off_phrase = 0, peak_e = 0, loud = 0, stopped_at = 0;
    uint32_t state_seen = 0, P, strips[8] = {0}, strip_bars[8] = {0}, strip_leak[8] = {0}, strip_edrop = 0, backs = 0;
    uint32_t hats_bar = 0, bass_bar = 0, prev_strip = 0, prev_e = 0;
    (void)argc, (void)argv;
    sim_init(4242);
    while (sq.panic)                                /* (the power-on sweep: a third of a second) */
        sim_block();
    ev_n = 0;
    {   /* the packet layout: find how a kick note-on looks on USB (one in CABLE TEST) */
    }
    {   /* master tempo: no style moves it, whatever the order (TRIP HOP included) */
        static const uint8_t bpms[] = {80, 86, 104, 128, 147, 160};
        for (uint32_t b = 0; b < sizeof bpms; b++) {
            sq.k.bpm = bpms[b];
            for (uint32_t k = 0; k < 2u * TK_NSTYLE; k++) {
                ui_style(TK_KEY_STYLE[(k * 7u + b) % TK_NSTYLE]);
                CHECK(sq.k.bpm == bpms[b], "tempo %u kept after style %u (got %u)", bpms[b], TK_KEY_STYLE[(k * 7u + b) % TK_NSTYLE], sq.k.bpm);
            }
            ui_style(ST_TRIP), ui_style(ST_PEAK), ui_style(ST_TRIP), ui_style(ST_HOUSE);
            CHECK(sq.k.bpm == bpms[b], "tempo %u kept in and out of TRIP HOP", bpms[b]);
        }
        sq.k.bpm = 132;
    }
    gig_default(g);
    g->on = 1;
    g->len5 = argc > 1 ? (uint8_t)(argv[1][0] - '0') * 12u : 36u;   /* hours */
    ui_style(ST_PEAK);
    P = gig_phrase(g);
    /* the GLO screen at every row draws without trouble */
    ui.page = 1;
    for (uint32_t r = 0; r < G_N; r++) {
        ui.glo_row = (uint8_t)r;
        ui.dirty = 1;
        sim_ui(sim_ms += 1);
    }
    ui.page = 0;
    press(MB_PLAY);
    while (sq.playing || nbars < 4u) {
        run_block();
        if (((sim_s >> 8) & 3u) == 0u)
            sim_ui(sim_ms += 23);
        if (!sq.playing)
            break;
        uint32_t b = sq.ds ? (sq.ds - 1u) / 16u : 0u;
        if (b != bar) {
            uint32_t pat = 0, i;
            for (i = 0; i < sizeof sq.pat.d; i++)
                pat = pat * 31u + ((const uint8_t *)sq.pat.d)[i];
            {
                static uint8_t prev_off;               /* the bar that just ended: was its kick out? */
                if (prev_off)
                    kick_in_brk += kicks_bar[0] > 0u, brk_bars++;
                prev_off = sq.gig_kick_off;
            }
            if (prev_strip) {                       /* the bar that just ended was stripped: was the part out? */
                strip_bars[prev_strip]++;
                strip_leak[prev_strip] += prev_strip == SQ_STRIP_HATS ? hats_bar > 0u :
                                          prev_strip == SQ_STRIP_BASS ? bass_bar > 0u : kicks_bar[0] > 0u;
            }
            if (sq.gig_strip && !prev_strip)
                strips[sq.gig_strip]++, strip_edrop += sq.k.denergy + 6u < prev_e;
            backs += !sq.gig_strip && prev_strip;
            prev_strip = sq.gig_strip;
            prev_e = sq.k.denergy;
            hats_bar = bass_bar = 0;
            if (pat != lastpat && nbars > 0u) {
                changes++;
                if (b % P != 0u && !(ui.slowev && b % 16u == 0u) && !(gr.drop_bar == b))
                    pat_off_phrase++;
            }
            lastpat = pat;
            if (sq.k.bpm > maxbpm) maxbpm = sq.k.bpm;
            if (sq.k.bpm < minbpm) minbpm = sq.k.bpm;
            if (sq.k.denergy > peak_e) peak_e = sq.k.denergy;
            loud += sq.k.denergy >= 80u;
            state_seen |= 1u << gr.state;
            if (b % 64u == 0u || gr.state == GS_BREAK || gr.state == GS_DROP || gr.state == GS_STRIP) {
                static uint8_t last_state = 255;
                if (b % 64u == 0u || gr.state != last_state) {
                    char t[16];
                    ui_clock(t, gig_now_ms());
                    printf("%8s bar %5u  %-10s bpm %3u  drums %3u  A %3u  B %3u  kick %s\n", t, b, gig_state_name(), sq.k.bpm,
                           sq.k.denergy, sq.k.l[0].energy, sq.k.l[1].energy, sq.gig_kick_off ? "OUT" : "in");
                }
                last_state = gr.state;
            }
            brk += gr.state == GS_BREAK && b == gr.brk_start;
            drops += b == gr.drop_bar && b;
            kicks_bar[1] = kicks_bar[0];
            kicks_bar[0] = 0;
            bar = b;
            nbars++;
        }
        kicks_bar[0] += blk_kicks;                  /* (after the bar check: a block's kicks are its bar's) */
        hats_bar += blk_hats, bass_bar += blk_bass;
        if (gig_now_ms() > gig_len_ms(g) + 10u * 60000u)
            break;                                  /* (a stop that never comes) */
    }
    stopped_at = gig_now_ms();
    {
        char t[16];
        ui_clock(t, stopped_at);
        printf("set: %u bars, stopped at %s, %u pattern changes, %u breakdowns, %u drops, bpm %u..%u, drum energy max %u\n",
               nbars, t, changes, brk, drops, minbpm, maxbpm, peak_e);
    }
    CHECK(!sq.playing, "the set stops by itself (FADE OUT)");
    CHECK(stopped_at >= gig_len_ms(g) && stopped_at < gig_len_ms(g) + 3u * 60000u, "it stops on time (%u ms)", stopped_at);
    CHECK(minbpm == g->bpm0 && maxbpm == g->bpm1, "the tempo runs %u..%u", minbpm, maxbpm);
    printf("strips: hats %u (%u bars), bass %u (%u bars), kick %u (%u bars); back in %u\n", strips[1], strip_bars[1],
           strips[2], strip_bars[2], strips[4], strip_bars[4], backs);
    {
        uint32_t ns = strips[1] + strips[2] + strips[4];
        CHECK(ns >= gig_len_ms(g) / 60000u / g->brk - 2u, "STRIPS: a strip every %u min (%u)", g->brk, ns);
        CHECK(strips[1] && strips[2] && strips[4] && strips[1] + 1u >= strips[4] && strips[4] + 1u >= strips[1],
              "STRIPS: hats, bass and kick in turn (%u %u %u)", strips[1], strips[2], strips[4]);
        CHECK(strip_bars[1] == 4u * strips[1] && strip_bars[2] == 4u * strips[2] && strip_bars[4] == 4u * strips[4],
              "STRIPS: 4 bars each by default");
        CHECK(!strip_leak[1] && !strip_leak[2] && !strip_leak[4], "STRIPS: the part really is out (%u %u %u leaked)",
              strip_leak[1], strip_leak[2], strip_leak[4]);
        CHECK(strip_edrop == 0u, "STRIPS: the energy does not fall for a strip (%u did)", strip_edrop);
        CHECK(backs == ns, "STRIPS: every strip comes back (%u / %u)", backs, ns);
        CHECK(drops == 0u && !(state_seen >> GS_BUILD & 1u) && !(state_seen >> GS_BREAK & 1u),
              "STRIPS: no build-up, no drop");
    }
    CHECK(pat_off_phrase == 0u, "patterns change only on a phrase or a drop (%u did not)", pat_off_phrase);
    CHECK(changes >= gig_len_ms(g) / 60000u / (g->drums + 1u), "new drums all set long (%u)", changes);
    CHECK(peak_e >= 95u, "the peak reaches its energy (%u)", peak_e);
    CHECK((state_seen >> GS_WARM & 1u) && (state_seen >> GS_PEAK & 1u) && (state_seen >> GS_STRIP & 1u) && (state_seen >> GS_FADE & 1u),
          "warm up, peak, strips and fade all happen (%x)", state_seen);
    /* CLASSIC: a 1-hour set, a 16-bar breakdown every 16 minutes: the kick out, the build-up, the drop */
    {
        uint32_t cbrk = 0, cdrops = 0, ckick = 0, cbars = 0, cseen = 0, cb = 0xFFFFFFFFu;
        uint8_t coff = 0;
        gig_default(g);
        g->on = 1, g->len5 = 12, g->strips = 0, g->brk = 16;
        press(MB_PLAY);
        while (sq.playing || sq.req_start) {
            run_block();
            if (((sim_s >> 8) & 3u) == 0u)
                sim_ui(sim_ms += 23);
            uint32_t b = sq.ds ? (sq.ds - 1u) / 16u : 0u;
            if (b != cb) {
                if (coff)
                    ckick += kicks_bar[0] > 0u, cbars++;
                coff = sq.gig_kick_off;
                kicks_bar[0] = 0;
                cseen |= 1u << gr.state;
                cbrk += gr.state == GS_BREAK && b == gr.brk_start;
                cdrops += b == gr.drop_bar && b;
                cb = b;
            }
            kicks_bar[0] += blk_kicks;
            if (gig_now_ms() > 70u * 60000u)
                break;
        }
        printf("classic: %u breakdowns, %u drops, %u bars without the kick\n", cbrk, cdrops, cbars);
        CHECK(cbrk >= 2u, "CLASSIC: breakdowns (%u)", cbrk);
        CHECK(cdrops == cbrk, "CLASSIC: every breakdown has its drop (%u / %u)", cdrops, cbrk);
        CHECK(ckick == 0u && cbars >= 16u * cbrk, "CLASSIC: no kick in a breakdown (%u of %u bars had one)", ckick, cbars);
        CHECK((cseen >> GS_BUILD & 1u) && (cseen >> GS_DROP & 1u), "CLASSIC: build-up and drop (%x)", cseen);
    }
    /* a 30-minute set that STOPs; your hands on K1 at bar 200: the drums stay where you put them for a phrase */
    {
        uint32_t hb = 0, held = 1, back = 0, user = 0, b0 = 0;
        gig_default(g);
        g->on = 1, g->len5 = 6, g->ending = 2, g->hand = 0;
        press(MB_PLAY);
        while (sq.playing || sq.req_start) {
            run_block();
            if (((sim_s >> 8) & 3u) == 0u)
                sim_ui(sim_ms += 23);
            uint32_t b = gig_bar_now();
            if (!hb && b == 200u) {
                sim_enc(ME_K1, -10);                /* K1 down 20 % */
                sim_ui(sim_ms += 1);
                user = sq.k.denergy, hb = 1, b0 = b;
            }
            if (hb == 1u && b > b0 && b < b0 + P && sq.k.denergy != user)
                held = 0;
            if (hb == 1u && b >= b0 + P + 8u)
                back = sq.k.denergy > user, hb = 2;
            if (gig_now_ms() > 40u * 60000u)
                break;
        }
        CHECK(held, "K1 stays yours for a phrase");
        CHECK(back, "then the automation glides back (%u -> %u)", user, sq.k.denergy);
        CHECK(!sq.playing && gig_now_ms() >= 30u * 60000u && gig_now_ms() < 32u * 60000u, "STOP ends the set on the phrase (%u ms)", gig_now_ms());
    }
    /* SOUNDCHECK runs through and stops by itself */
    {
        uint32_t n = 0;
        ui.page = 1;
        ui.glo_row = G_SC;
        sim_enc(ME_ALGO, 1);
        sim_ui(sim_ms += 1);
        CHECK(sq.test == 3u, "SOUNDCHECK starts");
        while (sq.test == 3u && n < 100000u) {
            run_block(), n++;
            if ((n & 3u) == 0u) sim_ui(sim_ms += 23);
        }
        sim_ui(sim_ms += 23);
        CHECK(sq.test == 0u && ui.out.test == 0u, "SOUNDCHECK ends by itself (%u blocks)", n);
        ui.page = 0;
    }
    printf(fails ? "gig_test: %u FAILED\n" : "gig_test: all passed\n", fails);
    return fails ? 1 : 0;
}
