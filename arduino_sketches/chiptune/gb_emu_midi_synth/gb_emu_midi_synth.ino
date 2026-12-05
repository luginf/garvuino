// MIDI synth on a Game Boy style APU: 2 pulse channels, 1 wave channel, 1 noise channel.
//
// Voice 1 and 2 = pulse channels (duty 12.5 / 25 / 50 / 75 % depending on the patch),
// voice 3 = the wave channel with a 32 x 4 bit wavetable you can morph with the pot
// on A0 (sine -> triangle -> saw -> square), drums on MIDI channel 10 = noise channel.
// Emulated in the Arduino (gb_emu.h), sound on D9 (audio jack, "mono" jumper ON).
//
//  - 3 voice polyphony, velocity, pitch bend (+/-2 semitones), CC1 vibrato, CC7 volume
//  - CC74 or the pot on A0: wave morph.  Program change 0..4 or the switch on D6: patches
//  - set USE_POTS to 0 if your board has no potentiometers
//
// MIDI: DIN5 plug (31250 baud) or USB MIDI through ttymidi / Hairless (115200, USBMIDI).

#define USBMIDI 0
#define USE_POTS 1

#define POLY_VOICES 3
#define POLY_DRUMS
#define POLY_CC_HOOK(cc, val) gb_cc(cc, val)
#include "gb_emu.h"
#include <math.h>

static const uint8_t duty_of_patch[5] = {0, 2, 1, 3, 2};
static uint16_t last_x[3];
static uint8_t  last_vol[3] = {255, 255, 255};

// build the wave channel table: morph 0..127 (sine, triangle, saw, square)
static void gb_morph(uint8_t morph)
{
  uint8_t seg = morph * 3 / 128, k = (morph * 3) % 128 * 2;
  for (uint8_t i = 0; i < 32; i++) {
    float ph = i / 32.0;
    float sine = sin(6.2832 * ph);
    float tri = (ph < 0.25) ? ph * 4 : (ph < 0.75) ? 2 - ph * 4 : ph * 4 - 4;
    float saw = ph * 2 - 1;
    float sq = ph < 0.5 ? 1 : -1;
    float a = seg == 0 ? sine : seg == 1 ? tri : saw;
    float b = seg == 0 ? tri : seg == 1 ? saw : sq;
    float w = (a * (255 - k) + b * k) / 255.0;
    uint8_t n = (uint8_t)((w + 1.0) * 7.5 + 0.5);
    if (i & 1) gb_wave_table[i >> 1] = (gb_wave_table[i >> 1] & 0xF0) | n;
    else       gb_wave_table[i >> 1] = (gb_wave_table[i >> 1] & 0x0F) | (n << 4);
  }
}

void gb_cc(uint8_t cc, uint8_t val) { if (cc == 74) gb_morph(val); }

void poly_voice_out(uint8_t v, uint8_t on, uint32_t f16, uint8_t amp, uint8_t patch)
{
  if (v < 2) {
    uint8_t vol = on ? (amp >> 4) : 0;
    if (on) {
      int32_t x = 2048 - (int32_t)(2097152UL / f16);          // f = 131072 / (2048 - x)
      if (x < 0) x = 0;
      last_x[v] = x;
    }
    gb_pulse(v, last_x[v], duty_of_patch[patch % 5], vol);
  } else {
    if (on) {
      int32_t x = 2048 - (int32_t)(1048576UL / f16);          // f = 65536 / (2048 - x)
      if (x < 0) x = 0;
      last_x[2] = x;
    }
    uint8_t code = !on ? 0 : amp > 170 ? 1 : amp > 70 ? 2 : amp > 12 ? 3 : 0;
    gb_wave(last_x[2], code);
  }
}

void poly_drum_out(uint8_t on, uint8_t noise, uint32_t tone16, uint8_t amp)
{
  uint8_t shift = 1 + (noise * 9) / 16;                        // high noise .. low rumble
  gb_noise(shift, noise >= 12, 1, on ? (amp >> 4) : 0);
}

#include "poly_synth.h"

#if USE_POTS
#include "pots.h"
static Pot pot_morph = {A0};
#endif

void setup()
{
  pinMode(6, INPUT_PULLUP);
  Serial.begin(USBMIDI ? 115200 : 31250);
  gb_begin();
  gb_morph(20);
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

#if USE_POTS
  uint8_t pv;
  if (pot_moved(&pot_morph, &pv)) gb_morph(pv >> 1);
#endif
}

