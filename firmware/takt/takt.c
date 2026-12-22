/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: 2026. The hardware layer (hal/), the LCD, drawing, USB and update code are Felucca's
 * (Leo Kuroshita, Hügelton Instruments) and the Hortator drum firmware's (DEADACTIVE), GPL-3.0-only. */
/* TAKT: a generative techno MIDI sequencer for the M-VAVE FM-1, and nothing else. No sound of its own: drums for a
 * Vermona DRM1 MKIV (channel 10, its notes), a melody for a Dreadbox Nyx (channel 1), out of the headphone jack
 * (tk_mout.c draws the MIDI signal on the DAC) and USB MIDI at once.
 * One compilation unit; the HAL is header-only. Boot as Felucca: WDT, boot-loop guard, then LCD, input (TIMER5,
 * 10 kHz), audio (ALNK0). OCT- and OCT+ held 5 s enter UBOOT (the official updater), and the update entry (M-UPGRADE
 * SysEx over USB, ota.c) stays, so any firmware can be installed again from TAKT. */
#include <stdint.h>
#include "fm1_time.h"
#include "fm1_sys.h"
#include "fm1_irq.h"
#include "fm1_guard.h"
#include "fm1_input.h"
#include "fm1_timer.h"
#include "fm1_audio.h"
#include "fm1_lcd_hw.h"
#include "fm1_midi_pin.h"

#ifndef FELUCCA_ID
#define FELUCCA_ID "FM-1_900"
#endif
#ifndef TAKT_VERSION
#define TAKT_VERSION "0.1"
#endif
#define FELUCCA_OTA 1
#define FELUCCA_OTA_DRYRUN 0
#define FELUCCA_CDC 0
#define FELUCCA_UAC 0
#define RING_PUBLISH() __asm__ volatile("" ::: "memory")
#define HALF_FRAMES 256u
#define HALF_WORDS (HALF_FRAMES * 2u)
#define BOOTGUARD_MAGIC 0x42475244u
struct { uint32_t magic, failed, pending; } bootguard __attribute__((section(".noinit")));

#include "libc.c"
/* 64-bit division (the tuner's period and its line fit, tk_tune.c): the toolchain's runtime has none. Shift and
 * subtract in 32-bit halves, so nothing here needs a runtime helper either (a division by 0 gives all ones) */
static uint64_t tk_udivmod64(uint64_t n, uint64_t d, uint64_t *rem)
{
    uint32_t nh = (uint32_t)(n >> 32), nl = (uint32_t)n, dh = (uint32_t)(d >> 32), dl = (uint32_t)d;
    uint32_t rh = 0, rl = 0, qh = 0, ql = 0;
    int i;
    for (i = 0; i < 64; i++) {
        rh = (rh << 1) | (rl >> 31);
        rl = (rl << 1) | (nh >> 31);
        nh = (nh << 1) | (nl >> 31);
        nl <<= 1;
        qh = (qh << 1) | (ql >> 31);
        ql <<= 1;
        if (rh > dh || (rh == dh && rl >= dl)) {
            uint32_t borrow = rl < dl;
            rl -= dl;
            rh -= dh + borrow;
            ql |= 1u;
        }
    }
    if (rem)
        *rem = ((uint64_t)rh << 32) | rl;
    return ((uint64_t)qh << 32) | ql;
}
__attribute__((used)) uint64_t __udivdi3(uint64_t a, uint64_t b) { return tk_udivmod64(a, b, 0); }
__attribute__((used)) uint64_t __umoddi3(uint64_t a, uint64_t b)
{
    uint64_t r;
    tk_udivmod64(a, b, &r);
    return r;
}
__attribute__((used)) int64_t __divdi3(int64_t a, int64_t b)
{
    uint64_t ua = a < 0 ? (uint64_t)0 - (uint64_t)a : (uint64_t)a, ub = b < 0 ? (uint64_t)0 - (uint64_t)b : (uint64_t)b;
    uint64_t q = tk_udivmod64(ua, ub, 0);
    return ((a < 0) != (b < 0)) ? (int64_t)((uint64_t)0 - q) : (int64_t)q;
}
__attribute__((used)) int64_t __moddi3(int64_t a, int64_t b)   /* (the sign of a, as C's %) */
{
    uint64_t ua = a < 0 ? (uint64_t)0 - (uint64_t)a : (uint64_t)a, ub = b < 0 ? (uint64_t)0 - (uint64_t)b : (uint64_t)b, r;
    tk_udivmod64(ua, ub, &r);
    return a < 0 ? (int64_t)((uint64_t)0 - r) : (int64_t)r;
}
#include "lcd.c"
#include "gfx.c"
#include "enc.c"
#include "usb_app.c"

#define TK_BIG __attribute__((section(".pool"), aligned(4)))   /* zeroed at boot like the rest of the pool */
#include "tk_core.h"
#include "tk_mout.c"
#include "tk_gen.c"
#include "tk_seq.c"

/* ---------------------------------------------------------------- flash */
#include "fm1_flash.h"
#define FL_JEDEC_OK(id) ((id) == 0x856014u || (id) == 0xB36014u)   /* the FM-1's flash parts (project.c) */
static uint8_t flash_ok;
static int32_t abuf[2u * HALF_WORDS] __attribute__((aligned(4)));
static void audio_silence(void)                     /* IRQs off: the DMA would loop the stale half (garbage MIDI) */
{
    uint32_t i;
    for (i = 0; i < 2u * HALF_WORDS; i++)
        abuf[i] = 0;
}
static int st_read(uint32_t off, void *dst, uint32_t n)
{
    uint8_t *d = dst;
    while (n) {
        uint32_t k = n > 256u ? 256u : n, f = irq_save();
        int rc = FL_FAR(fl_read_ram)(off, d, k);
        irq_restore(f);
        if (rc)
            return rc;
        off += k;
        d += k;
        n -= k;
    }
    return 0;
}
__attribute__((always_inline)) static inline int st_erase(uint32_t off)
{
    uint32_t took, f;
    int rc;
    if (!FL_STORE_OK(off, 0x1000u))
        return -8;
    f = irq_save();
    audio_silence();
    rc = FL_FAR(fl_erase4k_ram)(off, &took);
    irq_restore(f);
    return rc;
}
static int st_prog(uint32_t off, const void *src, uint32_t n)
{
    if (!FL_STORE_OK(off, n))
        return -8;
    return fl_write(off, src, n);
}
static int ts_read(uint32_t off, void *dst, uint32_t n) { return flash_ok ? st_read(off, dst, n) : -1; }
static int ts_erase(uint32_t off) { return flash_ok ? st_erase(off) : -1; }
static int ts_prog(uint32_t off, const void *src, uint32_t n) { return flash_ok ? st_prog(off, src, n) : -1; }
#include "tk_store.c"

/* ---------------------------------------------------------------- the update entry (Felucca's ota.c) */
#include "ota.c"
static uint32_t ota_now_ms(void) { return fm1_ms; }
static void ota_idle(void) { fm1_wdt_feed(); }
static int ota_in_area(uint32_t off, uint32_t n) { return FL_IN(off, n, OTA_AREA, OTA_AREA + OTA_AREA_LEN); }
static int ota_erase(uint32_t off)
{
    uint32_t took;
    if (!ota_in_area(off, 0x1000u) || (off & 0xFFFu))
        return -8;
    audio_silence();
    return fl_erase4k(off, &took);
}
static int ota_prog(uint32_t off, const void *p, uint32_t n)
{
    if (!ota_in_area(off, n))
        return -8;
    return fl_write(off, p, n);
}
static int ota_fread(uint32_t off, void *p, uint32_t n) { return st_read(off, p, n); }
static void ota_show(uint32_t step, int32_t code)
{
    static const char *const STEP[] = {"", "PACKAGE", "CHECK HEAD", "LOADER", "CONFIRM", "RESTART"};
    lcd_fill(0, 0, 240, 240, C_BG);
    draw_text_box(0, 92, 240, &FONT_S, "UPDATE", C_INK, 1);
    draw_text_box(0, 124, 240, &FONT_S, step < 9u ? STEP[step < 6u ? step : 0] : code == 1 ? "DRY RUN OK" : "FAILED",
                  C_INK, 1);
    if (step >= 9u)
        fm1_delay_ms(1500);
}
static void ota_commit(const uint8_t *parm)
{
    bootguard.pending = 0;
    usb_detach();
    fm1_delay_ms(30);
    fm1_enter_update(parm);
}

/* ---------------------------------------------------------------- the platform the panel code uses */
static uint32_t plat_btn_edges(uint32_t *released) { return fm1_input_edges(released); }
static uint32_t plat_btn_down(void) { return fm1_in.buttons; }
static uint32_t plat_note_edges(void) { return fm1_input_note_edges(); }
static int32_t plat_enc(uint32_t e) { return enc_take(e); }
static void plat_led(uint32_t id, int on) { fm1_led_key(id, on); }
static uint32_t plat_ms(void) { return fm1_ms; }
static uint32_t plat_lock(void) { return irq_save(); }
static void plat_unlock(uint32_t f) { irq_restore(f); }
static int plat_playing_save_ok(void) { return !sq.playing; }   /* a flash erase stops the audio for ~50 ms */
static volatile uint32_t audio_s, in_audio;
/* the tuner's clock: TIMER4's 24 MHz; a sample's time from where the audio is now (the half being played is the
 * one before the half last rendered) */
static uint32_t tt_plat_now(void) { return fm1_ticks(); }
static uint32_t tt_plat_ticks_of_sample(uint32_t s)
{
    int32_t ahead = (int32_t)(s - (audio_s - HALF_FRAMES));
    return fm1_ticks() + (uint32_t)((int64_t)ahead * 24000000 / 44100);
}
static void plat_tune_view(uint32_t lane, uint32_t *note, uint32_t *seq, uint32_t *t_on)
{
    *note = sq.held[lane][1] ? 0u : sq.held[lane][0];   /* (a chord is two pitches: not measured) */
    *seq = sq.mel_n[lane];
    *t_on = sq.mel_t[lane];
}
/* a flash page write keeps interrupts off up to 3 ms: start it just after an audio block, so the next one (5.8 ms
 * away) is never late */
static void plat_flash_sync(void)
{
    uint32_t a = audio_s, t0 = fm1_ms;
    while (audio_s == a && fm1_ms - t0 < 20u)
        ;
}
/* REC: the keys as they are, and when one closed in terms of what was sounding then. When the audio interrupt runs, the
 * half after the one it renders starts to play: samples audio_s - 2 halves (after its count goes up) */
static volatile uint32_t audio_tk;                  /* TIMER4 at the last audio block */
static uint32_t plat_notes_down(void) { return fm1_in.notes; }
static uint32_t plat_q8_at(uint32_t ticks)
{
    uint32_t f = irq_save(), s = audio_s, tk = audio_tk;
    irq_restore(f);
    return (s - 2u * HALF_FRAMES - MO_LAT) * 256u + (uint32_t)((int64_t)(int32_t)(ticks - tk) * 44100 * 256 / 24000000);
}
static uint32_t plat_key_q8(uint32_t k) { return plat_q8_at(fm1_in.note_t0[k]); }
static uint32_t plat_now_q8(void) { return plat_q8_at(fm1_ticks()); }
static int plat_lcd_busy(void) { return lcd_busy && !(FM1_LCD_SPI_CON & 0x8000u); }
#define TK_NOINIT __attribute__((section(".noinit")))   /* the rescue copy: a reset leaves it */
#include "tk_tune.c"
#include "tk_ui.c"

/* ---------------------------------------------------------------- audio: the MIDI signal and the sequencer */
void fm1_alnk0_irq(void)
{
    uint8_t p;
    in_audio = 1;
    p = fm1_audio_pending();
    fm1_audio_ack_aux(p);
    if (p & FM1_AUDIO_HALF) {
        int32_t *o = &abuf[fm1_audio_free_half() * HALF_WORDS];
        sq_block(audio_s, HALF_FRAMES);             /* what is due in this half -> the MIDI queue (and USB) */
        mo_render(o, HALF_FRAMES, audio_s);         /* the jack's MIDI line */
        audio_s += HALF_FRAMES;
        audio_tk = fm1_ticks();
        fm1_audio_ack_half();
    }
    in_audio = 0;
}
extern void isr_alnk0(void);

/* ---------------------------------------------------------------- TIMER5: keys, knobs, ms, USB */
void fm1_timer5_irq(void)
{
    static uint32_t sub, owed, last, acc;
    uint32_t t0 = fm1_ticks();
    fm1_timer5_ack();
    fm1_input_tick();
    tt_sample(fm1_midi_pin(), t0);                  /* the tuner: the synth's audio on MIDI IN */
    if (!fm1__tick_col)
        enc_frame();                                /* a scan frame done: the knobs (enc.c) */
    acc += t0 - last;
    last = t0;
    while (acc >= 1000u * FM1_TICKS_PER_US) {
        acc -= 1000u * FM1_TICKS_PER_US;
        fm1_ms++;
    }
    if (sub % 5u == 0u)
        owed |= 1u;                                 /* 2 kHz: all USB traffic here, never nested in the audio */
    if (++sub == 10u)
        sub = 0;
    if (in_audio)
        return;
    if (owed)
        usb_poll();
    owed = 0;
}
extern void isr_timer5(void);

/* ---------------------------------------------------------------- boot, main loop */
static void takt_boot_screen(void)
{
    lcd_fill(0, 0, 240, 240, C_BG);
    draw_text_box(0, 80, 240, &FONT_L, "TAKT", C_INK, 1);
    draw_text_box(0, 130, 240, &FONT_S, "MIDI SEQUENCER " TAKT_VERSION, C_INK, 1);
    draw_text_box(0, 150, 240, &FONT_S, "DRM1 + T-8 + NYX", C_INK, 1);
}

static void takt_main(void)
{
    uint32_t f;
    f = irq_save();
    flash_ok = FL_JEDEC_OK(FL_FAR(fl_jedec_ram)());
    irq_restore(f);
    if (flash_ok)
        ota_boot_cleanup();
    theme_set(THEME_TAG | 0u);
    C_BG = 0;                                       /* the boot screen as the instrument's: white on black */
    C_INK = RGB(236, 236, 228);
    lcd_init();
    takt_boot_screen();
    fm1_input_init();
    fm1_midi_pin_init();
    mo_init();
    ui_ask = 1;                                     /* GEN or REC (unless a set goes on after a crash) */
    ui_init(fm1_ticks());
    audio_silence();
    fm1_audio_init(abuf, HALF_WORDS, isr_alnk0, 3);
    usb_start();
    fm1_timer5_start(isr_timer5, 4);
    fm1_guard_lock_top();
    fm1_irq_enable_all();
    if (!sq.req_start)
        fm1_delay_ms(700);                          /* (a set going on after a crash: no boot screen pause) */
    lcd_fill(0, 0, 240, 240, C_BG);
    ui.dirty = 1;
    for (;;) {
        uint32_t m = fm1_ms;
        fm1_wdt_feed();
        usb_retry(fm1_ms);
        if (fm1_ms > 30000u && bootguard.pending)  /* a crash or hang in the first 30 s counts as a failed boot */
            bootguard.pending = bootguard.failed = 0;
        mi_r = mi_w;                                /* USB MIDI in: nothing to play (SysEx is taken by usb_app.c) */
        midi_in_overflow = 0;
        {   /* OCT- + OCT+ held 5 s: UBOOT (the official updater) */
            static uint32_t t0;
            if ((fm1_in.buttons & 3u) != 3u)
                t0 = fm1_ms;
            else if (fm1_ms - t0 > 5000u) {
                fm1_audio_stop();
                ui_rescue_disarm();                 /* (the updater is no crash: nothing to go on with) */
                lcd_fill(0, 0, 240, 240, C_BLACK);
                draw_text_box(0, 110, 240, &FONT_S, "UBOOT", C_WHITE, 1);
                usb_detach();
                fm1_delay_ms(30);
                bootguard.pending = 0;
                fm1_enter_uboot();
            }
        }
        ota_service();
        if (usb.ota_req) {                          /* an update from the web installer */
            usb.ota_req = 0;
            sq.req_stop = 1;
            ui_rescue_disarm();                     /* an update is no crash */
            fm1_delay_ms(20);
            if (flash_ok)
                ota_session();
            lcd_fill(0, 0, 240, 240, C_BG);
            ui.dirty = 1;
        }
        if (usb.uboot_req) {
            fm1_audio_stop();
            usb_detach();
            fm1_delay_ms(30);
            bootguard.pending = 0;
            fm1_enter_uboot();
        }
        ui_input();
        ui_leds();
        ui_draw();
        while (fm1_ms - m < 16u) {
            ui_input();
            ota_service();
        }
    }
}

void fm1_cstart(void)
{
    extern uint32_t _data_start[], _data_end[], _data_load[], _bss_start[], _bss_end[];
    extern uint32_t _pool_start[], _pool_end[], _rt_start[], _rt_end[], _rt_load[];
    uint32_t *s, *d, p3, src, wdt;
    fm1_time_init();
    fm1_reset_reason();
    p3 = fm1_boot.p3_rst;
    src = fm1_boot.rst_src;
    wdt = fm1_boot.wdt_con;
    fm1_wdt_arm(0x0D);
    if (bootguard.magic != BOOTGUARD_MAGIC) {
        bootguard.magic = BOOTGUARD_MAGIC;
        bootguard.failed = 0;
        bootguard.pending = 0;
    }
    if (bootguard.pending)
        bootguard.failed++;
    bootguard.pending = 1;
    if (bootguard.failed >= 2u) {                  /* two boots that never got going: the official updater */
        bootguard.failed = bootguard.pending = 0;
        fm1_enter_uboot();
    }
    fm1_irq_init();
    for (d = _bss_start; d < _bss_end; d++)
        *d = 0;
    for (d = _pool_start; d < _pool_end; d++)
        *d = 0;
    for (s = _data_load, d = _data_start; d < _data_end; s++, d++)
        *d = *s;
    for (s = _rt_load, d = _rt_start; d < _rt_end; s++, d++)
        *d = *s;
    fm1_mailbox_clear();
    fm1_guard_enable(FM1_GUARD_STACK | FM1_GUARD_WRITE | FM1_GUARD_BUS | FM1_GUARD_PC);
    fm1_boot.p3_rst = (uint8_t)p3;
    fm1_boot.rst_src = src;
    fm1_boot.wdt_con = (uint8_t)wdt;
    takt_main();
    for (;;)
        ;
}

/* a fatal exception (fm1_vec.S): the screen says so, then a reboot */
static void fm1_fault(const fm1_crash_t *c)
{
    (void)c;
    fm1_audio_stop();
    lcd_fill(0, 0, 240, 240, RGB(160, 0, 0));
    draw_text_box(0, 100, 240, &FONT_S, "TAKT CRASH", C_WHITE, 1);
    fm1_delay_ms(ui_rescue.armed ? 300u : 3000u);  /* a set playing: back at once, it goes on from the next bar */
    fm1_reboot();
}
