// MIDI synth on an emulated NES APU (2A03): 2 pulse channels, triangle and noise.
//
// Voice 1 and 2 = pulse channels (duty cycle depends on the patch), voice 3 = the
// triangle channel (fixed volume: on/off only, like on the real chip), drums on MIDI
// channel 10 use the noise channel. No DPCM channel. Emulated in the Arduino
// (nes_emu.h), sound on D9 (audio jack, "mono" jumper ON).
//
//  - 3 voice polyphony, velocity, pitch bend (+/-2 semitones), CC1 vibrato, CC7 volume
//  - program change 0..4 or the switch on D6: the 5 patches use the duty cycles
//    12.5 %, 50 %, 25 %, 75 %, 50 % with different envelopes
//
// MIDI: DIN5 plug (31250 baud) or USB MIDI through ttymidi / Hairless (115200, USBMIDI).

#define USBMIDI 0

#define POLY_VOICES 3
#define POLY_DRUMS
#include "nes_emu.h"

static const uint8_t duty_of_patch[5] = {0, 2, 1, 3, 2};
static uint16_t last_t[3];
static uint8_t  last_reg[3] = {255, 255, 255};

void poly_voice_out(uint8_t v, uint8_t on, uint32_t f16, uint8_t amp, uint8_t patch)
{
  if (v < 2) {                                         // pulse 1 / 2
    uint16_t base = 0x4000 + v * 4;
    uint8_t reg = 0x30 | (on ? (amp >> 4) : 0);
    if (on) {
      uint32_t t = NES_CPU / f16;                      // (t+1) = CPU / (16 f)
      t = t ? t - 1 : 0;
      if (t < 8) t = 8;
      if (t > 2047) t = 2047;
      if (t != last_t[v]) { nes_write(base + 2, t & 255); nes_write(base + 3, t >> 8); last_t[v] = t; }
    }
    reg |= duty_of_patch[patch % 5] << 6;
    if (reg != last_reg[v]) { nes_write(base, reg); last_reg[v] = reg; }
  } else {                                             // triangle
    if (on) {
      uint32_t t = (NES_CPU / 2) / f16;
      t = t ? t - 1 : 0;
      if (t > 2047) t = 2047;
      if (t != last_t[2]) { nes_write(0x400A, t & 255); nes_write(0x400B, t >> 8); last_t[2] = t; }
    }
    uint8_t reg = (on && amp > 24) ? 0xFF : 0x00;
    if (reg != last_reg[2]) { nes_write(0x4008, reg); last_reg[2] = reg; }
  }
}

void poly_drum_out(uint8_t on, uint8_t noise, uint32_t tone16, uint8_t amp)
{
  nes_write(0x400C, on ? (amp >> 4) : 0);
  if (on) nes_write(0x400E, ((noise >= 13) ? 0x80 : 0) | (noise < 15 ? noise : 14));
}

#include "poly_synth.h"

void setup()
{
  pinMode(6, INPUT_PULLUP);
  Serial.begin(USBMIDI ? 115200 : 31250);
  nes_begin();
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

