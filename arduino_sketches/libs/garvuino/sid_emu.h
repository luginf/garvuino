/*
 * sid_emu.h - MOS 6581 (C64 SID) style emulator, register compatible
 *
 *   3 voices: triangle / sawtooth / pulse / noise (combined waveforms are ANDed,
 *   not the real analog mess), hardware ADSR with the SID rate tables and the
 *   exponential decay, ring modulation, oscillator sync, and the 12 dB/octave
 *   state variable filter (low / band / high pass, resonance, voice routing).
 *   Registers: sid_write(0..24, value) as on the real chip:
 *     voice n (n*7): 0/1 freq lo/hi, 2/3 pulse width lo/hi (12 bit), 4 control
 *        (bit0 gate, 1 sync, 2 ring, 3 test, 4 tri, 5 saw, 6 pulse, 7 noise), 5 AD, 6 SR
 *     21/22 filter cutoff (3 + 8 bits), 23 resonance (hi nibble) + routing (bits 0-2),
 *     24 volume (low nibble) + mode (bit4 LP, 5 BP, 6 HP, 7 voice 3 off)
 *
 * Differences with the real chip: 11.9 kHz sample rate, the filter cutoff is
 * capped at about 1.8 kHz, 16 bit noise register, no analog waveform quirks.
 * Output: mono PWM on D9. The SID clock is the PAL one (985248 Hz).
 */
#ifndef SID_EMU_H
#define SID_EMU_H

#ifndef AUDIO_OCR
#define AUDIO_OCR 167              // 11905 Hz: with the filter, 15.6 kHz does not fit in the CPU budget
#endif
#include "dsp_common.h"            // u24, -O3 helpers

#ifdef GARV_HOST
#define SID_PROGMEM
#define sid_rd16(p) (*(p))
#else
#define SID_PROGMEM PROGMEM
#define sid_rd16(p) pgm_read_word(p)
#endif

#ifndef SID_CLOCK
#define SID_CLOCK 985248UL
#endif

// attack time of 0..255 in ms, decay/release times are 3x that
static const uint16_t sid_attack_ms[16] SID_PROGMEM =
  {2, 8, 16, 24, 38, 56, 68, 80, 100, 250, 500, 800, 1000, 3000, 5000, 8000};

struct SidVoice {
  u24      ph, inc;
  uint16_t pw;              // 12 bit
  uint8_t  ctrl, ad, sr;
  uint8_t  state;           // 0 attack, 1 decay, 2 sustain, 3 release
  uint32_t env;             // Q24, 0..255<<24
  uint32_t atk_inc, dec_inc, rel_inc;
  uint16_t lfsr;
  uint8_t  prev_msb;        // for sync / ring of the next voice
  uint8_t  wrapped;
};
static SidVoice sid_v[3];
static uint8_t  sid_reg[25];
static int16_t  sid_lp, sid_bp;
static uint16_t sid_f_q12, sid_q_q12 = 4096;
static uint8_t  sid_vol = 15, sid_mode, sid_route;

static uint32_t sid_rate_inc(uint16_t ms, uint8_t mult)     // Q24 step per sample for a 255 sweep
{
  uint32_t samples = ((uint32_t)ms * mult * AUDIO_RATE) / 1000UL;
  if (samples < 4) samples = 4;
  return 0xFF000000UL / (samples / 4);              // the envelope runs every 4th sample
}

static void sid_update_env(uint8_t n)
{
  SidVoice *v = &sid_v[n];
  v->atk_inc = sid_rate_inc(sid_rd16(&sid_attack_ms[v->ad >> 4]), 1);
  v->dec_inc = sid_rate_inc(sid_rd16(&sid_attack_ms[v->ad & 15]), 3);
  v->rel_inc = sid_rate_inc(sid_rd16(&sid_attack_ms[v->sr & 15]), 3);
}

static void sid_update_filter()
{
  uint16_t fc = ((uint16_t)sid_reg[22] << 3) | (sid_reg[21] & 7);     // 0..2047
  uint32_t hz = 30UL + (uint32_t)fc * 3 / 2;                          // ~30 Hz .. 2.6 kHz
  uint32_t f = (uint32_t)(6.2832 * 4096.0 * hz) / AUDIO_RATE;         // 2 pi f / fs, Q12
  if (f > 3900) f = 3900;                   // the filter is unstable above ~1.05 (cutoff ~ 1.8 kHz at 11.9 kHz)
  uint8_t res = sid_reg[23] >> 4;
  GARV_ATOMIC_BEGIN
  sid_f_q12 = f;
  sid_q_q12 = 5734 - 340 * (uint16_t)res;               // damping 1.4 (no resonance) .. 0.15
  GARV_ATOMIC_END
}

static void sid_write(uint8_t r, uint8_t val)
{
  if (r > 24) return;
  sid_reg[r] = val;
  if (r < 21) {
    uint8_t n = r / 7, k = r % 7;
    SidVoice *v = &sid_v[n];
    switch (k) {
      case 0: case 1: {
        uint16_t fn = sid_reg[n * 7] | ((uint16_t)sid_reg[n * 7 + 1] << 8);
        // 24 bit phase: inc = fn * clock / rate  (Q8 constant for precision)
        uint32_t i = ((uint32_t)fn * (uint32_t)(((uint64_t)SID_CLOCK * 256) / AUDIO_RATE)) >> 8;
        GARV_ATOMIC_BEGIN v->inc = i; GARV_ATOMIC_END
        break; }
      case 2: case 3: {
        uint16_t pw = (sid_reg[n * 7 + 2] | ((uint16_t)sid_reg[n * 7 + 3] << 8)) & 0xFFF;
        GARV_ATOMIC_BEGIN v->pw = pw; GARV_ATOMIC_END
        break; }
      case 4: {
        uint8_t old = v->ctrl;
        GARV_ATOMIC_BEGIN
        v->ctrl = val;
        if ((val & 1) && !(old & 1)) v->state = 0;          // gate on: attack
        if (!(val & 1) && (old & 1)) v->state = 3;          // gate off: release
        if (val & 8) { v->ph = 0; }
        GARV_ATOMIC_END
        break; }
      case 5: v->ad = val; sid_update_env(n); break;
      case 6: v->sr = val; sid_update_env(n); break;
    }
  } else if (r == 21 || r == 22) {
    sid_update_filter();
  } else if (r == 23) {
    sid_route = val & 7; sid_update_filter();
  } else if (r == 24) {
    sid_vol = val & 15; sid_mode = val >> 4;
  }
}

static void sid_reset()
{
  for (uint8_t i = 0; i < 25; i++) sid_write(i, 0);
  for (uint8_t n = 0; n < 3; n++) { sid_v[n].lfsr = 0x7FFF; sid_v[n].env = 0; sid_v[n].state = 3; }
  sid_write(24, 15);
}

static inline void sid_env_step(SidVoice *v)       // called every 4th sample
{
  uint32_t e = v->env;
  switch (v->state) {
    case 0:
      e += v->atk_inc;
      if (e >= 0xFF000000UL || e < v->env) { e = 0xFF000000UL; v->state = 1; }
      break;
    case 1: {
      uint32_t sus = ((uint32_t)(v->sr >> 4) * 17UL) << 24;
      uint8_t lvl = e >> 24;
      uint8_t sh = lvl > 93 ? 0 : lvl > 54 ? 1 : lvl > 26 ? 2 : lvl > 14 ? 3 : lvl > 6 ? 4 : 5;
      uint32_t d = v->dec_inc >> sh;
      if (e > sus + d) e -= d; else { e = sus; v->state = 2; }
      break; }
    case 2: break;
    case 3: {
      uint8_t lvl = e >> 24;
      uint8_t sh = lvl > 93 ? 0 : lvl > 54 ? 1 : lvl > 26 ? 2 : lvl > 14 ? 3 : lvl > 6 ? 4 : 5;
      uint32_t d = v->rel_inc >> sh;
      e = (e > d) ? e - d : 0;
      break; }
  }
  v->env = e;
}

DSP_FAST_BEGIN
static inline int8_t sid_voice(uint8_t n)
{
  SidVoice *v = &sid_v[n];
  SidVoice *pv = &sid_v[n == 0 ? 2 : n - 1];             // oscillator sync / ring source
  uint8_t c = v->ctrl;
  uint8_t e8 = v->env >> 24;
  u24 old = v->ph;
  if (!(c & 8)) { v->ph += v->inc; U24_FIX(v->ph); }
  uint8_t msb = (uint8_t)(v->ph >> 23) & 1;
  v->wrapped = (v->ph < old);                            // accumulator overflow (also when silent: sync master)
  if ((c & 2) && pv->wrapped) v->ph = 0;                 // sync with the previous voice
  if (!e8) { v->prev_msb = msb; return 0; }

  uint8_t w = 255;
  uint8_t hi = (uint8_t)(v->ph >> 16);
  if (c & 0xF0) {
    if (c & 0x10) {                                      // triangle (ring: msb of previous voice)
      uint8_t t = hi << 1;
      uint8_t m = (c & 4) ? (msb ^ pv->prev_msb) : msb;
      if (m) t = ~t;
      w &= t;
    }
    if (c & 0x20) w &= hi;                               // sawtooth
    if (c & 0x40) w &= ((uint16_t)(v->ph >> 12) >= v->pw) ? 255 : 0;   // pulse
    if (c & 0x80) {                                      // noise: clocked by bit 19 of 24
      if (((uint32_t)old ^ (uint32_t)v->ph) & (1UL << 19)) {
        uint16_t x = (v->lfsr ^ (v->lfsr >> 1)) & 1;
        v->lfsr = (v->lfsr >> 1) | (x << 14);
      }
      w &= v->lfsr >> 7;
    }
  } else {
    w = 128;
  }
  v->prev_msb = msb;
  return (int8_t)((int16_t)(int8_t)(w - 128) * e8 >> 8);   // -128..127
}
DSP_FAST_END

static uint8_t sid_ctr;

DSP_FAST_BEGIN
static inline uint8_t sid_sample()
{
  if (!(++sid_ctr & 3)) { sid_env_step(&sid_v[0]); sid_env_step(&sid_v[1]); sid_env_step(&sid_v[2]); }
  int16_t dry = 0, wet = 0;
  for (uint8_t n = 0; n < 3; n++) {
    int8_t s = sid_voice(n);
    if (n == 2 && (sid_mode & 8)) s = 0;                 // voice 3 off
    if (sid_route & (1 << n)) wet += s; else dry += s;
  }
  if (sid_mode & 7) {                                    // filter on (LP/BP/HP)
    int16_t in = wet << 2;
    int16_t hp = in - sid_lp - (int16_t)(((int32_t)sid_q_q12 * sid_bp) >> 12);
    sid_bp += (int16_t)(((int32_t)sid_f_q12 * hp) >> 12);
    sid_lp += (int16_t)(((int32_t)sid_f_q12 * sid_bp) >> 12);
    if (sid_bp > 12000) sid_bp = 12000; else if (sid_bp < -12000) sid_bp = -12000;
    if (sid_lp > 12000) sid_lp = 12000; else if (sid_lp < -12000) sid_lp = -12000;
    int16_t o = 0;
    if (sid_mode & 1) o += sid_lp;
    if (sid_mode & 2) o += sid_bp;
    if (sid_mode & 4) o += hp;
    wet = o >> 2;
  }
  int16_t out = ((dry + wet) * (int16_t)sid_vol) >> 5;       // /2 headroom, /16 volume
  out += 128;
  if (out < 0) out = 0;
  if (out > 255) out = 255;
  return (uint8_t)out;
}
DSP_FAST_END

#ifndef GARV_HOST
ISR(TIMER2_COMPA_vect) { OCR1A = sid_sample(); }
static void sid_begin() { sid_reset(); audio_pwm_begin(); }
#else
static void sid_begin() { sid_reset(); }
#endif

#endif
