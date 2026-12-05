// Tests of seq_engine.h (pattern generator, clock, arpeggiator) without any audio.
#include <stdio.h>
#include <stdlib.h>
#include <vector>
#include <set>
#include "seq_engine.h"
struct Ev { unsigned long t; char type; uint8_t note; };
static std::vector<Ev> ev; static unsigned long now_ms;
void seq_note_on(uint8_t n, uint8_t v) { ev.push_back({now_ms, 'N', n}); }
void seq_note_off(uint8_t n) { ev.push_back({now_ms, 'F', n}); }
void seq_drum(uint8_t n, uint8_t v) { ev.push_back({now_ms, 'D', n}); }
static int fails = 0;
#define CHECK(c, ...) do { bool ok_ = (c); printf("  %s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)
static int run(unsigned long ms) { int steps = 0; for (unsigned long t = 0; t < ms; t++) { now_ms = t; if (seq_tick(t)) steps++; } return steps; }
static int count(char type) { int n = 0; for (auto &e : ev) n += e.type == type; return n; }
int main()
{
  // 1. clock: 120 BPM = 8 sixteenth notes per second; 90 BPM = 6
  seq_bpm = 120; seq_density = 255; seq_init(); ev.clear();
  int st = run(10000);
  CHECK(abs(st - 80) <= 1, "120 BPM: %d steps in 10 s (80 expected)", st);
  seq_bpm = 90; seq_init(); ev.clear(); seq_next_ms = 0;
  st = run(10000);
  CHECK(abs(st - 60) <= 1, "90 BPM: %d steps in 10 s (60 expected)", st);
  seq_bpm = 173; seq_init(); ev.clear(); seq_next_ms = 0;
  st = run(10000);
  CHECK(abs(st - 115) <= 2, "173 BPM: %d steps in 10 s (115.3 expected, no drift)", st);
  // 2. every note on is followed by its note off before the next step
  seq_bpm = 120; seq_density = 255; seq_gate = 128; seq_init(); ev.clear(); seq_next_ms = 0; run(4000);
  int on = count('N'), off = count('F');
  CHECK(on > 20 && (on - off) <= 1, "note on %d / note off %d", on, off);
  // 3. determinism and variety of the patterns
  std::set<uint32_t> pats; bool det = true;
  for (int s = 0; s < 256; s++) {
    seq_seed = s; seq_generate(); uint32_t h = 0; for (int i = 0; i < 16; i++) h = h * 31 + seq_on[i] * 8 + seq_deg[i] + seq_oct[i] * 3;
    seq_generate(); uint32_t h2 = 0; for (int i = 0; i < 16; i++) h2 = h2 * 31 + seq_on[i] * 8 + seq_deg[i] + seq_oct[i] * 3;
    det &= (h == h2); pats.insert(h);
  }
  CHECK(det, "same seed -> same pattern");
  CHECK(pats.size() > 240, "%zu different patterns out of 256 seeds", pats.size());
  // 4. notes stay in the scale
  bool inscale = true;
  for (int sc = 0; sc < SEQ_SCALES; sc++) for (int s = 0; s < 64; s++) {
    seq_scale = sc; seq_seed = s; seq_root = 40; seq_generate();
    for (int i = 0; i < 16; i++) {
      int rel = (seq_note_of(i) - 40) % 12, ok = 0;
      for (int d = 0; d < 8; d++) ok |= (seq_scale_notes[sc][d] % 12) == rel;
      inscale &= ok;
    }
  }
  CHECK(inscale, "all generated notes belong to their scale");
  // 5. density
  int d_lo = 0, d_hi = 0;
  for (int s = 0; s < 64; s++) {
    seq_seed = s; seq_density = 40; seq_generate(); for (int i = 0; i < 16; i++) d_lo += seq_on[i];
    seq_density = 220; seq_generate(); for (int i = 0; i < 16; i++) d_hi += seq_on[i];
  }
  CHECK(d_hi > d_lo * 2, "density: %d active steps at 40, %d at 220 (64 patterns)", d_lo, d_hi);
  // 6. arpeggio: held C E G goes up and down
  seq_density = 255; seq_seed = 3; seq_mode = 2; seq_bpm = 120; seq_init(); ev.clear(); seq_next_ms = 0;
  seq_hold(60, 1); seq_hold(67, 1); seq_hold(64, 1);                       // sorted internally
  run(2600);
  std::vector<int> played; for (auto &e : ev) if (e.type == 'N') played.push_back(e.note);
  int want[] = {60, 64, 67, 64, 60, 64, 67, 64, 60};
  bool arp = played.size() >= 9; for (int i = 0; i < 9 && arp; i++) arp &= played[i] == want[i];
  printf("      played:"); for (size_t i = 0; i < played.size() && i < 10; i++) printf(" %d", played[i]); printf("\n");
  CHECK(arp, "arpeggio order up/down");
  seq_hold(60, 0); seq_hold(64, 0); seq_hold(67, 0);
  CHECK(seq_nheld == 0, "released notes are removed");
  // 7. drums only in the +drums modes
  seq_mode = 0; seq_init(); ev.clear(); seq_next_ms = 0; run(4000);
  int d0 = count('D');
  seq_mode = 1; seq_init(); ev.clear(); seq_next_ms = 0; run(4000);
  int d1 = count('D');
  CHECK(d0 == 0 && d1 > 12, "drum hits: %d without, %d with drums mode", d0, d1);
  printf(fails ? "SEQ TESTS FAILED\n" : "SEQ TESTS OK\n");
  return fails != 0;
}
