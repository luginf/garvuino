/*
 * ay_synth.h - 3 voice MIDI synth engine for an AY-3-8910 / YM2149
 *
 * Backend independent: the sketch must define
 *
 *     void ay_write(uint8_t reg, uint8_t value);
 *
 * BEFORE including this file. It can drive
 *   - the built in software chip (ay_emu.h, Arduino alone), or
 *   - the AVR-AY atmega8 chip through the serial port (ay_serial_synth sketch).
 *
 * Features: 3 voice polyphony with voice stealing, velocity, pitch bend
 * (+/-2 semitones), mod wheel vibrato (CC1), channel volume (CC7), all notes
 * off (CC120/123), program change = 5 patches, GM drums on MIDI channel 10
 * (noise + tone sweeps), hardware envelope "buzz bass" patch.
 *
 * Usage:
 *     synth_init();
 *     loop(): while (Serial.available()) synth_midi_byte(Serial.read());
 *             synth_tick();     // as often as possible, it runs at 100 Hz
 *
 * GPL v3.
 */

#ifndef AY_SYNTH_H
#define AY_SYNTH_H

#include <Arduino.h>
#include <math.h>

#ifndef SYNTH_AY_CLOCK
#ifdef AY_CLOCK
#define SYNTH_AY_CLOCK AY_CLOCK      // built in emulator: same clock
#else
#define SYNTH_AY_CLOCK 1750000UL     // must match the real chip clock
#endif
#endif

// MIDI channel to listen to (1..16), 0 = omni. Channel 10 is always the drums.
#ifndef SYNTH_MIDI_CHANNEL
#define SYNTH_MIDI_CHANNEL 0
#endif

#define SYNTH_VOICES 3
#define SYNTH_PATCHES 5
#define SYNTH_TICK_MS 10

// ---- patches ---------------------------------------------------------------

struct SynthPatch {
  uint8_t attack;   // level increase per tick (255 = instant)
  uint8_t decay;    // level decrease per tick towards sustain (0 = none)
  uint8_t sustain;  // sustain level 0..255
  uint8_t release;  // level decrease per tick after note off
  uint8_t noise;    // noise period mixed with the tone (0 = none)
  uint8_t buzz;     // 1 = hardware envelope sawtooth instead of tone
};

static const SynthPatch synth_patches[SYNTH_PATCHES] = {
  //  atk  dec  sus  rel  noise buzz
  { 255,  10,   0,  40,   0,   0 },   // 0 pluck
  { 255,   0, 255,  30,   0,   0 },   // 1 lead (sustained square)
  {  18,   2, 190,   6,   0,   0 },   // 2 soft pad
  { 255,   1, 200,  20,  12,   0 },   // 3 noisy lead
  { 255,   0, 255, 255,   0,   1 },   // 4 buzz bass (hardware envelope)
};

// ---- state -----------------------------------------------------------------

struct SynthVoice {
  uint8_t  stage;     // 0 free, 1 attack, 2 decay/sustain, 3 release
  uint8_t  note;
  uint8_t  vel;
  uint8_t  chan;
  uint8_t  level;     // envelope level 0..255
  uint8_t  patch;
  uint16_t baseP;     // tone period of the note
  uint32_t age;       // for voice stealing
  // drums
  uint8_t  drum;      // 1 if a drum voice
  uint8_t  dnoise;    // noise period (0 = none)
  uint8_t  dtone;     // 1 if the drum has a tone part
  int16_t  dsweep;    // period change per tick
  uint8_t  ddecay;    // level decrease per tick
};

static SynthVoice synth_v[SYNTH_VOICES];
static uint8_t  synth_regs[14];
static uint8_t  synth_regs_valid;
static uint32_t synth_age;
static uint8_t  synth_patch = 1;
static uint8_t  synth_chanvol = 127;
static uint8_t  synth_modwheel = 0;
static uint16_t synth_bendQ12 = 4096;        // pitch factor, Q12 fixed point
static uint8_t  synth_lfo = 0;
static unsigned long synth_next_tick;

// MIDI parser state
static uint8_t synth_status, synth_data[2], synth_ndata;

// ---- helpers ---------------------------------------------------------------

// write a register only if its value changed
static void synth_set(uint8_t reg, uint8_t val)
{
  if (!synth_regs_valid || synth_regs[reg] != val || reg == 13) {
    synth_regs[reg] = val;
    ay_write(reg, val);
  }
}

static uint16_t synth_note_period(uint8_t note)
{
  float f = 440.0 * pow(2.0, ((int)note - 69) / 12.0);
  float p = (SYNTH_AY_CLOCK / 16.0) / f + 0.5;
  if (p > 4095) p = 4095;
  if (p < 1) p = 1;
  return (uint16_t)p;
}

static uint16_t synth_bend_period(uint16_t baseP, uint16_t bendQ12, int16_t vibQ12)
{
  uint32_t p = ((uint32_t)baseP * bendQ12) >> 12;
  p = (p * (uint16_t)(4096 + vibQ12)) >> 12;
  if (p < 1) p = 1;
  if (p > 4095) p = 4095;
  return (uint16_t)p;
}

static void synth_silence_all()
{
  for (uint8_t i = 0; i < SYNTH_VOICES; i++) synth_v[i].stage = 0;
  for (uint8_t r = 0; r < 14; r++) synth_set(r, 0);
  synth_set(7, 0x3F);
}

static void synth_init()
{
  synth_regs_valid = 0;
  for (uint8_t i = 0; i < SYNTH_VOICES; i++) synth_v[i].stage = 0;
  synth_silence_all();
  synth_regs_valid = 1;
  synth_next_tick = millis();
}

static void synth_set_patch(uint8_t p)
{
  synth_patch = p % SYNTH_PATCHES;
}

static uint8_t synth_next_patch()
{
  synth_set_patch(synth_patch + 1);
  return synth_patch;
}

// ---- voice allocation ------------------------------------------------------

static SynthVoice *synth_alloc()
{
  SynthVoice *best = 0;
  for (uint8_t i = 0; i < SYNTH_VOICES; i++)       // 1. a free voice
    if (synth_v[i].stage == 0) return &synth_v[i];
  for (uint8_t i = 0; i < SYNTH_VOICES; i++)       // 2. quietest releasing voice
    if (synth_v[i].stage == 3 && (!best || synth_v[i].level < best->level)) best = &synth_v[i];
  if (best) return best;
  best = &synth_v[0];                              // 3. the oldest voice
  for (uint8_t i = 1; i < SYNTH_VOICES; i++)
    if (synth_v[i].age < best->age) best = &synth_v[i];
  return best;
}

static void synth_drum(SynthVoice *v, uint8_t note)
{
  v->drum = 1; v->dnoise = 0; v->dtone = 0; v->dsweep = 0; v->baseP = 0;
  switch (note) {
    case 35: case 36:                    // kick: low tone sweeping down
      v->dtone = 1; v->baseP = 500; v->dsweep = 70; v->ddecay = 18; break;
    case 38: case 40: case 37: case 39:  // snare / rim / clap: noise + tone
      v->dtone = 1; v->baseP = 420; v->dsweep = 10; v->dnoise = 9; v->ddecay = 16; break;
    case 42: case 44:                    // closed hat
      v->dnoise = 2; v->ddecay = 70; break;
    case 46:                             // open hat
      v->dnoise = 3; v->ddecay = 14; break;
    case 49: case 52: case 55: case 57:  // crashes
      v->dnoise = 5; v->ddecay = 5; break;
    case 41: case 43: case 45: case 47: case 48: case 50:   // toms
      v->dtone = 1; v->baseP = 900 - (note - 41) * 70; v->dsweep = 25; v->ddecay = 14; break;
    default:                             // anything else: short noise blip
      v->dnoise = 4 + (note & 7); v->ddecay = 30; break;
  }
}

static void synth_note_on(uint8_t chan, uint8_t note, uint8_t vel)
{
  if (vel == 0) return;
  SynthVoice *v = synth_alloc();
  v->stage = 1; v->note = note; v->vel = vel; v->chan = chan;
  v->age = ++synth_age; v->patch = synth_patch;
  if (chan == 9) {                       // drums
    synth_drum(v, note);
    v->level = 255; v->stage = 2;
  } else {
    v->drum = 0;
    v->baseP = synth_note_period(note);
    v->level = (synth_patches[v->patch].attack == 255) ? 255 : 0;
    if (synth_patches[v->patch].buzz) synth_set(13, 12);   // restart sawtooth envelope
  }
}

static void synth_note_off(uint8_t chan, uint8_t note)
{
  for (uint8_t i = 0; i < SYNTH_VOICES; i++) {
    SynthVoice *v = &synth_v[i];
    if (v->stage && v->stage != 3 && v->note == note && v->chan == chan && !v->drum)
      v->stage = 3;
  }
}

// ---- 100 Hz update: envelopes, vibrato, register writes ----------------------

static void synth_update()
{
  uint8_t mixer = 0x3F;                       // all off
  int8_t  buzzvoice = -1;
  synth_lfo += 15;
  int16_t tri = (synth_lfo < 128) ? (int16_t)synth_lfo * 2 - 128 : 383 - (int16_t)synth_lfo * 2;
  int16_t vib = (int16_t)(((int32_t)tri * synth_modwheel) >> 7);
  uint8_t any = 0;

  for (uint8_t i = 0; i < SYNTH_VOICES; i++) {
    SynthVoice *v = &synth_v[i];
    uint8_t amp = 0;

    if (v->stage) {
      any = 1;
      const SynthPatch *p = &synth_patches[v->patch];
      uint16_t l = v->level;

      if (v->drum) {
        if (l > v->ddecay) l -= v->ddecay; else l = 0;
        if (v->dsweep) {
          int32_t np = (int32_t)v->baseP + v->dsweep;
          if (np > 4095) np = 4095;
          if (np < 1) np = 1;
          v->baseP = np;
        }
      } else if (v->stage == 1) {             // attack
        l += p->attack;
        if (l >= 255) { l = 255; v->stage = 2; }
      } else if (v->stage == 2) {             // decay towards sustain
        if (p->decay && l > p->sustain)
          l = (l > p->sustain + p->decay) ? l - p->decay : p->sustain;
      } else {                                // release
        l = (l > p->release) ? l - p->release : 0;
      }
      v->level = l;
      if (l == 0) {
        v->stage = 0;
      } else {
        amp = ((uint32_t)l * v->vel * synth_chanvol) >> 18;
        if (amp > 15) amp = 15;
        if (amp == 0 && v->stage != 3) amp = 1;
      }
    }

    uint8_t r = i * 2;
    if (v->stage) {
      uint16_t period;
      if (v->drum) period = v->baseP ? v->baseP : 1;
      else         period = synth_bend_period(v->baseP, synth_bendQ12, vib);
      const SynthPatch *p = &synth_patches[v->patch];
      uint8_t buzz = !v->drum && p->buzz;

      if (buzz) {
        // envelope frequency = tone frequency  ->  envelope period = tone period / 16
        uint16_t ep = period >> 4; if (!ep) ep = 1;
        synth_set(11, ep & 255); synth_set(12, ep >> 8);
        synth_set(8 + i, 16);                 // amplitude from the envelope
        buzzvoice = i;
        // tone and noise off for this channel (bits stay 1)
        if (v->stage == 3) synth_set(8 + i, 0);
      } else {
        synth_set(r + 1, period >> 8);
        synth_set(r, period & 255);
        synth_set(8 + i, amp);
        uint8_t noisep = v->drum ? v->dnoise : p->noise;
        if (!v->drum || v->dtone) mixer &= ~(1 << i);          // tone on
        if (noisep) { mixer &= ~(8 << i); synth_set(6, noisep); } // noise on
      }
    } else {
      synth_set(8 + i, 0);
    }
  }
  (void)buzzvoice;
  synth_set(7, mixer);

#ifdef SYNTH_LED_PIN
  digitalWrite(SYNTH_LED_PIN, any ? HIGH : LOW);
#endif
  (void)any;
}

// Call as often as possible from loop().
static void synth_tick()
{
  unsigned long now = millis();
  if ((long)(now - synth_next_tick) >= 0) {
    synth_next_tick += SYNTH_TICK_MS;
    if ((long)(now - synth_next_tick) > 100) synth_next_tick = now + SYNTH_TICK_MS; // lost time
    synth_update();
  }
}

// ---- MIDI input ------------------------------------------------------------

static void synth_handle_message(uint8_t status, uint8_t d1, uint8_t d2)
{
  uint8_t type = status & 0xF0;
  uint8_t chan = status & 0x0F;
#if SYNTH_MIDI_CHANNEL > 0
  if (chan != SYNTH_MIDI_CHANNEL - 1 && chan != 9) return;
#endif
  switch (type) {
    case 0x90:
#ifdef SYNTH_NOTE_FILTER                     // a sketch can take over the notes (arpeggiator)
      if (SYNTH_NOTE_FILTER(chan, d1, d2)) break;
#endif
      if (d2) synth_note_on(chan, d1, d2); else synth_note_off(chan, d1);
      break;
    case 0x80:
#ifdef SYNTH_NOTE_FILTER
      if (SYNTH_NOTE_FILTER(chan, d1, 0)) break;
#endif
      synth_note_off(chan, d1);
      break;
    case 0xB0:
      if (d1 == 1)        synth_modwheel = d2;
      else if (d1 == 7)   synth_chanvol = d2;
      else if (d1 == 120 || d1 == 123) {
        for (uint8_t i = 0; i < SYNTH_VOICES; i++)
          if (synth_v[i].stage) synth_v[i].stage = 3;
      }
      break;
    case 0xC0:
      synth_set_patch(d1);
      break;
    case 0xE0: {                              // pitch bend, +/- 2 semitones
      int16_t bend = (int16_t)(d1 | ((uint16_t)d2 << 7)) - 8192;
      float k = pow(2.0, -(bend / 8192.0) * 2.0 / 12.0);
      synth_bendQ12 = (uint16_t)(4096.0 * k + 0.5);
      break;
    }
  }
}

static void synth_midi_byte(uint8_t b)
{
  if (b >= 0xF8) return;                      // realtime messages: ignore
  if (b & 0x80) {
    if (b >= 0xF0) { synth_status = 0; return; }   // sysex / system common: ignore
    synth_status = b; synth_ndata = 0;
    return;
  }
  if (!synth_status) return;
  synth_data[synth_ndata++] = b;
  uint8_t need = ((synth_status & 0xF0) == 0xC0 || (synth_status & 0xF0) == 0xD0) ? 1 : 2;
  if (synth_ndata >= need) {
    synth_handle_message(synth_status, synth_data[0], need == 2 ? synth_data[1] : 0);
    synth_ndata = 0;                          // running status
  }
}

#endif // AY_SYNTH_H
