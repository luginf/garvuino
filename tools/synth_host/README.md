# synth_host

PC tests for the software synths. They compile the real `.ino` sketches against stub Arduino headers (`stub/Arduino.h`), play a scripted MIDI sequence and analyse the rendered WAV files (pitches, silence after release, pitch bend, drums).

    ./run_all.sh [output_dir]

It builds and checks: the SN76489, NES, Game Boy, SID, subtractive, wavetable and FM synths, the AY MIDI synth and the AY sequencer, plus `sid_test.cpp` (ADSR timing, pulse width, filter modes, oscillator sync, noise) and `seq_test.cpp` (sequencer clock, patterns, scales, arpeggio, drums). Needs g++, python3 and numpy.

The AVR cycle counts quoted in CLAUDE.md were measured with simavr (`apt-get install simavr libsimavr-dev`) by running the `*_sample()` functions 2000 times on an emulated ATmega328P.
