#!/bin/bash
# Build and render every synth sketch on the PC, then analyse the WAV files.
set -e
cd "$(dirname "$0")"
OUT=${1:-/tmp/synth_host}; mkdir -p "$OUT"
S=../../arduino_sketches
declare -A SK=(
  [sn]="chiptune/sn_emu_midi_synth/sn_emu_midi_synth.ino sn_sample"
  [nes]="chiptune/nes_emu_midi_synth/nes_emu_midi_synth.ino nes_sample"
  [gb]="chiptune/gb_emu_midi_synth/gb_emu_midi_synth.ino gb_sample"
  [sid]="sid/sid_emu_midi_synth/sid_emu_midi_synth.ino sid_sample"
  [sub]="synths/sub_midi_synth/sub_midi_synth.ino sub_sample"
  [wt]="synths/wavetable_midi_synth/wavetable_midi_synth.ino wt_sample"
  [fm]="synths/fm_midi_synth/fm_midi_synth.ino fm_sample"
)
for k in "${!SK[@]}"; do
  set -- ${SK[$k]}
  g++ -O2 -w -DGARV_HOST -I stub -I $S/libs/garvuino -I $S/$(dirname $1) \
      -DSKETCH="\"$S/$1\"" -DSAMPLE_FN=$2 -o $OUT/${k}_host synth_host.cpp
  $OUT/${k}_host $OUT/$k.wav
done
python3 analyse.py $OUT
# targeted tests
g++ -O2 -w -DGARV_HOST -I stub -I $S/libs/garvuino -o $OUT/sid_test sid_test.cpp && $OUT/sid_test
g++ -O2 -w -I $S/libs/garvuino -o $OUT/seq_test seq_test.cpp && $OUT/seq_test
# the AY sketches must at least build and make sound on the PC
for sk in avray/ay_emu_midi_synth/ay_emu_midi_synth.ino avray/ay_emu_sequencer/ay_emu_sequencer.ino; do
  g++ -O2 -w -DGARV_HOST -I stub -I $S/libs/garvuino -I $S/$(dirname $sk) -DSKETCH="\"$S/$sk\"" -DSAMPLE_FN=ay_sample -o $OUT/ay_host synth_host.cpp
  $OUT/ay_host $OUT/ay.wav
  python3 - $OUT/ay.wav "$sk" <<'PY'
import sys, wave, numpy as np
w = wave.open(sys.argv[1]); x = np.frombuffer(w.readframes(w.getnframes()), np.uint8).astype(float)
print("  ok  " if x.std() > 3 else "  FAIL", sys.argv[2], "renders audio, std %.1f" % x.std())
sys.exit(0 if x.std() > 3 else 1)
PY
done
