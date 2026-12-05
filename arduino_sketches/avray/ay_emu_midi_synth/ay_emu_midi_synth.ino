// 3 voice MIDI synth on the AY-3-8910 emulated INSIDE the Arduino (no atmega8).
//
// Version of ay_atmega8_midi_synth.ino that does not need the atmega8 chip:
// the sound chip is emulated by ay_emu.h and comes out of D9 (audio jack, "mono"
// jumper ON). The serial port is free, so you can use a real DIN5 MIDI input
// (31250 baud) or USB MIDI (ttymidi / Hairless at 115200 baud, see USBMIDI).
//
//  - 3 voice polyphony (voice stealing), velocity, pitch bend (+/-2 semitones)
//  - CC1 (mod wheel): vibrato      CC7: volume      CC120 / CC123: all notes off
//  - Program change 0..4, or the switch on D6, selects the sound:
//      0 pluck   1 sustained lead   2 soft pad   3 noisy lead   4 buzz bass
//  - MIDI channel 10: GM drums (kick, snare, hats, toms, crash) on noise + tone
//  - LED on D8 lights up when a note is playing
//
// Like on the real chip, the 3 voices are the 3 AY channels, so 3 notes at the
// same time maximum (drums take a voice too).
//
// See ay_emu.h to change the AY clock (pitch reference) and the sample rate.
// No external library needed.

// 1 = USB MIDI through ttymidi / Hairless (115200 baud), 0 = DIN5 MIDI plug (31250)
#define USBMIDI 0

// MIDI channel to listen to (1..16), 0 = all channels. Channel 10 is always drums.
#define SYNTH_MIDI_CHANNEL 0

#define SYNTH_LED_PIN 8
const int switchInPin = 6;

#include "ay_emu.h"      // the emulated chip: provides ay_begin() and ay_write()
#include "ay_synth.h"    // the synth: needs ay_write()

void setup()
{
  pinMode(SYNTH_LED_PIN, OUTPUT);
  pinMode(switchInPin, INPUT_PULLUP);

  Serial.begin(USBMIDI ? 115200 : 31250);

  ay_begin();
  synth_init();
}

static bool button_down = false;

void loop()
{
  while (Serial.available()) synth_midi_byte(Serial.read());
  synth_tick();

  // switch on D6: next sound
  bool down = (digitalRead(switchInPin) == LOW);
  if (down && !button_down) synth_next_patch();
  button_down = down;
}
