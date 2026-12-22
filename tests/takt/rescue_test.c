/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: a set survives a crash and a power cut; HOLD TO STOP, STYLE KEYS, NYX FILTER, ACID MOVES. Through the
 * simulator's build (the real panel code, sequencer, generators, MIDI out, flash store).
 * A crash = everything zeroed but the RAM a reset leaves (ui_rescue) and the flash; a power cut = that RAM lost too.
 *   gcc -O1 -w -fno-builtin -I../../firmware/src -I../../firmware/takt -I../../build/gen -I../../web/takt \
 *       -o /tmp/rescue_test rescue_test.c && /tmp/rescue_test */
#include "../../web/takt/takt_sim.c"
int printf(const char *, ...);

static uint32_t fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

/* what reached the synths in the blocks run */
static uint32_t n_off_sweep[16], n_cc123[16], first_on_blk, blk_no, cc1_n, cc1_jumps, cc1_max, cc1_last = 999,
                cc1_bad_step, b_on, b_acc;
static void scan(void)
{
    uint32_t i;
    for (i = 0; i < ev_n; i++) {
        uint32_t st = (ev_p[i] >> 8) & 0xFFu, d1 = (ev_p[i] >> 16) & 0xFFu, d2 = ev_p[i] >> 24, ch = st & 15u;
        if ((st & 0xF0u) == 0x90u && !d2)
            n_off_sweep[ch]++;
        if ((st & 0xF0u) == 0x90u && d2 && !first_on_blk)
            first_on_blk = blk_no;
        if ((st & 0xF0u) == 0x90u && d2 && ch == 1u) {
            b_on++;
            if (d2 == 127u)
                b_acc++;
        }
        if ((st & 0xF0u) == 0xB0u && d1 == 123u)
            n_cc123[ch]++;
        if ((st & 0xF0u) == 0xB0u && d1 == 1u && ch == 0u) {
            cc1_n++;
            if (d2 > cc1_max)
                cc1_max = d2;
            if (cc1_last != 999u) {
                uint32_t dd = d2 > cc1_last ? d2 - cc1_last : cc1_last - d2;
                if (dd > 2u && d2 != 0u) {
                    if (sq.ds % 16u <= 1u)
                        cc1_jumps++;        /* a drop, on its downbeat */
                    else
                        cc1_bad_step++;
                }
            }
            cc1_last = d2;
        }
    }
    ev_n = 0;
}
static void blocks(uint32_t n)
{
    uint32_t k;
    for (k = 0; k < n; k++) {
        sim_block();
        blk_no++;
        scan();
        if ((k & 3u) == 0u)
            sim_ui(sim_ms += 23);
    }
}
static uint32_t secs_blocks(uint32_t s) { return s * 44100u / 256u; }
static void hold_ms(uint32_t ms)                    /* PLAY held this long (time moves 10 ms a look) */
{
    uint32_t t0 = sim_ms;
    while (sim_ms - t0 < ms) {
        sim_ui(sim_ms += 10);
        sim_block(), blk_no++, scan();
        sim_block(), blk_no++, scan();
    }
}
static void press(uint32_t id) { sim_button(id, 1); sim_ui(sim_ms += 5); sim_button(id, 0); sim_ui(sim_ms += 5); }
/* a restart: RAM gone but the reset-proof copy (crash) or not even that (power cut); the flash stays */
static void restart(int power_cut)
{
    if (power_cut)
        memset(&ui_rescue, 0x5A, sizeof ui_rescue);   /* (whatever RAM holds after power-on) */
    memset(&sq, 0, sizeof sq);
    memset(&ui, 0, sizeof ui);
    memset(&gr, 0, sizeof gr);
    memset(&lg, 0, sizeof lg);
    ev_n = 0;
    sim_s = 0;                                      /* (a restart: the audio's sample count starts again) */
    sim_log_w = 0;
    sim_init(4242u + blk_no);
}
static uint32_t pat_sum(const tk_pat_t *p) { return ts_crc32(p, sizeof *p); }

int main(void)
{
    uint64_t el0;
    uint32_t ds0, sum0, style0, bpm0, i;
    sim_init(4242);
    blocks(200);                                    /* (the power-on sweep goes out) */
    CHECK(n_off_sweep[0] >= 128u && n_off_sweep[1] >= 128u && n_cc123[0] == 1u && n_cc123[1] == 1u,
          "power-on: every note off on both synths (A %u, B %u) and All Notes Off", n_off_sweep[0], n_off_sweep[1]);

    /* ---- a GIG set, crashed at about 6 minutes */
    ui.gig.on = 1;
    ui.gig.len5 = 12;                               /* an hour */
    ui.acid = 1;
    ui.nyxf = 1;
    ui_style(ST_DEEP);
    press(MB_PLAY);
    blocks(secs_blocks(370));
    CHECK(sq.playing && gr.live, "the set plays");
    CHECK(lg.next >= 6u, "power-cut log: a record a minute (%u)", lg.next);
    el0 = sq.el_q8, ds0 = sq.ds, sum0 = pat_sum(&ui.cur), style0 = ui.cur.style, bpm0 = sq.k.bpm;
    printf("crash at %u s, bar %u, %s, %u BPM, %s\n", (unsigned)(el0 / 256u / 44100u), ds0 / 16u,
           TK_STYLE_NAME[style0], bpm0, GS_NAME[gr.state]);
    restart(0);
    memset(n_off_sweep, 0, sizeof n_off_sweep), first_on_blk = 0;
    {
        uint32_t b0 = blk_no;
        blocks(secs_blocks(3));
        CHECK(sq.playing, "after a crash it plays on by itself");
        CHECK(first_on_blk && first_on_blk - b0 < 80u, "back within a second (%u blocks)", first_on_blk - b0);
        CHECK(n_off_sweep[0] >= 128u, "the sweep before (nothing hangs)");
    }
    CHECK(ui.cur.style == style0 && pat_sum(&ui.cur) == sum0, "the same pattern");
    CHECK(sq.k.bpm == bpm0 && gr.live && ui.gig.on, "the same tempo, the GIG goes on");
    CHECK(sq.ds / 16u >= ds0 / 16u && sq.ds / 16u <= ds0 / 16u + 3u, "from the next bar (%u -> %u)", ds0 / 16u, sq.ds / 16u);
    CHECK(sq.el_q8 >= el0 && sq.el_q8 - el0 < 6u * 44100u * 256u, "the set clock goes on (%u s -> %u s)",
          (unsigned)(el0 / 256u / 44100u), (unsigned)(sq.el_q8 / 256u / 44100u));
    CHECK(ui.acid && ui.nyxf, "the MOVES settings came back");

    /* ---- it crashes again 20 s later: no circles, it asks */
    blocks(secs_blocks(20));
    sum0 = pat_sum(&ui.cur);                        /* (SLOW EVOLVE may have moved a detail) */
    restart(0);
    blocks(secs_blocks(2));
    CHECK(!sq.playing && ui.page == 4u && lg.offer_src == 2u, "crashed twice within a minute: it asks");
    press(MB_PLAY);
    blocks(secs_blocks(2));
    CHECK(sq.playing && ui.page == 0u && pat_sum(&ui.cur) == sum0, "PLAY goes on (same pattern)");

    /* ---- HOLD TO STOP in a GIG: a tap does nothing, a second's hold stops */
    blocks(secs_blocks(70));                        /* (past the minute: a later crash would resume by itself) */
    press(MB_PLAY);
    blocks(secs_blocks(2));
    CHECK(sq.playing, "a tap on PLAY does not end the set");
    sim_button(MB_PLAY, 1);
    hold_ms(500);
    CHECK(sq.playing, "half a second held: still playing");
    hold_ms(600);
    sim_button(MB_PLAY, 0);
    sim_ui(sim_ms += 10);
    blocks(20);
    CHECK(!sq.playing, "a second held: stopped");
    blocks(secs_blocks(1));
    CHECK(!ui_rescue.armed, "a stop disarms the crash copy");

    /* ---- a clean stop then a restart: nothing to resume, the log is erased while idle */
    restart(0);
    blocks(secs_blocks(4));
    CHECK(!sq.playing && ui.page == 0u && lg.offer_src == 0u, "after a clean stop: no resume, no question");
    CHECK(!lg.erasing && lg.next == 0u, "the log erased while stopped (next %u, erasing %u)", lg.next, lg.erasing);

    /* ---- a power cut in a set */
    ui.gig.on = 1;
    ui.gig.len5 = 12;
    ui_style(ST_PEAK);
    press(MB_PLAY);
    blocks(secs_blocks(250));
    el0 = sq.el_q8, style0 = ui.cur.style, bpm0 = sq.k.bpm;
    {
        uint32_t sc = ui.gig.screen, scale = sq.k.scale, root = sq.k.root;
        restart(1);
        blocks(secs_blocks(2));
        CHECK(sq.k.scale == scale && sq.k.root == root && ui.gig.screen == sc, "the key, scale and GIG rules");
    }
    blocks(secs_blocks(2));
    CHECK(!sq.playing && ui.page == 4u && lg.offer_src == 1u, "after a power cut: it asks");
    CHECK(lg.offer.el_q8 <= el0 && el0 - lg.offer.el_q8 <= 62u * 44100u * 256u,
          "the record is the last minute (%u s of %u s)", (unsigned)(lg.offer.el_q8 / 256u / 44100u),
          (unsigned)(el0 / 256u / 44100u));
    {   /* the question screen draws */
        tk_ink = TK_SCREEN_INK[0], tk_bg = 0;
        ui.dirty = 1;
        ui_draw();
    }
    press(MB_OCTDN);                                /* (other keys do nothing here) */
    blocks(50);
    CHECK(ui.page == 4u && !sq.playing, "only PLAY or HOME answer");
    press(MB_PLAY);
    blocks(secs_blocks(3));
    CHECK(sq.playing && gr.live && ui.cur.style == style0, "PLAY goes on: the GIG, the style");
    CHECK(sq.k.bpm + 2u >= bpm0 && sq.k.bpm <= bpm0 + 2u, "the tempo (%u, was %u)", sq.k.bpm, bpm0);
    CHECK(sq.el_q8 / 256u / 44100u + 70u >= el0 / 256u / 44100u, "from about where it was");
    {   /* hold to stop, then a power cut while stopped: no question */
        sim_button(MB_PLAY, 1);
        hold_ms(1200);
        sim_button(MB_PLAY, 0);
        blocks(secs_blocks(1));
        restart(1);
        blocks(secs_blocks(3));
        CHECK(ui.page == 0u && lg.offer_src == 0u, "a power cut after a stop: no question");
    }
    /* ---- HOME starts fresh */
    ui.gig.on = 1;
    press(MB_PLAY);
    blocks(secs_blocks(65));
    restart(1);
    blocks(secs_blocks(1));
    CHECK(ui.page == 4u, "asked again");
    press(MB_HOME);
    blocks(secs_blocks(4));
    CHECK(ui.page == 0u && !sq.playing && lg.next == 0u, "HOME: a fresh start, the log erased");

    /* ---- STYLE KEYS in a GIG: twice within 2 s */
    ui.gig.on = 1;
    ui_style(ST_DEEP);
    press(MB_PLAY);
    blocks(secs_blocks(3));
    sim_key(BLACK[8]);                              /* PEAK */
    sim_ui(sim_ms += 10);
    blocks(10);
    CHECK(ui.cur.style == ST_DEEP, "one press in a GIG: the style stays");
    sim_key(BLACK[8]);
    sim_ui(sim_ms += 10);
    blocks(10);
    CHECK(ui.cur.style == ST_PEAK, "the second press changes it");

    /* ---- NYX FILTER and ACID MOVES over a set */
    {
        uint32_t acc_warm, on_warm, acc_peak, on_peak;
        cc1_n = cc1_max = cc1_jumps = cc1_bad_step = 0, cc1_last = 999;
        ui.gig.len5 = 6;                            /* half an hour, start to end */
        sim_button(MB_PLAY, 1);
        hold_ms(1200);
        sim_button(MB_PLAY, 0);
        blocks(100);
        ui.acid = 1, ui.nyxf = 1, ui.gig.spare[0] = 60;
        ui.gig.brk = 6;
        press(MB_PLAY);
        b_on = b_acc = 0;
        blocks(secs_blocks(240));                   /* the warm-up */
        acc_warm = b_acc, on_warm = b_on;
        b_on = b_acc = 0;
        blocks(secs_blocks(1200));                  /* into the night: breakdowns, builds, drops, the peak */
        acc_peak = b_acc, on_peak = b_on;
        printf("NYX FILTER: %u CC 1 messages, max %u (range 60 %% = %u), %u drop jumps, %u odd steps\n", cc1_n,
               cc1_max, 60u * 127u / 100u, cc1_jumps, cc1_bad_step);
        printf("ACID MOVES: T-8 accents %u of %u in the warm-up, %u of %u later\n", acc_warm, on_warm, acc_peak,
               on_peak);
        CHECK(cc1_n > 50u && cc1_max <= 60u * 127u / 100u + 1u, "CC 1 within the range");
        CHECK(cc1_bad_step == 0u, "CC 1 glides (jumps only on a drop's downbeat)");
        CHECK(on_warm && on_peak && acc_peak * 100u / on_peak > acc_warm * 100u / on_warm + 10u,
              "ACID MOVES: more accents later in the night");
        ui.nyxf = 0;
        blocks(400);
        CHECK(cc1_last == 0u, "NYX FILTER off: the filter goes back to its knob (CC 1 = 0)");
    }
    {   /* a crash deep into a set (the Q8 sample times have wrapped several times by now) */
        uint64_t e1 = sq.el_q8;
        uint32_t s1 = pat_sum(&ui.cur);
        restart(0);
        blocks(secs_blocks(3));
        CHECK(sq.playing && pat_sum(&ui.cur) == s1 && sq.el_q8 >= e1 && sq.el_q8 - e1 < 8ull * 44100u * 256u,
              "a crash at %u min: on again, same pattern, the clock at %u min", (unsigned)(e1 / 256u / 44100u / 60u),
              (unsigned)(sq.el_q8 / 256u / 44100u / 60u));
    }
    {   /* outside a GIG a tap stops (HOLD TO STOP: IN A GIG) */
        sim_button(MB_PLAY, 1);
        hold_ms(1200);
        sim_button(MB_PLAY, 0);
        blocks(100);
        ui.gig.on = 0;
        press(MB_PLAY);
        blocks(200);
        CHECK(sq.playing, "outside a GIG: playing");
        press(MB_PLAY);
        blocks(50);
        CHECK(!sq.playing, "outside a GIG: a tap stops");
    }
    printf(fails ? "rescue_test: %u FAILED\n" : "rescue_test: all passed\n", fails);
    return fails != 0;
}
