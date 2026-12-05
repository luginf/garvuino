/*
 * sn_emu.h - SN76489 (Sega Master System / BBC Micro / ColecoVision PSG) emulator
 *
 * 3 square channels (10 bit dividers), 1 noise channel (white or periodic, 3
 * rates or tone 3 frequency), 4 bit attenuation per channel (2 dB steps).
 * Same byte interface as the real chip: sn_write(byte).
 * Output: mono PWM on D9 (see audio_pwm.h), 31.25 kHz by default.
 *
 *   sn_begin();                    // start the sound
 *   sn_write(0x80 | (ch<<5) | (n & 15)); sn_write(n >> 4);   // tone ch, divider n
 *   sn_write(0x90 | (ch<<5) | att);                           // attenuation 0..15
 *   sn_write(0xE0 | (fb<<2) | rate);                          // noise control
 * or the helpers sn_tone(ch, n), sn_att(ch, a), sn_noise(fb, rate).
 */
#ifndef SN_EMU_H
#define SN_EMU_H

#include "audio_pwm.h"

#ifndef SN_CLOCK
#define SN_CLOCK 3579545UL
#endif
// phase increment for a divider of 1 (1/65536 cycle per sample); f = SN_CLOCK / (32 n)
#define SN_K ((uint32_t)(((uint64_t)(SN_CLOCK / 32) * 65536ULL) / AUDIO_RATE))

static uint16_t sn_ph[3], sn_inc[3];
static uint16_t sn_div[3] = {1, 1, 1};
static uint8_t  sn_att_[4] = {15, 15, 15, 15};
static uint8_t  sn_vol[4];             // attenuation through the table
static uint16_t sn_nph, sn_ninc;
static uint16_t sn_lfsr = 0x8000;
static uint8_t  sn_nctrl;              // noise control: bit2 white, bits0-1 rate
static uint8_t  sn_latch;              // last latched register (bit7 = latch byte)

static const uint8_t sn_vol_table[16]
#ifndef GARV_HOST
PROGMEM
#endif
= { 63, 50, 40, 32, 25, 20, 16, 13, 10, 8, 6, 5, 4, 3, 2, 0 };

static inline uint8_t sn_voltab(uint8_t a)
{
#ifndef GARV_HOST
  return pgm_read_byte(&sn_vol_table[a & 15]);
#else
  return sn_vol_table[a & 15];
#endif
}

static uint16_t sn_div_to_inc(uint16_t n)
{
  if (n == 0) n = 1024;
  uint32_t i = SN_K / n;
  return i > 32767 ? 32767 : (uint16_t)i;
}

static void sn_update_noise()
{
  uint8_t r = sn_nctrl & 3;
  uint32_t rate = (r == 3) ? 0 : (SN_CLOCK / (512UL << r));    // shift rate in Hz
  uint16_t i = (r == 3) ? sn_inc[2] : (uint16_t)(((uint64_t)rate * 65536ULL) / AUDIO_RATE);
  GARV_ATOMIC_BEGIN sn_ninc = i; GARV_ATOMIC_END
}

static void sn_write(uint8_t b)
{
  uint8_t ch, ty, d;
  if (b & 0x80) {                         // latch + low data
    sn_latch = b;
    ch = (b >> 5) & 3; ty = (b >> 4) & 1; d = b & 15;
    if (ty) {                             // attenuation
      sn_att_[ch] = d;
      GARV_ATOMIC_BEGIN sn_vol[ch] = sn_voltab(d); GARV_ATOMIC_END
      return;
    }
    if (ch == 3) {                        // noise control
      sn_nctrl = d & 7; sn_lfsr = 0x8000;
      sn_update_noise();
      return;
    }
    sn_div[ch] = (sn_div[ch] & 0x3F0) | d;
  } else {                                // data byte: high bits of the latched tone
    ch = (sn_latch >> 5) & 3;
    if ((sn_latch & 0x10) || ch == 3) {   // attenuation or noise: low data again
      sn_write((sn_latch & 0xF0) | (b & 15));
      return;
    }
    sn_div[ch] = (sn_div[ch] & 15) | ((uint16_t)(b & 0x3F) << 4);
  }
  uint16_t i = sn_div_to_inc(sn_div[ch]);
  GARV_ATOMIC_BEGIN sn_inc[ch] = i; GARV_ATOMIC_END
  if (ch == 2 && (sn_nctrl & 3) == 3) sn_update_noise();
}

// helpers
static void sn_tone(uint8_t ch, uint16_t n)
{
  if (n > 1023) n = 1023;
  sn_write(0x80 | (ch << 5) | (n & 15));
  sn_write(n >> 4);
}
static void sn_att(uint8_t ch, uint8_t a) { sn_write(0x90 | (ch << 5) | (a & 15)); }
static void sn_noise(uint8_t white, uint8_t rate) { sn_write(0xE0 | (white ? 4 : 0) | (rate & 3)); }

static void sn_reset()
{
  for (uint8_t c = 0; c < 4; c++) sn_att(c, 15);
  for (uint8_t c = 0; c < 3; c++) sn_tone(c, 1);
  sn_noise(1, 0);
}

static inline uint8_t sn_sample()
{
  uint8_t mix = 0;
  sn_nph += sn_ninc;                       // noise
  if (sn_nph < sn_ninc) {
    uint8_t fb = (sn_nctrl & 4) ? ((sn_lfsr ^ (sn_lfsr >> 3)) & 1) : (sn_lfsr & 1);
    sn_lfsr = (sn_lfsr >> 1) | ((uint16_t)fb << 15);
  }
  if (sn_lfsr & 1) mix += sn_vol[3];
  for (uint8_t c = 0; c < 3; c++) {
    sn_ph[c] += sn_inc[c];
    if (sn_ph[c] & 0x8000) mix += sn_vol[c];
  }
  return mix;
}

#ifndef GARV_HOST
ISR(TIMER2_COMPA_vect) { OCR1A = sn_sample(); }
static void sn_begin() { sn_reset(); audio_pwm_begin(); }
#else
static void sn_begin() { sn_reset(); }
#endif

#endif
