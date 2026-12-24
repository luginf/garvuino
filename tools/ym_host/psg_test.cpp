// Checks of the SN76489 emulator alone (pitch, attenuation, noise, rates).  g++ -I ../../arduino_sketches/libs/garvuino
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include "sn76489_emu.h"
static int fails = 0;
static void check(bool ok, const char *what) { printf("%s %s\n", ok ? "PASS" : "FAIL", what); if (!ok) fails++; }
static void tone(int ch, int n) { psg_write(0x80 | (ch << 5) | (n & 15)); psg_write(n >> 4); }
static void att(int ch, int a) { psg_write(0x90 | (ch << 5) | a); }
static int crossings(uint32_t rate, double secs, int32_t *peak, double *rms)
{
  int n = (int)(rate * secs), c = 0, prev = 0; *peak = 0; double e = 0;
  for (int i = 0; i < n; i++) { int v = psg_step(); if (abs(v) > *peak) *peak = abs(v); e += (double)v * v; if (i && (v < 0) != (prev < 0)) c++; prev = v; }
  *rms = sqrt(e / n); return c;
}
int main()
{
  const uint32_t rates[3] = { 53267, 44100, 24000 };
  for (int k = 0; k < 3; k++) {
    uint32_t rate = rates[k]; int32_t pk; double rms; char m[100];
    psg_reset(3579545, rate); att(0, 0); tone(0, 254);                      // 3579545 / 32 / 254 = 440.4 Hz
    int c = crossings(rate, 1.0, &pk, &rms);
    sprintf(m, "%u Hz: tone 254 is 440 Hz (%d crossings in 1 s)", rate, c); check(c >= 876 && c <= 886, m);
    sprintf(m, "%u Hz: full volume peaks near 1300 (%d)", rate, pk); check(pk > 1200 && pk <= 1320, m);
    att(0, 5);                                                              // 10 dB down = 0.316
    crossings(rate, 0.1, &pk, &rms); double r5 = rms; att(0, 0); crossings(rate, 0.1, &pk, &rms);
    sprintf(m, "%u Hz: attenuation 5 = -10 dB (ratio %.3f)", rate, r5 / rms); check(fabs(r5 / rms - 0.3162) < 0.03, m);
    att(0, 15); c = crossings(rate, 0.1, &pk, &rms); sprintf(m, "%u Hz: attenuation 15 is silence", rate); check(pk == 0, m);
    tone(1, 127); att(1, 0); tone(2, 508); att(2, 0);                      // three together: peak up to 3 x 1300
    crossings(rate, 0.2, &pk, &rms); sprintf(m, "%u Hz: three channels add (peak %d)", rate, pk); check(pk > 2500 && pk <= 3900, m);
    att(1, 15); att(2, 15);
    psg_write(0xe4); att(3, 0);                                             // white noise, rate 0
    c = crossings(rate, 0.5, &pk, &rms); sprintf(m, "%u Hz: noise makes a signal (rms %.0f, %d crossings)", rate, rms, c); check(rms > 600 && c > 200, m);
    psg_write(0xe3); att(3, 0);                                             // periodic noise, tone 3 as the rate
    c = crossings(rate, 0.5, &pk, &rms); sprintf(m, "%u Hz: periodic noise makes a signal (rms %.0f)", rate, rms); check(rms > 600, m);
  }
  printf("%s\n", fails ? "SOME FAILED" : "ALL PASS");
  return fails != 0;
}
