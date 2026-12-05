// Host test for ay_synth.h + ay_emu.h: plays a few MIDI events and renders a WAV.
//   g++ -O2 -I stub -o synth_test synth_test.cpp && ./synth_test out.wav
#define AY_HOST
#include <stdio.h>
#include "../../arduino_sketches/libs/garvuino/ay_emu.h"
unsigned long fake_millis = 0;
#include "../../arduino_sketches/libs/garvuino/ay_synth.h"

static FILE *out; static uint32_t total;
static void run_ms(int ms) {
  for (int m = 0; m < ms; m++) {
    fake_millis++; synth_tick();
    for (unsigned i = 0; i < AY_SAMPLE_RATE / 1000; i++) { fputc(ay_sample(), out); total++; }
  }
}
static void midi(uint8_t a, uint8_t b, uint8_t c) { synth_midi_byte(a); synth_midi_byte(b); synth_midi_byte(c); }

int main(int argc, char **argv) {
  out = fopen(argc > 1 ? argv[1] : "synth.wav", "wb");
  uint8_t hdr[44] = {0}; fwrite(hdr, 1, 44, out);
  ay_reset(); synth_init();
  // 1) chord C4 E4 G4, patch 1 (sustained lead) -> expect 262 / 330 / 392 Hz
  synth_midi_byte(0xC0); synth_midi_byte(1);
  midi(0x90, 60, 100); midi(0x90, 64, 100); midi(0x90, 67, 100); run_ms(1000);
  midi(0x80, 60, 0); midi(0x80, 64, 0); midi(0x80, 67, 0); run_ms(500);
  // 2) 4th note steals a voice (polyphony 3)
  midi(0x90, 72, 100); midi(0x90, 74, 100); midi(0x90, 76, 100); midi(0x90, 79, 100); run_ms(500);
  midi(0xB0, 123, 0); run_ms(500);
  // 3) pitch bend up a tone on A4 (440 -> ~494)
  midi(0x90, 69, 100); run_ms(300); midi(0xE0, 127, 127); run_ms(600); midi(0xE0, 0, 64); midi(0x80, 69, 0); run_ms(300);
  // 4) buzz bass A1 (55 Hz) patch 4
  synth_midi_byte(0xC0); synth_midi_byte(4); midi(0x90, 33, 100); run_ms(800); midi(0x80, 33, 0); run_ms(300);
  // 5) drums on channel 10: kick, snare, closed hat, open hat
  midi(0x99, 36, 120); run_ms(250); midi(0x99, 38, 120); run_ms(250); midi(0x99, 42, 100); run_ms(150); midi(0x99, 46, 100); run_ms(400);
  fseek(out, 0, SEEK_SET);
  uint32_t rate = AY_SAMPLE_RATE, v; uint16_t s;
  fwrite("RIFF", 1, 4, out); v = 36 + total; fwrite(&v, 4, 1, out);
  fwrite("WAVEfmt ", 1, 8, out); v = 16; fwrite(&v, 4, 1, out); s = 1; fwrite(&s, 2, 1, out); fwrite(&s, 2, 1, out);
  fwrite(&rate, 4, 1, out); fwrite(&rate, 4, 1, out); s = 1; fwrite(&s, 2, 1, out); s = 8; fwrite(&s, 2, 1, out);
  fwrite("data", 1, 4, out); fwrite(&total, 4, 1, out); fclose(out);
  return 0;
}
