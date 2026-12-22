/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: THE LINE (tk_line.inc): 128 bars a track, a new colour each time, the restart by hand, crash and power cut, and
 * that the music does not know about it. (build as rec_test.c) */
#include "rec_harness.h"
static uint32_t pos(uint32_t *n) { return tl_pos(tl_bar(), n); }
static void to_ds(uint32_t ds) { while (sq.ds < ds) block(); }
static uint16_t at(uint32_t x, uint32_t y) { ui.dirty = 1; sim_ui(sim_ms); return fb[y * 240 + x]; }
static void combo(void) { uint32_t h = heard(); btn_at(h + 256, MB_SEQ, 1), btn_at(h + 60u * 11290u, MB_HOME, 1), btn_at(h + 110u * 11290u, MB_HOME, 0), btn_at(h + 160u * 11290u, MB_SEQ, 0); }
int main(void)
{
    uint32_t mode, b, n, p, i;
    setvbuf(stdout, 0, 2, 0);
    for (mode = 0; mode < 2u; mode++) {             /* 0 GEN, 1 REC */
        uint32_t und;
        wipe(), power(5 + mode, 1);
        while (sq.panic) block();
        run_ms(100), tap(mode ? MB_OCTUP : MB_OCTDN), run_ms(500);
        CHECK(sq.rec == mode, "mode");
        sq.k.bpm = 160, play();
        for (b = 0; b < 400u; b++) {                /* three tracks: every bar */
            to_ds(b * 16u + 1u);
            p = pos(&n);
            CHECK(p == b % 128u && n == b / 128u, "mode %u bar %u: place %u, track %u", mode, b, p, n);
            if (b % 128u == 2u) {
                uint32_t k;
                CHECK(at(TL_X0, 41) == TL_COL[n % 6u], "bar %u: the first dot's colour", b);
                CHECK(at(TL_X0, 41) != TL_COL[(n + 1u) % 6u], "the colours are the same");
                for (k = 1; k < 5u; k++) CHECK(at(TL_X0 + k * 55u, 41) == 0u, "bar %u: big dot %u is not hollow", b, k);
            }
            if (b % 128u == 97u)
                for (i = 0; i < 4u; i++) CHECK(at(TL_X0 + i * 55u, 41) == TL_COL[n % 6u], "bar 97: big dot %u is not solid", i);
        }
        /* by hand: late in a bar the next one, on its first beat this one */
        to_ds(410u * 16u + 9u), und = mode ? rc.nundo : ui.nundo, combo();
        to_ds(411u * 16u + 1u), block(), p = pos(&n);
        CHECK(p == 0u && n == 4u, "restart from the next bar: %u, track %u", p, n);
        CHECK((mode ? rc.nundo : ui.nundo) == und && !sq.k.trip, "SEQ + HOME did something else too");
        to_ds(500u * 16u + 1u);
        tl_restart(), block(), p = pos(&n);
        CHECK(p == 0u && n == 5u, "restart on the first beat: %u, track %u", p, n);
        tl_restart(), block(), p = pos(&n);
        CHECK(p == 0u && n == 5u, "twice is once: track %u", n);
        to_ds((500u + 128u) * 16u + 1u), p = pos(&n);
        CHECK(p == 0u && n == 6u, "128 bars after a restart: %u, track %u", p, n);
        to_ds((500u + 128u + 40u) * 16u + 3u);
        power(9, 0), run_ms(1500);                  /* a crash */
        CHECK(sq.playing, "it did not go on");
        p = pos(&n);
        CHECK(p == sq.ds / 16u - 628u && n == 6u && p >= 40u && p < 44u, "after a crash: %u, track %u", p, n);
        to_ds((628u + 90u) * 16u);
        {
            uint32_t was = pos(&n), nn = n;
            power(9, 1), run_ms(500);               /* a power cut: as of the last record, at most two minutes back */
            CHECK(ui.page == 4u, "not asked");
            tap(MB_PLAY), run_ms(900), p = pos(&n);
            CHECK(sq.playing && p <= was + 1u && p + 82u > was && n % 6u == nn % 6u, "after a power cut: %u (was %u), track %u", p, was, n);
        }
        stop(), run_ms(500);
        if (sq.playing) tap(MB_PLAY), run_ms(500);
        play(), run_ms(300), p = pos(&n);
        CHECK(sq.playing && p == 0u && n == 0u, "PLAY starts it from the beginning (%u, %u)", p, n);
    }
    printf("line_test: %u checks, %u failed\n", checks, fails);
    return fails != 0u;
}
