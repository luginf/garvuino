/*
 * seq_engine.h - 16 step generative sequencer / arpeggiator (no hardware access)
 *
 * The pattern is generated from a seed (0..255): which steps play, which scale
 * degree and octave, accents. The same seed always gives the same pattern, so
 * turning the pot on the "pattern" knob browses 256 patterns. Notes always stay
 * in the selected scale.
 *
 * The sketch defines BEFORE including this file:
 *     void seq_note_on(uint8_t note, uint8_t vel);
 *     void seq_note_off(uint8_t note);
 *     void seq_drum(uint8_t gm_note, uint8_t vel);      // MIDI channel 10 style drums
 * and calls seq_init(), then seq_tick(millis()) as often as possible (it returns
 * true when a new step has just started). Parameters are plain variables.
 *
 * Modes:  0 sequence   1 sequence + drums   2 arpeggio   3 arpeggio + drums
 * In the arpeggio modes the sequencer plays the notes held on the MIDI keyboard
 * (seq_hold(note, on)) in the rhythm of the pattern, going up and down. Without
 * any held note it plays the generated melody.
 */
#ifndef SEQ_ENGINE_H
#define SEQ_ENGINE_H

#include <stdint.h>

#define SEQ_STEPS 16
#define SEQ_SCALES 5
#define SEQ_MODES 4

static uint8_t seq_bpm = 120;          // 60..240
static uint8_t seq_root = 48;          // MIDI note of the root
static uint8_t seq_density = 160;      // 0..255: how many steps play
static uint8_t seq_seed = 42;          // pattern number
static uint8_t seq_gate = 128;         // 0..255: note length (10 % .. 100 % of a step)
static uint8_t seq_scale = 0;
static uint8_t seq_mode = 0;

static const uint8_t seq_scale_notes[SEQ_SCALES][8] = {
  { 0, 3, 5, 7, 10, 12, 15, 17 },      // minor pentatonic
  { 0, 2, 4, 5, 7,  9, 11, 12 },       // major
  { 0, 2, 3, 5, 7,  8, 10, 12 },       // natural minor
  { 0, 2, 3, 5, 7,  9, 10, 12 },       // dorian
  { 0, 3, 5, 6, 7, 10, 12, 15 },       // blues
};

static uint8_t seq_on[SEQ_STEPS], seq_deg[SEQ_STEPS], seq_oct[SEQ_STEPS], seq_acc[SEQ_STEPS];
static uint8_t seq_step;               // step that will play next
static uint8_t seq_cur = 255;          // step playing now (255 = none)
static uint8_t seq_playing = 255;      // note currently sounding (255 = none)
static uint8_t seq_held[8], seq_nheld;
static uint8_t seq_arp_pos, seq_arp_dir, seq_arp_first = 1;
static unsigned long seq_next_ms, seq_off_ms;
static uint32_t seq_frac;              // fractional ms, in 1/16 ms
static uint8_t seq_rng;
static uint8_t seq_gen_seed = 0, seq_gen_valid = 0;

void seq_note_on(uint8_t note, uint8_t vel);
void seq_note_off(uint8_t note);
void seq_drum(uint8_t gm_note, uint8_t vel);

static uint8_t seq_rand()              // xorshift8
{
  seq_rng ^= seq_rng << 3; seq_rng ^= seq_rng >> 5; seq_rng ^= seq_rng << 4;
  return seq_rng;
}

static void seq_generate()
{
  seq_rng = seq_seed * 37 + 11; if (!seq_rng) seq_rng = 1;
  for (uint8_t i = 0; i < 8; i++) seq_rand();
  for (uint8_t s = 0; s < SEQ_STEPS; s++) {
    uint16_t th = (uint16_t)seq_density + ((s & 3) == 0 ? 70 : 0);
    if (th > 255) th = 255;
    seq_on[s]  = seq_rand() < th;
    seq_deg[s] = seq_rand() & 7;
    seq_oct[s] = ((seq_rand() & 3) == 0) ? 12 : 0;
    seq_acc[s] = seq_rand() & 1;
  }
  seq_on[0] = 1;                       // always something on the first beat
  seq_gen_seed = seq_seed; seq_gen_valid = 1;
}

static uint8_t seq_note_of(uint8_t s)
{
  uint8_t n = seq_root + seq_scale_notes[seq_scale % SEQ_SCALES][seq_deg[s]] + seq_oct[s];
  return n > 108 ? 108 : n;
}

static void seq_hold(uint8_t note, uint8_t on)
{
  uint8_t i;
  for (i = 0; i < seq_nheld; i++) if (seq_held[i] == note) break;
  if (on) {
    if (i < seq_nheld || seq_nheld >= 8) return;
    if (seq_nheld == 0) seq_arp_first = 1;       // restart the arpeggio on a new chord
    uint8_t j = seq_nheld++;           // keep the list sorted
    while (j > 0 && seq_held[j - 1] > note) { seq_held[j] = seq_held[j - 1]; j--; }
    seq_held[j] = note;
  } else if (i < seq_nheld) {
    for (; i + 1 < seq_nheld; i++) seq_held[i] = seq_held[i + 1];
    seq_nheld--;
  }
}

static void seq_init()
{
  seq_step = 0; seq_cur = 255; seq_playing = 255; seq_frac = 0; seq_nheld = 0;
  seq_generate();
}

static void seq_stop_note()
{
  if (seq_playing != 255) { seq_note_off(seq_playing); seq_playing = 255; }
}

static uint8_t seq_arp_note()          // up, then down, then up...
{
  uint8_t n = seq_nheld;
  if (n == 1) { seq_arp_pos = 0; return seq_held[0]; }
  if (seq_arp_pos >= n) seq_arp_pos = n - 1;
  if (seq_arp_first) { seq_arp_first = 0; seq_arp_pos = 0; seq_arp_dir = 0; return seq_held[0]; }
  if (seq_arp_dir == 0) {
    if (seq_arp_pos + 1 >= n) { seq_arp_dir = 1; seq_arp_pos = n - 2; } else seq_arp_pos++;
  } else {
    if (seq_arp_pos == 0) { seq_arp_dir = 0; seq_arp_pos = 1; } else seq_arp_pos--;
  }
  return seq_held[seq_arp_pos];
}

// Call as often as possible. Returns true when a new step has started.
static bool seq_tick(unsigned long now)
{
  if (!seq_gen_valid || seq_gen_seed != seq_seed) seq_generate();
  uint32_t interval16 = 60000UL * 16 / ((uint32_t)seq_bpm * 4);        // 16th note in 1/16 ms

  if (seq_playing != 255 && (long)(now - seq_off_ms) >= 0) seq_stop_note();

  if ((long)(now - seq_next_ms) < 0) return false;
  seq_frac += interval16;
  unsigned long adv = seq_frac >> 4; seq_frac &= 15;
  if ((long)(now - seq_next_ms) > 500) seq_next_ms = now;               // we were late
  seq_next_ms += adv;

  uint8_t s = seq_step;
  seq_cur = s;
  seq_step = (seq_step + 1) % SEQ_STEPS;
  uint8_t vel = seq_acc[s] ? 112 : 78;

  seq_stop_note();
  if (seq_on[s]) {
    uint8_t note;
    if ((seq_mode & 2) && seq_nheld) note = seq_arp_note();
    else                             note = seq_note_of(s);
    seq_note_on(note, vel);
    seq_playing = note;
    uint32_t len = (adv * (25 + (uint32_t)seq_gate * 230 / 255)) / 255;  // 10 % .. 100 % of the step
    if (len < 8) len = 8;
    seq_off_ms = now + len;
  }
  if (seq_mode & 1) {                                                    // drums
    if ((s & 3) == 0) seq_drum(36, 120);                                 // kick on the beat
    if ((s & 7) == 4) seq_drum(38, 110);                                 // snare on 2 and 4
    if ((s & 3) == 2 && seq_density > 60) seq_drum(42, 70);   // hat on the off 8ths
    if (s == 15 && seq_density > 200) seq_drum(46, 80);                  // open hat before the bar
  }
  return true;
}

#endif
