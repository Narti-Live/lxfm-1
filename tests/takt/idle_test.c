/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: silence of any length. The clock of the MIDI line and the sequencer wraps every 6 min 20 s; after a stop of three
 * minutes the old firmware (up to 1.0.2) kept the jack silent for up to three minutes more. Here: stopped for anything
 * from half a minute to twenty, then PLAY; and playing with everything muted as long, then on again. The first byte
 * must leave the jack at once.
 *   (build as rec_test.c) */
#include "../../web/takt/takt_sim.c"
int printf(const char *, ...);
static uint32_t fails, k;
static void blocks(uint32_t n) { while (n--) { sim_block(); ev_n = 0; } }
static uint32_t wait_byte(void)                     /* blocks until the line sends */
{
    uint32_t s0 = mo.sent, n = 0;
    while (mo.sent == s0 && n < 172u * 400u)
        blocks(1), n++;
    return n;
}
int main(void)
{
    uint32_t s, n, rec, worst = 0, tests = 0;
    for (rec = 0; rec < 2u; rec++) {
        memset(&mo, 0, sizeof mo), memset(&sq, 0, sizeof sq), memset(&rc, 0, sizeof rc);
        sim_s = 0;
        memset(flash_img, 0xFF, sizeof flash_img);
        sim_init(3);
        while (sq.panic)
            blocks(1);
        if (rec)
            rc_enter();
        for (s = 20; s < (rec ? 800u : 1210u); s += 23u) {
            sq.req_start = 1;
            blocks(172 * 4);
            sq.req_stop = 1;
            blocks(172 * s);
            sq.req_start = 1;
            n = wait_byte(), tests++;
            if (n > worst)
                worst = n;
            if (n > 6u)
                printf("FAIL: %s stopped %u s, PLAY: silent for %u blocks\n", rec ? "REC" : "GEN", s, n), fails++;
            sq.k.mutes = 255, sq.k.l[0].mute = sq.k.l[1].mute = 1, sq.nts_ch = 0;
            blocks(172 * s);
            sq.k.mutes = 0;
            n = wait_byte(), tests++;
            if (n > 172u)
                printf("FAIL: %s muted %u s: silent for %u blocks after\n", rec ? "REC" : "GEN", s, n), fails++;
            sq.k.l[0].mute = sq.k.l[1].mute = 0;
            sq.req_stop = 1, blocks(200);
        }
    }
    printf("idle_test: %u silences, the first byte at most %u ms after PLAY, %u failed\n", tests, worst * 256u * 1000u / 44100u, fails);
    return fails != 0u;
}
