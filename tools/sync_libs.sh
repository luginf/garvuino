#!/bin/bash
# The Arduino IDE only sees files in the sketch folder, so the shared headers of
# arduino_sketches/libs/garvuino/ are copied into every sketch that uses them.
# Edit the masters in libs/garvuino/, then run this script (or "sync_libs.sh --check").
cd "$(dirname "$0")/../arduino_sketches" || exit 1
L=libs/garvuino
declare -A USES=(
  [avray/ay_emu_sd_player]="ay_emu.h"
  [pico/ay_emu_sd_player_maker_pi_pico]="ay_emu.h"
  [pico/ay_emu_midi_synth_maker_pi_pico]="ay_emu.h ay_synth.h"
  [pico/ym2612_vgm_player_maker_pi_pico]="ym2612_emu.h sn76489_emu.h vgm_player.h"
  [pico/ym2612_midi_synth_maker_pi_pico]="ym2612_emu.h ym_synth.h poly_synth.h"
  [avray/ay_emu_midi_synth]="ay_emu.h ay_synth.h"
  [avray/ay_atmega8_midi_synth]="ay_synth.h"
  [avray/ay_emu_sequencer]="ay_emu.h ay_synth.h seq_engine.h pots.h"
  [chiptune/sn_emu_midi_synth]="audio_pwm.h sn_emu.h poly_synth.h"
  [chiptune/nes_emu_midi_synth]="audio_pwm.h nes_emu.h poly_synth.h"
  [chiptune/gb_emu_midi_synth]="audio_pwm.h gb_emu.h poly_synth.h pots.h"
  [sid/sid_emu_midi_synth]="audio_pwm.h dsp_common.h sid_emu.h poly_synth.h pots.h"
  [synths/sub_midi_synth]="audio_pwm.h dsp_common.h sub_synth.h poly_synth.h pots.h"
  [synths/wavetable_midi_synth]="audio_pwm.h dsp_common.h wt_synth.h poly_synth.h pots.h"
  [synths/fm_midi_synth]="audio_pwm.h dsp_common.h fm_synth.h poly_synth.h pots.h"
)
rc=0
for d in "${!USES[@]}"; do
  for h in ${USES[$d]}; do
    if [ "$1" == "--check" ]; then
      cmp -s "$L/$h" "$d/$h" || { echo "out of date: $d/$h"; rc=1; }
    else
      cp "$L/$h" "$d/$h"
    fi
  done
done
[ "$1" == "--check" ] && [ $rc == 0 ] && echo "all copies are up to date"
exit $rc
