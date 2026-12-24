#!/usr/bin/env python3
"""Make a VGM (SN76489 + a YM2612 clock) from a gen_psg_scenario.py text script: make_psg_vgm.py in.txt out.vgm
   The waits of the script are frames of the native rate (53267 Hz); a VGM waits in 44100 Hz samples."""
import struct, sys
ev = [l.split() for l in open(sys.argv[1])]
d = bytearray(); acc = 0.0
for k, v in ev:
    v = int(v)
    if k == 'p': d += bytes([0x50, v])
    else:
        acc += v * 44100 / 53267.0; n = int(round(acc)); acc -= n
        while n > 0: m = min(n, 65535); d += struct.pack('<BH', 0x61, m); n -= m
d += b'\x66'
h = bytearray(0x100)
h[0:4] = b'Vgm '; struct.pack_into('<I', h, 8, 0x150); struct.pack_into('<I', h, 0x0c, 3579545)
struct.pack_into('<I', h, 0x2c, 7670453); struct.pack_into('<I', h, 0x34, 0x100 - 0x34)
struct.pack_into('<I', h, 0x04, len(h) + len(d) - 4)
open(sys.argv[2], 'wb').write(h + d)
