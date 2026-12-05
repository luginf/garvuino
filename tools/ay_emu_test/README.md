# ay_emu_test

PC tests for the software AY emulator (`arduino_sketches/libs/garvuino/ay_emu.h`) and the MIDI synth engine (`ay_synth.h`). They compile the very same code that runs on the Arduino.

    # render an RSF tune to a WAV file (mono, 8 bit, 31250 Hz)
    gcc -O2 -o ay_emu_test ay_emu_test.c
    ./ay_emu_test ../../tunes/aym_tunes/1_75MHz/rsf/garvalf_-_aym_-_le_droit_chemin.rsf out.wav 20
    ./ay_emu_test --tone tone.wav          # A440 test tone

    # play a scripted MIDI sequence (chords, voice stealing, bend, buzz bass, drums)
    g++ -O2 -I stub -o synth_test synth_test.cpp
    ./synth_test synth.wav

The Arduino sketches contain copies of `ay_emu.h` / `ay_synth.h` (the IDE needs them in the sketch folder). Edit the masters in `arduino_sketches/libs/garvuino/` and copy them back into the sketches.
