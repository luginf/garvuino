// Run a scenario of gen_psg_scenario.py on the C++ SN76489 at the native rate of the YM2612 (53267 Hz).
#include <stdio.h>
#include "sn76489_emu.h"
int main(int argc, char **argv)
{
  FILE *f = fopen(argv[1], "r"); char c; int a;
  psg_reset(3579545, 53267);
  while (fscanf(f, " %c %d", &c, &a) == 2) {
    if (c == 'p') psg_write(a);
    else for (int i = 0; i < a; i++) printf("%d\n", psg_step());
  }
}
