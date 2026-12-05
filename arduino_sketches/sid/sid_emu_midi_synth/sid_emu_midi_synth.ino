// C64 SID style MIDI synth with the filter, entirely emulated inside the Arduino.
//
// sid_emu.h is register compatible with the 6581: 3 voices (triangle, saw, pulse,
// noise), hardware ADSR, ring modulation, oscillator sync and the resonant
// low / band / high pass filter. Sound on D9 (audio jack, "mono" jumper ON).
// Unlike sid_midi.ino this does not need the SID library or a fast sample rate
// hack: it is a self contained engine with filters and envelopes.
//
//  - 3 voices, pitch bend (+/-2 semitones), CC1 vibrato, CC7 volume
//  - program change 0..4 or the switch on D6: bass (pulse), lead (saw), pad
//    (triangle + pulse), sync lead, ring mod bell
//  - filter: CC74 = cutoff, CC71 = resonance, or the pots on A0 / A1;
//    the switch on D10 cycles filter off / low pass / band pass / high pass
//  - pulse width modulation (PWM) on the pulse patches, depth: CC73 or pot on A2
//  - set USE_POTS to 0 if your board has no potentiometers
//
// MIDI: DIN5 plug (31250 baud) or USB MIDI through ttymidi / Hairless (115200, USBMIDI).

#define USBMIDI 0
#define USE_POTS 1

#define POLY_VOICES 3
#define POLY_NOTE_HOOK(v, on) sid_note(v, on)
#define POLY_CC_HOOK(cc, val) sid_cc(cc, val)
#include "sid_emu.h"

void sid_note(uint8_t v, uint8_t on);
void sid_cc(uint8_t cc, uint8_t val);

struct SidPatch { uint8_t wave, ad, sr; uint16_t pw; uint8_t pwm; };
static const SidPatch sid_patches[5] = {
  { 0x40, 0x09, 0x40, 0x600, 1 },   // 0 bass: pulse, plucked
  { 0x20, 0x08, 0xA6, 0x800, 0 },   // 1 lead: sawtooth
  { 0x50, 0x68, 0x8A, 0x800, 1 },   // 2 pad: triangle + pulse, slow attack
  { 0x42, 0x08, 0xA6, 0x400, 0 },   // 3 sync lead: pulse with oscillator sync
  { 0x14, 0x0A, 0x00, 0x800, 0 },   // 4 ring mod bell: triangle with ring modulation
};

static uint8_t filter_mode = 0;        // 0 off, 1 LP, 2 BP, 3 HP
static uint8_t cutoff = 90, resonance = 6, pwm_depth = 60;
static uint16_t last_fn[3];
static uint8_t  pwm_phase;

static void sid_apply_filter()
{
  static const uint8_t modes[4] = {0x00, 0x10, 0x20, 0x40};
  uint16_t fc = (uint16_t)cutoff << 3;                         // 0..2040
  sid_write(21, fc & 7);
  sid_write(22, fc >> 3);
  sid_write(23, (resonance << 4) | (filter_mode ? 7 : 0));      // all voices through the filter
  sid_write(24, 15 | modes[filter_mode]);
}

void sid_cc(uint8_t cc, uint8_t val)
{
  if (cc == 74) { cutoff = val << 1; sid_apply_filter(); }
  else if (cc == 71) { resonance = val >> 3; sid_apply_filter(); }
  else if (cc == 73) pwm_depth = val << 1;
}

void poly_voice_out(uint8_t v, uint8_t on, uint32_t f16, uint8_t amp, uint8_t patch)
{
  if (!on) return;
  uint16_t fn = (uint16_t)((f16 * 17437UL) >> 14);            // f * 2^24 / clock
  if (fn != last_fn[v]) {
    sid_write(v * 7, fn & 255);
    sid_write(v * 7 + 1, fn >> 8);
    last_fn[v] = fn;
  }
  const SidPatch *p = &sid_patches[patch % 5];
  if (p->pwm) {                                               // PWM sweep
    pwm_phase += 3;
    int16_t tri = (pwm_phase < 128) ? (int16_t)pwm_phase * 2 - 128 : 383 - (int16_t)pwm_phase * 2;
    int16_t pw = p->pw + (tri * pwm_depth) / 32;
    if (pw < 64) pw = 64;
    if (pw > 4031) pw = 4031;
    sid_write(v * 7 + 2, pw & 255);
    sid_write(v * 7 + 3, pw >> 8);
  }
}

#include "poly_synth.h"

void sid_note(uint8_t v, uint8_t on)
{
  const SidPatch *p = &sid_patches[poly_v[v].patch % 5];
  uint8_t base = v * 7;
  if (on) {
    sid_write(base + 5, p->ad);
    sid_write(base + 6, p->sr);
    sid_write(base + 2, p->pw & 255);
    sid_write(base + 3, p->pw >> 8);
    sid_write(base + 4, p->wave);             // gate low first: retrigger a held voice
    sid_write(base + 4, p->wave | 1);
  } else {
    sid_write(base + 4, sid_reg[base + 4] & ~1);   // release
  }
}

#if USE_POTS
#include "pots.h"
static Pot pot_cut = {A0}, pot_res = {A1}, pot_pwm = {A2};
#endif

void setup()
{
  pinMode(6, INPUT_PULLUP);
  pinMode(10, INPUT_PULLUP);
  Serial.begin(USBMIDI ? 115200 : 31250);
  sid_begin();
  sid_apply_filter();
  poly_init();
}

static bool button_down = false, button2_down = false;

void loop()
{
  while (Serial.available()) poly_midi_byte(Serial.read());
  poly_tick();

  bool down = (digitalRead(6) == LOW);                        // next patch
  if (down && !button_down) poly_next_patch();
  button_down = down;

  down = (digitalRead(10) == LOW);                            // next filter mode
  if (down && !button2_down) { filter_mode = (filter_mode + 1) & 3; sid_apply_filter(); }
  button2_down = down;

#if USE_POTS
  uint8_t pv;
  if (pot_moved(&pot_cut, &pv)) { cutoff = pv; sid_apply_filter(); }
  if (pot_moved(&pot_res, &pv)) { resonance = pv >> 4; sid_apply_filter(); }
  if (pot_moved(&pot_pwm, &pv)) pwm_depth = pv;
#endif
}
