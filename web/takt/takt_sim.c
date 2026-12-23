/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT web simulator: the firmware's own sequencer, generators, panel code and screen drawing, compiled to
 * WebAssembly. The page (index.html) feeds the keys and knobs in, plays the MIDI it sends on its 808 / 303 voices
 * (or Web MIDI), and shows the 240 x 240 screen the code draws. */
#include <stdint.h>

/* ---- what the page reads */
#define SIM_EVQ 4096u
static uint32_t ev_t[SIM_EVQ], ev_p[SIM_EVQ];
static uint32_t ev_n;
static uint16_t fb[240 * 240];
static void sim_ev(uint32_t pkt, uint32_t t_q8)
{
    if (ev_n < SIM_EVQ) {
        ev_t[ev_n] = t_q8;
        ev_p[ev_n] = pkt;
        ev_n++;
    }
}
#define MO_USB(P_) sim_ev((P_), t_q8)

/* ---- the LCD the drawing code blits to */
static void lcd_sync(void) {}
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)
{
    uint32_t r, c;
    for (r = 0; r < h && y + r < 240u; r++)
        for (c = 0; c < w && x + c < 240u; c++) {
            uint16_t v = px[r * w + c];
            fb[(y + r) * 240u + x + c] = (uint16_t)((v >> 8) | (v << 8));   /* (the panel's byte order) */
        }
}
static void lcd_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    uint32_t r, k;
    for (r = 0; r < h && y + r < 240u; r++)
        for (k = 0; k < w && x + k < 240u; k++)
            fb[(y + r) * 240u + x + k] = c;
}
#include "libc.c"
#include "gfx.c"

#include "tk_core.h"
#include "tk_mout.c"
#include "tk_gen.c"
#include "tk_seq.c"

/* ---- flash: kept in a memory image the page stores in the browser (from the REC bank to the last settings sector).
 * sim_cut: the tests' power cut: that many more flash operations work, the one after is torn, then nothing does */
#define SIM_FL0 0xC8000u
#ifndef SIM_TRACE
#define SIM_TRACE(x) ((void)(x))
#endif
static uint8_t flash_img[22 * 4096];
static int32_t sim_cut = -1;
static uint32_t sim_erase_playing;
static int sim_cut_now(void)                        /* 0: works, 1: torn, 2: dead */
{
    if (sim_cut < 0)
        return 0;
    if (!sim_cut)
        return 2;
    return --sim_cut ? 0 : 1;
}
static int ts_read(uint32_t off, void *dst, uint32_t n)
{
    uint32_t i;
    if (off < SIM_FL0 || off + n > SIM_FL0 + sizeof flash_img)
        return -1;
    for (i = 0; i < n; i++)
        ((uint8_t *)dst)[i] = flash_img[off - SIM_FL0 + i];
    return 0;
}
static int ts_erase(uint32_t off)
{
    uint32_t i;
    int c = sim_cut_now();
    if (off < SIM_FL0 || off + 4096u > SIM_FL0 + sizeof flash_img)
        return -1;
    sim_erase_playing += sq.playing;
    if (sq.playing && sim_erase_playing < 4u) SIM_TRACE(off);
    for (i = 0; i < 4096u && c < 2; i++)            /* (torn: every other byte still what it was) */
        if (!c || (i & 1u))
            flash_img[off - SIM_FL0 + i] = 0xFF;
    return c ? -1 : 0;
}
static int ts_prog(uint32_t off, const void *src, uint32_t n)
{
    uint32_t i;
    int c = sim_cut_now();
    if (off < SIM_FL0 || off + n > SIM_FL0 + sizeof flash_img)
        return -1;
    for (i = 0; i < n && c < 2; i++)                /* (torn: the first half of it) */
        if (!c || i < n / 2u)
            flash_img[off - SIM_FL0 + i] &= ((const uint8_t *)src)[i];
    return c ? -1 : 0;
}
#include "tk_store.c"

/* ---- the panel's platform */
static uint32_t in_btn, in_pressed, in_released, in_notes, sim_ms;
static int32_t in_enc[7];
static uint64_t leds;
static uint32_t plat_btn_edges(uint32_t *released)
{
    uint32_t p = in_pressed;
    *released = in_released;
    in_pressed = in_released = 0;
    return p;
}
static uint32_t plat_btn_down(void) { return in_btn; }
static uint32_t plat_note_edges(void) { uint32_t n = in_notes; in_notes = 0; return n; }
static int32_t plat_enc(uint32_t e) { int32_t v = in_enc[e]; in_enc[e] = 0; return v; }
static void plat_led(uint32_t id, int on)
{
    if (on)
        leds |= (uint64_t)1 << id;
    else
        leds &= ~((uint64_t)1 << id);
}
static uint32_t plat_ms(void) { return sim_ms; }
static uint32_t plat_lock(void) { return 0; }
static void plat_unlock(uint32_t f) { (void)f; }
static int plat_playing_save_ok(void) { return !(sq.rec && sq.playing); }   /* (the page has no flash to wait for; in REC as
                                                                              * the FM-1: SAVE only while stopped) */
/* the tuner's clock in the page: the audio's own time, as samples x 24 MHz / 44.1 kHz (the page passes "now") */
static uint32_t sim_now_ticks, sim_now_s;
static uint32_t tt_plat_now(void) { return sim_now_ticks; }
static uint32_t tt_plat_ticks_of_sample(uint32_t s) { return (uint32_t)((uint64_t)s * 24000000u / 44100u); }
/* the page runs the sequencer ~120 ms ahead of what is heard: the tuner looks at the lane as it was when the audio
 * now playing was made (a log of the blocks) */
#define SIM_LOG 256u
static struct { uint32_t s; uint8_t note[TK_NL]; uint32_t n[TK_NL], t[TK_NL]; } sim_log[SIM_LOG];
static uint32_t sim_log_w;
static void sim_log_block(uint32_t s)
{
    uint32_t l, i = sim_log_w++ % SIM_LOG;
    sim_log[i].s = s;
    for (l = 0; l < TK_NL; l++) {
        sim_log[i].note[l] = sq.held[l][1] ? 0u : sq.held[l][0];   /* (a chord is not measured) */
        sim_log[i].n[l] = sq.mel_n[l];
        sim_log[i].t[l] = sq.mel_t[l];
    }
}
static void plat_tune_view(uint32_t lane, uint32_t *note, uint32_t *seq, uint32_t *t_on)
{
    uint32_t now_s = sim_now_s, k, best = 0xFFFFFFFFu;
    *note = 0, *seq = 0, *t_on = 0;
    for (k = 0; k < SIM_LOG && k < sim_log_w; k++) {   /* the newest block that started by now */
        uint32_t i = (sim_log_w - 1u - k) % SIM_LOG;
        if ((int32_t)(sim_log[i].s - now_s) <= 0) {
            best = i;
            break;
        }
    }
    if (best == 0xFFFFFFFFu)
        return;
    *note = sim_log[best].note[lane];
    *seq = sim_log[best].n[lane];
    *t_on = sim_log[best].t[lane];
}
static void plat_flash_sync(void) {}
/* REC: the keys held, and when each closed in the time of what is heard (the page: sim_now; the tests set it) */
static uint32_t sim_down, sim_key_t[27], sim_heard_q8;
static uint32_t plat_notes_down(void) { return sim_down; }
static uint32_t plat_key_q8(uint32_t k) { return sim_key_t[k]; }
static uint32_t plat_now_q8(void) { return sim_heard_q8; }
static int plat_lcd_busy(void) { return 0; }
#include "tk_tune.c"
#include "tk_ui.c"

/* ---- exports */
static int32_t scratch[2 * 256];
static uint32_t sim_s;
#define EXPORT __attribute__((visibility("default")))
EXPORT void sim_init(uint32_t seed)
{
    theme_set(THEME_TAG | 0u);
    mo_init();
    ui_init(seed);
    ui.dirty = 1;
}
EXPORT void sim_boot(uint32_t seed)                 /* as the FM-1 powers on: GEN or REC first */
{
    ui_ask = 1;
    sim_init(seed);
}
EXPORT uint32_t sim_samples(void) { return sim_s; }
EXPORT void sim_block(void)                         /* 256 samples of time: sequencer + the jack's MIDI line */
{
    sq_block(sim_s, 256);
    sim_log_block(sim_s + 256u);                    /* (what this block made sounds from its end on) */
    mo_render(scratch, 256, sim_s);
    sim_s += 256;
}
EXPORT void sim_ui(uint32_t ms)
{
    if ((int32_t)(ms - sim_ms) > 0)                 /* (a browser frame's time can lie before the touch just handled:
                                                     * time never goes back, or every hold would be over at once) */
        sim_ms = ms;
    ui_input();
    ui_leds();
    ui_draw();
}
EXPORT void sim_button(uint32_t id, uint32_t down)
{
    uint32_t m = 1u << id;
    if (down && !(in_btn & m))
        in_pressed |= m, in_btn |= m;
    else if (!down && (in_btn & m))
        in_released |= m, in_btn &= ~m;
}
EXPORT void sim_key(uint32_t k) { in_notes |= 1u << k; }
EXPORT void sim_keydown(uint32_t k, uint32_t down)  /* a key held (REC) */
{
    if (down && !((sim_down >> k) & 1u)) {
        sim_down |= 1u << k;
        sim_key_t[k] = sim_heard_q8;
        in_notes |= 1u << k;
    } else if (!down)
        sim_down &= ~(1u << k);
}
EXPORT void sim_enc(uint32_t e, int32_t steps) { in_enc[e] += steps; }
EXPORT uint32_t sim_leds_lo(void) { return (uint32_t)leds; }
EXPORT uint32_t sim_leds_hi(void) { return (uint32_t)(leds >> 32); }
EXPORT uint16_t *sim_fb(void) { return fb; }
EXPORT uint32_t sim_ev_count(void) { return ev_n; }
EXPORT uint32_t *sim_ev_time(void) { return ev_t; }
EXPORT uint32_t *sim_ev_pkt(void) { return ev_p; }
EXPORT void sim_ev_clear(void) { ev_n = 0; }
EXPORT uint8_t *sim_flash(void) { return flash_img; }
EXPORT uint32_t sim_flash_size(void) { return sizeof flash_img; }
EXPORT int32_t *sim_jack(void) { return scratch; }  /* the last block of the jack's signal (L, R) */
EXPORT uint32_t sim_playing(void) { return sq.playing; }
EXPORT uint32_t sim_knob(uint32_t i)
{
    const tk_lane_t *F = &sq.k.l[ui.focus];
    switch (i) {
    case 0: return sq.k.denergy; case 1: return sq.k.dprob; case 2: return F->energy; case 3: return F->prob;
    case 4: return sq.k.bpm; case 5: return F->div; case 6: return sq_mlen(ui.focus); case 7: return sq.k.swing;
    case 8: return sq.k.dch; case 9: return sq.k.l[0].ch; case 10: return sq.pat.style; case 11: return sq_dlen();
    case 12: return sq.k.l[1].ch; case 13: return ui.focus; case 14: return ui.page; case 15: return sq.k.trip;
    case 16: return ui_nts_ch();
    case 17: return sq.rec; case 18: return rc.syn; case 19: return rc.p.len[rc.syn]; case 20: return rc.slot;
    case 21: return rc.gstyle;
    case 22: return sq.nts_alone && !sq.rec;
    case 23: return sq.nts_sc; case 24: return sq.nts_snd;
    default: return 0;
    }
}
EXPORT void sim_edge(uint32_t ticks) { tt_edge(ticks); }
EXPORT void sim_nts(uint32_t ch) { ui_nts_set(ch <= 16u ? ch : 0u, ui_nts_oct()); }   /* the page: NTS-1 CHORDS on / off */
EXPORT void sim_octs(void) { sq.k.l[0].oct = TK_A_OCT; sq.k.l[1].oct = TK_B_OCT; }   /* the page: as a new FM-1 */
EXPORT void sim_sc(uint32_t v) { sq.nts_sc = v & 3u; }   /* the page: NTS-1 SIDECHAIN */
EXPORT uint32_t sim_mask(void) { return sq_nts_mask(); }
EXPORT void sim_alone(uint32_t on) { sq.nts_alone = on != 0u; }   /* the page: only the DRM1 and the NTS-1 */
EXPORT void sim_now(uint32_t s)                    /* the sample being heard now */
{
    sim_now_s = s;
    sim_heard_q8 = s << 8;
    sim_now_ticks = tt_plat_ticks_of_sample(s);
}
