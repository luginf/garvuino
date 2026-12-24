# ym_host

PC tests for the YM2612 (Sega Mega Drive FM chip) emulator `arduino_sketches/libs/garvuino/ym2612_emu.h`, the VGM player `vgm_player.h` and the FM synth `ym_synth.h`.

    ./run_all.sh [/path/of/the/lugforth/checkout]

* `ym_test.cpp`: pitch (A3 A4 A5), MUL, TL, key off, envelope time, LFO, timer A, the six channels, pan, at the native chip rate (53267 Hz) and at 44100 / 32000 Hz (the rate of the Pico).
* `compare_forth.sh`: the C++ emulator is a translation of the Forth one of the [Lugforth](https://github.com/luginf/lugforth) project (`examples/music/ym2612/ym2612.fs`). `gen_scenario.py` writes a random register script (patches with SSG-EG, AM, detune, LFO, channel 3 special mode, timers and CSM, DAC, pan, key on/off) once as text for `ym_scenario.cpp` and once as Forth; both emulators run it and **every sample has to be the same** (12 seeds of 40000 frames checked identical). Needs a Lugforth checkout built with `python3 configure.py && ninja out/posix/lugforth`.
* `vgm2wav.cpp`: renders a VGM file (YM2612 part) to a stereo WAV: `./vgm2wav song.vgm out.wav [rate (0 = native)] [loops]`. `make_test_vgm.py` makes a small VGM (registers + PCM data block for the DAC); its WAV is byte for byte the one of `vgm.fs` of Lugforth.
* `ym_synth_host.cpp` + `analyse.py`: the MIDI synth plays a script (chord, release, pitch bend, drums, soft and loud notes) for the 5 patches, the WAV is checked (pitches, silence, drums, velocity).
* `psg_test.cpp`: the SN76489 alone (pitch, attenuation, three channels, noise, at 53267 / 44100 / 24000 Hz). `compare_psg.sh` runs random scripts through the Forth `sn76489.fs` and the C++ one and prints the difference: they are **not identical** (the Forth steps the chip every 16 clocks and averages, the C++ computes the mean of each square from its toggle times), the correlation is 0.90 to 0.995. `make_psg_vgm.py` makes a VGM from such a script (compare `vgm2wav` with `vgm.fs`: correlation 0.995).
* `bench_thumb.sh`: counts the Thumb-1 (Cortex-M0+) instructions of one sample with the six channels sounding, under qemu-user (needs `gcc-arm-linux-gnueabi g++-arm-linux-gnueabi qemu-user`). Last result: about 2750 instructions (3450 with the LFO) with the PSG, 2400 without; the PSG alone costs 100 to 340.

What these tests cannot say: how it sounds on a real board, and the real cycles of the RP2040 (instructions are counted, cycles are estimated at 1.3 to 1.4 per instruction).

`ym2612_emu.h` is under the Apache License 2.0 like the Forth original (same author); `vgm_player.h` follows `vgm.fs`.
