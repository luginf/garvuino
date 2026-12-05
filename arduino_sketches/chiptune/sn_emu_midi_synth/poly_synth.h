/*
 * poly_synth.h - chip independent polyphonic MIDI engine
 *
 * MIDI parser, voice allocation with stealing, per voice ADSR (100 Hz), pitch
 * bend, mod wheel vibrato, GM drum slot on channel 10. It computes *what* to
 * play (frequency, amplitude) and the sketch decides *how* (which chip /
 * oscillator). Used by the SN76489, NES, Game Boy, SID, wavetable, FM and
 * subtractive synths. (ay_synth.h is the AY register level equivalent.)
 *
 * The sketch defines BEFORE including this file:
 *     #define POLY_VOICES 3                     (default 3)
 *     void poly_voice_out(uint8_t v, uint8_t on, uint32_t f16, uint8_t amp, uint8_t patch);
 *         called every tick (10 ms) for every voice. f16 = frequency in Hz*16,
 *         amp = 0..255 (velocity, volume and envelope applied), patch = 0..4.
 * and optionally:
 *     #define POLY_DRUMS
 *     void poly_drum_out(uint8_t on, uint8_t noise, uint32_t tone16, uint8_t amp);
 *         noise: 1 (high pitched) .. 15 (low rumble). tone16: Hz*16 of the tone
 *         part (0 = none), amp 0..255.
 *     #define POLY_NOTE_HOOK(v, on)    on=1 at note on, on=0 at note off (release starts)
 *     #define POLY_CC_HOOK(cc, val)    for the controllers not handled here
 *
 * Handled MIDI: note on/off, CC1 vibrato, CC7 volume, CC120/123 all off,
 * program change (patch 0..4), pitch bend +/-2 semitones, channel 10 drums.
 *
 * Usage: poly_init(); loop(): feed poly_midi_byte(b); call poly_tick().
 */
#ifndef POLY_SYNTH_H
#define POLY_SYNTH_H

#include <Arduino.h>
#include <math.h>

#ifndef POLY_VOICES
#define POLY_VOICES 3
#endif
#ifndef POLY_MIDI_CHANNEL
#define POLY_MIDI_CHANNEL 0          // 0 = omni (channel 10 is always the drums)
#endif
#define POLY_TICK_MS 10
#define POLY_PATCHES 5

// ADSR of the 5 patches (editable at run time, a sketch may map pots on it)
struct PolyAdsr { uint8_t atk, dec, sus, rel; };   // per tick (10 ms) level steps
static PolyAdsr poly_adsr[POLY_PATCHES] = {
  { 255, 10,   0, 40 },     // 0 pluck
  { 255,  0, 255, 30 },     // 1 sustained
  {  18,  2, 190,  6 },     // 2 pad (slow attack)
  { 255,  2, 160, 12 },     // 3 organ-ish
  { 255,  1, 230,  3 },     // 4 long release
};

struct PolyVoice {
  uint8_t  stage;      // 0 free, 1 attack, 2 decay/sustain, 3 release
  uint8_t  note, vel, chan, level, patch;
  uint32_t f16;        // frequency of the note, Hz*16
  uint32_t age;
};

static PolyVoice poly_v[POLY_VOICES];
static uint32_t  poly_age;
static uint8_t   poly_patch = 1;
static uint8_t   poly_chanvol = 127;
static uint8_t   poly_modwheel = 0;
static uint16_t  poly_bendQ12 = 4096;
static uint8_t   poly_lfo = 0;
static unsigned long poly_next_tick;
static uint8_t   poly_status, poly_data[2], poly_ndata;

void poly_voice_out(uint8_t v, uint8_t on, uint32_t f16, uint8_t amp, uint8_t patch);

#ifdef POLY_DRUMS
void poly_drum_out(uint8_t on, uint8_t noise, uint32_t tone16, uint8_t amp);
static struct { uint8_t on, noise, level, decay; uint32_t tone16; int16_t sweep; } poly_drum;
#endif

static uint32_t poly_note_f16(uint8_t note)
{
  return (uint32_t)(16.0 * 440.0 * pow(2.0, ((int)note - 69) / 12.0) + 0.5);
}

static void poly_init()
{
  for (uint8_t i = 0; i < POLY_VOICES; i++) poly_v[i].stage = 0;
  poly_next_tick = millis();
}

static void poly_set_patch(uint8_t p) { poly_patch = p % POLY_PATCHES; }
static uint8_t poly_next_patch() { poly_set_patch(poly_patch + 1); return poly_patch; }

// ---- voices -------------------------------------------------------------------

static PolyVoice *poly_alloc()
{
  PolyVoice *best = 0;
  for (uint8_t i = 0; i < POLY_VOICES; i++)
    if (poly_v[i].stage == 0) return &poly_v[i];
  for (uint8_t i = 0; i < POLY_VOICES; i++)
    if (poly_v[i].stage == 3 && (!best || poly_v[i].level < best->level)) best = &poly_v[i];
  if (best) return best;
  best = &poly_v[0];
  for (uint8_t i = 1; i < POLY_VOICES; i++)
    if (poly_v[i].age < best->age) best = &poly_v[i];
  return best;
}

#ifdef POLY_DRUMS
static void poly_drum_hit(uint8_t note, uint8_t vel)
{
  uint8_t noise = 8, decay = 30; uint32_t tone = 0; int16_t sweep = 0;
  switch (note) {
    case 35: case 36: noise = 15; tone = 16UL * 120; sweep = -60; decay = 16; break;   // kick
    case 38: case 40: case 37: case 39: noise = 7; tone = 16UL * 200; sweep = -20; decay = 16; break; // snare
    case 42: case 44: noise = 1; decay = 70; break;                                     // closed hat
    case 46: noise = 2; decay = 14; break;                                              // open hat
    case 49: case 52: case 55: case 57: noise = 4; decay = 5; break;                    // crash
    case 41: case 43: case 45: case 47: case 48: case 50:                               // toms
      noise = 12; tone = 16UL * (200 - (note - 41) * 14); sweep = -40; decay = 14; break;
    default: noise = 3 + (note & 7); decay = 30; break;
  }
  poly_drum.on = 1; poly_drum.noise = noise; poly_drum.decay = decay;
  poly_drum.tone16 = tone; poly_drum.sweep = sweep;
  poly_drum.level = ((uint16_t)vel * 2 > 255) ? 255 : vel * 2;
}
#endif

static void poly_note_on(uint8_t chan, uint8_t note, uint8_t vel)
{
  if (!vel) return;
#ifdef POLY_DRUMS
  if (chan == 9) { poly_drum_hit(note, vel); return; }
#endif
  PolyVoice *v = poly_alloc();
  v->stage = 1; v->note = note; v->vel = vel; v->chan = chan;
  v->age = ++poly_age; v->patch = poly_patch;
  v->f16 = poly_note_f16(note);
  v->level = (poly_adsr[v->patch].atk == 255) ? 255 : 0;
#ifdef POLY_NOTE_HOOK
  POLY_NOTE_HOOK((uint8_t)(v - poly_v), 1);
#endif
}

static void poly_note_off(uint8_t chan, uint8_t note)
{
  for (uint8_t i = 0; i < POLY_VOICES; i++) {
    PolyVoice *v = &poly_v[i];
    if (v->stage && v->stage != 3 && v->note == note && v->chan == chan) {
      v->stage = 3;
#ifdef POLY_NOTE_HOOK
      POLY_NOTE_HOOK(i, 0);
#endif
    }
  }
}

static void poly_all_off()
{
  for (uint8_t i = 0; i < POLY_VOICES; i++)
    if (poly_v[i].stage && poly_v[i].stage != 3) {
      poly_v[i].stage = 3;
#ifdef POLY_NOTE_HOOK
      POLY_NOTE_HOOK(i, 0);
#endif
    }
}

// ---- 100 Hz update ------------------------------------------------------------

static void poly_update()
{
  poly_lfo += 15;
  int16_t tri = (poly_lfo < 128) ? (int16_t)poly_lfo * 2 - 128 : 383 - (int16_t)poly_lfo * 2;
  int16_t vib = (int16_t)(((int32_t)tri * poly_modwheel) >> 7);
  uint16_t vibQ12 = 4096 + vib;

  for (uint8_t i = 0; i < POLY_VOICES; i++) {
    PolyVoice *v = &poly_v[i];
    if (v->stage) {
      const PolyAdsr *p = &poly_adsr[v->patch];
      uint16_t l = v->level;
      if (v->stage == 1) {
        l += p->atk;
        if (l >= 255) { l = 255; v->stage = 2; }
      } else if (v->stage == 2) {
        if (p->dec && l > p->sus) l = (l > (uint16_t)p->sus + p->dec) ? l - p->dec : p->sus;
        if (p->sus == 0 && l == 0) l = 0;
      } else {
        l = (l > p->rel) ? l - p->rel : 0;
      }
      v->level = l;
      if (!l) v->stage = 0;
    }
    if (v->stage) {
      uint32_t f = (v->f16 * poly_bendQ12) >> 12;
      f = (f * vibQ12) >> 12;
      uint8_t amp = ((uint32_t)v->level * v->vel * poly_chanvol) >> 14;
      poly_voice_out(i, 1, f, amp, v->patch);
    } else {
      poly_voice_out(i, 0, 0, 0, v->patch);
    }
  }

#ifdef POLY_DRUMS
  if (poly_drum.on) {
    if (poly_drum.level > poly_drum.decay) poly_drum.level -= poly_drum.decay;
    else { poly_drum.level = 0; poly_drum.on = 0; }
    if (poly_drum.tone16) {
      int32_t t = (int32_t)poly_drum.tone16 + poly_drum.sweep;
      poly_drum.tone16 = (t < 16 * 30) ? 16 * 30 : t;
    }
    poly_drum_out(poly_drum.on, poly_drum.noise, poly_drum.tone16,
                  ((uint16_t)poly_drum.level * poly_chanvol) >> 7);
  } else {
    poly_drum_out(0, 1, 0, 0);
  }
#endif
}

static void poly_tick()
{
  unsigned long now = millis();
  if ((long)(now - poly_next_tick) >= 0) {
    poly_next_tick += POLY_TICK_MS;
    if ((long)(now - poly_next_tick) > 100) poly_next_tick = now + POLY_TICK_MS;
    poly_update();
  }
}

// ---- MIDI ---------------------------------------------------------------------

static void poly_handle(uint8_t status, uint8_t d1, uint8_t d2)
{
  uint8_t type = status & 0xF0, chan = status & 0x0F;
#if POLY_MIDI_CHANNEL > 0
  if (chan != POLY_MIDI_CHANNEL - 1 && chan != 9) return;
#endif
  switch (type) {
    case 0x90: if (d2) poly_note_on(chan, d1, d2); else poly_note_off(chan, d1); break;
    case 0x80: poly_note_off(chan, d1); break;
    case 0xB0:
      if (d1 == 1) poly_modwheel = d2;
      else if (d1 == 7) poly_chanvol = d2;
      else if (d1 == 120 || d1 == 123) poly_all_off();
#ifdef POLY_CC_HOOK
      else POLY_CC_HOOK(d1, d2);
#endif
      break;
    case 0xC0: poly_set_patch(d1); break;
    case 0xE0: {
      int16_t bend = (int16_t)(d1 | ((uint16_t)d2 << 7)) - 8192;
      poly_bendQ12 = (uint16_t)(4096.0 * pow(2.0, (bend / 8192.0) * 2.0 / 12.0) + 0.5);
      break;
    }
  }
}

static void poly_midi_byte(uint8_t b)
{
  if (b >= 0xF8) return;
  if (b & 0x80) {
    if (b >= 0xF0) { poly_status = 0; return; }
    poly_status = b; poly_ndata = 0; return;
  }
  if (!poly_status) return;
  poly_data[poly_ndata++] = b;
  uint8_t need = ((poly_status & 0xF0) == 0xC0 || (poly_status & 0xF0) == 0xD0) ? 1 : 2;
  if (poly_ndata >= need) {
    poly_handle(poly_status, poly_data[0], need == 2 ? poly_data[1] : 0);
    poly_ndata = 0;
  }
}

#endif // POLY_SYNTH_H
