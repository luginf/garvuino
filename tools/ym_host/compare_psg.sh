#!/bin/bash
# Compare the C++ SN76489 with the Forth one of Lugforth on random scripts: the two are not identical
# (the Forth steps every 16 clocks, the C++ computes the average directly), the difference is printed.
#   compare_psg.sh /path/of/the/lugforth/checkout [seeds...]    (MILD=1: low tones, no noise)
LF=${1:?path of the lugforth checkout}; shift; SEEDS=${*:-1 2 3 4 5}
cd "$(dirname "$0")"; O=${TMPDIR:-/tmp}/psg_cmp; mkdir -p $O
g++ -O2 -w -I ../../arduino_sketches/libs/garvuino -o $O/psg_scenario psg_scenario.cpp || exit 1
for s in $SEEDS; do
  python3 gen_psg_scenario.py $s $O/p$s 60000 ${MILD:+mild}
  { echo "include $LF/examples/music/ym2612/ym2612.fs"; echo "include $LF/examples/music/ym2612/sn76489.fs"; cat $O/p$s.fs; } > $O/run$s.fs
  $LF/out/posix/lugforth $O/run$s.fs 2>&1 | sed 's/[[:space:]]*$//' > $O/forth$s.txt
  $O/psg_scenario $O/p$s.txt > $O/cpp$s.txt
  python3 - $O/forth$s.txt $O/cpp$s.txt $s <<'PY'
import sys, numpy as np
a = np.loadtxt(sys.argv[1]); b = np.loadtxt(sys.argv[2])
n = min(len(a), len(b))
a, b = a[:n], b[:n]
rms = np.sqrt((a ** 2).mean()); err = np.sqrt(((a - b) ** 2).mean())
c = np.corrcoef(a, b)[0, 1] if rms > 0 else 1
print("seed %s: %d frames, signal rms %.0f, difference rms %.0f (%.1f %%), correlation %.4f" % (sys.argv[3], n, rms, err, 100 * err / max(rms, 1), c))
PY
done
