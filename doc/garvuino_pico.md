# Garvuino on the Raspberry Pi Pico (Cytron Maker Pi Pico)

The AY-3-8910 emulator and the MIDI synth also run on a **Raspberry Pi Pico (RP2040)**, with no atmega8 and no Arduino Nano. The reference board is the **Cytron Maker Pi Pico**, which already has an audio jack, a microSD slot, a button and LEDs.

> **Status: untested on hardware.** The code was only checked on a PC (the emulator engine rendered at 44.1 kHz) and with a syntax check against stub headers. It was never compiled with the real arduino-pico core or the Adafruit TinyUSB library, and the board pin numbers below come from memory of the Cytron pinout: check them against the schematic of your board revision. They are plain `#define`s / constants at the top of each sketch.

## What is there

| Sketch (`arduino_sketches/pico/`) | What it does |
|---|---|
| `ay_emu_sd_player_maker_pi_pico` | plays `.rsf` / `.yrg` tunes from the SD card (same files as the Garvuino, `tunes/aym_tunes/1_75MHz/`) |
| `ay_emu_midi_synth_maker_pi_pico` | 3 voice MIDI synth over **USB MIDI**, optional DIN5 input |
| `ym2612_vgm_player_maker_pi_pico` | plays **Sega Mega Drive music** (`.vgm` files with a YM2612 FM chip) from the SD card, stereo |
| `ym2612_midi_synth_maker_pi_pico` | 5 voice **FM MIDI synth** (YM2612) over USB MIDI, FM drums, 5 patches, stereo |

Both use `ay_emu.h`, which has an RP2040 backend (selected automatically by the arduino-pico core). The synth also uses `ay_synth.h`, shared with the Nano sketches. The other synths of the project (SN76489, NES, Game Boy, SID, FM, ...) are still AVR only: they need `audio_pwm.h` ported like `ay_emu.h` was.

Compared to the Nano version the emulator runs at **44.1 kHz** (31.25 kHz on the Nano), so high notes alias much less. Output is mono.

## Pins (Maker Pi Pico)

| Function | Pin | Note |
|---|---|---|
| audio out | GP18 + GP19 | PWM, same mono signal on both, goes to the audio jack. GP18 also drives the onboard **buzzer**: turn its slide switch **OFF** |
| SD card | SPI1: GP10 SCK, GP11 MOSI, GP12 MISO, GP15 CS | player only |
| button | GP20 | player: next song. synth: next sound (active low) |
| LED | GP25 | player: blinks while the card can't be read. synth: lit while a note plays |
| DIN5 MIDI in (optional) | GP5 (UART1 RX) | synth only, `MIDI_DIN5 1`, 31250 baud |

The audio pins can be changed with `AY_PIN_L` / `AY_PIN_R` (before including `ay_emu.h`), but both pins must be on the **same PWM slice** (GP18 / GP19 are; so are GP16 / GP17, GP20 / GP21...). Use `-1` for an unused channel.

## Arduino IDE setup

1. Install the core **"Raspberry Pi Pico/RP2040" by Earle Philhower** (arduino-pico) with the Boards Manager (add its index URL in the preferences, see the core's README).
2. Board: **Raspberry Pi Pico**, CPU speed **125 MHz** (the default).
3. Open the sketch folder; `ay_emu.h` (and `ay_synth.h`) are already in it, the IDE needs them there.
4. Upload: hold **BOOTSEL** while plugging the USB cable, then upload.

### SD player

Nothing else to install: the SD library comes with the core. Copy `.rsf` / `.yrg` files to the root of a FAT formatted card. The AY clock defaults to 1.75 MHz (`AY_CLOCK` in `ay_emu.h`); change it for tunes made for 1 MHz (Amstrad) or 2 MHz (Atari ST).

### USB MIDI synth

1. *Tools > USB Stack > **Adafruit TinyUSB*** (required, the default stack has no MIDI).
2. Library Manager: install **Adafruit TinyUSB Library**.
3. Upload. With the TinyUSB stack the IDE can't reset the board through the serial port any more: use BOOTSEL (or the 1200 baud touch the core still supports).

The Pico then appears as a class compliant USB MIDI device named **"Garvuino AY"** on Linux, macOS and Windows: no `ttymidi`, Hairless or baud rate. Connect it to a DAW, a keyboard program, or on Linux `aconnect -l` / `aconnect <keyboard> <Garvuino AY>`.

Features (same as the Nano `ay_emu_midi_synth`):

- 3 voice polyphony with voice stealing, velocity, pitch bend (+/-2 semitones)
- CC1 vibrato, CC7 volume, CC120 / CC123 all notes off
- program change 0..4 (or the button): 0 pluck, 1 sustained lead, 2 soft pad, 3 noisy lead, 4 buzz bass
- MIDI channel 10: GM drums on noise + tone
- `SYNTH_MIDI_CHANNEL` (1..16, 0 = all) in the sketch

The 3 voices are the 3 AY channels, so 3 notes at the same time at most (a drum hit takes a voice).

**DIN5 input (optional):** set `MIDI_DIN5 1`. The standard MIDI optocoupler circuit must be powered from **3.3 V**, not 5 V, as the Pico pins are not 5 V tolerant. Both inputs (USB and DIN5) can be used at the same time.

## YM2612 (Sega Mega Drive FM chip)

The two `ym2612_*` sketches emulate the **YM2612 (OPN2)**: six FM channels of four operators, the LFO (vibrato, tremolo), the SSG-EG, the two timers and the DAC of channel 6 (the PCM drums of Mega Drive tunes). `ym2612_emu.h` is a C++ translation of the Forth emulator of the [Lugforth](https://github.com/luginf/lugforth) project (`examples/music/ym2612/ym2612.fs`, same author): same tables and registers, and on the PC **every sample is identical to the Forth one** (tested on 12 random register scripts, see `tools/ym_host/`). It is close to the chip, not claimed to be bit for bit. The file is under the Apache License 2.0 like the Forth original.

**VGM player** (`ym2612_vgm_player_maker_pi_pico`): put uncompressed `.vgm` files in the root of the SD card (a `.vgz` is a gzip: `gunzip` it first). Plays the YM2612 with its PCM data **and the SN76489 PSG** of the Mega Drive (`sn76489_emu.h`: three square waves and a noise; a file with only an SN76489, like the Master System or BBC Micro tunes, plays too, so the `.vgm` files of `tunes/vgm_tunes` work). Files of other chips (no YM2612 and no SN76489) are skipped. Comment out `#define YM_PSG` in the sketch to leave the PSG out and save about 10 % of the CPU. The PSG is mixed into both channels at the level of `vgm.fs` of Lugforth (a square wave peaks at 1300 of 32767, quiet next to the FM; if your tunes want more PSG, scale `p` in `ym_step`). Same button (next song) and LED as the AY player. `VGM_LOOPS` repeats a song with a loop point.

**MIDI synth** (`ym2612_midi_synth_maker_pi_pico`): USB MIDI like the AY synth (same IDE setup: TinyUSB stack). 5 notes at once on the YM channels 1..5, velocity, pitch bend, CC1 vibrato, CC7 volume; program change 0..4 = e-piano, lead, pad, bass (the bass and bell are the patches of the Lugforth demo), bell. Channel 10: GM drums on YM channel 6 (FM kick, snare, hats). The chip makes its own envelopes; velocity and volume set the total level of the carrier operators. The patches are 48 bytes (`dt mul tl rs ar am d1r d2r sl rr ssg` for each of the four operators, then algorithm, feedback, ams, fms), edit `ys_patches` in `ym_synth.h` to make your own.

**Stereo**: the YM2612 has a pan per channel, so left and right are different: GP18 = left, GP19 = right on the audio jack of the Maker Pi Pico.

### Will the RP2040 keep up?

The sound is made in an interrupt, one YM2612 sample at a time. Counted on a PC under qemu (Thumb-1 code, the instruction set of the Cortex-M0+): **about 2750 instructions per sample with the six channels and the PSG sounding, 3450 with the LFO on** (2400 / 3100 without the PSG; silent channels are skipped, so a tune that uses 3 channels costs about half). A Cortex-M0+ needs about 1.3 to 1.4 cycles per instruction on such code, so roughly 3700 to 4700 cycles per sample (an estimate, nothing was measured on a Pico). That gives:

| CPU | rate | share of the CPU, six channels |
|---|---|---|
| RP2040 at 125 MHz (default) | 24 kHz (default) | about 70 to 90 % |
| RP2040 at 125 MHz | 44.1 kHz | over 100 %: it does not fit |
| RP2040 at 200 MHz (Tools > CPU Speed, overclock) | 32 kHz (default from 200 MHz) | about 60 to 75 % |
| RP2040 at 250 MHz (overclock) | 44.1 kHz (default from 250 MHz) | about 65 to 80 % |
| Pico 2 (RP2350, 150 MHz) | 44.1 kHz (default) | not measured |

The rate is set with `#define YM_PICO_RATE` (before including `ym2612_emu.h`); the chip is emulated at its own time scale whatever the rate (pitch and envelope times don't change, only the high frequencies are cut: at 24 kHz nothing above 12 kHz). The sketches print **the real CPU load of the sound interrupt every 5 seconds on the USB serial port** (Serial Monitor): if it is over about 85 %, lower the rate or overclock.

Lugforth itself cannot run this emulator in real time on a Pico: the Forth version needs about 3.4 times real time on a PC for six channels, so a Pico would be 15 to 45 times too slow. The C++ translation is the same program in a form the Pico can run. The same C code is also in Lugforth's Pico build (`ports/pico/ym.h` in `luginf/lugforth`), so the words `ym!`, `ym-patch`, `ym-note!`, `psg-write`... of its YM2612 examples run there in real time.

## How it works

- `ay_emu.h` (RP2040 backend): the sample clock is the **PWM wrap interrupt** of the slice driving the audio pins (wrap = `F_CPU / 44100 - 1`, so 44.1 kHz at 125 MHz). The interrupt computes one AY sample (0..255), scales it to the PWM range and writes it to both pins. The ISR is placed in RAM. `AY_PICO_WRAP` changes the rate.
- Same register interface as on the Nano: `ay_begin()`, `ay_write(reg, value)`, `ay_reset()`.
- The emulator has the same differences with the real chip as on the Nano: mono, 16 bit noise LFSR, 16 step envelope.
- CPU load was **not measured** on the Pico. It should be small (the RP2040 runs at 125 MHz against 16 MHz on the Nano for the same engine, at a bit more than 1.4x the sample rate), but there are no numbers.

## Rebuilding / testing

- Edit the masters in `arduino_sketches/libs/garvuino/`, then run `tools/sync_libs.sh` (it copies the headers into the Pico sketch folders too; `--check` verifies).
- PC test of the engine at the Pico rate: `gcc -O2 -DAY_SAMPLE_RATE=44100 -o ay_emu_test tools/ay_emu_test/ay_emu_test.c && ./ay_emu_test --tone tone.wav`.
- The Nano synth tests (`tools/synth_host/run_all.sh`) still pass: the AVR backend is unchanged.

## Planned

A Pico 2 / RP2350 based Garvuino board is planned (more power: full SID, more FM operators, I2S DAC), see `CLAUDE.md`. A USB-C module with the Pico footprint (Pimoroni Pico Plus 2, Waveshare RP2350-Plus) would keep the PCB compatible with the official Pico 2.
