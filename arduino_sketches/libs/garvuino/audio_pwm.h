/*
 * audio_pwm.h - audio output shared by all the software synths / chip emulators
 *
 * Timer1 = 8 bit fast PWM on D9 (OC1A, the audio jack), 62.5 kHz carrier.
 * Timer2 = CTC sample clock; the sketch / emulator defines
 *     ISR(TIMER2_COMPA_vect) { OCR1A = my_sample(); }
 * Sample rate = 2000000 / (AUDIO_OCR + 1):  63 -> 31250 Hz, 127 -> 15625 Hz.
 *
 * On a PC (GARV_HOST defined) this file only defines the sample rate.
 */
#ifndef AUDIO_PWM_H
#define AUDIO_PWM_H

#include <stdint.h>

#ifndef AUDIO_OCR
#define AUDIO_OCR 63
#endif
#define AUDIO_RATE (2000000UL / (AUDIO_OCR + 1))

#ifndef GARV_HOST
#include <Arduino.h>
#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/atomic.h>

static void audio_pwm_begin()
{
  pinMode(9, OUTPUT);
  TCCR1A = _BV(COM1A1) | _BV(WGM10);      // 8 bit fast PWM, non inverting
  TCCR1B = _BV(WGM12) | _BV(CS10);        // no prescaler
  OCR1A = 128;
  TCCR2A = _BV(WGM21);                    // CTC
  TCCR2B = _BV(CS21);                     // /8 -> 2 MHz
  OCR2A = AUDIO_OCR;
  TCNT2 = 0;
  TIMSK2 = _BV(OCIE2A);
}
#define GARV_ATOMIC_BEGIN ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
#define GARV_ATOMIC_END   }
#else
#define GARV_ATOMIC_BEGIN {
#define GARV_ATOMIC_END   }
#endif

#endif
