// The YM2612 MIDI synth (ym_synth.h) on a PC: plays a MIDI script, writes a stereo 16 bit WAV.
//   g++ -O2 -w -I ../synth_host/stub -I ../../arduino_sketches/libs/garvuino -o ym_synth_host ym_synth_host.cpp
#include <stdio.h>
#include <stdlib.h>
#include "Arduino.h"
unsigned long fake_millis = 0;
int fake_analog[8] = {0};
FakeSerial Serial;
#define YM_HOST
#include "ym2612_emu.h"
#include "ym_synth.h"

static FILE *out; static uint32_t total; static double carry; static const uint32_t RATE = 44100;
static void run_ms(int ms)
{
  for (int m = 0; m < ms; m++) {
    fake_millis++; ys_tick();
    carry += RATE / 1000.0;
    while (carry >= 1.0) { int32_t l, r; ym_step(&l, &r); int16_t s[2] = { (int16_t)l, (int16_t)r }; fwrite(s, 4, 1, out); total++; carry -= 1.0; }
  }
}
static void midi(uint8_t a, uint8_t b, uint8_t c) { ys_midi_byte(a); ys_midi_byte(b); ys_midi_byte(c); }
static void prog(uint8_t p) { ys_midi_byte(0xC0); ys_midi_byte(p); }

int main(int argc, char **argv)
{
  out = fopen(argc > 1 ? argv[1] : "out.wav", "wb");
  int patch = argc > 2 ? atoi(argv[2]) : 1;
  uint8_t hdr[44] = {0}; fwrite(hdr, 1, 44, out);
  ym_reset(); ym_set_rate(RATE); ys_init();
  prog(patch);
  midi(0x90, 60, 100); midi(0x90, 64, 100); midi(0x90, 67, 100); midi(0x90, 72, 100);   // 0..1000 chord
  run_ms(1000);
  midi(0x80, 60, 0); midi(0x80, 64, 0); midi(0x80, 67, 0); midi(0x80, 72, 0);
  run_ms(1200);                                           // 1000..2200 release / silence
  midi(0x90, 57, 100); run_ms(500); midi(0xE0, 127, 127); run_ms(500); midi(0xE0, 0, 64); midi(0x80, 57, 0);   // A3, bend up
  run_ms(1000);                                           // up to 3200
  midi(0x99, 36, 120); run_ms(250); midi(0x99, 38, 120); run_ms(250); midi(0x99, 42, 100); run_ms(150);
  midi(0x99, 46, 100); run_ms(400);                       // drums
  midi(0x90, 48, 20); run_ms(400); midi(0x80, 48, 0); run_ms(300);   // a soft note (velocity 20)
  midi(0x90, 48, 127); run_ms(400); midi(0x80, 48, 0); run_ms(300);  // the same, loud
  fseek(out, 0, SEEK_SET);
  uint32_t bytes = total * 4, v; uint16_t s;
  fwrite("RIFF", 1, 4, out); v = 36 + bytes; fwrite(&v, 4, 1, out); fwrite("WAVEfmt ", 1, 8, out);
  v = 16; fwrite(&v, 4, 1, out); s = 1; fwrite(&s, 2, 1, out); s = 2; fwrite(&s, 2, 1, out);
  v = RATE; fwrite(&v, 4, 1, out); v = RATE * 4; fwrite(&v, 4, 1, out); s = 4; fwrite(&s, 2, 1, out); s = 16; fwrite(&s, 2, 1, out);
  fwrite("data", 1, 4, out); fwrite(&bytes, 4, 1, out); fclose(out);
  fprintf(stderr, "%u frames @ %u Hz\n", total, RATE);
  return 0;
}
