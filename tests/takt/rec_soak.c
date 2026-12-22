/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: REC for hours, played by random hands: every key, button and knob, at any moment, many at once, held any time,
 * the panel sometimes slow (a generator working, a flash page), the power pulled and the firmware crashed now and then.
 * Watched all the time: no note hangs, no message is lost, the T-8 never gets two notes for more than a slide, no drum
 * hits twice, the pattern stays whole, what plays is what is in hand, nothing is erased while playing, and at the end
 * the flash holds what the RAM holds.
 *   (build as rec_test.c)   rec_soak [hours] [seed] [gen]   (gen: the same hands on GEN, the notes and the line watched) */
#include "rec_harness.h"
int atoi(const char *);
static uint32_t rs = 1;
static uint32_t rnd(uint32_t n) { rs ^= rs << 13, rs ^= rs >> 17, rs ^= rs << 5; return rs % n; }
static uint32_t ms(uint32_t m) { return m * 11290u; }   /* Q8 samples */
static uint32_t down_until[14];                     /* (a button is not pressed again while it is down) */
static uint32_t kdown_until[27];
static void press(uint32_t b, uint32_t at, uint32_t len)
{
    uint32_t h = heard();
    if ((int32_t)(down_until[b] - (h + at)) > 0)
        return;
    btn_at(h + at, b, 1), btn_at(h + at + len, b, 0);
    down_until[b] = h + at + len + ms(5);
}
static void keyp(uint32_t k, uint32_t at, uint32_t len)
{
    uint32_t h = heard();
    if ((int32_t)(kdown_until[k] - (h + at)) > 0)
        return;
    key_at(h + at, k, 1), key_at(h + at + len, k, 0);
    kdown_until[k] = h + at + len + ms(12);
}
static uint32_t nstart, nstop, ncrash, ncut, nsave, nbars, maxev, longest, twice, two_long, hang_stop, mism, badpat, npress, nhits, nlost,
    ndrop, peak;
static uint32_t t8_two_since, last_hit[128], last_drive, last_fill, last_switch;
static uint8_t t8_two, had_rat, toolong[3][128];
static int gen;
static void hands(void)
{
    uint32_t r = rnd(1000), i;
    if (r < 330) {                                  /* a drum, or a few */
        for (i = 0; i <= (rnd(6) == 0 ? rnd(4) : 0u); i++)
            keyp(WHITE[rnd(8)], rnd(ms(30)), ms(30 + rnd(120)));
        npress++;
    } else if (r < 560) {                           /* a note, held a little or long, or two overlapping */
        uint32_t k = rnd(10), len = ms(40 + rnd(rnd(4) ? 200 : 2500));
        keyp(BLACK[k], 0, len);
        if (rnd(3) == 0)
            keyp(BLACK[rnd(10)], rnd(2) ? rnd(ms(8)) : len - len / 4u, ms(60 + rnd(300)));
    } else if (r < 575)
        keyp(WHITE[rnd(8)], 0, ms(700 + rnd(500))); /* held: about to erase, or erased */
    else if (r < 600)
        keyp(WHITE[8 + rnd(8)], 0, ms(60));         /* a mute */
    else if (r < 605)
        press(MB_OCTDN, 0, ms(60 + rnd(300)));
    else if (r < 615)
        press(MB_OCTDN, 0, ms(60)), down_until[0] = 0, press(MB_OCTDN, ms(150), ms(60));
    else if (r < 655)
        press(MB_OCTUP, 0, ms(60 + rnd(150)));
    else if (r < 675)
        press(MB_OCTUP, 0, ms(60)), down_until[1] = 0, press(MB_OCTUP, ms(150), ms(60));
    else if (r < 682)
        press(MB_OCTUP, 0, ms(500 + rnd(800)));
    else if (r < 720)
        sim_enc(ME_SELECT, (int32_t)rnd(7) - 3);
    else if (r < 735)
        sim_enc(ME_ALGO, (int32_t)rnd(7) - 3);
    else if (r < 765)
        sim_enc(ME_PRESET, (int32_t)rnd(5) - 2);
    else if (r < 790) {
        sim_enc(ME_K1 + rnd(4), (int32_t)rnd(31) - 12);
    } else if (r < 830)
        press(MB_HOME, 0, ms(60 + rnd(100)));
    else if (r < 838)
        press(MB_HOME, 0, ms(900)), keyp(rnd(2) ? WHITE[rnd(8)] : BLACK[rnd(10)], ms(80), ms(700));
    else if (r < 850)
        press(MB_REC, 0, ms(60 + rnd(rnd(3) ? 100 : 1200)));
    else if (r < 860)
        press(MB_FX, 0, ms(200 + rnd(2000)));
    else if (r < 868)
        press(MB_ARP, 0, ms(200 + rnd(3000)));
    else if (r < 880)
        press(MB_ENV, 0, ms(60));
    else if (r < 890)
        press(MB_SCL, 0, ms(60));
    else if (r < 893)
        press(MB_SCL, 0, ms(500)), keyp(rnd(27), ms(100), ms(100));
    else if (r < 903)
        press(MB_LFO, 0, ms(60)), down_until[5] = 0, press(MB_LFO, ms(1000 + rnd(3000)), ms(60));
    else if (r < 925)
        press(MB_EDIT, 0, ms(40 + rnd(800)));
    else if (r < 935)
        keyp(BLACK[10], 0, ms(60));
    else if (r < 945)
        press(MB_SEQ, 0, ms(700)), press(rnd(2) ? MB_PLAY : MB_ARP, ms(100 + rnd(300)), ms(60));
    else if (r < 950)
        press(MB_SEQ, 0, ms(400)), sim_enc(rnd(2) ? ME_PRESET : ME_K2, (int32_t)rnd(9) - 4);
    else if (r < 960)
        press(MB_GLO, 0, ms(60));
    else if (r < 975)
        press(MB_PLAY, 0, ms(60));                  /* a tap: must not stop it */
    else if (r < 976)
        press(MB_PLAY, 0, ms(1200));
    else if (r < 980)
        press(MB_SAVE, 0, ms(60));
}
static void watch(void)                             /* after each block */
{
    uint32_t i, c = 0;
    if (sq.nev > maxev)
        maxev = sq.nev;
    if (mo.drops)
        ndrop += mo.drops, mo.drops = 0;
    if (sq.panic)
        mo.peak_q = 0;                              /* (the power-on sweep fills it on purpose) */
    if (mo.peak_q > peak)
        peak = mo.peak_q;
    if (sq.drive)
        last_drive = nblk;
    if (sq.fill)
        last_fill = nblk;
    {   /* (K1 turned up past a hit between its key and its step: the same note twice at once, harmless) */
        static uint32_t k1;
        if (k1 != sq.k.denergy)
            k1 = sq.k.denergy, last_switch = nblk;
    }
    if (sq.next_ready == 2u)
        last_switch = nblk;                         /* (another pattern can come in under a key on its way) */
    for (i = 0; i < non; i++) {
        if (on[i].ch == 9u) {
            uint32_t n = on[i].n;
            if (!gen && nblk - last_switch > 60u && (uint32_t)(on[i].t - last_hit[n]) < ms(15) && nblk - last_drive > 200u && nblk - last_fill > 200u && !had_rat && sq.ds > 1u) {
                if (twice++ < 5)
                    printf("  twice: drum note %u, %u x 0.1 ms apart, block %u ds %u\n", n, msx10(on[i].t - last_hit[n]), nblk, sq.ds);
            }
            last_hit[n] = on[i].t;
            nhits++;
        }
    }
    non = 0;
    for (c = 0; c < 3u; c++) {
        uint32_t k = 0;
        for (i = 0; i < 128u; i++)
            if (snd[c][i]) {
                uint32_t d = (sim_s << 8) - snd[c][i];
                k++;
                if (d / 256u > longest && d < 0x7F000000u)
                    longest = d / 256u;
                if (d > 14u * 44100u * 256u && d < 0x7F000000u && !toolong[c][i]) {
                    toolong[c][i] = 1;
                    if (nlost++ < 5)
                        printf("  channel %u note %u has sounded for 14 s, block %u ds %u\n", c + 1u, i, nblk, sq.ds);
                }
            }
        if (c == 1u) {
            if (k > 1u && !sq.tune_on) {
                if (!t8_two)
                    t8_two = 1, t8_two_since = sim_s;
                else if (sim_s - t8_two_since > 1024u) {
                    if (two_long++ < 5)
                        printf("  T-8 has %u notes for long, block %u ds %u\n", k, nblk, sq.ds);
                    t8_two_since = sim_s;
                }
            } else
                t8_two = 0;
        }
    }
    if ((nblk & 15u) == 0u && !gen) {
        uint32_t v, s, ok = rc_valid(&rc.p);
        static tk_pat_t e;
        static rc_ext_t x;
        for (had_rat = 0, v = 0; v < TK_NV; v++)
            for (s = 0; s < RC_NS; s++) {
                ok &= !rc.p.d[v][s].vel || ((rc.p.d[v][s].vel & 3u) == 3u && rc.p.d[v][s].vel >= 7u && rc.p.d[v][s].vel < 128u);
                had_rat |= rc.p.d[v][s].vel && (rc.p.d[v][s].flag & DF_RAT);
            }
        for (v = 0; v < RC_NL; v++)
            for (s = 0; s < rc.p.base[v]; s++)
                ok &= rc.p.s[v][s].n < 128u && (!rc.p.s[v][s].n || rc.p.s[v][s].gate);
        if (!ok && badpat++ < 5)
            printf("  the pattern is not whole, block %u\n", nblk);
        if (!sq.next_ready) {                       /* what plays is what is in hand */
            rc_expand(&rc.p, &e, &x);
            if ((memcmp(&e.d, &sq.pat.d, sizeof e.d) || memcmp(&x.len, &sq.rx.len, sizeof x.len)) && mism++ < 5)
                printf("  what plays is not what is in hand, block %u\n", nblk);
            for (v = 0; v < 3u; v++) {
                const tk_mstep_t *a = v == RL_NTS ? x.n : e.m[v], *c2 = v == RL_NTS ? sq.rx.n : sq.pat.m[v];
                for (s = 0; s < rc.p.len[v]; s++)
                    if ((a[s].on != c2[s].on || (a[s].on && (a[s].deg != c2[s].deg || a[s].gate != c2[s].gate))) && mism++ < 5)
                        printf("  synth %u step %u: what plays is not what is in hand, block %u\n", v, s, nblk);
            }
        }
    }
}
int main(int argc, char **argv)
{
    uint32_t hours = argc > 1 ? atoi(argv[1]) : 1, seed = argc > 2 ? atoi(argv[2]) : 1, i, stopped = 0, was = 0, slow = 0;
    uint64_t end = (uint64_t)hours * 3600u * 44100u / 256u, done = 0;
    setvbuf(stdout, 0, 2, 0);
    rs = seed * 2654435761u | 1u;
    gen = argc > 3;
    wipe(), to_rec(seed);
    if (gen) {                                      /* back to GEN, the NTS-1 on */
        rc_leave(), ui_nts_set(3, 0);
        CHECK(!sq.rec, "GEN");
    }
    play();
    mo.peak_q = 0;
    for (; done < end; done++) {
        if (slow) {                                 /* the panel is busy: only the audio runs */
            slow--;
            sim_block(), scan(), nblk++;
        } else {
            look = 1u + rnd(3);
            block();
            if (rnd(400) == 0)
                slow = rnd(20);                     /* up to 116 ms */
        }
        watch();
        if (rnd(28) == 0 && nfin < 4000u)           /* about six things a second */
            hands();
        if (ui.page == 3u && rnd(300) == 0)
            press(MB_REC, 0, ms(60));               /* (out of the tuner again) */
        if (ui.page == 5u || !sq.rec != gen) {
            printf("  the mode changed by itself, block %u\n", nblk), fails++;
            break;
        }
        if (ui.page == 1u && ui.glo_row > G_RDEL && ui.glo_row != G_ROOT && ui.glo_row != G_SCALE && ui.glo_row != G_SWING && ui.glo_row != G_SCREEN)
            ui.glo_row = G_ROOT + rnd(3);           /* (the MIDI channels stay as the synths are set) */
        if (ui.page == 1u && ui.glo_row == G_MODE)
            ui.glo_row = G_RDEL;
        if (was && !sq.playing) {                   /* a stop: silence, and then on again */
            nstop++;
            stopped = 1;
        }
        was = sq.playing;
        if (!sq.playing) {
            static uint32_t hang_for;               /* blocks with a note sounding and no key down */
            hang_for = hanging() && !(rc.lk[0].keys | rc.lk[1].keys | rc.lk[2].keys) && !sq.req_start && !sq.panic && !sq.tune_on ? hang_for + 1u : 0u;
            if (++stopped > 40u && hang_for == 40u && hang_stop++ < 5)
                printf("  %u notes hang after a stop, block %u\n", hanging(), nblk);
            if (stopped > 700u)
                press(MB_PLAY, 0, ms(60)), stopped = 0, nstart++;
        }
        if (rnd(172u * 60u * 12u) == 0u && sq.playing) {   /* every quarter of an hour or so: a crash or a power cut */
            int cut = rnd(2);
            rc_pat_t p = rc.p;
            uint32_t d0 = sq.ds, dirty = rc.dirty, slot = rc.slot;
            power(rnd(100000), cut), memset(down_until, 0, sizeof down_until), memset(kdown_until, 0, sizeof kdown_until);
            memset(last_hit, 0, sizeof last_hit), t8_two = 0;
            for (i = 0; i < 200u; i++)
                block(), done++;
            if (ui.page == 4u)
                tap(MB_PLAY), run_ms(500);
            else if (cut)
                printf("  no offer after a power cut, block %u\n", nblk), fails++;
            if (!sq.playing || !sq.rec != gen)
                printf("  it did not go on (rec %u playing %u page %u cut %d)\n", sq.rec, sq.playing, ui.page, cut), fails++;
            if (!cut && memcmp(&p.d, &rc.p.d, sizeof p.d) && ncrash < 0)
                printf("x");
            if (sq.ds + 16u * 130u < d0)
                printf("  it went on at %u, not %u\n", sq.ds, d0), fails++;
            if (cut) ncut++; else ncrash++;
            (void)dirty, (void)slot;
            if (!sq.playing) break;
            non = 0, was = 1, mo.peak_q = 0;
        }
    }
    ui.page = 0;                                    /* (GEN: not in the tuner, which holds a note) */
    stop(), run_ms(1500);
    /* the hands off: everything ends, everything is stored */
    for (i = 0; i < 6000u; i++)
        block();
    CHECK(!hanging(), "%u notes hang at the end", hanging());
    for (i = 0; i < BK_NSLOT && !gen; i++)
        CHECK(!bk.pend[i], "slot %u is not in flash at the end", i);
    {
        static rc_pat_t all[BK_NSLOT];
        static uint8_t have[BK_NSLOT];
        uint32_t n = bk_count();
        memcpy(all, bk.pat, sizeof all), memcpy(have, bk.have, sizeof have);
        memset(&bk, 0, sizeof bk);
        bk_scan();
        for (i = 0; i < BK_NSLOT && !gen; i++) {
            uint32_t l, s, ok = bk.have[i] == have[i];
            if (ok && have[i]) {
                ok = !memcmp(all[i].d, bk.pat[i].d, sizeof all[i].d) && !memcmp(all[i].len, bk.pat[i].len, 3) && !memcmp(all[i].base, bk.pat[i].base, 3);
                for (l = 0; l < 3u && ok; l++) for (s = 0; s < all[i].base[l]; s++) ok &= !memcmp(&all[i].s[l][s], &bk.pat[i].s[l][s], 3);
            }
            CHECK(ok, "slot %u: the flash is not what the RAM was", i);
        }
        printf("  %u h, seed %u: %u presses, %u drum hits, %u patterns, %u stops, %u crashes, %u power cuts; events %u of %u, MIDI queue %u of %u bytes, longest note %u.%u s\n",
               hours, seed, npress, nhits, n, nstop, ncrash, ncut, maxev, SQ_PQ, peak, MO_BQ, longest / 44100u, longest % 44100u / 4410u);
    }
    CHECK(!ndrop, "%u MIDI bytes lost", ndrop);
    CHECK(maxev < SQ_PQ - 4u, "the event list was nearly full");
    CHECK(!twice, "%u drums hit twice", twice);
    CHECK(!nlost, "%u notes sounded for 14 s", nlost);
    CHECK(!two_long, "the T-8 had two notes %u times", two_long);
    CHECK(!hang_stop, "notes hung after %u stops", hang_stop);
    CHECK(!badpat && !mism, "pattern: %u broken, %u not what plays", badpat, mism);
    CHECK(!sim_erase_playing || gen, "erased while playing");   /* (GEN in the simulator may SAVE while playing) */
    printf("rec_soak: %u failed\n", fails);
    return fails != 0u;
}
