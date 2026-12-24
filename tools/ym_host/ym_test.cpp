// Checks of ym2612_emu.h on a PC, at the native chip rate and at the 44.1 kHz of the Pico.
//   g++ -O2 -I ../../arduino_sketches/libs/garvuino -o ym_test ym_test.cpp && ./ym_test
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#define YM_HOST
#include "ym2612_emu.h"

static int fails = 0;
static void check(bool ok, const char *what, double v = 0) { printf("  %s %s %g\n", ok ? "ok  " : "FAIL", what, v); if (!ok) fails++; }

// a pure tone: algorithm 7, only operator 4 heard (tl 0), the others silent
static uint8_t patch[48];
static void fresh()
{
  static const uint8_t op_silent[11] = { 0, 1, 127, 0, 31, 0, 0, 0, 0, 15, 0 };
  static const uint8_t op_tone[11]   = { 0, 1,   0, 0, 31, 0, 0, 0, 0, 15, 0 };
  for (int k = 0; k < 3; k++) memcpy(patch + k * 11, op_silent, 11);
  memcpy(patch + 33, op_tone, 11);
  patch[44] = 7; patch[45] = 0; patch[46] = 0; patch[47] = 0;
}
static void tone(int ch, int note, uint32_t rate)
{
  ym_reset(); ym_set_rate(rate); ym_patch(patch, ch); ym_note(ch, note); ym_on(ch);
}
static int N;
static int32_t buf[200000][2];
static void render(int n) { N = n; for (int i = 0; i < n; i++) ym_step(&buf[i][0], &buf[i][1]); }
static int crossings(int from, int to) { int c = 0; for (int i = from + 1; i < to; i++) if ((buf[i-1][0] < 0) != (buf[i][0] < 0)) c++; return c; }
static int peak(int from, int to) { int p = 0; for (int i = from; i < to; i++) { int a = abs(buf[i][0]); if (a > p) p = a; } return p; }
static void set4(int op, int field, int v) { patch[op * 11 + field] = v; }    // fields: dt mul tl rs ar am d1r d2r sl rr ssg

static void run(uint32_t rate)
{
  uint32_t r = rate ? rate : ym_rate_native();
  printf("rate %u Hz\n", r);
  int half = r / 2;
  fresh(); tone(0, 69, rate); render(r);
  double f = crossings(0, r) / 2.0; check(fabs(f - 440) < 3, "A4 = 440 Hz", f);
  fresh(); tone(0, 57, rate); render(r); f = crossings(0, r) / 2.0; check(fabs(f - 220) < 2, "A3 = 220 Hz", f);
  fresh(); tone(0, 81, rate); render(r); f = crossings(0, r) / 2.0; check(fabs(f - 880) < 5, "A5 = 880 Hz", f);
  fresh(); set4(3, 1, 2); tone(0, 69, rate); render(r); f = crossings(0, r) / 2.0; check(fabs(f - 880) < 5, "MUL 2 doubles the frequency", f);
  fresh(); set4(3, 1, 0); tone(0, 69, rate); render(r); f = crossings(0, r) / 2.0; check(fabs(f - 220) < 3, "MUL 0 halves it", f);
  fresh(); tone(0, 69, rate); render(4000); check(peak(2000, 4000) > 8000, "TL 0 is loud", peak(2000, 4000));
  fresh(); set4(3, 2, 32); tone(0, 69, rate); render(4000); int p = peak(2000, 4000); check(p > 300 && p < 700, "TL 32 is 24 dB lower", p);
  fresh(); tone(0, 69, rate); render(3000); ym_off(0); render(r); check(peak(r - 1000, r) < 4, "key off ends in silence", peak(r - 1000, r));
  // the envelope has to take the same time whatever the output rate: a decay to -20 dB (D1R 12)
  fresh(); set4(3, 6, 12); set4(3, 8, 15); tone(0, 69, rate); render(r * 2);
  int a = peak(r / 50, r / 50 + 200), t = 0; while (t < (int)r * 2 - 400 && peak(t, t + 400) > a / 10) t += 200;
  printf("  -- decay to -20 dB in %.2f s\n", (double)t / r);
  static double decay_ref = 0; if (rate == 0) decay_ref = (double)t / r; else check(fabs((double)t / r - decay_ref) < 0.08 * decay_ref + 0.02, "same decay time as at the chip rate", (double)t / r);
  // LFO vibrato moves the pitch, timers still count in chip time
  fresh(); tone(0, 69, rate); ym_write(0, 0x22, 0x0f); ym_write(0, 0xb4, 0xc7); render(r);
  int c0 = crossings(0, half), c1 = crossings(half, r); check(c0 > 400 && c1 > 400, "tone with the LFO still sounds", c0);
  ym_reset(); ym_set_rate(rate); ym_write(0, 0x24, 255); ym_write(0, 0x25, 0); ym_write(0, 0x27, 0x05);
  int32_t l, rr; int n = 0; while (!(ym_status & 1) && n < 100) { ym_step(&l, &rr); n++; }
  double want = 4.0 * r / ym_rate_native(); check(fabs(n - want) <= 2.5, "timer A period follows the chip clock", n);
  // each channel sounds, and only it
  for (int ch = 0; ch < 6; ch++) {
    fresh(); tone(ch, 69, rate); render(4000);
    bool ok = peak(2000, 4000) > 8000; for (int c = 0; c < 6; c++) for (int k = 0; k < 4; k++) if (ym_op[c * 4 + k].kon != (c == ch)) ok = false;
    check(ok, "channel sounds alone", ch);
  }
  // pan
  fresh(); tone(0, 69, rate); ym_write(0, 0xb4, 0x40); render(3000);
  int pl = 0, pr = 0; for (int i = 0; i < 3000; i++) { if (abs(buf[i][0]) > pl) pl = abs(buf[i][0]); if (abs(buf[i][1]) > pr) pr = abs(buf[i][1]); }
  check(pl == 0 && pr > 0, "pan right only", pr);
}

int main()
{
  check(ym_logsin[0] == 2137 && ym_logsin[255] == 0 && ym_exp[0] == 1018 && ym_exp[255] == 0, "tables");
  run(0);          // the native 53267 Hz, identical to the Forth emulator (see compare_forth.sh)
  run(44100);      // the Pico
  run(32000);      // a lower rate, if the CPU is short
  printf(fails ? "FAIL ym2612 (%d)\n" : "PASS ym2612\n", fails);
  return fails != 0;
}
