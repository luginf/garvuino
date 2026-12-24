// Render a VGM file (YM2612 + SN76489) to a stereo 16 bit WAV with ym2612_emu.h.
//   g++ -O2 -I ../../arduino_sketches/libs/garvuino -o vgm2wav vgm2wav.cpp
//   ./vgm2wav song.vgm out.wav [rate_hz (0 = native chip rate, default 44100)] [loops]
#include <stdio.h>
#include <stdlib.h>
#define YM_HOST
#define YM_PSG
#include "ym2612_emu.h"
#include "vgm_player.h"

static uint8_t *data; static uint32_t len, pos;
static uint8_t g_get() { return pos < len ? data[pos++] : 0x66; }
static void g_seek(uint32_t p) { pos = p; }
static uint32_t g_tell() { return pos; }
static uint8_t g_pcm(uint32_t p) { return p < len ? data[p] : 0x80; }
static void g_ym(uint8_t part, uint8_t reg, uint8_t val) { ym_write(part, reg, val); }
static void g_psg(uint8_t v) { ym_psg_write(v); }

int main(int argc, char **argv)
{
  if (argc < 3) { fprintf(stderr, "usage: vgm2wav in.vgm out.wav [rate] [loops]\n"); return 1; }
  FILE *f = fopen(argv[1], "rb"); if (!f) { perror(argv[1]); return 1; }
  fseek(f, 0, SEEK_END); len = ftell(f); fseek(f, 0, SEEK_SET); data = (uint8_t *)malloc(len + 8); fread(data, 1, len, f); fclose(f);
  uint32_t rate = argc > 3 ? atoi(argv[3]) : 44100;
  vgm_loops_left = argc > 4 ? atoi(argv[4]) : 0;
  static const VgmIO io = { g_get, g_seek, g_tell, g_pcm, g_ym, g_psg };
  if (!vgm_open(&io)) { fprintf(stderr, "not a VGM file (or gzip: gunzip it first)\n"); return 1; }
  if (!vgm_ym_clock && !vgm_psg_clock) { fprintf(stderr, "no YM2612 or SN76489 in this file\n"); return 1; }
  ym_clock = vgm_ym_clock ? vgm_ym_clock : YM_CLOCK_DEFAULT; if (vgm_psg_clock) ym_psg_clock = vgm_psg_clock;
  ym_reset(); ym_set_rate(rate);
  uint32_t out_rate = rate ? rate : ym_rate_native();
  FILE *o = fopen(argv[2], "wb"); uint8_t hdr[44] = {0}; fwrite(hdr, 1, 44, o);
  uint64_t t = 0, frames = 0; uint32_t w;
  while ((w = vgm_step()) != 0) {
    t += w; uint64_t want = t * out_rate / 44100;
    for (; frames < want; frames++) { int32_t l, r; ym_step(&l, &r); int16_t s[2] = { (int16_t)l, (int16_t)r }; fwrite(s, 4, 1, o); }
  }
  uint32_t bytes = (uint32_t)frames * 4, v; uint16_t s;
  fseek(o, 0, SEEK_SET); fwrite("RIFF", 1, 4, o); v = 36 + bytes; fwrite(&v, 4, 1, o); fwrite("WAVEfmt ", 1, 8, o);
  v = 16; fwrite(&v, 4, 1, o); s = 1; fwrite(&s, 2, 1, o); s = 2; fwrite(&s, 2, 1, o);
  fwrite(&out_rate, 4, 1, o); v = out_rate * 4; fwrite(&v, 4, 1, o); s = 4; fwrite(&s, 2, 1, o); s = 16; fwrite(&s, 2, 1, o);
  fwrite("data", 1, 4, o); fwrite(&bytes, 4, 1, o); fclose(o);
  fprintf(stderr, "wrote %s: %llu frames at %u Hz (%.1f s)\n", argv[2], (unsigned long long)frames, out_rate, (double)frames / out_rate);
  return 0;
}
