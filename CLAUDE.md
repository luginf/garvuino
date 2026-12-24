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

## Pico port (Cytron Maker Pi Pico, RP2040)
User doc: `doc/garvuino_pico.md` (keep it in sync with this section).
The owner has a Cytron Maker Pi Pico (Pico 1) and starts the Pico work there. `ay_emu.h` has a second backend (`AY_PICO`, auto selected with the arduino-pico core `ARDUINO_ARCH_RP2040`): sample clock = PWM wrap IRQ (44.1 kHz, `AY_PICO_WRAP`), mono PWM on `AY_PIN_L`/`AY_PIN_R` (default GP18 + GP19 = audio jack of the Maker Pi Pico; both pins must be on the same PWM slice). Sketch: `arduino_sketches/pico/ay_emu_sd_player_maker_pi_pico` (SD on SPI1 GP10/11/12, CS GP15, button GP20, LED GP25). Pin numbers come from memory of the Cytron pinout and are NOT verified; the arduino-pico compile and the sound are untested (only a stub syntax check and the engine at 44.1 kHz on the PC). GP18 also drives the onboard buzzer (slide switch off). USB MIDI synth: `pico/ay_emu_midi_synth_maker_pi_pico` (ay_synth.h on the emulator, class compliant USB MIDI through the Adafruit TinyUSB stack of arduino-pico, `MIDI_DIN5` option on UART1 RX GP5; Adafruit_USBD_MIDI calls unverified, not compiled against the real library). YM2612 (Mega Drive FM): `libs/garvuino/ym2612_emu.h` is a C++ translation of the Forth emulator of the owner's Lugforth project (`luginf/lugforth`, `examples/music/ym2612/`, Apache-2.0, same author): same tables, **bit identical output at the native rate** (`tools/ym_host/compare_forth.sh`, needs a Lugforth checkout built with `ninja out/posix/lugforth`). The rate is scaled by `ym_set_rate()` (chip ticks per output sample, 24 bit phases). `vgm_player.h` (VGM command interpreter, same output as `vgm.fs`), `ym_synth.h` (poly_synth glue, 5 patches, FM drums on channel 6), sketches `pico/ym2612_vgm_player_maker_pi_pico` and `pico/ym2612_midi_synth_maker_pi_pico`. The PSG (SN76489) of Genesis / Master System VGMs is played by `sn76489_emu.h` (`#define YM_PSG` before `ym2612_emu.h`; SN-only files play too, e.g. `tunes/vgm_tunes`): exact mean of each square over a sample from the toggle times, close to but not identical to the Forth `sn76489.fs` (`tools/ym_host/compare_psg.sh`: correlation 0.90-0.995, the difference is at the edges). The core compiles as C and C++; `YM_QUEUED`, `YM_FAST`, `YM_TABLE` let a host embed it: Lugforth's Pico build does (`luginf/lugforth` `ports/pico/ym.h` with copies of both headers, words `ym!` `ym-patch`... `ym-start` and the test `tools/ym_pico_test.sh` there). Cost: ~2750 Thumb-1 instructions per sample for six channels and the PSG (2400 without it; 3450 with the LFO), counted with `tools/ym_host/bench_thumb.sh` (gcc-arm-linux-gnueabi + qemu-user); cycles on a real RP2040 NOT measured (estimate 1.3-1.4 cycles per instruction), hence the default 24 kHz at 125 MHz, 32 kHz from 200 MHz and 44.1 kHz from 250 MHz or on RP2350; the sketches print the real load of the interrupt on the USB serial port. Lugforth itself is far too slow for real time on a Pico (15-45x), the C++ translation exists for that. Not tested on a board; the sound of the patches was never heard. Tests: `tools/ym_host/run_all.sh [lugforth checkout]`. Still AVR only: the synths (`audio_pwm.h` and the other emulators).

## Planned: new board version on RP2350 (Pico 2), to look at later
Decided with the owner (nothing built yet): the Pico does NOT fit the Nano footprint (Nano: 30 pins, 15.24 mm between rows, ~18x45 mm; Pico: 40 pins, 17.78 mm between rows, ~21x51 mm), so the plan is a **new PCB version designed for a Pico 2** (RP2350: 2 cores @150 MHz, FPU), to gain power (full SID, more FM operators, 44.1 kHz audio) without the ATmega328P compromises. A "Nano format + RP2350" board was only found as a vendor claim (Unit Electronics "Pulsar Nano RP2350A", seems unreleased, Mexican shop, prices in MXN, "Sense" variant has IMU + mic); nothing confirmed in France. Pico 2 sellers in France: Farnell, Audiophonics, Gotronic (~10 EUR).
Things to decide before drawing the board:
- Pots: the Pico has only 3 usable ADC inputs (GP26-28) but the Garvuino has 5 pots -> add a multiplexer (CD4051) or an I2C ADC (ADS1115).
- Audio: PWM works, but an I2S DAC (PCM5102 / PCM5101 / PCM5100A) gives 16 bit 44.1 kHz without PWM noise. Ready made Pico add-ons with a DAC: Pimoroni Pico Audio Pack (PCM5100A + headphone amp, jack line out, I2S pins set in code, default data 9 / clock 10) and Waveshare Pico-Audio (PCM5101A, headphone + speaker). No Pico sized RP2350 board with a built-in DAC + jack was found.
- Everything is 3.3 V: MIDI DIN5 optocoupler powered from 3.3 V, check the SD module (some have a 5 V regulator), OLED is fine.
- The atmega8 can probably go (software emulation on RP2350 will beat it).
- Software: the emulators use AVR registers (Timer1 / Timer2, avr-gcc), so only the audio output layer needs rewriting for the RP2040 / RP2350 SDK or arduino-pico; the engines (poly_synth.h, seq_engine.h, chip logic) are plain C++ and can be tested on the PC like today (`tools/synth_host`).
- Possible next steps: pin assignment proposal, port the engines to RP2350, bill of materials.

## Testing without hardware
- `tools/ay_emu_test/`: AY emulator + AY synth on a PC (WAV output).
- `tools/synth_host/run_all.sh`: compiles every synth `.ino` against stub Arduino headers, renders MIDI scripts to WAV and checks pitches / bend / release / drums, plus `sid_test.cpp` and `seq_test.cpp`. Needs g++, python3, numpy.
- AVR side: `apt-get update && apt-get install gcc-avr avr-libc` lets you compile for the atmega328p with stub headers (no Arduino core in the sandbox); `simavr libsimavr-dev libelf-dev` lets you count real cycles (run `*_sample()` N times between two PORTB writes and read `avr->cycle` from an irq callback; the first PORTB irq fires at the DDRB write, ignore it).
- Sound itself can only be judged on a real board: none of this has run on hardware yet. The OLED code in the sequencer (`USE_OLED`) is not compiled at all (needs the ssd1306 library).

## Conventions
Docs and comments are in English, with the manual in `doc/garvuino_manual.md`. The repo owner speaks French.
