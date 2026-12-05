// Stand alone generative sequencer / arpeggiator on the AY emulated inside the Arduino.
//
// No computer needed: turn the pots and listen. A 16 step pattern is generated from the
// "pattern" knob (256 different patterns, always in the chosen scale), played on the
// built in AY emulator (ay_emu.h + ay_synth.h) with optional drums. Sound on D9 (audio
// jack, "mono" jumper ON); the atmega8 is not used.
//
//   Pots (Garvuino v2.10):   A0 tempo 60..240 BPM      A1 root note (C1..C4)
//                            A2 density (how many steps play)
//                            A3 pattern number        A6 note length
//   Switches:   D6  next sound (5 AY patches: pluck, lead, pad, noisy lead, buzz bass)
//               D10 next scale (minor pentatonic, major, minor, dorian, blues)
//               D7  next mode: sequence / sequence + drums / arpeggio / arpeggio + drums
//   LED D8:     flashes on every beat
//   MIDI in:    plug a keyboard (DIN5, 31250 baud, or USB with USBMIDI 1). In sequence
//               modes the keyboard plays on top of the sequence; in the arpeggio modes the
//               held notes are arpeggiated (up and down) in the rhythm of the pattern.
//   OLED (USE_OLED 1, needs the ssd1306 library by Alexey Dynda like the other garvuino
//               sketches, untested here): tempo, scale, mode and the 16 steps.
//
// The AY has only 3 voices: drums take one of them while they play.

#define USBMIDI 0
#define USE_OLED 0

#define SYNTH_LED_PIN 8
#define SYNTH_NOTE_FILTER(chan, note, vel) sketch_note_filter(chan, note, vel)
bool sketch_note_filter(uint8_t chan, uint8_t note, uint8_t vel);

#include "ay_emu.h"
#include "ay_synth.h"
#include "seq_engine.h"
#include "pots.h"

#if USE_OLED
#include "ssd1306.h"
#endif

static const char *scale_names[SEQ_SCALES] = {"min pent", "major   ", "minor   ", "dorian  ", "blues   "};
static const char *mode_names[SEQ_MODES] = {"seq     ", "seq+drum", "arp     ", "arp+drum"};

// called by the synth for every MIDI note: in arpeggio mode the keyboard feeds the arpeggiator
bool sketch_note_filter(uint8_t chan, uint8_t note, uint8_t vel)
{
  if (chan == 9 || !(seq_mode & 2)) return false;      // drums and sequence modes: play normally
  seq_hold(note, vel > 0);
  return true;
}

void seq_note_on(uint8_t note, uint8_t vel)  { synth_note_on(0, note, vel); }
void seq_note_off(uint8_t note)              { synth_note_off(0, note); }
void seq_drum(uint8_t gm_note, uint8_t vel)  { synth_note_on(9, gm_note, vel); }

static Pot pot_tempo = {A0}, pot_root = {A1}, pot_dens = {A2}, pot_seed = {A3}, pot_gate = {A6};
static bool sw_patch_down, sw_scale_down, sw_mode_down;

#if USE_OLED
static void oled_params()
{
  char line[22];
  snprintf(line, sizeof(line), "%3d BPM  %s", seq_bpm, scale_names[seq_scale]);
  ssd1306_printFixed(0, 0, line, STYLE_NORMAL);
  snprintf(line, sizeof(line), "root %3d  %s", seq_root, mode_names[seq_mode]);
  ssd1306_printFixed(0, 16, line, STYLE_NORMAL);
  snprintf(line, sizeof(line), "pattern %3d dens %3d", seq_seed, seq_density);
  ssd1306_printFixed(0, 32, line, STYLE_NORMAL);
}
static void oled_steps()
{
  char row[SEQ_STEPS + 1];
  for (uint8_t s = 0; s < SEQ_STEPS; s++)
    row[s] = (s == seq_cur) ? (seq_on[s] ? '#' : '-') : (seq_on[s] ? 'o' : '.');
  row[SEQ_STEPS] = 0;
  ssd1306_printFixed2x(0, 48, row, STYLE_NORMAL);
}
#endif

void setup()
{
  pinMode(SYNTH_LED_PIN, OUTPUT);
  pinMode(6, INPUT_PULLUP);
  pinMode(7, INPUT_PULLUP);
  pinMode(10, INPUT_PULLUP);
  Serial.begin(USBMIDI ? 115200 : 31250);
  ay_begin();
  synth_init();
  seq_init();
#if USE_OLED
  ssd1306_128x64_i2c_init();
  ssd1306_setFixedFont(ssd1306xled_font6x8);
  ssd1306_clearScreen();
  oled_params();
#endif
}

void loop()
{
  while (Serial.available()) synth_midi_byte(Serial.read());
  synth_tick();

  if (seq_tick(millis())) {
    digitalWrite(SYNTH_LED_PIN, (seq_cur & 3) == 0 ? HIGH : LOW);   // flash on the beat
#if USE_OLED
    oled_steps();
#endif
  }

  // switches
  bool d = (digitalRead(6) == LOW);
  if (d && !sw_patch_down) synth_next_patch();
  sw_patch_down = d;
  d = (digitalRead(10) == LOW);
  if (d && !sw_scale_down) { seq_scale = (seq_scale + 1) % SEQ_SCALES; seq_generate(); }
  sw_scale_down = d;
  d = (digitalRead(7) == LOW);
  if (d && !sw_mode_down) {
    seq_mode = (seq_mode + 1) % SEQ_MODES;
#if USE_OLED
    oled_params();
#endif
  }
  sw_mode_down = d;

  // pots
  uint8_t v;
  bool changed = false;
  if (pot_moved(&pot_tempo, &v)) { seq_bpm = 60 + (uint16_t)v * 180 / 255; changed = true; }
  if (pot_moved(&pot_root, &v))  { seq_root = 24 + (uint16_t)v * 36 / 255; changed = true; }
  if (pot_moved(&pot_dens, &v))  { seq_density = v; seq_generate(); changed = true; }
  if (pot_moved(&pot_seed, &v))  { seq_seed = v; changed = true; }
  if (pot_moved(&pot_gate, &v))  { seq_gate = v; }
#if USE_OLED
  if (changed) oled_params();
#endif
  (void)changed;
}
