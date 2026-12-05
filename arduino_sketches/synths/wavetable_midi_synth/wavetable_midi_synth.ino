// 4 voice wavetable synth: two detuned oscillators per voice playing a table that
// morphs sine -> triangle -> saw -> square, followed by a low pass (wt_synth.h).
// Sound on D9 (audio jack, "mono" jumper ON). 15.6 kHz sample rate.
//
// Pots (USE_POTS 1): A0 wave morph, A1 detune, A2 tone (low pass), A3 release time,
//                    A6 attack time of the current patch.
// MIDI control changes: CC74 morph, CC94 detune, CC71 tone, CC72 release, CC73 attack,
//                    CC1 vibrato (mod wheel), CC7 volume.
// Program change 0..4 or switch D6: envelopes (pluck, lead, pad, organ, long).
//
// MIDI: DIN5 plug (31250 baud) or USB MIDI through ttymidi / Hairless (115200, USBMIDI).

#define USBMIDI 0
#define USE_POTS 1

#define POLY_VOICES 4
#define POLY_CC_HOOK(cc, val) wt_cc(cc, val)
#include "wt_synth.h"


void wt_cc(uint8_t cc, uint8_t val);
void poly_voice_out(uint8_t v, uint8_t on, uint32_t f16, uint8_t amp, uint8_t patch)
{
  wt_voice(v, on, f16, amp);
}

#include "poly_synth.h"

static void set_attack(uint8_t v)  { poly_adsr[poly_patch].atk = 255 - (v * 245UL) / 255; }
static void set_release(uint8_t v) { poly_adsr[poly_patch].rel = 1 + (255 - v) / 6; }

void wt_cc(uint8_t cc, uint8_t val)
{
  switch (cc) {
    case 74: wt_morph = val << 1; break;
    case 94: wt_detune = val << 1; break;
    case 71: wt_tone = val << 1; break;
    case 72: set_release(val << 1); break;
    case 73: set_attack(val << 1); break;
  }
}

#if USE_POTS
#include "pots.h"
static Pot pot_morph = {A0}, pot_det = {A1}, pot_tone = {A2}, pot_rel = {A3}, pot_atk = {A6};
#endif

void setup()
{
  pinMode(6, INPUT_PULLUP);
  Serial.begin(USBMIDI ? 115200 : 31250);
  wt_begin();
  poly_init();
}

static bool button_down = false;

void loop()
{
  while (Serial.available()) poly_midi_byte(Serial.read());
  poly_tick();
  if (wt_built != wt_morph) wt_build();           // morph changed: rebuild the table (not in the ISR)

  bool down = (digitalRead(6) == LOW);
  if (down && !button_down) poly_next_patch();
  button_down = down;

#if USE_POTS
  uint8_t pv;
  if (pot_moved(&pot_morph, &pv)) wt_morph = pv;
  if (pot_moved(&pot_det, &pv)) wt_detune = pv;
  if (pot_moved(&pot_tone, &pv)) wt_tone = pv;
  if (pot_moved(&pot_rel, &pv)) set_release(pv);
  if (pot_moved(&pot_atk, &pv)) set_attack(pv);
#endif
}
