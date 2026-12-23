/* SPDX-License-Identifier: GPL-3.0-only
 * The web page's NTS-1: the real CHORDWAVE 5, compiled for the browser. */
#include <stdint.h>
static float rate = 48000.f;
static float w0(int n, int f)
{
    static const float W[12] = {8.1757989f, 8.6619572f, 9.1770240f, 9.7227182f, 10.3008612f, 10.9133822f, 11.5623257f,
                                12.2498574f, 12.9782718f, 13.75f, 14.5676175f, 15.4338532f};
    return W[n % 12] * (float)(1 << (n / 12)) / rate * (1.f + (float)f * (.0595f / 256.f));
}
#define CW_W0(n, f) w0(n, f)
#include "../../nts1/chordwave/chordwave_core.h"
#define EXPORT __attribute__((visibility("default")))
static cw_t c;
static int note = 60;
static float buf[4096];
void *memset(void *d, int v, unsigned long n) { uint8_t *p = d; while (n--) *p++ = (uint8_t)v; return d; }
EXPORT void osc_boot(float r) { rate = r; cw_init(&c); }
EXPORT float * osc_buf(void) { return buf; }
EXPORT void osc_render(int at, int n) { cw_render(&c, note, 0, 0.f, buf + at, n); }
EXPORT void osc_on(int n) { note = n; cw_note_on(&c, n, 0); }
EXPORT void osc_off(int n) { if (n == note) cw_note_off(&c); }
EXPORT void osc_alt(int v) { cw_alt(&c, (uint32_t)((v << 3) | (v >> 4))); }
EXPORT void osc_knob(int k, float v) { if (k) c.envk = v; else c.wave = v; }
EXPORT void osc_sound(int i) { c.sound_p = i; }      /* 0 AUTO: TAKT's */
EXPORT void osc_chord(int i) { c.chord_p = i; }
EXPORT int osc_now(int what) { return what ? cw_chord_now(&c) : (int)((c.x_s + .5f) * (1.f / 3.f)); }   /* the family it is in */
EXPORT void osc_eq(float v) { c.eq_p = v; }
EXPORT float osc_duck(void) { return c.dk; }
EXPORT void osc_keys(int mask) { c.mask = (uint32_t)mask; c.have = 15u; }   /* the FM-1's scale, for the keys before PLAY */
