/*
 * sub_synth.h - paraphonic subtractive synth engine: 3 voices of two detuned
 * oscillators (sawtooth + sawtooth/pulse) through ONE shared resonant low pass
 * filter with its own decay envelope (retriggered by every note), like a
 * string machine / Juno in paraphonic mode.
 *
 * Parameters (all 0..255, a sketch maps pots / MIDI CC on them):
 *   sub_cut     base cutoff           sub_res     resonance
 *   sub_envamt  filter envelope depth sub_fdecay  filter envelope decay (0 fast .. 255 slow)
 *   sub_detune  osc 2 detune          sub_pw      pulse width of osc 2
 *   sub_wave2   0 = osc 2 is a saw, 1 = osc 2 is a pulse
 */
#ifndef SUB_SYNTH_H
#define SUB_SYNTH_H

#ifndef AUDIO_OCR
#define AUDIO_OCR 167              // 11905 Hz: with the filter, 15.6 kHz does not fit in the CPU budget
#endif
#include "dsp_common.h"
#include <math.h>

#define SUB_VOICES 3

static u24      sub_ph1[SUB_VOICES], sub_ph2[SUB_VOICES], sub_inc1[SUB_VOICES], sub_inc2[SUB_VOICES];
static uint8_t  sub_amp_tgt[SUB_VOICES], sub_amp[SUB_VOICES], sub_ctr;
static uint8_t  sub_cut = 90, sub_res = 80, sub_envamt = 150, sub_fdecay = 100;
static uint8_t  sub_detune = 60, sub_pw = 128, sub_wave2 = 1;
static uint8_t  sub_fenv;                         // filter envelope 0..255
static int16_t  sub_lp, sub_bp;
static uint16_t sub_f_q12 = 800, sub_q_q12 = 3000;

static void sub_voice(uint8_t v, uint8_t on, uint32_t f16, uint8_t amp)
{
  if (!on) { GARV_ATOMIC_BEGIN sub_amp_tgt[v] = 0; GARV_ATOMIC_END return; }
  uint32_t i1 = dsp_inc(f16);
  uint32_t i2 = i1 + (i1 >> 13) * sub_detune;      // up to +3 %
  GARV_ATOMIC_BEGIN sub_inc1[v] = i1; sub_inc2[v] = i2; sub_amp_tgt[v] = amp; GARV_ATOMIC_END
}

static void sub_trigger() { sub_fenv = 255; }

// call every 10 ms: filter envelope and cutoff / resonance mapping
static void sub_update()
{
  uint16_t dec = 1 + (sub_fdecay >> 5);              // decay per tick shift-ish
  uint16_t drop = ((uint16_t)sub_fenv * (9 - (sub_fdecay >> 5))) >> 6;   // fast .. slow
  if (!drop) drop = (sub_fenv && dec) ? 1 : 0;
  sub_fenv = (sub_fenv > drop) ? sub_fenv - drop : 0;
  int16_t c = sub_cut + (((int16_t)sub_fenv * sub_envamt) >> 8);
  if (c > 255) c = 255;
  float hz = 40.0 * pow(2.0, c / 255.0 * 5.5);        // 40 Hz .. 1.8 kHz
  uint32_t f = (uint32_t)(6.2832 * 4096.0 * hz / AUDIO_RATE);
  if (f > 3900) f = 3900;                   // the filter is unstable above ~1.05 (cutoff ~ 1.8 kHz at 11.9 kHz)
  uint16_t q = 5700 - 21 * (uint16_t)sub_res;
  GARV_ATOMIC_BEGIN sub_f_q12 = f; sub_q_q12 = q; GARV_ATOMIC_END
}

DSP_FAST_BEGIN
static inline uint8_t sub_sample()
{
  if (!(++sub_ctr & 15))
    for (uint8_t v = 0; v < SUB_VOICES; v++) sub_amp[v] = dsp_smooth8(sub_amp[v], sub_amp_tgt[v]);
  int16_t mix = 0;
  for (uint8_t v = 0; v < SUB_VOICES; v++) {
    uint8_t a = sub_amp[v];
    sub_ph1[v] += sub_inc1[v]; U24_FIX(sub_ph1[v]);
    sub_ph2[v] += sub_inc2[v]; U24_FIX(sub_ph2[v]);
    int8_t o1 = (uint8_t)(sub_ph1[v] >> 16) - 128;
    uint8_t h2 = sub_ph2[v] >> 16;
    int8_t o2 = sub_wave2 ? ((h2 < sub_pw) ? 127 : -128) : (int8_t)(h2 - 128);
    int8_t o = (int8_t)(((int16_t)o1 + o2) >> 1);
    mix += ((int16_t)o * a) >> 8;
  }
  int16_t in = mix << 2;
  int16_t hp = in - sub_lp - (int16_t)(((int32_t)sub_q_q12 * sub_bp) >> 12);
  sub_bp += (int16_t)(((int32_t)sub_f_q12 * hp) >> 12);
  sub_lp += (int16_t)(((int32_t)sub_f_q12 * sub_bp) >> 12);
  if (sub_bp > 12000) sub_bp = 12000; else if (sub_bp < -12000) sub_bp = -12000;
  if (sub_lp > 12000) sub_lp = 12000; else if (sub_lp < -12000) sub_lp = -12000;
  int16_t out = 128 + (sub_lp >> 3);
  if (out < 0) out = 0;
  if (out > 255) out = 255;
  return (uint8_t)out;
}
DSP_FAST_END

#ifndef GARV_HOST
ISR(TIMER2_COMPA_vect) { OCR1A = sub_sample(); }
static void sub_begin() { audio_pwm_begin(); }
#else
static void sub_begin() {  }
#endif

#endif
