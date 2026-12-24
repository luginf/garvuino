#!/bin/bash
# Count the Thumb-1 (Cortex-M0+, RP2040) instructions the YM2612 core needs for one sample, with the six
# channels sounding, by running it under qemu-user. Instructions, not cycles: a Cortex-M0+ takes about
# 1.3 to 1.4 cycles per instruction on this kind of code (loads and taken branches cost 2).
#   apt-get install gcc-arm-linux-gnueabi g++-arm-linux-gnueabi qemu-user
#   ./bench_thumb.sh            prints the count for algorithm 4 (two pairs), 7 (four carriers), without / with LFO
cd "$(dirname "$0")"; O=${TMPDIR:-/tmp}/ym_bench; mkdir -p $O
INC=../../arduino_sketches/libs/garvuino
# the core is built for armv6-m (Thumb-1); the small main is built for the ARM Linux of qemu-user
arm-linux-gnueabi-g++ -mthumb -march=armv6-m -O2 -w -I $INC -c -o $O/core.o bench/core_arm.cpp || exit 1
arm-linux-gnueabi-objcopy --remove-section .ARM.attributes $O/core.o $O/core2.o   # no architecture clash at link time
arm-linux-gnueabi-g++ -mthumb -march=armv7-a -O2 -w -c -o $O/main.o bench/main_arm.cpp || exit 1
arm-linux-gnueabi-g++ -static -o $O/bench $O/main.o $O/core2.o || exit 1
RANGE=$(arm-linux-gnueabi-nm -n -S $O/bench | python3 -c '
import sys,re
s=[(int(p[0],16),int(p[1],16)) for p in (l.split() for l in sys.stdin) if len(p)==4 and re.match(r"_ZL\d+(ym|psg)_|bench_(init|run)",p[3]) and p[2] in "tT"]
print("0x%x..0x%x"%(min(a for a,_ in s),max(a+b for a,b in s)))')
count() { qemu-arm -one-insn-per-tb -d exec,nochain -dfilter $RANGE -D $O/exec.log $O/bench $1 $2 $3 >/dev/null; wc -l < $O/exec.log; }
for cfg in "4 0" "4 1" "7 0" "7 1" "4 8" "4 9"; do set -- $cfg
  a=$(count $1 500 $2); b=$(count $1 1500 $2)
  case $2 in 8) w="nothing sounds";; 9) w="only the SN76489 (3 tones + noise)";; *) w="algorithm $1, LFO $2";; esac
  echo "$w: $(( (b-a)/1000 )) Thumb-1 instructions per sample"
done
