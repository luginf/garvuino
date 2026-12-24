/*
 * vgm_player.h - VGM file command interpreter for the YM2612 (Sega Mega Drive music logs)
 *
 * No hardware inside: the sketch (or a PC tool) gives it a few functions to read the
 * file and to write the chip. Follows examples/music/ym2612/vgm.fs of the Lugforth project.
 *
 *   struct VgmIO { uint8_t (*get)(); void (*seek)(uint32_t pos); uint32_t (*tell)();
 *                  uint8_t (*pcm)(uint32_t file_pos);        // random read of one byte of the file
 *                  void (*ym)(uint8_t part, uint8_t reg, uint8_t val);
 *                  void (*psg)(uint8_t val); };              // SN76489 write, may be 0
 *   vgm_open(&io)        reads the header, false if it is not a VGM; vgm_ym_clock is the chip clock
 *   vgm_step()           runs commands up to the next wait; returns the wait in samples of 44100 Hz
 *                        (>0), or 0 at the end (after the loops are played)
 *
 * Handled: YM2612 writes (0x52 0x53), SN76489 writes (0x50), the waits (0x61 0x62 0x63 0x7n),
 * the PCM data bank of the YM2612 DAC (data block type 0, 0x8n, 0xE0), the loop point. The
 * commands of other chips are skipped. A .vgz must be gunzipped first.
 */
#ifndef VGM_PLAYER_H
#define VGM_PLAYER_H
#include <stdint.h>

struct VgmIO {
  uint8_t (*get)();
  void (*seek)(uint32_t pos);
  uint32_t (*tell)();
  uint8_t (*pcm)(uint32_t file_pos);
  void (*ym)(uint8_t part, uint8_t reg, uint8_t val);
  void (*psg)(uint8_t val);
};

#define VGM_MAX_BLOCKS 8
static const VgmIO *vgm_io;
static uint32_t vgm_ym_clock = 7670453, vgm_psg_clock, vgm_total_samples, vgm_loop_pos, vgm_data_pos;
static uint32_t vgm_version;
static int32_t  vgm_loops_left;                 // how many more times to play the loop (0 = once)
static uint32_t vgm_bank_pos[VGM_MAX_BLOCKS], vgm_bank_len[VGM_MAX_BLOCKS], vgm_bank_start[VGM_MAX_BLOCKS];
static uint8_t  vgm_nblocks;
static uint32_t vgm_bank_total, vgm_dacpos;

static uint32_t vgm_get32() { uint32_t v = vgm_io->get(); v |= (uint32_t)vgm_io->get() << 8; v |= (uint32_t)vgm_io->get() << 16; v |= (uint32_t)vgm_io->get() << 24; return v; }
static uint16_t vgm_get16() { uint16_t v = vgm_io->get(); v |= (uint16_t)vgm_io->get() << 8; return v; }
static uint32_t vgm_at32(uint32_t off) { vgm_io->seek(off); return vgm_get32(); }

static bool vgm_open(const VgmIO *io)
{
  vgm_io = io;
  if (vgm_at32(0) != 0x206d6756UL) return false;           // "Vgm "
  vgm_version = vgm_at32(8);
  vgm_psg_clock = vgm_at32(0x0c) & 0x3fffffffUL;
  vgm_total_samples = vgm_at32(0x18);
  uint32_t l = vgm_at32(0x1c); vgm_loop_pos = l ? l + 0x1c : 0;
  vgm_ym_clock = 0;
  if (vgm_version >= 0x110) vgm_ym_clock = vgm_at32(0x2c) & 0x3fffffffUL;
  uint32_t d = (vgm_version >= 0x150) ? vgm_at32(0x34) : 0;
  vgm_data_pos = d ? d + 0x34 : 0x40;
  vgm_nblocks = 0; vgm_bank_total = 0; vgm_dacpos = 0;
  vgm_io->seek(vgm_data_pos);
  return true;
}

static uint8_t vgm_bank_byte(uint32_t i, bool *ok)
{
  for (uint8_t b = 0; b < vgm_nblocks; b++)
    if (i >= vgm_bank_start[b] && i < vgm_bank_start[b] + vgm_bank_len[b]) { *ok = true; return vgm_io->pcm(vgm_bank_pos[b] + (i - vgm_bank_start[b])); }
  *ok = false; return 0;
}

static void vgm_skip(uint32_t n) { vgm_io->seek(vgm_io->tell() + n); }

// run commands until a wait; returns the wait (samples of 44100 Hz) or 0 when the song is over
static uint32_t vgm_step()
{
  for (;;) {
    uint8_t c = vgm_io->get();
    if (c == 0x66) {                                        // end of the data
      if (vgm_loop_pos && vgm_loops_left > 0) { vgm_loops_left--; vgm_io->seek(vgm_loop_pos); continue; }
      return 0;
    }
    if (c == 0x52 || c == 0x53) { uint8_t r = vgm_io->get(), v = vgm_io->get(); vgm_io->ym(c - 0x52, r, v); continue; }
    if (c == 0x50) { uint8_t v = vgm_io->get(); if (vgm_io->psg) vgm_io->psg(v); continue; }
    if (c == 0x61) return vgm_get16();
    if (c == 0x62) return 735;
    if (c == 0x63) return 882;
    if (c >= 0x70 && c <= 0x7f) return (c & 15) + 1;
    if (c >= 0x80 && c <= 0x8f) {                           // a byte of the PCM bank to the DAC, then wait
      bool ok; uint8_t b = vgm_bank_byte(vgm_dacpos, &ok);
      if (ok) { vgm_io->ym(0, 0x2a, b); vgm_dacpos++; }
      if (c & 15) return c & 15;
      continue;
    }
    if (c == 0xe0) { vgm_dacpos = vgm_get32(); continue; }
    if (c == 0x67) {                                        // data block: 66 tt ssssssss data
      vgm_io->get(); uint8_t type = vgm_io->get(); uint32_t size = vgm_get32() & 0x7fffffffUL;
      if (type == 0 && vgm_nblocks < VGM_MAX_BLOCKS) {
        vgm_bank_pos[vgm_nblocks] = vgm_io->tell(); vgm_bank_len[vgm_nblocks] = size;
        vgm_bank_start[vgm_nblocks] = vgm_bank_total; vgm_bank_total += size; vgm_nblocks++;
      }
      vgm_skip(size); continue;
    }
    // the commands of other chips: skipped
    if (c >= 0x30 && c < 0x40) { vgm_skip(1); continue; }
    if ((c >= 0x40 && c < 0x4f) || c == 0x51 || (c >= 0x54 && c < 0x60) || c == 0xa0 || (c >= 0xb0 && c < 0xc0)) { vgm_skip(2); continue; }
    if (c == 0x4f) { vgm_skip(1); continue; }
    if (c >= 0xc0 && c < 0xe0) { vgm_skip(3); continue; }
    if (c >= 0xe1) { vgm_skip(4); continue; }
    if (c == 0x68) { vgm_skip(11); continue; }
    if (c == 0x90 || c == 0x91 || c == 0x95) { vgm_skip(4); continue; }
    if (c == 0x92) { vgm_skip(5); continue; }
    if (c == 0x93) { vgm_skip(10); continue; }
    if (c == 0x94) { vgm_skip(1); continue; }
    return 0;                                               // unknown command: stop
  }
}
#endif // VGM_PLAYER_H
