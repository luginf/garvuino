// Run a scenario.txt (see gen_scenario.py) on the C++ YM2612 and print "left right" per frame.
#include <stdio.h>
#define YM_HOST
#include "ym2612_emu.h"
int main(int argc, char **argv)
{
  FILE *f = fopen(argv[1], "r"); char c; int a, b, d, n;
  ym_reset(); ym_set_rate(0);
  while (fscanf(f, " %c", &c) == 1) {
    if (c == 'w') { fscanf(f, "%d %d %d", &a, &b, &d); ym_write(a, b, d); }
    else { fscanf(f, "%d", &n); for (int i = 0; i < n; i++) { int32_t l, r; ym_step(&l, &r); printf("%d %d\n", l, r); } }
  }
  return 0;
}
