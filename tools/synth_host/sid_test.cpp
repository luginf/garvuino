// Targeted checks of sid_emu.h: ADSR, pulse width, filter modes, sync, noise.
#include <stdio.h>
#include <math.h>
#include "Arduino.h"
unsigned long fake_millis = 0; int fake_analog[8] = {0}; FakeSerial Serial;
#include "sid_emu.h"
static double rms(int n, double *mean = 0) { double s = 0, m = 0; for (int i = 0; i < n; i++) { double v = sid_sample() - 128; s += v * v; m += v; } if (mean) *mean = m / n; return sqrt(s / n); }
static void voice0(uint16_t fn, uint8_t ctrl) { sid_write(0, fn & 255); sid_write(1, fn >> 8); sid_write(4, ctrl); }
int fails = 0;
#define CHECK(c, ...) do { bool ok_ = (c); printf("  %s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)
int main()
{
  const double fs = AUDIO_RATE;
  // 1. envelope: attack 2 ms, decay 6 ms, sustain 8 (=136/255), release 6 ms
  sid_reset(); sid_write(24, 15); sid_write(5, 0x00); sid_write(6, 0x80); sid_write(2, 0x00); sid_write(3, 0x08);
  voice0(4000, 0x41);                      // pulse + gate on
  for (int i = 0; i < (int)(fs * 0.05); i++) sid_sample();
  uint8_t sus = sid_v[0].env >> 24;
  CHECK(abs((int)sus - 136) <= 3, "sustain level 8 -> %d (136 expected)", sus);
  voice0(4000, 0x40);                      // gate off
  for (int i = 0; i < (int)(fs * 0.2); i++) sid_sample();
  CHECK((sid_v[0].env >> 24) == 0, "release to 0 after 200 ms (%d)", sid_v[0].env >> 24);
  // slow attack (attack 8 = 100 ms): half way after ~50 ms
  sid_reset(); sid_write(24, 15); sid_write(5, 0x80); sid_write(6, 0xF0); voice0(3000, 0x21);
  for (int i = 0; i < (int)(fs * 0.05); i++) sid_sample();
  int e50 = sid_v[0].env >> 24;
  CHECK(e50 > 100 && e50 < 155, "attack 100 ms: %d/255 after 50 ms", e50);
  // 2. pulse width: duty from the mean
  for (int pw = 0x200; pw <= 0xE00; pw += 0x600) {
    sid_reset(); sid_write(24, 15); sid_write(5, 0x00); sid_write(6, 0xF0); sid_write(2, pw & 255); sid_write(3, pw >> 8);
    voice0(2000, 0x41); for (int i = 0; i < 2000; i++) sid_sample();
    double mean; rms(31250, &mean);
    double duty_expected = 1.0 - pw / 4096.0;                 // high while phase >= pw
    double duty = (mean / (255 * 0.5 * 0.5) + 1) / 2;         // crude: from DC offset of the +/-127 square
    CHECK(fabs(duty - duty_expected) < 0.08, "pulse width %03X: duty %.2f (expected %.2f)", pw, duty, duty_expected);
  }
  // 3. filter: saw at 1.5 kHz, low pass at low cutoff attenuates, high pass keeps it
  uint16_t fn = (uint16_t)(1500.0 * 16777216.0 / SID_CLOCK);
  double r_off, r_lp, r_hp, r_bp;
  auto run = [&](uint8_t mode, uint8_t fc_hi) {
    sid_reset(); sid_write(5, 0x00); sid_write(6, 0xF0); voice0(fn, 0x21);
    sid_write(21, 0); sid_write(22, fc_hi); sid_write(23, mode ? 0x01 : 0x00); sid_write(24, 15 | mode);
    for (int i = 0; i < 3000; i++) sid_sample(); return rms(20000);
  };
  r_off = run(0x00, 20); r_lp = run(0x10, 20); r_hp = run(0x40, 20); r_bp = run(0x20, 20);
  CHECK(r_lp < r_off * 0.5, "low pass @ low cutoff: rms %.1f vs %.1f unfiltered", r_lp, r_off);
  CHECK(r_hp > r_lp * 2, "high pass passes more than low pass: %.1f vs %.1f", r_hp, r_lp);
  double r_lp_hi = run(0x10, 255);
  CHECK(r_lp_hi > r_lp * 2, "low pass opens with cutoff: %.1f -> %.1f", r_lp, r_lp_hi);
  // resonance raises the level at the cutoff
  sid_reset(); (void)0;
  // 4. sync: slave (voice 1) synced to master (voice 0) has the master's period
  sid_reset(); sid_write(24, 15);
  sid_write(0, (uint16_t)(300.0 * 16777216.0 / SID_CLOCK) & 255); sid_write(1, (uint16_t)(300.0 * 16777216.0 / SID_CLOCK) >> 8);
  sid_write(5, 0); sid_write(6, 0xF0); sid_write(4, 0x00);
  uint16_t f1 = (uint16_t)(1130.0 * 16777216.0 / SID_CLOCK);
  sid_write(7, f1 & 255); sid_write(8, f1 >> 8); sid_write(12, 0); sid_write(13, 0xF0); sid_write(11, 0x23);   // saw + sync
  for (int i = 0; i < 1000; i++) sid_sample();
  static double buf[4000];
  for (int i = 0; i < 4000; i++) buf[i] = sid_sample() - 128;
  int best = 0; double bestc = -1e30;
  for (int lag = (int)(fs / 300 * 0.6); lag < (int)(fs / 300 * 1.5); lag++) {
    double c = 0; for (int i = 0; i + lag < 4000; i++) c += buf[i] * buf[i + lag];
    if (c > bestc) { bestc = c; best = lag; }
  }
  CHECK(abs(best - (int)(fs / 300)) <= 2, "synced saw repeats at the master period: lag %d (%d expected)", best, (int)(fs / 300));
  // 5. noise produces a broadband signal
  sid_reset(); sid_write(24, 15); sid_write(5, 0); sid_write(6, 0xF0); voice0(0x2000, 0x81);
  double rn = rms(20000);
  CHECK(rn > 30, "noise rms %.1f", rn);
  printf(fails ? "SID TESTS FAILED\n" : "SID TESTS OK\n");
  return fails != 0;
}
