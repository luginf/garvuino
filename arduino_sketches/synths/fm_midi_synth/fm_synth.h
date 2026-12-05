/*
 * fm_synth.h - 4 voice, 2 operator FM synth engine (modulator -> carrier, with
 * modulator feedback), in the spirit of the OPL / YM2413 "cheap FM" sounds.
 *
 * The modulation index follows the note amplitude, so the sound brightens at
 * the attack and mellows during the decay, like a real FM instrument.
 *
 *   fm_index    modulation depth 0..255      fm_ratio  modulator/carrier ratio, Q4 (16 = 1:1)
 *   fm_fb       modulator feedback 0..255    fm_patch  5 presets (ratio / index / feedback)
 */
#ifndef FM_SYNTH_H
#define FM_SYNTH_H

#include "dsp_common.h"

#define FM_VOICES 4

struct FmPatch { uint8_t ratio, index, fb; };
static const FmPatch fm_patches[5] = {
  { 56, 170,   0 },     // 0 bell      3.5 : 1
  { 16,  90,   0 },     // 1 e-piano   1 : 1
  {  8, 120,  50 },     // 2 bass      0.5 : 1 with feedback
  { 16, 140,  70 },     // 3 brass     1 : 1 with feedback
  { 23, 200,   0 },     // 4 metallic  1.41 : 1
};

static u24      fm_pc[FM_VOICES], fm_pm[FM_VOICES], fm_incc[FM_VOICES], fm_incm[FM_VOICES];
static uint8_t  fm_amp_tgt[FM_VOICES], fm_amp[FM_VOICES], fm_ctr;
static int8_t   fm_last[FM_VOICES];
static uint8_t  fm_idx[FM_VOICES], fm_fbv[FM_VOICES];     // per voice index / feedback (from its patch)
static uint8_t  fm_index_scale = 128;                     // 128 = patch default, 255 = x2
static uint8_t  fm_ratio_mul = 16;                        // modulator ratio multiplier, Q4 (16 = patch ratio)
static uint8_t  fm_fb_add;

static void fm_voice(uint8_t v, uint8_t on, uint32_t f16, uint8_t amp, uint8_t patch)
{
  if (!on) { GARV_ATOMIC_BEGIN fm_amp_tgt[v] = 0; GARV_ATOMIC_END return; }
  const FmPatch *p = &fm_patches[patch % 5];
  uint32_t ic = dsp_inc(f16);
  uint16_t ratio = ((uint16_t)p->ratio * fm_ratio_mul) >> 4;
  uint32_t im = (ic >> 4) * ratio;
  uint16_t idx = ((uint16_t)p->index * fm_index_scale) >> 7;
  if (idx > 255) idx = 255;
  uint16_t fb = (uint16_t)p->fb + fm_fb_add;
  if (fb > 255) fb = 255;
  GARV_ATOMIC_BEGIN
  fm_incc[v] = ic; fm_incm[v] = im; fm_amp_tgt[v] = amp; fm_idx[v] = idx; fm_fbv[v] = fb;
  GARV_ATOMIC_END
}

DSP_FAST_BEGIN
static inline uint8_t fm_sample()
{
  if (!(++fm_ctr & 15))
    for (uint8_t v = 0; v < FM_VOICES; v++) fm_amp[v] = dsp_smooth8(fm_amp[v], fm_amp_tgt[v]);
  int16_t mix = 0;
  for (uint8_t v = 0; v < FM_VOICES; v++) {
    uint8_t a = fm_amp[v];
    fm_pm[v] += fm_incm[v]; U24_FIX(fm_pm[v]);
    fm_pc[v] += fm_incc[v]; U24_FIX(fm_pc[v]);
    uint8_t mi = (uint8_t)(fm_pm[v] >> 16) + (uint8_t)(((int16_t)fm_last[v] * fm_fbv[v]) >> 9);
    int8_t m = dsp_sine(mi);
    fm_last[v] = m;
    uint8_t depth = (uint8_t)(((uint16_t)fm_idx[v] * a) >> 8);   // index follows the amplitude
    int16_t off = ((int16_t)m * depth) >> 6;
    int8_t c = dsp_sine((uint8_t)((uint8_t)(fm_pc[v] >> 16) + off));
    mix += ((int16_t)c * a) >> 9;
  }
  int16_t out = 128 + mix;
  if (out < 0) out = 0;
  if (out > 255) out = 255;
  return (uint8_t)out;
}
DSP_FAST_END

#ifndef GARV_HOST
ISR(TIMER2_COMPA_vect) { OCR1A = fm_sample(); }
static void fm_begin() { audio_pwm_begin(); }
#else
static void fm_begin() {  }
#endif

#endif
