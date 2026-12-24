#!/usr/bin/env python3
"""Make a small YM2612-only VGM (registers of gen_scenario.py + a PCM data block for the DAC)
   usage: make_test_vgm.py scenario.txt out.vgm"""
import struct, sys
ev = [l.split() for l in open(sys.argv[1])]
body = bytearray()
pcm = bytes((i * 7 + (i >> 3)) & 255 for i in range(600))
body += b'\x67\x66\x00' + struct.pack('<I', len(pcm)) + pcm        # data block, type 0 = YM2612 PCM
body += b'\xe0' + struct.pack('<I', 0)
loop_at = len(body)
total = 0; k = 0
for e in ev:
    if e[0] == 'w':
        part, reg, val = map(int, e[1:]); body += bytes([0x52 + part, reg, val])
    else:
        n = int(e[1]) * 44100 // 53267                              # frames of the chip -> samples of 44100
        total += n
        while n > 0:
            m = min(n, 65535); body += b'\x61' + struct.pack('<H', m); n -= m
        body += bytes([0x80 | (k % 5)]); total += k % 5; k += 1     # DAC byte + short wait
body += b'\x66'
hdr = bytearray(0x80)
hdr[0:4] = b'Vgm '; struct.pack_into('<I', hdr, 4, len(hdr) + len(body) - 4)
struct.pack_into('<I', hdr, 8, 0x150); struct.pack_into('<I', hdr, 0x18, total)
struct.pack_into('<I', hdr, 0x1c, (0x80 + loop_at) - 0x1c)
struct.pack_into('<I', hdr, 0x2c, 7670454); struct.pack_into('<I', hdr, 0x34, 0x80 - 0x34)
open(sys.argv[2], 'wb').write(bytes(hdr) + bytes(body))
