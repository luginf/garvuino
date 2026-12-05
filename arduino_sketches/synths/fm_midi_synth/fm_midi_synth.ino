// 4 voice, 2 operator FM synth (fm_synth.h): bells, e-pianos, basses, brass...
// Sound on D9 (audio jack, "mono" jumper ON). 15.6 kHz sample rate.
//
// The modulation index follows the note envelope, so notes start bright and mellow
// out, like on a real FM chip (OPL / YM2413 style).
//
// Pots (USE_POTS 1): A0 modulation index, A1 modulator ratio, A2 feedback, A3 release.
// MIDI control changes: CC74 index, CC71 ratio, CC73 feedback, CC72 release,
//                       CC1 vibrato, CC7 volume.
// Program change 0..4 or switch D6: bell, e-piano, bass, brass, metallic.
//
// MIDI: DIN5 plug (31250 baud) or USB MIDI through ttymidi / Hairless (115200, USBMIDI).

#define USBMIDI 0
#define USE_POTS 1

#define POLY_VOICES 4
#define POLY_CC_HOOK(cc, val) fm_cc(cc, val)
#include "fm_synth.h"


void fm_cc(uint8_t cc, uint8_t val);
void poly_voice_out(uint8_t v, uint8_t on, uint32_t f16, uint8_t amp, uint8_t patch)
{
  fm_voice(v, on, f16, amp, patch);
}

#include "poly_synth.h"

static void set_release(uint8_t v) { poly_adsr[poly_patch].rel = 1 + (255 - v) / 6; }

void fm_cc(uint8_t cc, uint8_t val)
{
  switch (cc) {
    case 74: fm_index_scale = val << 1; break;
    case 71: fm_ratio_mul = 8 + val / 6; break;       // x0.5 .. x1.8 on the patch ratio
    case 73: fm_fb_add = val << 1; break;
    case 72: set_release(val << 1); break;
  }
}

#if USE_POTS
#include "pots.h"
static Pot pot_idx = {A0}, pot_ratio = {A1}, pot_fb = {A2}, pot_rel = {A3};
#endif

void setup()
{
  pinMode(6, INPUT_PULLUP);
  Serial.begin(USBMIDI ? 115200 : 31250);
  fm_begin();
  poly_init();
}

static bool button_down = false;

void loop()
{
  while (Serial.available()) poly_midi_byte(Serial.read());
  poly_tick();

  bool down = (digitalRead(6) == LOW);
  if (down && !button_down) poly_next_patch();
  button_down = down;

#if USE_POTS
  uint8_t pv;
  if (pot_moved(&pot_idx, &pv)) fm_index_scale = pv;
  if (pot_moved(&pot_ratio, &pv)) fm_ratio_mul = 8 + pv / 12;
  if (pot_moved(&pot_fb, &pv)) fm_fb_add = pv;
  if (pot_moved(&pot_rel, &pv)) set_release(pv);
#endif
}
