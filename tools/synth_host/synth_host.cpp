// Host test for the chip emulators / synth engines: compiles a real .ino sketch
// against stub Arduino headers, plays a scripted MIDI sequence and renders a WAV.
//
//   g++ -O2 -DGARV_HOST -I stub -I ../../arduino_sketches/libs/garvuino \
//       -DSKETCH='"../../arduino_sketches/chiptune/sn_emu_midi_synth/sn_emu_midi_synth.ino"' \
//       -DSAMPLE_FN=sn_sample -o sn_host synth_host.cpp && ./sn_host out.wav
#include <stdio.h>
#include <stdlib.h>
#include "Arduino.h"
unsigned long fake_millis = 0;
int fake_analog[8] = {0};
FakeSerial Serial;

#include SKETCH
#if !defined(AUDIO_RATE) && defined(AY_SAMPLE_RATE)
#define AUDIO_RATE AY_SAMPLE_RATE
#endif
#ifndef AUDIO_RATE
#error AUDIO_RATE not defined
#endif

static FILE *out; static uint32_t total; static double carry;
static void run_ms(int ms)
{
  for (int m = 0; m < ms; m++) {
    fake_millis++;
    loop();
    carry += AUDIO_RATE / 1000.0;
    while (carry >= 1.0) { fputc(SAMPLE_FN(), out); total++; carry -= 1.0; }
  }
}
static void midi(uint8_t a, uint8_t b, uint8_t c) { Serial.push(a); Serial.push(b); Serial.push(c); }
static void prog(uint8_t p) { Serial.push(0xC0); Serial.push(p); }

int main(int argc, char **argv)
{
  out = fopen(argc > 1 ? argv[1] : "out.wav", "wb");
  uint8_t hdr[44] = {0}; fwrite(hdr, 1, 44, out);
  setup();
  prog(1);
  // t = 0..1000 : chord C4 E4 G4 (+ C5 for 4 voice synths)
  midi(0x90, 60, 100); midi(0x90, 64, 100); midi(0x90, 67, 100);
#if POLY_VOICES >= 4
  midi(0x90, 72, 100);
#endif
  run_ms(1000);
  midi(0x80, 60, 0); midi(0x80, 64, 0); midi(0x80, 67, 0); midi(0x80, 72, 0);
  run_ms(600);                                    // 1000..1600 release / silence
  // 1600..2400: A3 alone, 2400..3000 pitch bend up a tone
  midi(0x90, 57, 100); run_ms(500); midi(0xE0, 127, 127); run_ms(500); midi(0xE0, 0, 64); midi(0x80, 57, 0);
  run_ms(500);                                    // up to 3100
#ifdef POLY_DRUMS
  midi(0x99, 36, 120); run_ms(250); midi(0x99, 38, 120); run_ms(250); midi(0x99, 42, 100); run_ms(150);
  midi(0x99, 46, 100); run_ms(400);
#endif
  fseek(out, 0, SEEK_SET);
  uint32_t rate = AUDIO_RATE, v; uint16_t s;
  fwrite("RIFF", 1, 4, out); v = 36 + total; fwrite(&v, 4, 1, out);
  fwrite("WAVEfmt ", 1, 8, out); v = 16; fwrite(&v, 4, 1, out); s = 1; fwrite(&s, 2, 1, out); fwrite(&s, 2, 1, out);
  fwrite(&rate, 4, 1, out); fwrite(&rate, 4, 1, out); s = 1; fwrite(&s, 2, 1, out); s = 8; fwrite(&s, 2, 1, out);
  fwrite("data", 1, 4, out); fwrite(&total, 4, 1, out); fclose(out);
  fprintf(stderr, "%u samples @ %u Hz\n", total, (unsigned)AUDIO_RATE);
  return 0;
}
