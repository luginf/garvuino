// Paraphonic subtractive synth: 3 voices x 2 detuned oscillators -> one resonant
// low pass filter with a decay envelope (sub_synth.h). Sound on D9 (audio jack,
// "mono" jumper ON). 15.6 kHz sample rate.
//
// Pots (USE_POTS 1): A0 cutoff, A1 resonance, A2 filter envelope amount,
//                    A3 oscillator detune, A6 filter envelope decay.
// MIDI control changes: CC74 cutoff, CC71 resonance, CC73 envelope amount,
//                    CC94 detune, CC75 filter decay, CC1 vibrato, CC7 volume.
// Program change 0..4 or switch D6: amplitude envelopes (pluck, lead, pad, organ,
// long); odd patches use a saw + pulse oscillator pair, even ones saw + saw.
//
// MIDI: DIN5 plug (31250 baud) or USB MIDI through ttymidi / Hairless (115200, USBMIDI).

#define USBMIDI 0
#define USE_POTS 1

#define POLY_VOICES 3
#define POLY_NOTE_HOOK(v, on) if (on) sub_trigger()
#define POLY_CC_HOOK(cc, val) sub_cc(cc, val)
#include "sub_synth.h"

void sub_cc(uint8_t cc, uint8_t val)
{
  switch (cc) {
    case 74: sub_cut = val << 1; break;
    case 71: sub_res = val << 1; break;
    case 73: sub_envamt = val << 1; break;
    case 94: sub_detune = val << 1; break;
    case 75: sub_fdecay = val << 1; break;
  }
}

void poly_voice_out(uint8_t v, uint8_t on, uint32_t f16, uint8_t amp, uint8_t patch)
{
  sub_wave2 = patch & 1;
  sub_voice(v, on, f16, amp);
}

#include "poly_synth.h"

#if USE_POTS
#include "pots.h"
static Pot pot_cut = {A0}, pot_res = {A1}, pot_env = {A2}, pot_det = {A3}, pot_dec = {A6};
#endif

void setup()
{
  pinMode(6, INPUT_PULLUP);
  Serial.begin(USBMIDI ? 115200 : 31250);
  sub_begin();
  poly_init();
}

static bool button_down = false;
static unsigned long next_sub_update;

void loop()
{
  while (Serial.available()) poly_midi_byte(Serial.read());
  poly_tick();

  if ((long)(millis() - next_sub_update) >= 0) { next_sub_update += 10; sub_update(); }

  bool down = (digitalRead(6) == LOW);
  if (down && !button_down) poly_next_patch();
  button_down = down;

#if USE_POTS
  uint8_t pv;
  if (pot_moved(&pot_cut, &pv)) sub_cut = pv;
  if (pot_moved(&pot_res, &pv)) sub_res = pv;
  if (pot_moved(&pot_env, &pv)) sub_envamt = pv;
  if (pot_moved(&pot_det, &pv)) sub_detune = pv;
  if (pot_moved(&pot_dec, &pv)) sub_fdecay = pv;
#endif
}
