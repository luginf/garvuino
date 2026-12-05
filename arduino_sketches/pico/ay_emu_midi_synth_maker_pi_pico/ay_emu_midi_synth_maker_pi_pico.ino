// 3 voice USB MIDI synth on the AY-3-8910 emulated inside a Cytron Maker Pi Pico.
//
// The Pico shows up on the computer as a class compliant USB MIDI device (no
// ttymidi / Hairless): plug it in, pick "Garvuino AY" in your DAW or with
// `aconnect` / any MIDI keyboard software. Same synth as ay_emu_midi_synth
// (Nano version): ay_synth.h on top of the emulator ay_emu.h.
//
//  - 3 voice polyphony (voice stealing), velocity, pitch bend (+/-2 semitones)
//  - CC1 (mod wheel): vibrato      CC7: volume      CC120 / CC123: all notes off
//  - Program change 0..4, or the button on GP20, selects the sound:
//      0 pluck   1 sustained lead   2 soft pad   3 noisy lead   4 buzz bass
//  - MIDI channel 10: GM drums on noise + tone
//  - LED (GP25) lights up when a note is playing
//
// Audio: PWM on GP18 + GP19 = the audio jack of the Maker Pi Pico. GP18 also drives
// the onboard buzzer: turn its slide switch OFF.
//
// Arduino IDE setup (arduino-pico core by Earle Philhower):
//   - Tools > USB Stack > "Adafruit TinyUSB"   (required, gives USB MIDI)
//   - Library Manager: install "Adafruit TinyUSB Library"
//   - board "Raspberry Pi Pico", CPU 125 MHz
// With the TinyUSB stack the Pico is no longer reset by the IDE through the serial
// port: hold BOOTSEL while plugging it in to upload (or use the 1200 baud touch,
// which the core still supports).

// MIDI channel to listen to (1..16), 0 = all channels. Channel 10 is always drums.
#define SYNTH_MIDI_CHANNEL 0

// 1 = also read a DIN5 MIDI input on UART1 RX (GP5, 31250 baud, 3.3 V optocoupler)
#define MIDI_DIN5 0

#define SYNTH_LED_PIN 25
const int switchInPin = 20;

#include <Adafruit_TinyUSB.h>

#define AY_PIN_L 18
#define AY_PIN_R 19
#include "ay_emu.h"      // the emulated chip: provides ay_begin() and ay_write()
#include "ay_synth.h"    // the synth: needs ay_write()

Adafruit_USBD_MIDI usb_midi;

void setup()
{
  pinMode(SYNTH_LED_PIN, OUTPUT);
  pinMode(switchInPin, INPUT_PULLUP);

  TinyUSBDevice.setProductDescriptor("Garvuino AY");
  usb_midi.setStringDescriptor("Garvuino AY");
  usb_midi.begin();

#if MIDI_DIN5
  Serial2.setRX(5);
  Serial2.begin(31250);
#endif

  ay_begin();
  synth_init();
}

static bool button_down = false;

void loop()
{
  while (usb_midi.available()) synth_midi_byte(usb_midi.read());
#if MIDI_DIN5
  while (Serial2.available()) synth_midi_byte(Serial2.read());
#endif
  synth_tick();

  bool down = (digitalRead(switchInPin) == LOW);
  if (down && !button_down) synth_next_patch();
  button_down = down;
}
