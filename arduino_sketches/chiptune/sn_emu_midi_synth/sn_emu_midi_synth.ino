// MIDI synth on an emulated SN76489 (Sega Master System / BBC Micro / ColecoVision PSG).
//
// 3 square voices + 1 noise channel (drums on MIDI channel 10), 4 bit volume in 2 dB
// steps, like the real chip. Everything is emulated inside the Arduino (sn_emu.h),
// sound on D9 (audio jack, "mono" jumper ON). The atmega8 is not used.
//
//  - 3 voice polyphony, velocity, pitch bend (+/-2 semitones), CC1 vibrato, CC7 volume
//  - program change 0..4 or the switch on D6: 5 envelopes (pluck, lead, pad, organ, long)
//  - channel 10: GM drums on the noise channel (white / periodic noise, 3 rates)
//
// MIDI: DIN5 plug (31250 baud) or USB MIDI through ttymidi / Hairless (115200, USBMIDI).
// No external library needed.

#define USBMIDI 0           // 1 = USB MIDI at 115200 baud, 0 = DIN5 MIDI at 31250 baud

#define POLY_VOICES 3
#define POLY_DRUMS
#include "sn_emu.h"

static uint16_t last_n[3];
static uint8_t  last_att[3] = {255, 255, 255};
static uint8_t  last_noise = 255, last_natt = 255;

void poly_voice_out(uint8_t v, uint8_t on, uint32_t f16, uint8_t amp, uint8_t patch)
{
  uint8_t att = 15;
  if (on) {
    uint32_t n = (SN_CLOCK / 2) / f16;            // divider = clock / (32 f)
    if (n < 1) n = 1;
    if (n > 1023) n = 1023;
    if (n != last_n[v]) { sn_tone(v, n); last_n[v] = n; }
    att = 15 - (amp >> 4);
  }
  if (att != last_att[v]) { sn_att(v, att); last_att[v] = att; }
}

void poly_drum_out(uint8_t on, uint8_t noise, uint32_t tone16, uint8_t amp)
{
  uint8_t att = on ? 15 - (amp >> 4) : 15;
  uint8_t rate = noise <= 3 ? 0 : noise <= 7 ? 1 : 2;
  uint8_t ctrl = (noise < 13 ? 4 : 0) | rate;      // white noise, periodic (tonal buzz) for the kick
  if (on && ctrl != last_noise) { sn_write(0xE0 | ctrl); last_noise = ctrl; }
  if (att != last_natt) { sn_att(3, att); last_natt = att; }
}

#include "poly_synth.h"

void setup()
{
  pinMode(6, INPUT_PULLUP);
  Serial.begin(USBMIDI ? 115200 : 31250);
  sn_begin();
  poly_init();
}

static bool button_down = false;

void loop()
{
  while (Serial.available()) poly_midi_byte(Serial.read());
  poly_tick();

  // switch on D6: next sound (patch)
  bool down = (digitalRead(6) == LOW);
  if (down && !button_down) poly_next_patch();
  button_down = down;
}

