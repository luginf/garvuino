/*
 * Host test for arduino_sketches/libs/garvuino/ay_emu.h
 * Renders an RSF tune (see tunes/aym_tunes) to a mono 8 bit WAV file using the
 * very same emulator code that runs on the Arduino.
 *
 *   gcc -O2 -o ay_emu_test ay_emu_test.c
 *   ./ay_emu_test tune.rsf out.wav [seconds]
 *   ./ay_emu_test --tone out.wav        (A440 test tone, checks the pitch)
 */
#define AY_HOST
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../arduino_sketches/libs/garvuino/ay_emu.h"

static void wav_header(FILE *f, uint32_t n)
{
  uint32_t rate = AY_SAMPLE_RATE, v;
  uint16_t s;
  fwrite("RIFF", 1, 4, f); v = 36 + n; fwrite(&v, 4, 1, f);
  fwrite("WAVEfmt ", 1, 8, f); v = 16; fwrite(&v, 4, 1, f);
  s = 1; fwrite(&s, 2, 1, f); fwrite(&s, 2, 1, f);
  fwrite(&rate, 4, 1, f); fwrite(&rate, 4, 1, f);
  s = 1; fwrite(&s, 2, 1, f); s = 8; fwrite(&s, 2, 1, f);
  fwrite("data", 1, 4, f); fwrite(&n, 4, 1, f);
}

int main(int argc, char **argv)
{
  if (argc < 3) { fprintf(stderr, "usage: %s tune.rsf out.wav [seconds] | --tone out.wav\n", argv[0]); return 1; }
  FILE *out = fopen(argv[2], "wb");
  if (!out) return 1;
  wav_header(out, 0);
  uint32_t total = 0;
  ay_reset();

  if (!strcmp(argv[1], "--tone")) {
    // A440: period = clock/16/440
    uint16_t p = (AY_CLOCK / 16 + 220) / 440;
    ay_write(0, p & 255); ay_write(1, p >> 8);
    ay_write(7, 0x3E); ay_write(8, 15);
    for (uint32_t i = 0; i < AY_SAMPLE_RATE * 2; i++) { fputc(ay_sample(), out); total++; }
  } else {
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror("rsf"); return 1; }
    uint8_t h[18];
    if (fread(h, 1, 18, f) != 18 || memcmp(h, "RSF", 3) || h[3] != 3) { fprintf(stderr, "not RSF v3\n"); return 1; }
    uint16_t freq = h[4] | (h[5] << 8), off = h[6] | (h[7] << 8);
    // header: "RSF",3, then freq(2) offset(2) ... (same layout as avray_sd_sketch)
    freq = h[4] | (h[5] << 8); off = h[6] | (h[7] << 8);
    double secs = argc > 3 ? atof(argv[3]) : 20;
    fseek(f, off, SEEK_SET);
    uint8_t *d = malloc(1 << 20); size_t n = fread(d, 1, 1 << 20, f), p = 0;
    uint32_t spf = AY_SAMPLE_RATE / freq, frames = 0;
    while (p < n && frames < secs * freq) {
      uint8_t val = d[p++]; uint32_t skip = 1;
      if (val == 255) {}
      else if (val == 254) skip = d[p++];
      else {
        uint8_t mask2 = val, mask1 = d[p++], reg = 0;
        while (mask1) { if (mask1 & 1) ay_write(reg, d[p++]); mask1 >>= 1; reg++; }
        reg = 8;
        while (mask2) { if (mask2 & 1) ay_write(reg, d[p++]); mask2 >>= 1; reg++; }
      }
      for (uint32_t k = 0; k < skip * spf; k++) { fputc(ay_sample(), out); total++; }
      frames += skip;
    }
  }
  fseek(out, 0, SEEK_SET); wav_header(out, total); fclose(out);
  fprintf(stderr, "wrote %u samples at %u Hz\n", total, (unsigned)AY_SAMPLE_RATE);
  return 0;
}
