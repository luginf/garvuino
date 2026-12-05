/*
 * nes_emu.h - NES APU (2A03) emulator: 2 pulse channels, triangle, noise
 *
 * Register interface of the real chip ($4000-$400F, nes_write(addr, value)),
 * without the DPCM channel, the length counters, the sweep units and the frame
 * sequencer (volumes are the constant volume of the registers; the tracker /
 * synth drives the envelopes). Output: mono PWM on D9, 31.25 kHz by default.
 *
 *   $4000/$4004  DDLC VVVV   duty (0..3), constant volume V (bit4 = 1)
 *   $4002/$4006  timer low        $4003/$4007  ---- -HHH timer high (3 bits)
 *   $4008        C--- ----   bit7: triangle on        $400A/$400B timer
 *   $400C        --LC VVVV   noise volume             $400E  M--- PPPP  mode, period
 *
 * Pulse frequency = CPU / (16 (t+1)), triangle = CPU / (32 (t+1)).
 */
#ifndef NES_EMU_H
#define NES_EMU_H

#include "audio_pwm.h"
#ifdef GARV_HOST
#define NES_PROGMEM
#else
#define NES_PROGMEM PROGMEM
#endif

#ifndef NES_CPU
#define NES_CPU 1789773UL
#endif
// phase increment for (t+1) = 1: CPU/16 Hz
#define NES_K ((uint32_t)(((uint64_t)(NES_CPU / 16) * 65536ULL) / AUDIO_RATE))

static const uint8_t nes_pulse_tab[31] NES_PROGMEM = {0,4,9,13,17,21,25,29,32,36,39,43,46,50,53,56,59,62,65,68,71,74,77,79,82,85,87,90,92,95,97};
static const uint8_t nes_tri_tab[16] NES_PROGMEM = {0,7,14,21,28,34,41,47,53,59,65,71,76,82,87,92};
static const uint8_t nes_noise_tab[16] NES_PROGMEM = {0,5,10,14,19,24,28,32,37,41,45,49,54,58,62,65};
static const uint16_t nes_noise_period[16] NES_PROGMEM =
  {4, 8, 16, 32, 64, 96, 128, 160, 202, 254, 380, 508, 762, 1016, 2034, 4068};
static const uint8_t nes_duty_seq[4] NES_PROGMEM = {0x40, 0x60, 0x78, 0x9F};   // 8 step patterns

#ifdef GARV_HOST
#define nes_rd8(p) (*(p))
#define nes_rd16(p) (*(p))
#else
#define nes_rd8(p) pgm_read_byte(p)
#define nes_rd16(p) pgm_read_word(p)
#endif

static uint16_t nes_ph[3], nes_inc[3];            // pulse1, pulse2, triangle
static uint8_t  nes_duty[2], nes_vol[2], nes_nvol, nes_tri_on;
static uint16_t nes_timer[3];
static uint16_t nes_nph, nes_ninc, nes_lfsr = 1;
static uint8_t  nes_nmode, nes_nbit;

static uint16_t nes_inc_for(uint16_t t, uint8_t shift)   // shift 0: pulse, 1: triangle
{
  uint32_t i = NES_K / ((uint32_t)(t + 1) << shift);
  return i > 32767 ? 32767 : (uint16_t)i;
}

static void nes_write(uint16_t addr, uint8_t v)
{
  uint16_t i;
  switch (addr) {
    case 0x4000: case 0x4004: {
      uint8_t c = (addr >> 2) & 1;
      GARV_ATOMIC_BEGIN nes_duty[c] = v >> 6; nes_vol[c] = v & 15; GARV_ATOMIC_END
      break; }
    case 0x4002: case 0x4006: {
      uint8_t c = (addr >> 2) & 1;
      nes_timer[c] = (nes_timer[c] & 0x700) | v;
      i = nes_inc_for(nes_timer[c], 0);
      GARV_ATOMIC_BEGIN nes_inc[c] = i; GARV_ATOMIC_END
      break; }
    case 0x4003: case 0x4007: {
      uint8_t c = (addr >> 2) & 1;
      nes_timer[c] = (nes_timer[c] & 0xFF) | ((uint16_t)(v & 7) << 8);
      i = nes_inc_for(nes_timer[c], 0);
      GARV_ATOMIC_BEGIN nes_inc[c] = i; GARV_ATOMIC_END
      break; }
    case 0x4008: nes_tri_on = v >> 7; break;
    case 0x400A:
      nes_timer[2] = (nes_timer[2] & 0x700) | v;
      i = nes_inc_for(nes_timer[2], 1);
      GARV_ATOMIC_BEGIN nes_inc[2] = i; GARV_ATOMIC_END
      break;
    case 0x400B:
      nes_timer[2] = (nes_timer[2] & 0xFF) | ((uint16_t)(v & 7) << 8);
      i = nes_inc_for(nes_timer[2], 1);
      GARV_ATOMIC_BEGIN nes_inc[2] = i; GARV_ATOMIC_END
      break;
    case 0x400C: nes_nvol = v & 15; break;
    case 0x400E: {
      nes_nmode = v >> 7;
      uint32_t p = nes_rd16(&nes_noise_period[v & 15]);        // CPU cycles per shift
      i = (uint16_t)(((uint64_t)(NES_CPU / p) * 65536ULL) / AUDIO_RATE);
      GARV_ATOMIC_BEGIN nes_ninc = i; GARV_ATOMIC_END
      break; }
  }
}

static void nes_reset()
{
  for (uint16_t a = 0x4000; a <= 0x400E; a++) nes_write(a, 0);
  nes_tri_on = 0;
}

static inline uint8_t nes_sample()
{
  nes_nph += nes_ninc;                                  // noise
  if (nes_nph < nes_ninc) {
    uint8_t fb = (nes_lfsr ^ (nes_lfsr >> (nes_nmode ? 6 : 1))) & 1;
    nes_lfsr = (nes_lfsr >> 1) | ((uint16_t)fb << 14);
    nes_nbit = nes_lfsr & 1;
  }
  uint8_t p = 0;                                        // pulses
  nes_ph[0] += nes_inc[0];
  if ((nes_rd8(&nes_duty_seq[nes_duty[0]]) >> ((nes_ph[0] >> 13) & 7)) & 1) p += nes_vol[0];
  nes_ph[1] += nes_inc[1];
  if ((nes_rd8(&nes_duty_seq[nes_duty[1]]) >> ((nes_ph[1] >> 13) & 7)) & 1) p += nes_vol[1];
  uint8_t out = nes_rd8(&nes_pulse_tab[p]);
  nes_ph[2] += nes_inc[2];                              // triangle (32 steps)
  if (nes_tri_on) {
    uint8_t s = (nes_ph[2] >> 11) & 31;
    uint8_t t = (s & 16) ? (s & 15) : (15 - (s & 15));
    out += nes_rd8(&nes_tri_tab[t]);
  }
  if (nes_nbit == 0) out += nes_rd8(&nes_noise_tab[nes_nvol]);
  return out;
}

#ifndef GARV_HOST
ISR(TIMER2_COMPA_vect) { OCR1A = nes_sample(); }
static void nes_begin() { nes_reset(); audio_pwm_begin(); }
#else
static void nes_begin() { nes_reset(); }
#endif

#endif
