// AY / YM chiptune player from SD card on a Cytron Maker Pi Pico (RP2040).
//
// Port of ay_emu_sd_player for the Raspberry Pi Pico family: no atmega8, the
// AY-3-8910 is emulated in the RP2040 itself (ay_emu.h, 44.1 kHz, PWM audio).
// Plays the same .rsf / .yrg files as the Garvuino (tunes/aym_tunes/1_75MHz/).
//
// Board: Cytron Maker Pi Pico. Pins used (check them against the Cytron pinout
// of your board revision, they are plain #defines below):
//   audio jack  GP18 (+ GP19)  PWM, mono signal on both pins. GP18 also drives the
//                              onboard buzzer: turn the buzzer slide switch OFF.
//   SD card     SPI1: GP10 SCK, GP11 MOSI, GP12 MISO, GP15 CS
//   button      GP20  (next song, active low)
//   LED         GP25  (Pico LED, blinks while the card can't be read)
//
// Arduino IDE: install "Raspberry Pi Pico/RP2040" by Earle Philhower (arduino-pico),
// board "Raspberry Pi Pico" (or "Generic RP2040"), CPU speed 125 MHz (default).
// The SD library comes with that core. Keep ay_emu.h in the sketch folder.
//
// Tunes are made for a given AY clock (default 1.75 MHz, AY_CLOCK in ay_emu.h).

#include <SPI.h>
#include <SD.h>

#define AY_PIN_L 18
#define AY_PIN_R 19            // same PWM slice as GP18; -1 to leave it free
#include "ay_emu.h"

const int SD_SCK = 10, SD_MOSI = 11, SD_MISO = 12, CS_Pin = 15;
const int switchInPin = 20;   // next song
const int LedPin = 25;

File dataFile;
File entry, root;

#define BUF_MAX 16*15
static byte buf[BUF_MAX];
static byte prev[16];            // previous frame (yrg)
static bool next_song = false;
unsigned long t;

void setup()
{
  pinMode(switchInPin, INPUT_PULLUP);
  pinMode(LedPin, OUTPUT);

  ay_begin();                    // start the AY emulator (PWM on GP18 / GP19)

  SPI1.setSCK(SD_SCK);
  SPI1.setTX(SD_MOSI);
  SPI1.setRX(SD_MISO);

  // blink the LED while the card can't be read
  while (!SD.begin(CS_Pin, SPI1)) {
    digitalWrite(LedPin, !digitalRead(LedPin));
    delay(250);
  }
  digitalWrite(LedPin, LOW);
  root = SD.open("/", FILE_READ);
}

// the button on D6 skips to the next song
static void check_button()
{
  if (digitalRead(switchInPin) == LOW) {
    digitalWrite(LedPin, HIGH);
    next_song = true;
    delay(100);
    while (digitalRead(switchInPin) == LOW);   // wait for release
    delay(100);
    digitalWrite(LedPin, LOW);
  }
}

// wait until 'ms' milliseconds are elapsed since the previous frame
static void wait_frame(unsigned long ms)
{
  while (millis() - t < ms) check_button();
  t = millis();
}

// ---- PLAY YRG FILE (14 registers + 2 spare bytes per frame, 50 Hz) -----------
void play_yrg()
{
  memset(prev, 0, sizeof(prev));
  while (dataFile.available() && !next_song) {
    byte bframes = dataFile.read(buf, BUF_MAX) / 16;
    for (byte frame = 0; frame < bframes && !next_song; frame++) {
      for (byte reg = 0; reg < 14; reg++) {
        byte v = buf[frame * 16 + reg];
        if (reg == 13 && v == 255) break;                 // no envelope retrigger
        if (reg == 13 || prev[reg] != v) ay_write(reg, v);
      }
      memcpy(prev, &buf[frame * 16], 14);
      wait_frame(20);
    }
  }
}

// ---- PLAY RSF FILE ----------------------------------------------------------
void play_rsf()
{
  word freq, offset;
  byte val, ptr = 0, count, mask2, mask1, delay_time, skip;

  if (dataFile.read(buf, 4) <= 0) return;                 // short file
  if (buf[0] != 'R' || buf[1] != 'S' || buf[2] != 'F') return;   // not RSF
  if (buf[3] != 3) return;                                // only RSF v3 is supported

  if (dataFile.read(buf, 14) == 0) return;
  memcpy(&freq, &buf[0], sizeof(word));
  memcpy(&offset, &buf[2], sizeof(word));
  if (freq == 0 || freq > 1000) return;                   // bad / too fast
  delay_time = 1000 / freq;

  dataFile.seek(offset);                                  // skip text info
  if ((count = dataFile.read(buf, BUF_MAX)) <= 0) return;

  while (!next_song) {
    if (ptr > count >> 1) {          // half of the buffer is played: refill it
      byte msize = count - ptr;
      memmove(buf, &buf[ptr], msize);
      if ((count = dataFile.read(&buf[msize], ptr)) <= 0) return;
      count += msize;
      ptr = 0;
    }
    val = buf[ptr++];
    skip = 1;
    switch (val) {
      case 255:
        break;
      case 254:
        skip = buf[ptr++];
        if (ptr >= count) return;
        break;
      default:
        mask2 = val;
        mask1 = buf[ptr++];
        byte reg = 0;
        while (mask1 != 0) {         // registers 0..7
          if (mask1 & 1) ay_write(reg, buf[ptr++]);
          mask1 >>= 1;
          reg++;
        }
        reg = 8;
        while (mask2 != 0) {         // registers 8..13
          if (mask2 & 1) ay_write(reg, buf[ptr++]);
          mask2 >>= 1;
          reg++;
        }
    }
    wait_frame((unsigned long)delay_time * skip);
  }
}

void loop()
{
  // find the next .yrg / .rsf file on the card
  byte file_type;
  for (;;) {
    file_type = 0;
    if (entry) entry.close();
    entry = root.openNextFile();
    if (!entry) {                    // end of the card: start again
      root.rewindDirectory();
      entry = root.openNextFile();
      if (!entry) { delay(500); continue; }   // empty card
    }
    if (entry.isDirectory()) continue;
    if (strcasestr(entry.name(), ".yrg")) { file_type = 1; break; }
    if (strcasestr(entry.name(), ".rsf")) { file_type = 2; break; }
  }

  ay_reset();
  next_song = false;
  dataFile = SD.open(entry.name(), FILE_READ);
  t = millis();

  if (file_type == 1) play_yrg();
  else                play_rsf();

  dataFile.close();
  entry.close();
}
