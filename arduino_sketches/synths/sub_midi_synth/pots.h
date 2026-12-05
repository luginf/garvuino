/*
 * pots.h - read the garvuino potentiometers without jitter.
 *
 * A pot only "takes control" of its parameter once it has been moved, so a
 * board without pots (floating inputs) or MIDI control changes are not
 * overridden by noise. Garvuino v2.10: A0..A3 and A6 are pots.
 *
 *   static Pot p0 = {A0};
 *   uint8_t v;                       // 0..255
 *   if (pot_moved(&p0, &v)) ...
 */
#ifndef POTS_H
#define POTS_H
#include <Arduino.h>

struct Pot { uint8_t pin; int16_t last; uint8_t init; };

static bool pot_moved(Pot *p, uint8_t *value)
{
  int16_t v = analogRead(p->pin);
  if (!p->init) { p->init = 1; p->last = v; return false; }
  int16_t d = v - p->last;
  if (d < 0) d = -d;
  if (d < 12) return false;                 // below the noise threshold
  p->last = v;
  *value = v >> 2;
  return true;
}
#endif
