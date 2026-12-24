/*
 * ym_synth.h - 5 voice FM MIDI synth on the YM2612 emulator (+ FM drums on channel 6)
 *
 * Glue between poly_synth.h (MIDI parser, voice allocation, bend, vibrato, CC) and
 * ym2612_emu.h. The chip does its own envelopes: the software ADSR of poly_synth is
 * flattened, key on / key off go to the chip. Velocity and CC7 volume become the TL
 * (total level) of the carrier operators of the algorithm.
 *
 *   MIDI channels 1..16 (omni by default), 5 notes at once on the YM channels 1..5,
 *   channel 10 = GM drums on the YM channel 6 (the DAC channel is not used).
 *   Program change 0..4: 0 e-piano, 1 lead, 2 pad, 3 bass, 4 bell.
 *   CC1 vibrato, CC7 volume, CC120 / CC123 all notes off, pitch bend +/- 2 semitones.
 *
 * Usage: #include "ym2612_emu.h", #include "ym_synth.h", then ys_init(); loop(): ys_midi_byte(b); ys_tick();
 */
#ifndef YM_SYNTH_H
#define YM_SYNTH_H

#define POLY_VOICES 5
#define POLY_DRUMS
static void ys_note_hook(uint8_t v, uint8_t on);
#define POLY_NOTE_HOOK(v, on) ys_note_hook(v, on)
#include "poly_synth.h"
#include <math.h>

// dt mul tl rs ar am d1r d2r sl rr ssg  (x4: operators 1 2 3 4), then algorithm feedback ams fms
static const uint8_t ys_patches[5][48] = {
  { 0, 14, 36, 0, 31, 0, 20, 10, 5, 8, 0,   0, 1,  0, 0, 31, 0, 10, 5, 4, 6, 0,
    0,  1, 40, 0, 31, 0, 14,  8, 3, 8, 0,   0, 1,  0, 0, 31, 0, 10, 5, 4, 6, 0,   4, 3, 0, 0 },   // 0 e-piano
  { 0,  1, 30, 0, 28, 0,  0,  0, 0, 8, 0,   0, 1,  0, 0, 28, 0,  0, 0, 0, 8, 0,
    0,  2, 40, 0, 28, 0,  4,  2, 3, 8, 0,   3, 1,  0, 0, 28, 0,  0, 0, 0, 8, 0,   4, 5, 0, 0 },   // 1 lead
  { 0,  1,  0, 0, 10, 0,  0,  0, 0, 7, 0,   3, 1,  6, 0, 10, 0,  0, 0, 0, 7, 0,
    0,  2, 18, 0, 10, 0,  0,  0, 0, 7, 0,   5, 2, 24, 0, 10, 0,  0, 0, 0, 7, 0,   7, 0, 0, 0 },   // 2 pad
  { 0,  1, 24, 0, 31, 0, 12,  6, 4, 8, 0,   0, 1, 20, 0, 31, 0, 14, 7, 5, 8, 0,
    0,  1, 18, 0, 31, 0, 10,  5, 4, 8, 0,   0, 1,  0, 0, 31, 0,  6, 3, 3, 7, 0,   0, 5, 0, 0 },   // 3 bass
  { 0,  1, 30, 0, 31, 0, 10,  4, 8, 6, 0,   3, 1,  0, 0, 31, 0,  8, 4, 6, 6, 0,
    0,  7, 28, 0, 31, 0, 14,  6, 8, 7, 0,   0, 1,  0, 0, 31, 0,  6, 3, 7, 6, 0,   4, 3, 0, 0 },   // 4 bell
};
// drum sounds: sustained (the amplitude follows the drum envelope of poly_synth.h)
static const uint8_t ys_drums[3][48] = {
  { 0, 1, 20, 0, 31, 0, 24, 0, 15, 15, 0,   0, 1, 30, 0, 31, 0, 24, 0, 15, 15, 0,
    0, 1, 34, 0, 31, 0, 20, 0, 15, 15, 0,   0, 1,  0, 0, 31, 0, 12, 0, 15, 10, 0,   0, 6, 0, 0 },   // 0 kick / tom
  { 0, 3, 12, 0, 31, 0, 22, 0, 15, 15, 0,   0, 1,  0, 0, 31, 0, 16, 0, 15, 12, 0,
    0, 11, 8, 0, 31, 0, 22, 0, 15, 15, 0,   0, 7,  4, 0, 31, 0, 20, 0, 15, 12, 0,   4, 7, 0, 0 },   // 1 snare
  { 0, 15, 4, 0, 31, 0,  0, 0,  0, 15, 0,   0, 13, 6, 0, 31, 0,  0, 0,  0, 15, 0,
    0, 11, 4, 0, 31, 0,  0, 0,  0, 15, 0,   0,  9, 0, 0, 31, 0,  0, 0,  0, 15, 0,   4, 7, 0, 0 },   // 2 hats / crash
};
// carrier operators of each algorithm (bit k = operator k+1)
static const uint8_t ys_carriers[8] = { 8, 8, 8, 8, 10, 14, 14, 15 };
static const uint8_t ys_slot_reg[4] = { 0, 8, 4, 12 };   // register offset of operators 1 2 3 4

static const uint8_t *ys_cur[6];                 // patch loaded on each YM channel
static int16_t ys_fn[6];                         // last frequency written (fnum | block << 11)
static int16_t ys_att[6];                        // last attenuation added to the carriers
static uint8_t ys_amp_last[6];

static void ys_reg(int ch, int reg, int v) { ym_write(ch / 3, reg + (ch % 3), v); }

// attenuation (in TL units of 0.75 dB) for an amplitude 0..255
static int ys_att_of(uint8_t amp)
{
  if (amp == 0) return 127;
  int a = (int)lroundf(8.0f * log2f(255.0f / amp));
  return a > 127 ? 127 : a;
}
// the TL of the carriers = the TL of the patch + the attenuation
static void ys_levels(int ch, uint8_t amp)
{
  int att = ys_att_of(amp);
  if (att == ys_att[ch]) return;
  ys_att[ch] = att;
  const uint8_t *p = ys_cur[ch];
  uint8_t mask = ys_carriers[p[44] & 7];
  for (int k = 0; k < 4; k++)
    if (mask & (1 << k)) { int tl = p[k * 11 + 2] + att; ys_reg(ch, 0x40 + ys_slot_reg[k], tl > 127 ? 127 : tl); }
}
static void ys_pitch(int ch, uint32_t f16)
{
  int32_t fn, bl; ym_fnum_block(f16, &fn, &bl);
  int16_t key = (int16_t)(fn | (bl << 11));
  if (key == ys_fn[ch]) return;
  ys_fn[ch] = key; ym_freq(ch, fn, bl);
}
static void ys_load(int ch, const uint8_t *p, uint32_t f16, uint8_t amp)
{
  ym_off(ch);
  ys_cur[ch] = p; ys_att[ch] = -1; ys_fn[ch] = -1;
  ym_patch(p, ch);
  ys_pitch(ch, f16);
  ys_levels(ch, amp);
  ym_on(ch);
}

static void ys_note_hook(uint8_t v, uint8_t on)
{
  if (!on) { ym_off(v); return; }
  PolyVoice *pv = &poly_v[v];
  uint8_t amp = ((uint32_t)255 * pv->vel * poly_chanvol) >> 14;
  ys_load(v, ys_patches[pv->patch % 5], pv->f16, amp);
  ys_amp_last[v] = amp;
}

void poly_voice_out(uint8_t v, uint8_t on, uint32_t f16, uint8_t amp, uint8_t patch)
{
  (void)patch;
  if (!on) return;                                  // the chip releases the note by itself
  ys_pitch(v, f16);
  ys_levels(v, amp);
}

// drums on YM channel 6 (index 5): kick / toms, snare, hats / crash
static uint8_t ys_drum_on, ys_drum_kind, ys_drum_amp;
void poly_drum_out(uint8_t on, uint8_t noise, uint32_t tone16, uint8_t amp)
{
  if (!on) { if (ys_drum_on) { ym_off(5); ys_drum_on = 0; } return; }
  uint8_t kind = tone16 ? (noise >= 12 ? 0 : 1) : 2;
  uint32_t f16 = tone16 ? tone16 : (noise <= 1 ? 16UL * 300 : 16UL * 220);
  if (!ys_drum_on || kind != ys_drum_kind || amp > ys_drum_amp + 24) {    // a new hit
    ys_load(5, ys_drums[kind], f16, amp);
    ys_drum_on = 1; ys_drum_kind = kind;
  } else { ys_pitch(5, f16); ys_levels(5, amp); }
  ys_drum_amp = amp;
}

static void ys_init()
{
  for (int i = 0; i < POLY_PATCHES; i++) { poly_adsr[i].atk = 255; poly_adsr[i].dec = 0; poly_adsr[i].sus = 255; poly_adsr[i].rel = 255; }
  poly_init();
  ys_drum_on = 0;
  for (int c = 0; c < 6; c++) { ys_cur[c] = ys_patches[0]; ys_fn[c] = -1; ys_att[c] = -1; }
}
static void ys_midi_byte(uint8_t b) { poly_midi_byte(b); }
static void ys_tick() { poly_tick(); }
static void ys_next_patch() { poly_next_patch(); }

#endif // YM_SYNTH_H
