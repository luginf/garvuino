/*
 * ay_emu.h - AY-3-8910 / YM2149 software emulator for the ATmega328P (Arduino Nano)
 *
 * Replaces the external ATmega8 running AVR-AY: the whole chip is emulated in a
 * timer interrupt inside the Arduino itself.
 *
 * Two hardware backends, same engine:
 *   - AVR (Nano): Timer2 sample clock, Timer1 PWM on D9 (31.25 kHz)
 *   - RP2040 / RP2350 with the arduino-pico core (Raspberry Pi Pico, Cytron Maker
 *     Pi Pico...): PWM wrap interrupt as sample clock, 44.1 kHz, PWM on two pins
 *     (default GP18 + GP19 = the audio jack of the Maker Pi Pico)
 *
 *   - 3 square channels, noise, hardware envelope (all 16 shapes), mixer
 *   - same register interface as the real chip: ay_write(reg, value)
 *   - output: mono PWM on D9 (OC1A), the pin already wired to the audio jack
 *   - sample clock: Timer2 (CTC), PWM carrier: Timer1 8-bit fast PWM (62.5 kHz)
 *
 * Differences with the AVR-AY firmware / a real chip:
 *   - the sample rate is 31.25 kHz (AVR-AY runs at ~109 kHz on a 24 MHz atmega8),
 *     so very high notes alias a little (a "crunchy" sound)
 *   - the noise generator is a 16 bit LFSR instead of 17 bit (not audible)
 *   - the envelope has 16 steps instead of 32
 *   - output is mono (A+B+C mixed)
 *
 * The same file is compiled on a PC when AY_HOST is defined (used by
 * tools/ay_emu_test to render tunes to a WAV file and check the emulator).
 *
 * Usage:   ay_begin();  ay_write(0, 0x1C); ay_write(1, 0x01); ay_write(8, 15); ...
 *
 * GPL v3, based on the register description of the AY-3-8910 datasheet.
 */

#ifndef AY_EMU_H
#define AY_EMU_H

#include <stdint.h>

#ifdef GARV_HOST
#define AY_HOST            // PC build of a whole sketch (tools/synth_host)
#endif

#if !defined(AY_HOST) && defined(ARDUINO_ARCH_RP2040)
#define AY_PICO
#endif

#ifndef AY_HOST
#include <Arduino.h>
#ifdef AY_PICO
#include "hardware/pwm.h"
#include "hardware/irq.h"
#include "hardware/clocks.h"
#else
#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/atomic.h>
#endif
#endif

// ---- configuration -------------------------------------------------------

// AY master clock in Hz. 1750000 matches the tunes in tunes/aym_tunes/1_75MHz
// (ZX Spectrum 1773400, Atari ST 2000000, Amstrad CPC 1000000: use the matching
// tune folder or change this value).
#ifndef AY_CLOCK
#define AY_CLOCK 1750000UL
#endif

// Timer2 compare value: sample rate = 2000000 / (AY_OCR + 1).
//   63 -> 31250 Hz (default), 79 -> 25000 Hz, 99 -> 20000 Hz
#ifdef AY_PICO
// RP2040: sample clock = PWM wrap. rate = F_CPU / (AY_PICO_WRAP + 1)
// 2833 -> 44.1 kHz at 125 MHz, 3399 -> 44.1 kHz at 150 MHz (RP2350)
#ifndef AY_PICO_WRAP
#define AY_PICO_WRAP ((F_CPU / 44100) - 1)
#endif
// audio pins (both get the same mono signal; -1 = unused)
#ifndef AY_PIN_L
#define AY_PIN_L 18
#endif
#ifndef AY_PIN_R
#define AY_PIN_R 19
#endif
#define AY_SAMPLE_RATE (F_CPU / (AY_PICO_WRAP + 1))
#else
#ifndef AY_OCR
#define AY_OCR 63
#endif
#ifndef AY_F_CPU
#define AY_F_CPU 16000000UL
#endif
#ifndef AY_SAMPLE_RATE
#define AY_SAMPLE_RATE (AY_F_CPU / 8 / (AY_OCR + 1))
#endif
#endif

// phase increment for a period of 1, in 1/65536 of a cycle per sample.
// Tone frequency = AY_CLOCK / (16 * period).
#define AY_K ((uint32_t)(((uint64_t)(AY_CLOCK / 16) * 65536ULL) / AY_SAMPLE_RATE))

// ---- state ---------------------------------------------------------------

// AY registers as written by the user
static uint8_t ay_reg[16];

// per channel
static uint16_t ay_ph[3];      // tone phase
static uint16_t ay_inc[3];     // tone phase increment per sample
static uint8_t  ay_lvl[3];     // fixed amplitude (already through the volume table)
static uint8_t  ay_useenv[3];  // 0xFF if amplitude comes from the envelope
static uint8_t  ay_tdis[3];    // 0xFF if tone is disabled in the mixer
static uint8_t  ay_ndis[3];    // 0xFF if noise is disabled in the mixer

// noise
static uint16_t ay_nph, ay_ninc, ay_lfsr = 1;
static uint8_t  ay_nbit;

// envelope
static uint16_t ay_eph, ay_einc;
static int8_t   ay_evol;       // 0..15
static int8_t   ay_edir;       // +1 / -1
static uint8_t  ay_ehold;
static uint8_t  ay_eshape;
static uint8_t  ay_elvl;       // envelope level after volume table

// amplitude table, 4 bit volume -> 0..85 (3 channels sum to 255 max).
// shape taken from the AVR-AY "AY" table: 0,1,1,1,2,2,3,5,6,9,13,17,22,29,36,45
static const uint8_t ay_vol_table[16]
#if !defined(AY_HOST) && !defined(AY_PICO)
PROGMEM
#endif
= { 0, 2, 2, 2, 4, 4, 6, 9, 11, 17, 25, 32, 42, 55, 68, 85 };

static inline uint8_t ay_vol(uint8_t v)
{
#if !defined(AY_HOST) && !defined(AY_PICO)
  return pgm_read_byte(&ay_vol_table[v & 15]);
#else
  return ay_vol_table[v & 15];
#endif
}

// ---- register interface --------------------------------------------------

#if defined(AY_PICO)
// 16 bit stores are atomic on the Cortex-M0+/M33, nothing to protect
#define AY_ATOMIC_BEGIN {
#define AY_ATOMIC_END   }
#elif !defined(AY_HOST)
#define AY_ATOMIC_BEGIN ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
#define AY_ATOMIC_END   }
#else
#define AY_ATOMIC_BEGIN {
#define AY_ATOMIC_END   }
#endif

static uint16_t ay_period_to_inc(uint16_t period)
{
  if (period == 0) period = 1;
  uint32_t i = AY_K / period;
  if (i > 32767) i = 32767;   // above Nyquist anyway
  return (uint16_t)i;
}

static void ay_env_restart()
{
  if (ay_eshape & 4) { ay_evol = 0;  ay_edir = 1;  }
  else               { ay_evol = 15; ay_edir = -1; }
  ay_ehold = 0;
  ay_elvl = ay_vol(ay_evol);
}

// Write one of the 14 AY registers (r = 0..13).
static void ay_write(uint8_t r, uint8_t v)
{
  if (r > 13) return;
  static const uint8_t mask[14] = {0xFF, 0x0F, 0xFF, 0x0F, 0xFF, 0x0F, 0x1F,
                                   0xFF, 0x1F, 0x1F, 0x1F, 0xFF, 0xFF, 0x0F};
  v &= mask[r];
  ay_reg[r] = v;

  if (r < 6) {                               // tone periods
    uint8_t c = r >> 1;
    uint16_t p = ay_reg[c * 2] | ((uint16_t)ay_reg[c * 2 + 1] << 8);
    uint16_t i = ay_period_to_inc(p);
    AY_ATOMIC_BEGIN ay_inc[c] = i; AY_ATOMIC_END
  } else if (r == 6) {                       // noise period
    uint8_t n = v ? v : 1;
    uint16_t i = ay_period_to_inc(n);
    AY_ATOMIC_BEGIN ay_ninc = i; AY_ATOMIC_END
  } else if (r == 7) {                       // mixer
    AY_ATOMIC_BEGIN
    for (uint8_t c = 0; c < 3; c++) {
      ay_tdis[c] = (v & (1 << c)) ? 0xFF : 0;
      ay_ndis[c] = (v & (8 << c)) ? 0xFF : 0;
    }
    AY_ATOMIC_END
  } else if (r <= 10) {                      // amplitudes
    uint8_t c = r - 8;
    AY_ATOMIC_BEGIN
    ay_useenv[c] = (v & 16) ? 0xFF : 0;
    ay_lvl[c] = ay_vol(v & 15);
    AY_ATOMIC_END
  } else if (r <= 12) {                      // envelope period
    uint16_t p = ay_reg[11] | ((uint16_t)ay_reg[12] << 8);
    uint16_t i = ay_period_to_inc(p);
    AY_ATOMIC_BEGIN ay_einc = i; AY_ATOMIC_END
  } else {                                   // 13: envelope shape, restarts it
    AY_ATOMIC_BEGIN
    ay_eshape = v;
    ay_env_restart();
    AY_ATOMIC_END
  }
}

static void ay_reset()
{
  AY_ATOMIC_BEGIN
  for (uint8_t i = 0; i < 16; i++) ay_reg[i] = 0;
  AY_ATOMIC_END
  for (uint8_t r = 0; r < 14; r++) ay_write(r, 0);
  ay_write(7, 0xFF);   // everything off
}

// ---- audio generation (one call = one output sample, value 0..255) --------

static inline void ay_env_step()
{
  if (ay_ehold) return;
  ay_evol += ay_edir;
  if (ay_evol < 0 || ay_evol > 15) {
    uint8_t up = (ay_edir > 0);
    if (!(ay_eshape & 8)) {                  // shapes 0..7: one ramp then silence
      ay_ehold = 1; ay_evol = 0;
    } else if (ay_eshape & 1) {              // hold
      ay_ehold = 1;
      uint8_t end = up ? 15 : 0;
      ay_evol = (ay_eshape & 2) ? (15 - end) : end;
    } else if (ay_eshape & 2) {              // alternate
      ay_edir = -ay_edir;
      ay_evol = up ? 15 : 0;
    } else {                                 // repeat
      ay_evol = up ? 0 : 15;
    }
  }
  ay_elvl = ay_vol(ay_evol);
}

static inline uint8_t ay_sample()
{
  uint8_t mix = 0;

  // noise
  uint16_t old = ay_nph;
  ay_nph += ay_ninc;
  if (ay_nph < old) {
    ay_lfsr = (ay_lfsr >> 1) ^ ((ay_lfsr & 1) ? 0xB400 : 0);
    ay_nbit = ay_lfsr & 1;
  }

  // envelope
  old = ay_eph;
  ay_eph += ay_einc;
  if (ay_eph < old) ay_env_step();

  // tone channels (unrolled by hand: much faster on AVR than a loop)
#define AY_CHAN(c) \
  ay_ph[c] += ay_inc[c]; \
  if (((ay_ph[c] & 0x8000) || ay_tdis[c]) && (ay_nbit || ay_ndis[c])) \
    mix += ay_useenv[c] ? ay_elvl : ay_lvl[c];
  AY_CHAN(0)
  AY_CHAN(1)
  AY_CHAN(2)
#undef AY_CHAN
  return mix;
}

// ---- hardware setup (Arduino only) ----------------------------------------

#ifdef AY_PICO

static uint ay_slice_l, ay_slice_r;

static void __not_in_flash_func(ay_pico_isr)()
{
  pwm_clear_irq(ay_slice_l);
  uint32_t lvl = ((uint32_t)ay_sample() * (AY_PICO_WRAP + 1)) >> 8;
  if (AY_PIN_L >= 0) pwm_set_gpio_level(AY_PIN_L, lvl);
  if (AY_PIN_R >= 0) pwm_set_gpio_level(AY_PIN_R, lvl);
}

static void ay_begin()
{
  ay_reset();
  uint pl = (AY_PIN_L >= 0) ? AY_PIN_L : AY_PIN_R;
  ay_slice_l = pwm_gpio_to_slice_num(pl);
  pwm_config c = pwm_get_default_config();
  pwm_config_set_clkdiv(&c, 1.0f);
  pwm_config_set_wrap(&c, AY_PICO_WRAP);
  pwm_init(ay_slice_l, &c, false);
  if (AY_PIN_L >= 0) gpio_set_function(AY_PIN_L, GPIO_FUNC_PWM);
  if (AY_PIN_R >= 0) {
    gpio_set_function(AY_PIN_R, GPIO_FUNC_PWM);
    // the other pin must be on the same slice (GP18/GP19 are), else it would drift
  }
  pwm_clear_irq(ay_slice_l);
  pwm_set_irq_enabled(ay_slice_l, true);
  irq_set_exclusive_handler(PWM_IRQ_WRAP, ay_pico_isr);
  irq_set_enabled(PWM_IRQ_WRAP, true);
  pwm_set_enabled(ay_slice_l, true);
}

static void ay_end()
{
  pwm_set_enabled(ay_slice_l, false);
  pwm_set_irq_enabled(ay_slice_l, false);
}

#elif !defined(AY_HOST)

ISR(TIMER2_COMPA_vect)
{
  OCR1A = ay_sample();
}

// Start the emulator: PWM on D9 and the sample interrupt.
static void ay_begin()
{
  ay_reset();
  pinMode(9, OUTPUT);

  // Timer1: 8 bit fast PWM (WGM 0101), non inverting on OC1A, no prescaler
  TCCR1A = _BV(COM1A1) | _BV(WGM10);
  TCCR1B = _BV(WGM12) | _BV(CS10);
  OCR1A = 0;

  // Timer2: CTC, prescaler 8 -> 2 MHz, sample interrupt
  TCCR2A = _BV(WGM21);
  TCCR2B = _BV(CS21);
  OCR2A = AY_OCR;
  TCNT2 = 0;
  TIMSK2 = _BV(OCIE2A);
}

static void ay_end()
{
  TIMSK2 = 0;
  TCCR1A = 0;
  TCCR1B = 0;
}

#endif

#ifdef AY_HOST
static void ay_begin() { ay_reset(); }
#endif // AY_HOST

#endif // AY_EMU_H
