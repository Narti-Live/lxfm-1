/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: what the REC tests share: the simulator, the notes that go out, fingers at exact moments, the clock and grid */
#include "../../web/takt/takt_sim.c"
/* d1 of a packet; the NTS-1's notes as TAKT means them (sq_wire) */
static uint32_t unwire(uint32_t p)
{
    uint32_t d = (p >> 16) & 255u, st = (p >> 8) & 255u;
    return (st & 0xE0u) == 0x80u && sq.nts_ch && (st & 15u) == sq.nts_ch - 1u && d >= 109u ? d - 64u : d;
}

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
        uint32_t st = (ev_p[i] >> 8) & 0xFFu, d1 = unwire(ev_p[i]), d2 = ev_p[i] >> 24, ch = st & 15u;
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
    nfin = ifin = 0, non = ncc = 0, ev_n = 0, sim_cut = -1, sim_s = nblk = sim_ms = sim_log_w = 0, sim_heard_q8 = 0;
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

