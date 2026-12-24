// The YM2612 core alone (6 channels sounding), compiled for a Cortex-M0+ (Thumb-1) by bench_thumb.sh.
#include <stdint.h>
#define YM_HOST
#include "ym2612_emu.h"
extern "C" void bench_init(int alg, int lfo)
{
  ym_reset(); ym_set_rate(44100);
  uint8_t p[48] = {0};
  for (int k = 0; k < 4; k++) { uint8_t *q = p + k * 11; q[1] = k + 1; q[2] = 10 * k; q[4] = 31; q[9] = 7; }
  p[44] = alg; p[45] = 4; p[47] = lfo ? 3 : 0; p[46] = lfo ? 2 : 0;
  if (lfo) ym_write(0, 0x22, 0x0f);
  for (int c = 0; c < 6; c++) { ym_patch(p, c); ym_freq(c, 700 + c * 31, 3 + (c & 1)); ym_on(c); }
}
extern "C" int bench_run(int n) { int32_t l, r, acc = 0; for (int i = 0; i < n; i++) { ym_step(&l, &r); acc += l ^ r; } return acc; }
