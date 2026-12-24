#!/bin/bash
# Compare the C++ YM2612 with the Forth one of Lugforth, sample by sample.
#   compare_forth.sh /path/to/lugforth-checkout [seeds...]
# needs the checkout of https://github.com/luginf/lugforth built (python3 configure.py && ninja out/posix/lugforth)
LF=${1:?path of the lugforth checkout}; shift; SEEDS=${*:-1 2 3 4 5}
cd "$(dirname "$0")"; O=${TMPDIR:-/tmp}/ym_cmp; mkdir -p $O
g++ -O2 -w -I ../../arduino_sketches/libs/garvuino -o $O/ym_scenario ym_scenario.cpp || exit 1
rc=0
for s in $SEEDS; do
  python3 gen_scenario.py $s $O/sc$s 40000
  { echo "include $LF/examples/music/ym2612/ym2612.fs"; cat $O/sc$s.fs; } > $O/run$s.fs
  $LF/out/posix/lugforth $O/run$s.fs 2>&1 | sed "s/[[:space:]]*$//" > $O/forth$s.txt
  $O/ym_scenario $O/sc$s.txt > $O/cpp$s.txt
  if cmp -s $O/forth$s.txt $O/cpp$s.txt; then echo "seed $s: identical ($(wc -l < $O/cpp$s.txt) frames)"
  else echo "seed $s: DIFFERENT"; diff $O/forth$s.txt $O/cpp$s.txt | head -4; rc=1; fi
done
exit $rc
