// 5 voice FM MIDI synth on the YM2612 (Sega Mega Drive chip) emulated inside a Cytron Maker
// Pi Pico (RP2040), over USB MIDI, with FM drums. Stereo on the audio jack.
//
// The Pico shows up on the computer as a class compliant USB MIDI device "Garvuino YM2612".
//  - 5 notes at once (YM channels 1..5), velocity, pitch bend (+/-2 semitones)
//  - CC1 (mod wheel): vibrato      CC7: volume      CC120 / CC123: all notes off
//  - Program change 0..4, or the button on GP20: 0 e-piano, 1 lead, 2 pad, 3 bass, 4 bell
//  - MIDI channel 10: GM drums (kick, snare, hats, toms, crash) on the YM channel 6
//  - LED (GP25) lights up while the board is running; the USB serial port prints the CPU load
//
// Audio: PWM on GP18 (left) + GP19 (right). GP18 also drives the onboard buzzer: switch it OFF.
//
// Arduino IDE (arduino-pico core by Earle Philhower): Tools > USB Stack > "Adafruit TinyUSB",
// library "Adafruit TinyUSB Library", board "Raspberry Pi Pico", CPU 125 MHz. Hold BOOTSEL
// while plugging the cable to upload. Keep ym2612_emu.h, ym_synth.h and poly_synth.h in the
// sketch folder.

// MIDI channel to listen to (1..16), 0 = all channels. Channel 10 is always drums.
#define POLY_MIDI_CHANNEL 0

// 1 = also read a DIN5 MIDI input on UART1 RX (GP5, 31250 baud, 3.3 V optocoupler)
#define MIDI_DIN5 0

#include <Adafruit_TinyUSB.h>

// #define YM_PICO_RATE 20000        // output rate in Hz (default 24000 at 125 MHz): lower = less CPU
#include "ym2612_emu.h"
#include "ym_synth.h"

const int switchInPin = 20;
const int LedPin = 25;
Adafruit_USBD_MIDI usb_midi;

void setup()
{
  Serial.begin(115200);
  pinMode(LedPin, OUTPUT);
  pinMode(switchInPin, INPUT_PULLUP);
  TinyUSBDevice.setProductDescriptor("Garvuino YM2612");
  usb_midi.setStringDescriptor("Garvuino YM2612");
  usb_midi.begin();
#if MIDI_DIN5
  Serial2.setRX(5);
  Serial2.begin(31250);
#endif
  ym_begin();
  ys_init();
  digitalWrite(LedPin, HIGH);
}

static bool button_down = false;
static uint32_t last_report;

void loop()
{
  while (usb_midi.available()) ys_midi_byte(usb_midi.read());
#if MIDI_DIN5
  while (Serial2.available()) ys_midi_byte(Serial2.read());
#endif
  ys_tick();

  bool down = (digitalRead(switchInPin) == LOW);
  if (down && !button_down) ys_next_patch();
  button_down = down;

  if (millis() - last_report > 5000) {
    last_report = millis();
    Serial.print("CPU load of the sound: "); Serial.print(ym_load_permille() / 10.0f, 1); Serial.println(" %");
  }
}
