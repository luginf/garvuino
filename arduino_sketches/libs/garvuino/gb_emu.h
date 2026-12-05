/*
 * gb_emu.h - Game Boy APU style sound: 2 pulse, 1 wave, 1 noise channel
 *
 *   gb_pulse(ch, x, duty, vol)   ch 0/1, x = 11 bit frequency register (f = 131072 / (2048 - x) Hz),
 *                                duty 0..3 (12.5, 25, 50, 75 %), vol 0..15 (0 = off)
 *   gb_wave(x, vol)              wave channel, f = 65536 / (2048 - x) Hz, vol 0..3 (0 mute, 1 100%, 2 50%, 3 25%)
 *   gb_wave_table[16]            the 32 4-bit samples (high nibble first), editable at any time
 *   gb_noise(shift, width7, div, vol)   f = 262144 / (div * 2^(shift+1)) Hz (div 0 = 0.5), vol 0..15
 *
 * Not a register level copy (no length counters, hardware envelopes or sweep):
 * the synth drives the volumes itself. Output: mono PWM on D9.
 */
#ifndef GB_EMU_H
#define GB_EMU_H

#include "audio_pwm.h"

#define GB_CLOCK 4194304UL
// phase increment: f * 65536 / rate
static uint16_t gb_f_to_inc(uint32_t f_x16)           // f in Hz * 16
{
  uint32_t i = (uint32_t)(((uint64_t)f_x16 * 4096ULL) / AUDIO_RATE);   // f*65536/rate
  return i > 32767 ? 32767 : (uint16_t)i;
}

static uint16_t gb_ph[3], gb_inc[3];
static uint8_t  gb_duty[2], gb_vol[2], gb_wvol, gb_nvol;
static uint8_t  gb_wave_table[16];
static uint16_t gb_nph, gb_ninc, gb_lfsr = 0x7FFF;
static uint8_t  gb_nwidth7, gb_nbit;

static void gb_pulse(uint8_t ch, uint16_t x, uint8_t duty, uint8_t vol)
{
  if (x > 2047) x = 2047;
  uint16_t i = gb_f_to_inc((uint32_t)(131072UL * 16) / (2048 - x));
  GARV_ATOMIC_BEGIN gb_inc[ch] = i; gb_duty[ch] = duty & 3; gb_vol[ch] = vol & 15; GARV_ATOMIC_END
}

static void gb_wave(uint16_t x, uint8_t vol)
{
  if (x > 2047) x = 2047;
  uint16_t i = gb_f_to_inc((uint32_t)(65536UL * 16) / (2048 - x));
  GARV_ATOMIC_BEGIN gb_inc[2] = i; gb_wvol = vol & 3; GARV_ATOMIC_END
}

static void gb_noise(uint8_t shift, uint8_t width7, uint8_t div, uint8_t vol)
{
  // shift clock frequency x16: 262144*16 / (div * 2^(shift+1)), div 0 -> 0.5
  uint32_t f16 = div ? (262144UL * 16) / ((uint32_t)div << (shift + 1)) : (262144UL * 16 * 2) >> (shift + 1);
  uint16_t i = gb_f_to_inc(f16);
  GARV_ATOMIC_BEGIN gb_ninc = i; gb_nwidth7 = width7; gb_nvol = vol & 15; GARV_ATOMIC_END
}

static void gb_reset()
{
  gb_pulse(0, 0, 0, 0); gb_pulse(1, 0, 0, 0); gb_wave(0, 0); gb_noise(0, 0, 0, 0);
  for (uint8_t i = 0; i < 16; i++) gb_wave_table[i] = (i & 8) ? 0x00 : 0xFF;
}

static inline uint8_t gb_sample()
{
  uint8_t mix = 0;
  gb_nph += gb_ninc;                                       // noise
  if (gb_nph < gb_ninc) {
    uint16_t x = (gb_lfsr ^ (gb_lfsr >> 1)) & 1;
    gb_lfsr = (gb_lfsr >> 1) | (x << 14);
    if (gb_nwidth7) gb_lfsr = (gb_lfsr & ~0x40) | (x << 6);
    gb_nbit = gb_lfsr & 1;
  }
  if (!gb_nbit) mix += gb_nvol;
  gb_ph[0] += gb_inc[0];                                   // pulses, 8 steps
  uint8_t s0 = gb_ph[0] >> 13;
  static const uint8_t th[4] = {1, 2, 4, 6};               // steps high out of 8 (12.5, 25, 50, 75 %)
  if (s0 < th[gb_duty[0]]) mix += gb_vol[0];
  gb_ph[1] += gb_inc[1];
  uint8_t s1 = gb_ph[1] >> 13;
  if (s1 < th[gb_duty[1]]) mix += gb_vol[1];
  gb_ph[2] += gb_inc[2];                                   // wave, 32 samples
  if (gb_wvol) {
    uint8_t i = gb_ph[2] >> 11;
    uint8_t b = gb_wave_table[i >> 1];
    uint8_t n = (i & 1) ? (b & 15) : (b >> 4);
    mix += n >> (gb_wvol - 1);
  }
  return mix << 2;                                         // 4 channels x 15 x 4 = 240 max
}

#ifndef GARV_HOST
ISR(TIMER2_COMPA_vect) { OCR1A = gb_sample(); }
static void gb_begin() { gb_reset(); audio_pwm_begin(); }
#else
static void gb_begin() { gb_reset(); }
#endif

#endif
