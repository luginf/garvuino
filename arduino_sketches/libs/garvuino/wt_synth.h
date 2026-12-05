/*
 * wt_synth.h - 4 voice wavetable synth engine: two detuned oscillators per
 * voice read a 256 sample table that is morphed between sine, triangle,
 * sawtooth and square (wt_morph 0..255), followed by a one pole low pass.
 *
 *   wt_morph    waveform  (0 sine .. 85 triangle .. 170 saw .. 255 square)
 *   wt_detune   second oscillator detune (0..255, up to +3 %)
 *   wt_tone     low pass (255 = open)
 * wt_build() rebuilds the table after wt_morph changed (takes ~1 ms, call it
 * from loop(), not from the interrupt).
 */
#ifndef WT_SYNTH_H
#define WT_SYNTH_H

#include "dsp_common.h"

#define WT_VOICES 4

static int8_t   wt_table[256];
static uint8_t  wt_morph = 40, wt_detune = 40, wt_tone = 255, wt_built = 255;
static u24      wt_ph1[WT_VOICES], wt_ph2[WT_VOICES], wt_inc1[WT_VOICES], wt_inc2[WT_VOICES];
static uint8_t  wt_amp_tgt[WT_VOICES], wt_amp[WT_VOICES], wt_ctr;
static int16_t  wt_lp;

static void wt_build()
{
  uint8_t m = wt_morph;
  uint8_t seg = m / 86;                      // 0: sine>tri  1: tri>saw  2: saw>square
  uint8_t k = (uint8_t)((uint16_t)(m - seg * 86) * 255 / 85);
  for (uint16_t i = 0; i < 256; i++) {
    int16_t sine = dsp_sine(i);
    int16_t t = (int16_t)i;                  // triangle, same phase as the sine
    int16_t tri = (t < 64) ? t * 2 : (t < 192) ? 127 - (t - 64) * 2 : (t - 192) * 2 - 127;
    int16_t saw = (int16_t)i - 128;
    int16_t sq = (i < 128) ? 127 : -127;
    int16_t a, b;
    if (seg == 0)      { a = sine; b = tri; }
    else if (seg == 1) { a = tri;  b = saw; }
    else               { a = saw;  b = sq; }
    wt_table[i] = (int8_t)((a * (255 - k) + b * k) / 255);
  }
  wt_built = m;
}

static void wt_voice(uint8_t v, uint8_t on, uint32_t f16, uint8_t amp)
{
  if (!on) { GARV_ATOMIC_BEGIN wt_amp_tgt[v] = 0; GARV_ATOMIC_END return; }
  uint32_t i1 = dsp_inc(f16);
  uint32_t i2 = i1 + (i1 >> 13) * wt_detune;
  GARV_ATOMIC_BEGIN wt_inc1[v] = i1; wt_inc2[v] = i2; wt_amp_tgt[v] = amp; GARV_ATOMIC_END
}

DSP_FAST_BEGIN
static inline uint8_t wt_sample()
{
  if (!(++wt_ctr & 15))
    for (uint8_t v = 0; v < WT_VOICES; v++) wt_amp[v] = dsp_smooth8(wt_amp[v], wt_amp_tgt[v]);
  int16_t mix = 0;
  for (uint8_t v = 0; v < WT_VOICES; v++) {
    wt_ph1[v] += wt_inc1[v]; U24_FIX(wt_ph1[v]);
    wt_ph2[v] += wt_inc2[v]; U24_FIX(wt_ph2[v]);
    int8_t s = (int8_t)(((int16_t)wt_table[(uint8_t)(wt_ph1[v] >> 16)] + wt_table[(uint8_t)(wt_ph2[v] >> 16)]) >> 1);
    mix += ((int16_t)s * wt_amp[v]) >> 9;
  }
  wt_lp += (int16_t)(((int32_t)(mix - wt_lp) * (wt_tone + 1)) >> 8);
  int16_t out = 128 + wt_lp;
  if (out < 0) out = 0;
  if (out > 255) out = 255;
  return (uint8_t)out;
}
DSP_FAST_END

#ifndef GARV_HOST
ISR(TIMER2_COMPA_vect) { OCR1A = wt_sample(); }
static void wt_begin() { wt_build(); audio_pwm_begin(); }
#else
static void wt_begin() { wt_build(); }
#endif

#endif
