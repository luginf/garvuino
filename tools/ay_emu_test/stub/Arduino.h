// Minimal Arduino.h stand-in so ay_synth.h can be compiled and tested on a PC.
#pragma once
#include <stdint.h>
extern unsigned long fake_millis;
static inline unsigned long millis() { return fake_millis; }
static inline void digitalWrite(int, int) {}
#define HIGH 1
#define LOW 0
