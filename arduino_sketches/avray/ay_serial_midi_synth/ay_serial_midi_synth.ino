// 3 voice MIDI synth driving the AVR-AY chip (atmega8), through the serial port.
//
// This is the "with atmega8" version: the Arduino only parses MIDI and sends
// register writes to the atmega8 (flashed with AVR-AY, see ../../atmega8). The
// sound comes out of AY>L / AY>R (3 channels, stereo like in the original board).
// The matching version without atmega8 is ay_emu_midi_synth.ino. Both share the
// same synth engine (ay_synth.h): same sounds, same MIDI implementation.
//
// IMPORTANT, about MIDI input: the AVR-AY chip listens to the Arduino TX pin at
// 57600 baud, and the Arduino has only one serial port. So here the MIDI input
// is the USB serial port at 57600 baud (not the DIN5 plug, which needs 31250).
// Use ttymidi or Hairless MIDI with 57600 baud, e.g.:
//     ttymidi -s /dev/ttyUSB0 -b 57600
// The TX jumper (above the arduino nano) must be ON, and the AY>L / AY>R ones too.
// (Everything the Arduino sends to the atmega8 is also seen by the PC: ttymidi
//  may print garbage, it doesn't matter.)
//
//  - 3 voice polyphony (voice stealing), velocity, pitch bend (+/-2 semitones)
//  - CC1 (mod wheel): vibrato      CC7: volume      CC120 / CC123: all notes off
//  - Program change 0..4, or the switch on D6, selects the sound:
//      0 pluck   1 sustained lead   2 soft pad   3 noisy lead   4 buzz bass
//  - MIDI channel 10: GM drums (kick, snare, hats, toms, crash)
//  - LED on D8 lights up when a note is playing
//
// No external library needed.

// MIDI channel to listen to (1..16), 0 = all channels. Channel 10 is always drums.
#define SYNTH_MIDI_CHANNEL 0

#define SYNTH_LED_PIN 8
const int switchInPin = 6;

// AY clock of the atmega8 firmware (the avray config used by garvuino is 1.75 MHz)
#define SYNTH_AY_CLOCK 1750000UL

static unsigned long last_write_ms = 0;

// Send one AY register write to the atmega8: <register number> <value>.
// A 0xFF byte at the start of a burst re-synchronizes the receiver.
void ay_write(uint8_t reg, uint8_t val)
{
  unsigned long now = millis();
  if (now - last_write_ms >= 5) Serial.write((uint8_t)0xFF);
  last_write_ms = now;
  Serial.write(reg);
  Serial.write(val);
}

#include "ay_synth.h"

void setup()
{
  pinMode(SYNTH_LED_PIN, OUTPUT);
  pinMode(switchInPin, INPUT_PULLUP);

  Serial.begin(57600);
  delay(300);                 // let the atmega8 start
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
