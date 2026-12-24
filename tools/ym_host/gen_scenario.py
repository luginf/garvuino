#!/usr/bin/env python3
"""Random but reproducible register script for the YM2612, written twice:
   scenario.txt (read by ym_scenario.cpp) and scenario.fs (run by the Forth emulator of
   Lugforth), so that the two emulators can be compared sample by sample.
   usage: gen_scenario.py seed out_prefix [frames]"""
import random, sys
seed = int(sys.argv[1]); pre = sys.argv[2]; total = int(sys.argv[3]) if len(sys.argv) > 3 else 40000
R = random.Random(seed)
ev = []                                   # ('w', part, reg, val) or ('r', n)
def w(part, reg, val): ev.append(('w', part, reg, val & 0xff))
def patch(ch):
    part, c = divmod(ch, 3)
    for slot in (0, 4, 8, 12):
        o = c + slot
        w(part, 0x30 + o, (R.randrange(8) << 4) | R.randrange(16))
        w(part, 0x40 + o, R.choice([0, 0, 10, 20, 30, 60, 127]))
        w(part, 0x50 + o, (R.randrange(4) << 6) | R.choice([31, 31, 25, 18, 10, 5]))
        w(part, 0x60 + o, (R.randrange(2) << 7) | R.randrange(32))
        w(part, 0x70 + o, R.randrange(32))
        w(part, 0x80 + o, (R.randrange(16) << 4) | R.randrange(16))
        w(part, 0x90 + o, R.choice([0, 0, 0, 8, 9, 10, 11, 12, 13, 14, 15]))
    w(part, 0xb0 + c, R.randrange(8) | (R.randrange(8) << 3))
    w(part, 0xb4 + c, R.choice([0xc0, 0xc0, 0x80, 0x40]) | (R.randrange(4) << 4) | R.randrange(8))
def freq(ch):
    part, c = divmod(ch, 3)
    blk = R.randrange(8); fn = R.randrange(300, 1800)
    w(part, 0xa4 + c, (blk << 3) | (fn >> 8)); w(part, 0xa0 + c, fn & 255)
CH = [0, 1, 2, 4, 5, 6]
for ch in range(6): patch(ch); freq(ch)
w(0, 0x22, R.choice([0, 8 | R.randrange(8)]))
for ch in range(6): w(0, 0x28, 0xf0 | CH[ch])
left = total
while left > 0:
    n = min(left, R.randrange(200, 3000)); ev.append(('r', n)); left -= n
    for _ in range(R.randrange(1, 6)):
        k = R.randrange(10); ch = R.randrange(6)
        if k < 3: freq(ch)
        elif k < 5: w(0, 0x28, R.randrange(16) << 4 | CH[ch])
        elif k == 5: patch(ch)
        elif k == 6: w(0, 0x22, R.choice([0, 8 | R.randrange(8)]))
        elif k == 7:                       # channel 3 special mode: own frequencies
            w(0, 0x24, R.randrange(256)); w(0, 0x25, R.randrange(4)); w(0, 0x26, R.randrange(256))
            w(0, 0x27, R.choice([0x00, 0x40, 0x80, 0x05, 0x15, 0x4f, 0x8f, 0x3f, 0xbf]))
            for a in (0xa9, 0xaa, 0xa8):
                blk = R.randrange(7); fn = R.randrange(300, 1800)
                w(0, a + 4, (blk << 3) | (fn >> 8)); w(0, a, fn & 255)
        elif k == 8:
            w(0, 0x2b, R.choice([0, 0x80])); w(0, 0x2a, R.randrange(256))
        else: w(0, 0x28, CH[ch])
with open(pre + '.txt', 'w') as f:
    for e in ev: f.write(' '.join(map(str, e)) + '\n')
with open(pre + '.fs', 'w') as f:
    f.write('decimal\n: fr ym-step swap . . cr ;\n: run ( n -- ) 0 ?do fr loop ;\nym-reset\n')
    for e in ev:
        if e[0] == 'w': f.write('%d %d %s\n' % (e[3], e[2], 'ym!' if e[1] == 0 else 'ym2!'))
        else: f.write('%d run\n' % e[1])
    f.write('bye\n')
