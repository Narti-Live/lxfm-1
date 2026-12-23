/* CHORDWAVE 2 for the Korg NTS-1 (mk1): logue SDK wrapper around chordwave_core.h */
#include "userosc.h"

#define CW_W0(note, fine) osc_w0f_for_note((uint8_t)(note), (uint8_t)(fine))
#include "chordwave_core.h"

static cw_t s_cw;
static float s_buf[64];
static uint16_t s_pitch;

void OSC_INIT(uint32_t platform, uint32_t api)
{
  (void)platform; (void)api;
  cw_init(&s_cw);
}

void OSC_CYCLE(const user_osc_param_t * const params, int32_t *yn, const uint32_t frames)
{
  uint32_t done = 0;
  s_pitch = params->pitch;
  while (done < frames) {
    uint32_t n = frames - done, i;
    if (n > 64) n = 64;
    cw_render(&s_cw, s_pitch >> 8, s_pitch & 0xFF, 0.f, s_buf, (int)n);
    for (i = 0; i < n; i++) yn[done + i] = f32_to_q31(s_buf[i]);
    done += n;
  }
}

void OSC_NOTEON(const user_osc_param_t * const params)
{
  cw_note_on(&s_cw, params->pitch >> 8, params->pitch & 0xFF);
}

void OSC_NOTEOFF(const user_osc_param_t * const params)
{
  (void)params;
  cw_note_off(&s_cw);
}

void OSC_PARAM(uint16_t index, uint16_t value)
{
  switch (index) {
  case k_user_osc_param_id1: s_cw.sound_p = value > CW_NT ? CW_NT : value; break;            /* 0 AUTO */
  case k_user_osc_param_id2: s_cw.chord_p = value > CW_CHORDS ? CW_CHORDS : value; break;    /* 0 AUTO */
  case k_user_osc_param_id3: s_cw.voicing_p = value > CW_VOICINGS ? CW_VOICINGS : value; break;
  case k_user_osc_param_id4: s_cw.chorus_p = ((int)value - 100) * 0.01f; break;              /* bipolar: 0..200 */
  case k_user_osc_param_id5: s_cw.sub_p = ((int)value - 100) * 0.01f; break;
  case k_user_osc_param_id6: s_cw.motion = ((int)value - 100) * 0.01f; break;
  case k_user_osc_param_shape: s_cw.wave = param_val_to_f32(value); break;
  case k_user_osc_param_shiftshape: cw_alt(&s_cw, value > 1023 ? 1023 : value); break;
  default: break;
  }
}
