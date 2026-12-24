// Sega Mega Drive / Genesis music (.vgm files with a YM2612 and an SN76489) from an SD card, on a
// Cytron Maker Pi Pico (RP2040). The YM2612 FM chip is emulated in the Pico (ym2612_emu.h,
// a C++ translation of the Forth emulator of the Lugforth project), stereo on the audio jack.
//
// Same board wiring as ay_emu_sd_player_maker_pi_pico:
//   audio jack  GP18 (left) + GP19 (right), PWM     (GP18 also drives the onboard buzzer: switch it OFF)
//   SD card     SPI1: GP10 SCK, GP11 MOSI, GP12 MISO, GP15 CS
//   button      GP20  (next song, active low)
//   LED         GP25  (blinks while the card can't be read, lit while a song plays)
//
// Put uncompressed .vgm files in the root of the card (a .vgz is a gzip: gunzip it on the PC).
// Played: the YM2612 (with its PCM drums on the DAC) and the SN76489 PSG (the three square
// waves and the noise of the Mega Drive; a file with only an SN76489, like Master System or
// BBC Micro tunes, plays too). Files of other chips (no YM2612 and no SN76489) are skipped.
//
// The USB serial port prints the load of the CPU taken by the sound interrupt, in %. If it is
// close to 100 % the sound will break: lower YM_PICO_RATE below (20000 for example).
//
// Arduino IDE: arduino-pico core by Earle Philhower, board "Raspberry Pi Pico", CPU 125 MHz.
// Keep ym2612_emu.h, sn76489_emu.h and vgm_player.h in the sketch folder.

#include <SPI.h>
#include <SD.h>

// #define YM_PICO_RATE 20000        // output rate in Hz (default 24000 at 125 MHz): lower = less CPU
#define YM_PSG                       // also emulate the SN76489 (comment it out to skip the PSG)
#include "ym2612_emu.h"
#include "vgm_player.h"

#define VGM_LOOPS 0                  // how many more times a song with a loop point is repeated

const int SD_SCK = 10, SD_MOSI = 11, SD_MISO = 12, CS_Pin = 15;
const int switchInPin = 20;
const int LedPin = 25;

static File root, entry, vf, pf;
static uint8_t vbuf[512], pbuf[512];
static uint32_t vbase, vn, vi;                       // the command stream: buffer of the file
static uint32_t pbase = 0xFFFFFFFF, pn;              // the PCM data of the DAC: another window

static uint8_t g_get()
{
  if (vi >= vn) {                                    // refill
    vbase += vn; vi = 0;
    vf.seek(vbase);
    vn = vf.read(vbuf, sizeof(vbuf));
    if (vn == 0) return 0x66;                        // end of file: end of the data
  }
  return vbuf[vi++];
}
static void g_seek(uint32_t p)
{
  if (p >= vbase && p < vbase + vn) { vi = p - vbase; return; }
  vbase = p; vn = 0; vi = 0;
}
static uint32_t g_tell() { return vbase + vi; }
static uint8_t g_pcm(uint32_t p)
{
  if (p < pbase || p >= pbase + pn) {
    pbase = p & ~511UL; pf.seek(pbase); pn = pf.read(pbuf, sizeof(pbuf));
    if (p < pbase || p >= pbase + pn) return 0x80;
  }
  return pbuf[p - pbase];
}
static void g_ym(uint8_t part, uint8_t reg, uint8_t val) { ym_write(part, reg, val); }
static void g_psg(uint8_t val) { ym_psg_write(val); }
static const VgmIO io = { g_get, g_seek, g_tell, g_pcm, g_ym, g_psg };

static bool next_song = false;
static void check_button()
{
  if (digitalRead(switchInPin) == LOW) {
    next_song = true;
    delay(100);
    while (digitalRead(switchInPin) == LOW) ;
    delay(100);
  }
}

void setup()
{
  Serial.begin(115200);
  pinMode(switchInPin, INPUT_PULLUP);
  pinMode(LedPin, OUTPUT);
  ym_begin();
  SPI1.setSCK(SD_SCK); SPI1.setTX(SD_MOSI); SPI1.setRX(SD_MISO);
  while (!SD.begin(CS_Pin, SPI1)) { digitalWrite(LedPin, !digitalRead(LedPin)); delay(250); }
  digitalWrite(LedPin, LOW);
  root = SD.open("/", FILE_READ);
}

static void play(const char *name)
{
  vf = SD.open(name, FILE_READ); pf = SD.open(name, FILE_READ);
  vbase = 0; vn = 0; vi = 0; pbase = 0xFFFFFFFF; pn = 0;
  if (vf && pf && vgm_open(&io) && (vgm_ym_clock || vgm_psg_clock)) {
    Serial.print("playing "); Serial.print(name); Serial.print(", YM2612 clock "); Serial.print(vgm_ym_clock);
    Serial.print(", SN76489 clock "); Serial.println(vgm_psg_clock);
    vgm_loops_left = VGM_LOOPS;
    ym_hard_reset(vgm_ym_clock, vgm_psg_clock);
    digitalWrite(LedPin, HIGH);
    uint32_t start = ym_samples, rate = F_CPU / (YM_PICO_WRAP + 1);
    uint64_t t = 0; uint32_t w, lastreport = millis();
    next_song = false;
    while (!next_song && (w = vgm_step()) != 0) {
      t += w;
      uint32_t target = (uint32_t)(t * rate / 44100);        // samples of the chip to wait for
      while ((uint32_t)(ym_samples - start) < target && !next_song) {
        check_button();
        if (millis() - lastreport > 5000) {
          lastreport = millis();
          Serial.print("CPU load of the sound: "); Serial.print(ym_load_permille() / 10.0f, 1); Serial.println(" %");
        }
      }
    }
    digitalWrite(LedPin, LOW);
  } else {
    Serial.print("skipped "); Serial.println(name);
  }
  vf.close(); pf.close();
}

void loop()
{
  for (;;) {                                         // next .vgm file of the card
    if (entry) entry.close();
    entry = root.openNextFile();
    if (!entry) { root.rewindDirectory(); entry = root.openNextFile(); if (!entry) { delay(500); continue; } }
    if (!entry.isDirectory() && strcasestr(entry.name(), ".vgm")) break;
  }
  play(entry.name());
  ym_hard_reset();
}
