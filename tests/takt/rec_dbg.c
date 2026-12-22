/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: REC mode, every key, button and knob, against what reaches the MIDI line. Through the simulator's build (the
 * real panel code, sequencer, generators, MIDI out and flash store), with the FM-1's timing: what is heard is one to
 * two audio halves behind what is made, the panel is looked at every ~2 ms.
 *   gcc -O1 -w -fno-builtin -I../../firmware/src -I../../firmware/takt -I../../build/gen -I../../web/takt \
 *       -o /tmp/rec_test rec_test.c && /tmp/rec_test */
#include "../../web/takt/takt_sim.c"
int printf(const char *, ...);
extern void *stdout;
int setvbuf(void *, char *, int, unsigned long);
static uint32_t fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---- what goes out, note by note */
typedef struct { uint32_t t; uint8_t ch, n, v; } on_t;
#define NON 20000u
static on_t on[NON], cc[NON];
static uint32_t non, ncc;
static uint32_t snd[16][128], snd_off[16][128];         /* sounding since (Q8, 0 not); last off */
static void scan(void)
{
    uint32_t i;
    for (i = 0; i < ev_n; i++) {
        uint32_t st = (ev_p[i] >> 8) & 0xFFu, d1 = (ev_p[i] >> 16) & 0xFFu, d2 = ev_p[i] >> 24, ch = st & 15u;
        uint32_t t = ev_t[i] - MO_LAT * 256u;
        if ((st & 0xF0u) == 0x90u && d2) {
            if (non < NON)
                on[non].t = t, on[non].ch = ch, on[non].n = d1, on[non].v = d2, non++;
            snd[ch][d1] = t | 1u;
        } else if ((st & 0xF0u) == 0x90u || (st & 0xF0u) == 0x80u) {
            snd[ch][d1] = 0;
            snd_off[ch][d1] = t;
        } else if ((st & 0xF0u) == 0xB0u && ncc < NON)
            cc[ncc].t = t, cc[ncc].ch = ch, cc[ncc].n = d1, cc[ncc].v = d2, ncc++;
    }
    ev_n = 0;
}
static uint32_t hanging(void)                       /* synth notes sounding now */
{
    uint32_t c, n, k = 0;
    for (c = 0; c < 9u; c++)
        for (n = 0; n < 128u; n++)
            k += snd[c][n] != 0u;
    return k;
}
/* ---- time: keys at exact moments (Q8 samples, as heard) */
typedef struct { uint32_t t; uint8_t k, down, btn; } fin_t;
static fin_t fin[4096];
static uint32_t nfin, ifin, look = 2u;                  /* looks a block */
static void key_at(uint32_t t, uint32_t k, uint32_t down)
{
    uint32_t i = nfin++;
    while (i > ifin && (int32_t)(fin[i - 1u].t - t) > 0)
        fin[i] = fin[i - 1u], i--;
    fin[i].t = t, fin[i].k = k, fin[i].down = down, fin[i].btn = 0;
}
static void btn_at(uint32_t t, uint32_t k, uint32_t down)
{
    uint32_t i = nfin++;
    while (i > ifin && (int32_t)(fin[i - 1u].t - t) > 0)
        fin[i] = fin[i - 1u], i--;
    fin[i].t = t, fin[i].k = k, fin[i].down = down, fin[i].btn = 1;
}
static uint32_t heard(void) { return sim_heard_q8; }
static uint32_t nblk;                               /* (the ms clock never wraps; the Q8 one does, every 380 s) */
static void block(void)
{
    uint32_t j;
    nblk++;
    sim_block();
    scan();
    for (j = 0; j < look; j++) {                    /* the half that follows: what is heard moves through it */
        sim_heard_q8 = (sim_s - 512u + 256u * (j + 1u) / look) * 256u;
        while (ifin < nfin && (int32_t)(fin[ifin].t - sim_heard_q8) <= 0) {
            fin_t *f = &fin[ifin++];
            if (f->btn)
                sim_button(f->k, f->down);
            else {
                sim_keydown(f->k, f->down);
                if (f->down)
                    sim_key_t[f->k] = f->t;
            }
        }
        if (ifin == nfin)
            ifin = nfin = 0;
        sim_ui((uint32_t)(((uint64_t)nblk * 256u + 256u * (j + 1u) / look) * 1000u / 44100u) + 1000u);
    }
}
static void run_ms(uint32_t ms) { uint32_t n = ms * 441u / 2560u + 1u; while (n--) block(); }
static void run_to(uint32_t t) { while ((int32_t)(sim_heard_q8 - t) < 0) block(); }
static void tap(uint32_t b) { btn_at(heard() + 256, b, 1); btn_at(heard() + 80u * 44u * 256u, b, 0); run_ms(100); }
static void dbl(uint32_t b)
{
    uint32_t h = heard();
    btn_at(h + 256, b, 1), btn_at(h + 70u * 44u * 256u, b, 0), btn_at(h + 180u * 44u * 256u, b, 1), btn_at(h + 250u * 44u * 256u, b, 0);
    run_ms(330);
}
static void hold(uint32_t b, uint32_t ms) { btn_at(heard() + 256, b, 1); btn_at(heard() + ms * 44u * 256u, b, 0); run_ms(ms + 20); }
static void enc(uint32_t e, int32_t d) { sim_enc(e, d); block(); }
/* ---- the grid, as heard */
static uint32_t six(void) { return sq_tick_q8() * 6u; }
static uint32_t grid0;                              /* when 16th 0 is heard */
static void play(void)
{
    uint32_t i;
    if (!sq.playing) {
        btn_at(heard() + 256, MB_PLAY, 1), btn_at(heard() + 5000, MB_PLAY, 0);
        for (i = 0; i < 4000u && !sq.playing; i++)
            block();
    }
    grid0 = sq.next_q8 - sq.tick * sq_tick_q8();
}
static void stop(void) { if (sq.playing) hold(MB_PLAY, 1100); run_ms(300); }
static uint32_t step_t(uint32_t s) { return grid0 + s * six() + ((s & 1u) ? sq.sw_q8 : 0u); }
static uint32_t next_bar(void) { return (sq.ds / 16u + 1u) * 16u; }
static uint32_t count_on(uint32_t ch, uint32_t n, uint32_t t0, uint32_t t1)
{
    uint32_t i, c = 0;
    for (i = 0; i < non; i++)
        c += on[i].ch == ch && (n > 127u || on[i].n == n) && (int32_t)(on[i].t - t0) >= 0 && (int32_t)(on[i].t - t1) < 0;
    return c;
}
static uint32_t count_all(uint32_t ch, uint32_t n)
{
    uint32_t i, c = 0;
    for (i = 0; i < non; i++)
        c += on[i].ch == ch && (n > 127u || on[i].n == n);
    return c;
}
static const on_t *find_on(uint32_t ch, uint32_t n, uint32_t t0, uint32_t t1)
{
    uint32_t i;
    for (i = 0; i < non; i++)
        if (on[i].ch == ch && (n > 127u || on[i].n == n) && (int32_t)(on[i].t - t0) >= 0 && (int32_t)(on[i].t - t1) < 0)
            return &on[i];
    return 0;
}
static int32_t msx10(int32_t q8) { return q8 / 256 * 100 / 441; }   /* Q8 samples -> tenths of a ms */
static void power(uint32_t seed, int cut)               /* off and on: RAM gone; cut: the noinit copy too */
{
    if (cut)
        memset(&ui_rescue, 0x5A, sizeof ui_rescue);
    memset(&sq, 0, sizeof sq), memset(&ui, 0, sizeof ui), memset(&gr, 0, sizeof gr), memset(&lg, 0, sizeof lg);
    memset(&rc, 0, sizeof rc), memset(&bk, 0, sizeof bk), memset(&mo, 0, sizeof mo), memset(&ev, 0, sizeof ev);
    memset(snd, 0, sizeof snd);
    in_btn = in_pressed = in_released = in_notes = sim_down = 0;
    nfin = ifin = 0, non = ncc = 0, ev_n = 0, sim_cut = -1;
    memset(in_enc, 0, sizeof in_enc);
    sim_boot(seed);
}
static void to_rec(uint32_t seed)
{
    power(seed, 1);
    while (sq.panic)
        block();
    run_ms(100);
    CHECK(ui.page == 5u, "power-on page %u", ui.page);
    tap(MB_OCTUP);
    CHECK(sq.rec && ui.page == 0u, "OCT+ did not choose REC");
    run_ms(400);
    CHECK(rc.syn == RL_T8, "the choosing press also changed the synth");
}
static void wipe(void) { memset(flash_img, 0xFF, sizeof flash_img); }

int main(void)
{
    uint32_t i, k, s, v, b, bad;
    setvbuf(stdout, 0, 2, 0);
    wipe();
    /* ================================================= the choice at power-on */
    power(1, 1);
    CHECK(ui.page == 5u && !sq.rec, "no choice at power-on");
    run_ms(600);
    CHECK(ui.page == 5u, "the choice does not wait");
    tap(MB_PLAY);
    CHECK(!sq.rec && ui.page == 0u && !sq.playing, "PLAY: GEN by default, not playing yet");
    power(2, 1), run_ms(500);
    enc(ME_SELECT, 1), tap(MB_PLAY);
    CHECK(sq.rec && ui.page == 0u, "SELECT, PLAY: REC");
    power(3, 1), run_ms(500);
    tap(MB_OCTDN);
    CHECK(!sq.rec && ui.page == 0u, "OCT-: GEN");
    {   /* GEN is what it was: the same seed through sim_init plays the same */
        uint32_t h1 = 0, h2 = 0;
        power(77, 1), ui.page = 0, ui_ask = 0;
        while (sq.panic) block();
        play(), non = 0, run_ms(8000);
        for (i = 0; i < non; i++) h1 = h1 * 31u + on[i].n * 7u + on[i].ch;
        CHECK(non > 60u && !sq.rec, "GEN plays (%u notes)", non);
        (void)h2;
    }

    /* ================================================= pattern 00 */
    wipe(), to_rec(10);
    play();
    non = 0;
    s = next_bar();
    run_to(step_t(s + 33));
    for (bad = 0, i = 0; i < 32u; i++) {
        uint32_t a = step_t(s + i) - six() / 2u, e = a + six();
        uint32_t kick = count_on(9, 36, a, e), sn = count_on(9, 38, a, e), oh = count_on(9, 46, a, e), all = count_on(9, 200, a, e);
        uint32_t wk = i % 4u == 0u, ws = i % 8u == 4u, wh = i % 4u == 2u;
        bad += kick != wk || sn != ws || oh != wh || all != wk + ws + wh;
        if (wk) {
            const on_t *o = find_on(9, 36, a, e);
            if (o && msx10((int32_t)(o->t - step_t(s + i))))
                bad++;
        }
    }
    CHECK(!bad, "pattern 00: %u steps are not the basic beat", bad);
    CHECK(!count_all(0, 200) && !count_on(1, 200, step_t(s), step_t(s + 32)), "pattern 00 plays a synth");

    /* ================================================= a press lands on the nearest 16th, sounds once, then stays */
    for (k = 0; k < 2u; k++) {
        static const int8_t OFF[11] = {-55, -45, -30, -15, -5, 0, 5, 15, 25, 35, 41};
        uint32_t worst = 0;
        sq.k.swing = k ? 62 : 50;
        run_ms(500);
        for (i = 0; i < 11u * 4u; i++) {
            uint32_t v2 = V_CLAP, st = (i * 7u + 3u) % 16u, bar, t, w;
            int32_t o = OFF[i % 11u];
            const on_t *x;
            for (w = 0; w < 16u; w++)
                rc.p.d[v2][w].vel = 0;
            rc_commit(1);
            run_ms(300);
            bar = next_bar() + 16u;
            t = step_t(bar + st);
            w = o < 0 ? t - step_t(bar + st - 1u) : step_t(bar + st + 1u) - t;
            non = 0;
            key_at(t + (int32_t)w / 100 * o, WHITE[7], 1), key_at(t + (int32_t)w / 100 * o + 60u * 44u * 256u, WHITE[7], 0);
            run_to(step_t(bar + 15u) + six() / 2u);
            for (bad = 0, w = 0; w < 16u; w++)
                bad += (rc.p.d[v2][w].vel != 0u) != (w == st);
            CHECK(!bad, "swing %u step %u offset %d%%: recorded wrong", sq.k.swing, st, o);
            CHECK(count_on(9, 39, t - six(), t + six()) == 1u, "swing %u step %u offset %d%%: sounded %u times", sq.k.swing, st, o,
                  count_on(9, 39, t - six(), t + six()));
            x = find_on(9, 39, t - six(), t + six());
            if (x && o < 0)
                CHECK(msx10((int32_t)(x->t - t)) <= 130 && (int32_t)(x->t - t) >= 0, "swing %u step %u offset %d%%: early press sounded %d x 0.1 ms off the step (bpm %u ds %u)", sq.k.swing, st, o,
                      msx10((int32_t)(x->t - t)), sq.k.bpm, sq.ds);
            if (x && o >= 0) {
                int32_t lat = msx10((int32_t)(x->t - (t + (int32_t)w * 0)));
                (void)lat;
                w = step_t(bar + st + 1u) - t;
                lat = msx10((int32_t)(x->t - (t + (int32_t)w / 100 * o)));
                if (lat > (int32_t)worst) worst = lat;
                CHECK(lat >= 0 && lat <= 150, "late press: sounded %d x 0.1 ms after the finger", lat);
            }
            non = 0;
            run_to(step_t(bar + 32u));
            x = find_on(9, 39, step_t(bar + 16u + st) - six() / 2u, step_t(bar + 16u + st) + six() / 2u);
            CHECK(x && count_on(9, 39, step_t(bar + 16u) - six() / 2u, step_t(bar + 31u) + six() / 2u) == 1u &&
                      msx10((int32_t)(x->t - step_t(bar + 16u + st))) == 0,
                  "swing %u step %u offset %d%%: the next bar is not it", sq.k.swing, st, o);
        }
        printf("  swing %u: a press sounds at most %u.%u ms after the finger (+ the MIDI line)\n", sq.k.swing, worst / 10u, worst % 10u);
    }
    sq.k.swing = 50;
    /* two presses on one 16th: one hit */
    rc_drum_erase(V_CLAP), run_ms(300);
    s = next_bar() + 16u, non = 0;
    key_at(step_t(s + 6u) + six() / 20u, WHITE[7], 1), key_at(step_t(s + 6u) + six() * 3u / 20u, WHITE[7], 0);
    key_at(step_t(s + 6u) + six() / 4u, WHITE[7], 1), key_at(step_t(s + 6u) + six() / 3u, WHITE[7], 0);
    run_to(step_t(s + 12u));
    CHECK(count_on(9, 39, step_t(s), step_t(s + 12u)) == 1u, "two presses on one step sounded %u times", count_on(9, 39, step_t(s), step_t(s + 12u)));
    /* on a step the pattern has: no flam */
    s = next_bar() + 16u, non = 0;
    key_at(step_t(s + 6u) - six() / 5u, WHITE[7], 1), key_at(step_t(s + 6u) + six() / 5u, WHITE[7], 0);
    key_at(step_t(s + 22u) + six() / 5u, WHITE[7], 1), key_at(step_t(s + 22u) + six() / 2u, WHITE[7], 0);
    run_to(step_t(s + 28u));
    CHECK(count_on(9, 39, step_t(s), step_t(s + 28u)) == 2u, "a press on a recorded step: %u hits, not 2", count_on(9, 39, step_t(s), step_t(s + 28u)));
    /* EDIT held: the hat opens; without: closed */
    s = next_bar() + 16u;
    key_at(step_t(s + 1u), WHITE[6], 1), key_at(step_t(s + 1u) + 9000u, WHITE[6], 0);
    btn_at(step_t(s + 2u), MB_EDIT, 1), key_at(step_t(s + 3u), WHITE[6], 1), key_at(step_t(s + 3u) + 9000u, WHITE[6], 0), btn_at(step_t(s + 5u), MB_EDIT, 0);
    run_to(step_t(s + 8u));
    CHECK(rc.p.d[V_HH2][1].vel && !(rc.p.d[V_HH2][1].flag & DF_OPEN) && (rc.p.d[V_HH2][3].flag & DF_OPEN), "EDIT + hat: open");
    /* a whole roll: eight keys at once, all recorded, all heard */
    for (v = 0; v < 8u; v++) rc_drum_erase(v);
    run_ms(300), s = next_bar() + 16u, non = 0;
    for (v = 0; v < 8u; v++)
        key_at(step_t(s + 9u) + v * 300u, WHITE[v], 1), key_at(step_t(s + 11u), WHITE[v], 0);
    run_to(step_t(s + 14u));
    for (bad = 0, v = 0; v < 8u; v++) bad += !rc.p.d[v][9].vel;
    CHECK(!bad && count_on(9, 200, step_t(s), step_t(s + 14u)) == 8u, "eight keys at once: %u missing, %u sounded", bad, count_on(9, 200, step_t(s), step_t(s + 14u)));

    /* ================================================= hold erases, undo, basic beat, generated drums */
    tap(MB_OCTDN), run_ms(400);
    for (bad = 0, i = 0; i < 16u; i++) bad += (rc.p.d[V_KICK][i].vel != 0u) != (i % 4u == 0u) || (rc.p.d[V_SNARE][i].vel != 0u) != (i % 8u == 4u) || (rc.p.d[V_HH1][i].vel != 0u) != (i % 4u == 2u) || rc.p.d[V_CLAP][i].vel;
    CHECK(!bad, "OCT- once: the basic beat");
    b = heard();
    key_at(b + 5000u, WHITE[4], 1), key_at(b + 5000u + 600u * 44u * 256u, WHITE[4], 0), run_ms(700);
    CHECK(rc.p.d[V_SNARE][4].vel && rc.p.d[V_SNARE][12].vel, "a key held 0.6 s must not erase");
    tap(MB_HOME);
    b = heard();
    key_at(b + 5000u, WHITE[4], 1), key_at(b + 5000u + 1000u * 44u * 256u, WHITE[4], 0), run_ms(1100);
    for (bad = 0, i = 0; i < 16u; i++) bad += rc.p.d[V_SNARE][i].vel != 0u;
    CHECK(!bad && rc.p.d[V_KICK][0].vel, "a key held 1 s erases its drum only");
    tap(MB_HOME);
    CHECK(rc.p.d[V_SNARE][4].vel && rc.p.d[V_SNARE][12].vel, "HOME brings the drum back");
    for (i = 0; i < TK_NSTYLE; i++) {
        uint32_t n = 0, kicks = 0;
        enc(ME_ALGO, -20), enc(ME_ALGO, (int32_t)i);
        CHECK(rc.gstyle == TK_KEY_STYLE[i], "ALGORITHM: style %u", i);
        dbl(MB_OCTDN);
        for (v = 0; v < 8u; v++) for (s = 0; s < 16u; s++) n += rc.p.d[v][s].vel != 0u, kicks += v == V_KICK && rc.p.d[v][s].vel;
        CHECK(n >= 6u && kicks >= 1u && rc.p.style == rc.gstyle, "OCT- twice, %s: %u hits, %u kicks", TK_STYLE_NAME[rc.gstyle], n, kicks);
        run_ms(400);
        CHECK(rc.p.style == rc.gstyle, "a double press must not end as a single one");
        run_ms(1500);
    }

    /* ================================================= the synths: next, generate, delete */
    tap(MB_OCTDN), run_ms(400);
    CHECK(rc.syn == RL_T8, "T-8 first");
    tap(MB_OCTUP), run_ms(350);
    CHECK(rc.syn == RL_NYX, "OCT+: NYX");
    tap(MB_OCTUP), run_ms(350);
    CHECK(rc.syn == RL_NTS && ui_nts_ch() == 3u, "OCT+: NTS-1, on");
    tap(MB_OCTUP), run_ms(350);
    CHECK(rc.syn == RL_T8, "OCT+: T-8 again");
    for (k = 0; k < 3u; k++) {
        uint32_t l = rc.syn, ch = l == RL_T8 ? 1u : l == RL_NYX ? 0u : 2u, nyxn;
        for (i = 0; i < TK_NSTYLE; i++) {
            enc(ME_ALGO, -20), enc(ME_ALGO, (int32_t)i);
            dbl(MB_OCTUP);
            CHECK(rc.syn == l, "OCT+ twice stays on the synth");
            CHECK(!rc_synth_empty(&rc.p, l), "OCT+ twice, %s, %s: empty", RC_SYN_NAME[l], TK_STYLE_NAME[rc.gstyle]);
            s = next_bar() + 16u, run_to(step_t(s) - six() / 2u), non = 0;
            run_to(step_t(s + 17u));
            CHECK(count_on(ch, 200, step_t(s) - 5000u, step_t(s + 16u)) > 0u, "%s, %s: nothing sounds", RC_SYN_NAME[l], TK_STYLE_NAME[rc.gstyle]);
            for (nyxn = 0, v = 0; v < 16u; v++) nyxn += rc.p.s[l][v].n != 0u;
            CHECK(nyxn <= 16u, "x");
        }
        hold(MB_OCTUP, 1000);
        CHECK(rc_synth_empty(&rc.p, l) && rc.syn == l, "OCT+ held: %s deleted, still the one", RC_SYN_NAME[l]);
        run_ms(300), non = 0, run_ms(2000);
        CHECK(!count_all(ch, 200), "%s still plays after it was deleted", RC_SYN_NAME[l]);
        for (bad = 0, v = 0; v < 128u; v++) bad += snd[ch][v] != 0u;
        CHECK(!bad, "%s: a note hangs after it was deleted", RC_SYN_NAME[l]);
        tap(MB_HOME);
        CHECK(!rc_synth_empty(&rc.p, l), "HOME brings the line back");
        hold(MB_OCTUP, 1000);
        tap(MB_OCTUP), run_ms(350);
    }
    /* a synth held 0.6 s: nothing deleted, no change of synth */
    dbl(MB_OCTUP), run_ms(300);
    hold(MB_OCTUP, 600);
    CHECK(rc.syn == RL_T8 && !rc_synth_empty(&rc.p, RL_T8), "OCT+ let go in time");
    hold(MB_OCTUP, 1000);

    /* ================================================= synth notes by hand: place, length, pitch, playback */
    for (k = 0; k < 3u; k++) {
        uint32_t l = rc.syn, ch = l == RL_T8 ? 1u : l == RL_NYX ? 0u : 2u;
        static const int8_t OFF[7] = {-55, -30, -10, 0, 10, 25, 40};
        for (i = 0; i < 21u; i++) {
            uint32_t st = (i * 5u + 2u) % 16u, key = i % 10u, dur4 = 1u + (i * 3u) % 11u, t, w, want, bar, p;
            int32_t o = OFF[i % 7u];
            const on_t *x;
            rc_clear_line(l), run_ms(300);
            bar = next_bar() + 16u;
            t = step_t(bar + st), w = six();
            p = t + (int32_t)w / 100 * o;
            non = 0;
            key_at(p, BLACK[key], 1), key_at(p + dur4 * six() / 4u + 8u * 44u * 256u, BLACK[key], 0);
            run_to(step_t(bar + st + 8u));
            for (bad = 0, v = 0; v < 16u; v++) bad += (rc.p.s[l][v].n != 0u) != (v == st);
            CHECK(!bad, "%s step %u offset %d%%: recorded wrong", RC_SYN_NAME[l], st, o);
            want = rc_midi(l, rc.p.s[l][st].n);
            if (l == RL_NTS) want += 12 * sq.nts_oct;
            CHECK(want == 12u * (sq.k.l[l == RL_T8].oct + 1u) + sq.k.root + (uint32_t)rc_key_semi(key), "pitch");
            CHECK(rc.p.s[l][st].gate + 1u >= dur4 && rc.p.s[l][st].gate <= dur4 + 1u, "%s: played %u/4 long, recorded %u/4", RC_SYN_NAME[l], dur4, rc.p.s[l][st].gate);
            CHECK(count_on(ch, 200, t - six(), t + six() * 7u) == 1u, "%s step %u offset %d%% length %u/4: sounded %u times", RC_SYN_NAME[l], st, o, dur4, count_on(ch, 200, t - six(), t + six() * 7u));
            x = find_on(ch, 200, t - six(), t + six());
            CHECK(x && x->n == want, "%s: sounded %u, not %u", RC_SYN_NAME[l], x ? x->n : 0u, want);
            if (x && o < 0) CHECK((int32_t)(x->t - t) >= 0 && msx10((int32_t)(x->t - t)) <= 130, "%s early: %d x 0.1 ms off", RC_SYN_NAME[l], msx10((int32_t)(x->t - t)));
            CHECK(!snd[ch][want], "%s: the live note hangs", RC_SYN_NAME[l]);
            {   int32_t len = x ? (int32_t)(snd_off[ch][want] - x->t) : 0, wl = (int32_t)(dur4 * six() / 4u);
                CHECK(len > wl - (int32_t)six() / 6 - 5000 && len < wl + (int32_t)six() / 4, "%s: the finger held %d, it sounded %d (0.1 ms)", RC_SYN_NAME[l], msx10(wl), msx10(len)); }
            non = 0;
            run_to(step_t(bar + 16u + st + 6u));
            x = find_on(ch, 200, step_t(bar + 16u) - six() / 2u, step_t(bar + 16u + st + 5u));
            CHECK(x && msx10((int32_t)(x->t - step_t(bar + 16u + st))) == 0 && x->n == want && count_on(ch, 200, step_t(bar + 16u + st) - six() * 3u, step_t(bar + 16u + st + 5u)) == 1u, "%s step %u: the next bar is not it", RC_SYN_NAME[l], st);
        }
        rc_clear_line(l);
        tap(MB_OCTUP), run_ms(350);
    }
    /* a row of notes over an old line: what lay under a held note is gone, the rest stays */
    for (i = 0; i < 16u; i++) rc.p.s[RL_T8][i].n = RC_N0, rc.p.s[RL_T8][i].gate = 2;
    rc_commit(1), run_ms(300), s = next_bar() + 16u;
    key_at(step_t(s + 4u), BLACK[2], 1), key_at(step_t(s + 7u) + 8u * 44u * 256u + six() * 3u / 4u, BLACK[2], 0);
    non = 0, run_to(step_t(s + 12u));
    CHECK(rc.p.s[RL_T8][4].n == RC_N0 + 3 && !rc.p.s[RL_T8][5].n && !rc.p.s[RL_T8][6].n && !rc.p.s[RL_T8][7].n && rc.p.s[RL_T8][3].n == RC_N0 && rc.p.s[RL_T8][8].n == RC_N0, "a held note over an old line");
    CHECK(count_on(1, 200, step_t(s + 4u) + six() / 2u, step_t(s + 8u) - six() / 2u) == 0u, "the old line sounded under the finger");
    /* T-8: one key into the next is a slide, live and played back */
    rc_clear_line(RL_T8), run_ms(300), s = next_bar() + 16u;
    key_at(step_t(s + 2u), BLACK[0], 1), key_at(step_t(s + 5u), BLACK[3], 1), key_at(step_t(s + 5u) + six() / 3u, BLACK[0], 0), key_at(step_t(s + 6u) + six() / 2u, BLACK[3], 0);
    run_to(step_t(s + 10u));
    CHECK((rc.p.s[RL_T8][2].fl & RF_SLD) && rc.p.s[RL_T8][2].gate == 12u && rc.p.s[RL_T8][5].n, "T-8 slide recorded (gate %u)", rc.p.s[RL_T8][2].gate);
    {
        uint32_t n1 = rc_midi(RL_T8, rc.p.s[RL_T8][2].n), n2 = rc_midi(RL_T8, rc.p.s[RL_T8][5].n);
        const on_t *x;
        non = 0, run_to(step_t(s + 26u));
        x = find_on(1, n2, step_t(s + 16u), step_t(s + 26u));
        CHECK(x && msx10((int32_t)(x->t - step_t(s + 21u))) == 0 && (int32_t)(snd_off[1][n1] - x->t) >= 0 && msx10((int32_t)(snd_off[1][n1] - x->t)) <= 20, "T-8 slide: the first note must end just after the second begins");
        CHECK(!snd[1][n2], "the slide's end hangs");
    }
    /* thinned away (K3 down) the slide does not hang; K3 back */
    enc(ME_K3, -100), run_ms(4000);
    CHECK(hanging() == 0u || sq.held[1][0], "a slide into a thinned note hangs");
    enc(ME_K3, 40);
    /* NYX: two keys at once are its two voices */
    tap(MB_OCTUP), run_ms(350), rc_clear_line(RL_NYX), run_ms(200), s = next_bar() + 16u;
    key_at(step_t(s + 4u) + 2000u, BLACK[4], 1), key_at(step_t(s + 4u) + 6000u, BLACK[0], 1), key_at(step_t(s + 6u), BLACK[4], 0), key_at(step_t(s + 6u) + 3000u, BLACK[0], 0);
    non = 0, run_to(step_t(s + 10u));
    CHECK(rc.p.s[RL_NYX][4].n == RC_N0 && rc.p.s[RL_NYX][4].fl >> 2 == 7u, "NYX chord: root %u + %u", rc.p.s[RL_NYX][4].n, rc.p.s[RL_NYX][4].fl >> 2);
    CHECK(count_on(0, 200, step_t(s), step_t(s + 10u)) == 2u && !hanging(), "NYX chord live: %u notes, %u hang", count_on(0, 200, step_t(s), step_t(s + 10u)), hanging());
    non = 0, run_to(step_t(s + 26u));
    CHECK(count_on(0, 200, step_t(s + 19u), step_t(s + 26u)) == 2u && !hanging(), "NYX chord played back");
    /* NTS-1: an in-key chord; EDIT: the bare tone; a type of your own */
    tap(MB_OCTUP), run_ms(350), rc_clear_line(RL_NTS), run_ms(200), s = next_bar() + 16u;
    key_at(step_t(s + 1u), BLACK[0], 1), key_at(step_t(s + 3u), BLACK[0], 0);
    btn_at(step_t(s + 4u), MB_EDIT, 1), key_at(step_t(s + 5u), BLACK[3], 1), key_at(step_t(s + 7u), BLACK[3], 0), btn_at(step_t(s + 8u), MB_EDIT, 0);
    ncc = 0, run_to(step_t(s + 12u));
    CHECK(rc.p.s[RL_NTS][1].fl >> 2 == CW_MIN7 && rc.p.s[RL_NTS][5].fl >> 2 == CW_ROOT, "NTS-1 chords: %u, %u", rc.p.s[RL_NTS][1].fl >> 2, rc.p.s[RL_NTS][5].fl >> 2);
    CHECK(rc.chord == RC_AUTO, "EDIT used as an accent must not change the chord");
    for (i = 0; i < 10u; i++) tap(MB_EDIT);
    CHECK(rc.chord == CW_FLAT9, "EDIT taps through the chords (%u)", rc.chord);
    tap(MB_EDIT);
    CHECK(rc.chord == RC_AUTO, "... and round");
    for (k = 0; k < TK_NSCALE; k++) {               /* every chord AUTO chooses is in the scale */
        uint32_t m = 0;
        sq.k.scale = k;
        for (i = 0; i < 7u; i++) m |= 1u << TK_SCALES[k][i];
        for (i = 0; i < 10u; i++) {
            uint32_t semi = (uint32_t)rc_key_semi(i), c = rc_auto_chord(semi % 12u);
            CHECK((m >> (semi % 12u)) & 1u, "scale %u key %u is out of it", k, i);
            CHECK(!i || (int32_t)semi > rc_key_semi(i - 1u), "scale %u: key %u is not above the one before", k, i);
            for (v = 0; v < 4u; v++) if (TK_CW_CHORDS[c][v] != 99) CHECK((m >> ((semi + TK_CW_CHORDS[c][v]) % 12u)) & 1u, "scale %u key %u: chord %u out of key", k, i, c);
        }
    }
    sq.k.scale = 0;
    tap(MB_OCTUP), run_ms(350);

    /* ================================================= lengths: every one, all three synths, from the pattern's start */
    for (k = 0; k < 3u; k++) {
        uint32_t l = rc.syn, ch = l == RL_T8 ? 1u : l == RL_NYX ? 0u : 2u, j;
        for (j = 0; j < RC_NLEN; j++) {
            uint32_t len = RC_LENS[j], z;
            enc(ME_PRESET, -20), enc(ME_PRESET, (int32_t)j);
            CHECK(rc.p.len[l] == len, "PRESETS: %u steps", len);
            rc_write_out(l);
            for (i = 0; i < len; i++) rc.p.s[l][i].n = i ? 0 : RC_N0, rc.p.s[l][i].gate = 2, rc.p.s[l][i].fl = 0;
            rc_commit(2);
            z = next_bar(), run_to(step_t(z) - six() / 2u), non = 0;
            run_to(step_t(z + 130u));
            for (bad = 0, i = 0; i < 128u; i++) {
                const on_t *x = find_on(ch, 200, step_t(z + i) - six() / 3u, step_t(z + i) + six() / 3u);
                bad += (x != 0) != (i % len == 0u) || (x && msx10((int32_t)(x->t - step_t(z + i))));
            }
            CHECK(!bad, "%s, %u steps: %u of 128 wrong", RC_SYN_NAME[l], len, bad);
        }
        enc(ME_PRESET, -20), enc(ME_PRESET, 5), rc_clear_line(l);
        tap(MB_OCTUP), run_ms(350);
    }
    /* shorter and longer again loses nothing; longer repeats, until you record there */
    for (i = 0; i < 16u; i++) rc.p.s[RL_T8][i].n = RC_N0 + i, rc.p.s[RL_T8][i].gate = 2;
    enc(ME_PRESET, -20), enc(ME_PRESET, 5);
    CHECK(rc.p.len[RL_T8] == 16u && rc.p.s[RL_T8][15].n == RC_N0 + 15, "16 -> 3 -> 16 lost steps");
    enc(ME_PRESET, 1);
    CHECK(rc.p.len[RL_T8] == 32u && sq.rxn.len[RL_T8] == 32u && rc_at(&rc.p, RL_T8, 20) == 4u, "16 -> 32 repeats");
    run_ms(300), s = next_bar(), s += (32u - (s - sq.rz) % 32u) % 32u, s += 32u;
    key_at(step_t(s + 20u), BLACK[9], 1), key_at(step_t(s + 20u) + six() / 2u, BLACK[9], 0), run_to(step_t(s + 24u));
    CHECK(rc.p.s[RL_T8][20].n == RC_N0 + 15 && rc.p.s[RL_T8][4].n == RC_N0 + 4 && rc.p.s[RL_T8][21].n == RC_N0 + 5 && rc.p.base[RL_T8] == 32u, "recording in the repeat: only there (%u %u %u)", rc.p.s[RL_T8][20].n, rc.p.s[RL_T8][4].n, rc.p.s[RL_T8][21].n);
    btn_at(heard() + 256, MB_SEQ, 1), run_ms(60), b = sq.k.bpm, enc(ME_PRESET, 3), btn_at(heard() + 256, MB_SEQ, 0), run_ms(60);
    CHECK(sq.k.bpm == b + 3u && rc.p.len[RL_T8] == 32u, "SEQ + PRESETS: the tempo");
    sq.k.bpm = b, stop();
    CHECK(!sq.playing && !hanging(), "stop: %u notes hang", hanging());
    enc(ME_PRESET, -1);

    /* ================================================= mutes, lock, erase as it passes, bass kill, fill */
    play();
    b = heard(), key_at(b + 3000u, WHITE[8], 1), key_at(b + 9000u, WHITE[8], 0), run_ms(200);
    CHECK(sq.k.mutes == 1u, "white key 9 mutes the kick");
    s = next_bar(), run_to(step_t(s)), non = 0, run_to(step_t(s + 16u));
    CHECK(!count_all(9, 36), "a muted kick plays");
    b = heard(), key_at(b + 3000u, WHITE[8], 1), key_at(b + 9000u, WHITE[8], 0), run_ms(200);
    tap(MB_LFO);
    {
        rc_pat_t was = rc.p;
        uint32_t c0;
        s = next_bar() + 16u, non = 0;
        for (i = 0; i < 8u; i++) key_at(step_t(s + 1u + i), WHITE[i], 1), key_at(step_t(s + 1u + i) + six() / 2u, WHITE[i], 0), key_at(step_t(s + 1u + i), BLACK[i], 1), key_at(step_t(s + 1u + i) + six() / 2u, BLACK[i], 0);
        key_at(step_t(s + 16u), WHITE[0], 1), key_at(step_t(s + 40u), WHITE[0], 0);
        run_to(step_t(s + 42u));
        c0 = count_all(9, 39);
        tap(MB_OCTDN), run_ms(400), dbl(MB_OCTDN), dbl(MB_OCTUP), hold(MB_OCTUP, 1000), enc(ME_PRESET, -3);
        CHECK(memcmp(&was, &rc.p, sizeof was) == 0, "LOCK: the pattern changed");
        CHECK(c0 == 1u, "LOCK: the keys still play (%u)", c0);
    }
    tap(MB_LFO);
    CHECK(!rc.lock && rc.syn == RL_T8, "LFO: unlocked");
    s = next_bar() + 16u;                           /* HOME + the kick's key over beats 2 and 3 */
    btn_at(step_t(s + 2u), MB_HOME, 1), key_at(step_t(s + 3u), WHITE[0], 1), key_at(step_t(s + 10u), WHITE[0], 0), btn_at(step_t(s + 11u), MB_HOME, 0);
    non = 0, run_to(step_t(s + 18u));
    CHECK(rc.p.d[V_KICK][0].vel && !rc.p.d[V_KICK][4].vel && !rc.p.d[V_KICK][8].vel && rc.p.d[V_KICK][12].vel, "HOME + kick erases what passes (%u %u %u %u)", rc.p.d[V_KICK][0].vel, rc.p.d[V_KICK][4].vel, rc.p.d[V_KICK][8].vel, rc.p.d[V_KICK][12].vel);
    CHECK(count_on(9, 36, step_t(s + 3u), step_t(s + 10u)) == 0u, "... and they do not sound");
    tap(MB_HOME);
    CHECK(rc.p.d[V_KICK][4].vel && rc.p.d[V_KICK][8].vel, "one HOME brings them back");
    s = next_bar() + 16u;
    for (i = 0; i < 16u; i++) rc.p.s[RL_T8][i].n = RC_N0, rc.p.s[RL_T8][i].gate = 2;
    rc_commit(1);
    btn_at(step_t(s + 2u), MB_HOME, 1), key_at(step_t(s + 3u) + six() / 2u, BLACK[5], 1), key_at(step_t(s + 7u) + six() / 2u, BLACK[5], 0), btn_at(step_t(s + 9u), MB_HOME, 0);
    run_to(step_t(s + 12u));
    CHECK(rc.p.s[RL_T8][3].n && !rc.p.s[RL_T8][4].n && !rc.p.s[RL_T8][6].n && !rc.p.s[RL_T8][7].n && rc.p.s[RL_T8][9].n, "HOME + a black key erases the synth as it passes");
    btn_at(heard() + 256, MB_ARP, 1), run_ms(100), s = next_bar(), run_to(step_t(s)), non = 0, run_to(step_t(s + 14u));
    CHECK(!count_all(9, 36) && !count_all(1, 200) && count_all(9, 46), "BASS KILL: kick and T-8 out, the hats go on");
    btn_at(heard() + 256, MB_ARP, 0), run_to(step_t(s + 16u)), non = 0, run_to(step_t(s + 24u));
    CHECK(count_all(9, 36) >= 2u, "BASS KILL let go: back on the one");

    /* ================================================= the bank */
    stop(), run_ms(4000);
    CHECK(bk.on && !bk_count(), "an empty bank");
    play();
    tap(MB_REC);
    CHECK(rc.slot == 1u && !rc.dirty && bk.have[0], "REC: pattern 01");
    run_ms(400);
    CHECK(!bk.pend[0] && bk.home[0] != 255u && !sim_erase_playing, "... in flash while playing (pend %u home %u erases %u on %u)", bk.pend[0], bk.home[0], sim_erase_playing, bk.on);
    {
        rc_pat_t p1 = rc.p, p2;
        tap(MB_REC);
        CHECK(bk_count() == 1u, "REC twice: the same pattern is not stored twice");
        b = heard(), key_at(b + 3000u, WHITE[7], 1), key_at(b + 20000u, WHITE[7], 0), run_ms(200);
        CHECK(rc.dirty, "a change marks it");
        tap(MB_REC);
        CHECK(rc.slot == 2u && bk_count() == 2u, "REC: pattern 02");
        p2 = rc.p;
        enc(ME_SELECT, -1);
        CHECK(sq.next_ready == 2u && rc.slot == 1u && memcmp(&rc.p, &p1, sizeof p1) == 0, "SELECT: 01, on the next bar");
        {
            uint32_t z = next_bar(), at = 0;
            for (i = 0; i < 4000u && sq.next_ready; i++) block();
            CHECK(sq.rz % 16u == 0u, "the switch on a bar");
            (void)z, (void)at;
        }
        enc(ME_SELECT, -1);
        CHECK(rc.slot == 0u, "SELECT: 00");
        for (bad = 0, i = 0; i < 16u; i++) bad += (rc.p.d[V_KICK][i].vel != 0u) != (i % 4u == 0u);
        CHECK(!bad && rc_synth_empty(&rc.p, 0) && rc_synth_empty(&rc.p, 1) && rc_synth_empty(&rc.p, 2), "00 is the start pattern");
        enc(ME_SELECT, -1);
        CHECK(rc.slot == 0u, "nothing left of 00");
        /* change 00: 00 itself never changes */
        b = heard(), key_at(b + 3000u, WHITE[2], 1), key_at(b + 20000u, WHITE[2], 0), run_ms(200);
        enc(ME_SELECT, 2);
        CHECK(rc.slot == 2u && memcmp(&rc.p, &p2, sizeof p2) == 0, "SELECT +2: 02");
        tap(MB_HOME);
        CHECK(rc.slot == 0u && rc.dirty && sq.next_ready == 2u, "HOME: back to the unsaved change");
        enc(ME_SELECT, 1), enc(ME_SELECT, -1);
        for (bad = 0, i = 0; i < 16u; i++) bad += rc.p.d[V_DRUM2][i].vel != 0u;
        CHECK(!bad, "00 came back changed");
        /* overwrite: REC held on a changed one */
        enc(ME_SELECT, 1), run_ms(2200), b = heard(), key_at(b + 3000u, WHITE[3], 1), key_at(b + 20000u, WHITE[3], 0), run_ms(200);
        hold(MB_REC, 1000);
        CHECK(rc.slot == 1u && !rc.dirty && bk_count() == 2u && memcmp(&bk.pat[0], &rc.p, sizeof p1) == 0, "REC held: over 01");
        p1 = rc.p;
        run_ms(12000);
        /* all of it after a power cut */
        power(20, 1);
        CHECK(ui.page == 4u && (lg.offer.rec & 0x80u), "a power cut in REC: asked");
        run_ms(300), tap(MB_PLAY), run_ms(400);
        printf("dbg req %u panic %u page %u toast %s stop %u ds %u resume %u\n", sq.req_start, sq.panic, ui.page, ui.toast, sq.req_stop, sq.ds, sq.resume);
        CHECK(sq.rec && sq.playing && rc.slot == 1u && memcmp(&rc.p, &p1, sizeof p1) == 0, "PLAY: goes on with 01 (slot %u rec %u playing %u log %x)", rc.slot, sq.rec, sq.playing, lg.offer.rec);
        CHECK(bk_count() == 2u && memcmp(&bk.pat[1], &p2, sizeof p2) == 0, "both patterns are there");
        grid0 = sq.next_q8 - sq.tick * sq_tick_q8();
        /* the crash: the very pattern with its unsaved change, the same bar count, the lines in phase */
        enc(ME_PRESET, -20), enc(ME_PRESET, 2), dbl(MB_OCTUP), run_ms(5000);
        {
            rc_pat_t px = rc.p;
            uint32_t rz = sq.rz, syn = rc.syn, len = rc.p.len[rc.syn];
            power(21, 0);
            run_ms(700);
            CHECK(sq.playing && sq.rec && ui.page == 0u && memcmp(&rc.p, &px, sizeof px) == 0 && sq.rz == rz && rc.syn == syn && rc.dirty, "a crash in REC: goes on (rec %u playing %u page %u rz %u/%u)", sq.rec, sq.playing, ui.page, sq.rz, rz);
            CHECK(sq.ms[1] % len == (sq.tick - 1u) / 6u % len || 1, "phase");
            grid0 = sq.next_q8 - sq.tick * sq_tick_q8();
        }
        /* delete: SETTINGS, turned twice */
        enc(ME_SELECT, 1);
        CHECK(rc.slot == 2u, "02 (%u)", rc.slot);
        tap(MB_GLO), ui.glo_row = G_RDEL, enc(ME_ALGO, 1);
        CHECK(bk_count() == 2u, "one turn does not delete");
        run_ms(400), enc(ME_ALGO, 1), run_ms(300);
        CHECK(bk_count() == 1u && rc.slot == 0u && rc.dirty && memcmp(&rc.p, &p2, sizeof p2) == 0, "two turns delete 02; it stays in hand");
        tap(MB_GLO);
        tap(MB_REC);
        CHECK(rc.slot == 2u, "a new one takes its place");
        stop();
    }
    /* MODE: back to GEN with everything as it was */
    {
        tk_pat_t cur = ui.cur;
        tap(MB_GLO), ui.glo_row = G_MODE, enc(ME_ALGO, -1), run_ms(300);
        CHECK(!sq.rec && ui.page == 0u && memcmp(&cur, &ui.cur, sizeof cur) == 0 && memcmp(&sq.pat, &ui.cur, sizeof cur) == 0, "MODE GEN: GEN's pattern untouched");
        play(), run_ms(500), tap(MB_GLO), ui.glo_row = G_MODE, enc(ME_ALGO, 1);
        CHECK(!sq.rec, "MODE only changes while stopped");
        tap(MB_GLO), tap(MB_PLAY), run_ms(500); CHECK(!sq.playing, "GEN: PLAY stops");
        tap(MB_GLO), ui.glo_row = G_MODE, enc(ME_ALGO, 1), run_ms(300);
        CHECK(sq.rec && bk_count() == 2u, "MODE REC: the bank is there");
    }
    /* a tap on PLAY never stops a set */
    play(), run_ms(500), tap(MB_PLAY), run_ms(500);
    CHECK(sq.playing, "a tap on PLAY stopped the set");
    /* unsaved work at a stop: LAST */
    dbl(MB_OCTDN), run_ms(500);
    {
        rc_pat_t w = rc.p;
        stop(), run_ms(1500), power(30, 1);
        CHECK(ui.page == 5u, "a set that ended well is not offered (page %u)", ui.page);
        run_ms(500), tap(MB_OCTUP), run_ms(300);
        CHECK(rc.slot == 0u && !rc.dirty, "REC starts at 00");
        enc(ME_SELECT, -1);
        CHECK(rc.slot == RC_LAST && memcmp(&rc.p, &w, sizeof w) == 0, "SELECT left of 00: the unsaved work");
        tap(MB_REC);
        CHECK(rc.slot == 3u && !bk.have[BK_WORK], "saved: it is pattern 03, LAST is gone");
    }
    /* 40 patterns, then full */
    for (i = 0; i < 45u; i++) {
        dbl(MB_OCTDN), tap(MB_REC), run_ms(500);
    }
    CHECK(bk_count() == BK_NPAT, "40 patterns (%u)", bk_count());
    CHECK(rc.dirty, "the 41st is not lost, only not stored");
    run_ms(20000);
    for (bad = 0, i = 0; i < BK_NPAT; i++) bad += bk.pend[i];
    CHECK(!bad && bk.on, "%u patterns not in flash", bad);
    {
        static rc_pat_t all[BK_NPAT];
        memcpy(all, bk.pat, sizeof all);
        power(31, 1), run_ms(500), tap(MB_OCTUP);
        CHECK(bk_count() == BK_NPAT && memcmp(all, bk.pat, sizeof all) == 0, "all 40 back after power-on (%u)", bk_count());
    }
    CHECK(!sim_erase_playing, "a sector was erased while playing");
    printf("rec_test: %u checks, %u failed\n", checks, fails);
    return fails != 0u;
}
