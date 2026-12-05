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
- **The Arduino IDE needs headers in the sketch folder**, so `ay_emu.h` / `ay_synth.h` are copied into the sketches. Edit the masters in `libs/garvuino/` then copy them back (`cmp` to check they match).

## AVR-AY serial protocol (atmega8)
57600 8N1, pairs `<reg 0-13> <value>`. A byte with bit 7 set (0xFF) at a pair boundary re-synchronizes. Source: `atmega8/avray/source_AY_Emul_247.asm`.

## Testing without hardware
`tools/ay_emu_test/` compiles the same emulator/synth code on a PC and renders WAV files (see its README). No Arduino core is installed in the cloud sandbox, but `avr-gcc` can be installed (`apt-get update && apt-get install gcc-avr avr-libc`) to check that the code compiles for the atmega328p with stub headers. Sound itself can only be checked on real hardware.

## Conventions
Docs and comments are in English, with the manual in `doc/garvuino_manual.md`. The repo owner speaks French.
