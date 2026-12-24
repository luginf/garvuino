#!/usr/bin/env python3
"""Random register script for the SN76489, as text for psg_scenario.cpp and as Forth for sn76489.fs.
   usage: gen_psg_scenario.py seed out_prefix [frames]"""
import random, sys
seed = int(sys.argv[1]); pre = sys.argv[2]; total = int(sys.argv[3]) if len(sys.argv) > 3 else 60000
mild = len(sys.argv) > 4 and sys.argv[4] == 'mild'   # low tones only (<= 8000 Hz at most), no noise
R = random.Random(seed); ev = []
def tone(ch, n):
    if mild: n = max(n, 100)
    ev.append(('p', 0x80 | (ch << 5) | (n & 15))); ev.append(('p', (n >> 4) & 63))
def att(ch, a): ev.append(('p', 0x90 | (ch << 5) | a))
def noise(v):
    if mild: return
    ev.append(('p', 0xe0 | v))
for ch in range(3): tone(ch, R.choice([R.randrange(30, 1023), R.randrange(100, 400)])); att(ch, R.randrange(0, 8))
noise(R.randrange(8)); att(3, R.randrange(2, 9))
left = total
while left > 0:
    n = min(left, R.randrange(500, 6000)); ev.append(('r', n)); left -= n
    for _ in range(R.randrange(1, 5)):
        k = R.randrange(6); ch = R.randrange(3)
        if k < 3: tone(ch, R.randrange(30, 1023))
        elif k == 3: att(R.randrange(4), R.randrange(0, 12))
        elif k == 4: noise(R.randrange(8))
        else: tone(ch, R.randrange(8, 60))
open(pre + '.txt', 'w').write(''.join(' '.join(map(str, e)) + '\n' for e in ev))
with open(pre + '.fs', 'w') as f:
    f.write('decimal\n: fr psg-step . cr ;\n: run ( n -- ) 0 ?do fr loop ;\n7670453 ym-reset 3579545 psg-reset\n')
    for e in ev: f.write(('%d psg-write\n' % e[1]) if e[0] == 'p' else ('%d run\n' % e[1]))
    f.write('bye\n')
