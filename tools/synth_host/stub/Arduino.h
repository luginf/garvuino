// Minimal Arduino API stand-in to compile the garvuino sketches (.ino) on a PC.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <math.h>
#include <string.h>
typedef uint8_t byte;
typedef uint16_t word;
#define HIGH 1
#define LOW 0
#define OUTPUT 1
#define INPUT 0
#define INPUT_PULLUP 2
#define A0 0
#define A1 1
#define A2 2
#define A3 3
#define A4 4
#define A5 5
#define A6 6
#define A7 7
extern unsigned long fake_millis;
extern int fake_analog[8];
static inline unsigned long millis() { return fake_millis; }
static inline void delay(unsigned long) {}
static inline void pinMode(int, int) {}
static inline int digitalRead(int) { return HIGH; }
static inline void digitalWrite(int, int) {}
static inline int analogRead(int p) { return fake_analog[p & 7]; }
struct FakeSerial {
  uint8_t q[4096]; int head = 0, tail = 0;
  void begin(long) {}
  int available() { return head != tail; }
  int read() { return q[tail++ & 4095]; }
  void push(uint8_t b) { q[head++ & 4095] = b; }
};
extern FakeSerial Serial;
