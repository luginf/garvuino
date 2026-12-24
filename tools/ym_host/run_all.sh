#!/bin/bash
# All the PC tests of the YM2612 emulator and synth.  ./run_all.sh [/path/of/the/lugforth/checkout]
# With the Lugforth checkout built (python3 configure.py && ninja out/posix/lugforth) the C++ emulator is also
# compared sample by sample with the Forth one.
set -e
cd "$(dirname "$0")"
O=${TMPDIR:-/tmp}/ym_host; mkdir -p $O
L=../../arduino_sketches/libs/garvuino
g++ -O2 -w -I $L -o $O/ym_test ym_test.cpp && $O/ym_test | grep -E "FAIL|PASS"
g++ -O2 -w -I ../synth_host/stub -I $L -o $O/ym_synth_host ym_synth_host.cpp
for p in 0 1 2 3 4; do $O/ym_synth_host $O/ys$p.wav $p 2>/dev/null; done
python3 analyse.py $O | grep -E "FAIL|ALL OK|SOME"
g++ -O2 -w -I $L -o $O/psg_test psg_test.cpp && $O/psg_test | grep -E "FAIL|ALL PASS"
g++ -O2 -w -I $L -o $O/vgm2wav vgm2wav.cpp
python3 gen_scenario.py 3 $O/sc3 20000 && python3 make_test_vgm.py $O/sc3.txt $O/t.vgm && $O/vgm2wav $O/t.vgm $O/t.wav 44100 2>&1 | tail -1
if [ -n "$1" ] && [ -x "$1/out/posix/lugforth" ]; then ./compare_forth.sh "$1" 1 2 3 4 5; ./compare_psg.sh "$1" 1 2 3 4 5 6; else echo "(no Lugforth checkout given: Forth comparison skipped)"; fi
