# Garvuino – notes for Claude

Arduino Nano + optional atmega8 (AVR-AY chip) board for chiptunes. Sketches are in `arduino_sketches/`, manual in `doc/garvuino_manual.md`.

## Pins (see manual for the full table)
D9 audio out (mono jack), D6 switch, D8 LED, D4 SD CS, D10 switch Sw2, D3/D5/D6/D7 audio in some sketches. TX jumper = Nano TX to atmega8 RX (57600 baud, AVR-AY protocol).

## AY emulation without the atmega8
- `arduino_sketches/libs/garvuino/ay_emu.h`: software AY-3-8910 in a Timer2 interrupt (31.25 kHz, `AY_OCR`), PWM on D9 via Timer1 (8 bit, 62.5 kHz). API: `ay_begin()`, `ay_write(reg, val)`, `ay_reset()`. `AY_CLOCK` defaults to 1.75 MHz (matches `tunes/aym_tunes/1_75MHz`).
  Differences from AVR-AY: lower sample rate (aliasing on high notes), mono, 16 bit noise LFSR, 16-step envelope. ISR is ~200 cycles of 512 (estimated from the asm, not measured on hardware); lower the rate with `AY_OCR` 79 (25 kHz) or 99 (20 kHz) if needed.
- `arduino_sketches/libs/garvuino/ay_synth.h`: backend-independent 3 voice MIDI synth (patches, drums on channel 10, vibrato, bend). The sketch must define `ay_write(reg, val)` before including it.
- Sketches in `arduino_sketches/avray/`:
  - `avray_sd_sketch`: original SD player, drives the atmega8 over serial.
  - `ay_emu_sd_player`: same, but the emulator runs in the Nano (no atmega8).
  - `ay_emu_midi_synth`: MIDI synth on the built-in emulator, DIN5 (31250) or USB (115200, `USBMIDI`).
  - `ay_atmega8_midi_synth`: same synth driving the atmega8 over serial. The only UART is shared, so MIDI must come from USB at 57600 baud (`ttymidi -b 57600`), not DIN5.
- **The Arduino IDE needs headers in the sketch folder**, so the shared headers are copied into the sketches: edit the masters in `libs/garvuino/` then run `tools/sync_libs.sh`.

## AVR-AY serial protocol (atmega8)
57600 8N1, pairs `<reg 0-13> <value>`. A byte with bit 7 set (0xFF) at a pair boundary re-synchronizes. Source: `atmega8/avray/source_AY_Emul_247.asm`.

## More synths on the Nano alone (all sound on D9, mono)
Shared masters live in `arduino_sketches/libs/garvuino/`. The IDE needs the headers in each sketch folder, so **edit the masters then run `tools/sync_libs.sh`** (`--check` verifies the copies; the script holds the sketch -> headers table).
- `audio_pwm.h`: Timer1 8 bit PWM on D9 + Timer2 sample clock. `AUDIO_OCR` sets the rate (63 = 31.25 kHz, 127 = 15.6 kHz, 167 = 11.9 kHz).
- `poly_synth.h`: chip independent MIDI engine (parser, voice stealing, ADSR at 100 Hz, bend, vibrato, GM drum slot). The sketch defines `poly_voice_out(v,on,f16,amp,patch)` (f16 = Hz*16, amp 0..255), optionally `poly_drum_out`, `POLY_NOTE_HOOK`, `POLY_CC_HOOK`.
- Chip emulators (register-ish APIs, `*_sample()` returns 0..255): `sn_emu.h` (SN76489), `nes_emu.h` (2A03 without DPCM), `gb_emu.h` (function API, no hw envelopes), `sid_emu.h` (6581 register compatible, filter, ADSR, sync, ring), `ay_emu.h`.
- Audio rate synth engines: `sub_synth.h` (paraphonic subtractive), `wt_synth.h` (wavetable), `fm_synth.h` (2 op FM), helpers in `dsp_common.h` (24 bit phases `u24`, `DSP_FAST_BEGIN/END` = `#pragma GCC optimize O3` for the hot functions).
- `seq_engine.h`: generative 16 step sequencer / arpeggiator (no hardware), used by `avray/ay_emu_sequencer`. `pots.h`: jitter free pot reading (a pot only acts once moved).
- Sketches: `chiptune/{sn,nes,gb}_emu_midi_synth`, `sid/sid_emu_midi_synth`, `synths/{sub,wavetable,fm}_midi_synth`, `avray/ay_emu_sequencer`. All have `USBMIDI` (DIN5 31250 vs USB 115200) and `USE_POTS` defines.
- CPU load measured with simavr (cycles per sample + ~45 for the ISR entry, share of the CPU): AY 144 @31.25k = 37 %, SN 161 = 40 %, NES 219 = 52 %, GB 147 = 38 %, SID 1017 @11.9k = 63 %, subtractive 710 @11.9k = 45 %, wavetable 390 @15.6k = 42 %, FM 480 @15.6k = 51 %. The Chamberlin filter alone costs ~350 cycles, which is why SID / subtractive run at 11.9 kHz and cap the cutoff at ~1.8 kHz (the filter is unstable above f = 1.05). Keep any new engine under ~70 % of the CPU.
- Speed lessons: avoid 32 bit math and variable shifts in `*_sample()`, use 24 bit phases, smooth amplitudes only every 16 samples, `-Os` + the O3 pragma gave 2x over plain `-Os`.

## Testing without hardware
- `tools/ay_emu_test/`: AY emulator + AY synth on a PC (WAV output).
- `tools/synth_host/run_all.sh`: compiles every synth `.ino` against stub Arduino headers, renders MIDI scripts to WAV and checks pitches / bend / release / drums, plus `sid_test.cpp` and `seq_test.cpp`. Needs g++, python3, numpy.
- AVR side: `apt-get update && apt-get install gcc-avr avr-libc` lets you compile for the atmega328p with stub headers (no Arduino core in the sandbox); `simavr libsimavr-dev libelf-dev` lets you count real cycles (run `*_sample()` N times between two PORTB writes and read `avr->cycle` from an irq callback; the first PORTB irq fires at the DDRB write, ignore it).
- Sound itself can only be judged on a real board: none of this has run on hardware yet. The OLED code in the sequencer (`USE_OLED`) is not compiled at all (needs the ssd1306 library).

## Conventions
Docs and comments are in English, with the manual in `doc/garvuino_manual.md`. The repo owner speaks French.
