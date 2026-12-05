/*
 * dsp_common.h - helpers shared by the audio rate synths (subtractive, wavetable, FM)
 */
#ifndef DSP_COMMON_H
#define DSP_COMMON_H

#ifndef AUDIO_OCR
#define AUDIO_OCR 127              // 15625 Hz: 4 voices with filter need the cycles
#endif
#include "audio_pwm.h"

#ifdef GARV_HOST
#define DSP_PROGMEM
#define dsp_rd8(p) (*(p))
#else
#define DSP_PROGMEM PROGMEM
#define dsp_rd8(p) pgm_read_byte(p)
#endif

// one sine period, 256 steps, -127..127
static const int8_t dsp_sin[256] DSP_PROGMEM = {
0,3,6,9,12,16,19,22,25,28,31,34,37,40,43,46,
49,51,54,57,60,63,65,68,71,73,76,78,81,83,85,88,
90,92,94,96,98,100,102,104,106,107,109,111,112,113,115,116,
117,118,120,121,122,122,123,124,125,125,126,126,126,127,127,127,
127,127,127,127,126,126,126,125,125,124,123,122,122,121,120,118,
117,116,115,113,112,111,109,107,106,104,102,100,98,96,94,92,
90,88,85,83,81,78,76,73,71,68,65,63,60,57,54,51,
49,46,43,40,37,34,31,28,25,22,19,16,12,9,6,3,
0,-3,-6,-9,-12,-16,-19,-22,-25,-28,-31,-34,-37,-40,-43,-46,
-49,-51,-54,-57,-60,-63,-65,-68,-71,-73,-76,-78,-81,-83,-85,-88,
-90,-92,-94,-96,-98,-100,-102,-104,-106,-107,-109,-111,-112,-113,-115,-116,
-117,-118,-120,-121,-122,-122,-123,-124,-125,-125,-126,-126,-126,-127,-127,-127,
-127,-127,-127,-127,-126,-126,-126,-125,-125,-124,-123,-122,-122,-121,-120,-118,
-117,-116,-115,-113,-112,-111,-109,-107,-106,-104,-102,-100,-98,-96,-94,-92,
-90,-88,-85,-83,-81,-78,-76,-73,-71,-68,-65,-63,-60,-57,-54,-51,
-49,-46,-43,-40,-37,-34,-31,-28,-25,-22,-19,-16,-12,-9,-6,-3};

static inline int8_t dsp_sine(uint8_t i) { return (int8_t)dsp_rd8(&dsp_sin[i]); }

// 24 bit phase accumulators (a 24 bit add is 25 % cheaper than a 32 bit one on AVR)
#ifdef GARV_HOST
typedef uint32_t u24;
#define U24_FIX(x) ((x) &= 0xFFFFFFUL)
#else
typedef __uint24 u24;
#define U24_FIX(x) ((void)0)
#endif

// phase increment for a frequency in Hz*16: f * 2^24 / rate  (fast, no 64 bit division)
#define DSP_K ((uint32_t)((1UL << 28) / AUDIO_RATE))
static inline uint32_t dsp_inc(uint32_t f16) { return (f16 * DSP_K) >> 8; }

// amplitude smoothing: call once every 16 samples, moves cur 1/4 of the way to tgt
static inline uint8_t dsp_smooth8(uint8_t cur, uint8_t tgt)
{
  if (cur < tgt)      cur += ((uint16_t)(uint8_t)(tgt - cur) + 3) >> 2;
  else if (cur > tgt) cur -= ((uint16_t)(uint8_t)(cur - tgt) + 3) >> 2;
  return cur;
}

// the sample functions are hot: ask for -O3 and unrolled loops even if the IDE builds with -Os
#define DSP_FAST_BEGIN _Pragma("GCC push_options") _Pragma("GCC optimize (\"O3,unroll-loops\")")
#define DSP_FAST_END   _Pragma("GCC pop_options")

#endif
