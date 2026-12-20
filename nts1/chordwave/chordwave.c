/* CHORDWAVE for the Korg NTS-1 (mk1): logue SDK wrapper around chordwave_core.h */
#include "userosc.h"

#define CW_W0(note, fine) osc_w0f_for_note((uint8_t)(note), (uint8_t)(fine))
#include "chordwave_core.h"

static cw_t s_cw;
static float s_buf[64];

void OSC_INIT(uint32_t platform, uint32_t api)
{
  (void)platform; (void)api;
  cw_init(&s_cw);
  cw_set_sweep_time(&s_cw, 0.3f);
}

void OSC_CYCLE(const user_osc_param_t * const params, int32_t *yn, const uint32_t frames)
{
  const int note = params->pitch >> 8, fine = params->pitch & 0xFF;
  const float lfo = q31_to_f32(params->shape_lfo);
  uint32_t done = 0;
  while (done < frames) {
    uint32_t n = frames - done, i;
    if (n > 64) n = 64;
    cw_render(&s_cw, note, fine, lfo, s_buf, (int)n);
    for (i = 0; i < n; i++) yn[done + i] = f32_to_q31(s_buf[i]);
    done += n;
  }
}

void OSC_NOTEON(const user_osc_param_t * const params)
{
  (void)params;
  cw_note_on(&s_cw);
}

void OSC_NOTEOFF(const user_osc_param_t * const params)
{
  (void)params;
}

void OSC_PARAM(uint16_t index, uint16_t value)
{
  switch (index) {
  case k_user_osc_param_id1: s_cw.table = value % CW_NT; break;
  case k_user_osc_param_id2: s_cw.voicing = value % CW_VOICINGS; break;
  case k_user_osc_param_id3: s_cw.detune = clip01f(value * 0.01f); break;
  case k_user_osc_param_id4: s_cw.sweep = ((int)value - 100) * 0.01f; break;   /* bipolar: 0..200 */
  case k_user_osc_param_id5: cw_set_sweep_time(&s_cw, clip01f(value * 0.01f)); break;
  case k_user_osc_param_id6: s_cw.grit = value % CW_GRITS; break;
  case k_user_osc_param_shape: s_cw.shape = param_val_to_f32(value); break;
  case k_user_osc_param_shiftshape: s_cw.chord = cw_chord_of(value); break;
  default: break;
  }
}
