#!/usr/bin/env python3
"""Check the WAV files rendered by synth_host: pitches, silence, drums, bend."""
import sys, wave
import numpy as np

d = sys.argv[1]
def load(n):
    w = wave.open(f"{d}/{n}.wav"); r = w.getframerate()
    return np.frombuffer(w.readframes(w.getnframes()), np.uint8).astype(float), r
def peaks(x, r, t0, t1, n=4):
    s = x[int(t0 * r):int(t1 * r)]; s = s - s.mean()
    X = np.abs(np.fft.rfft(s * np.hanning(len(s)))); f = np.fft.rfftfreq(len(s), 1 / r)
    idx = [i for i in range(2, len(X) - 2) if X[i] > X[i-1] and X[i] >= X[i+1] and X[i] > X.max() * 0.25]
    idx = sorted(idx, key=lambda i: -X[i])[:n]
    return sorted(round(f[i]) for i in idx)
def ptp(x, r, a, b): s = x[int(a * r):int(b * r)]; return float(s.max() - s.min())

ok = True
def check(name, cond, info):
    global ok
    print(("  ok   " if cond else "  FAIL ") + name + "  " + str(info)); ok &= bool(cond)

for n in ["sn", "nes", "gb", "sid", "sub", "wt", "fm"]:
    x, r = load(n); print(f"{n}: {len(x)/r:.2f}s @ {r} Hz")
    chord = peaks(x, r, 0.15, 0.9, 8)
    want = [262, 330, 392]
    found = [w for w in want if any(abs(c - w) <= max(6, w * 0.025) for c in chord)]
    check("chord notes C4 E4 G4", len(found) == 3 or (n in ("nes",) and len(found) >= 2) , chord)
    check("silence after release", ptp(x, r, 1.45, 1.6) < 12, ptp(x, r, 1.45, 1.6))
    a3 = peaks(x, r, 1.75, 2.05, 1); bent = peaks(x, r, 2.2, 2.55, 1)
    check("A3 ~ 220 Hz", a3 and abs(a3[0] - 220) < 12, a3)
    check("pitch bend up ~247 Hz", bent and abs(bent[0] - 247) < 14, bent)
    if n in ("sn", "nes", "gb"):
        dr = [x[int((3.1 + i * .05) * r):int((3.15 + i * .05) * r)].std() for i in range(0, 16)]
        check("drums: sound then decay", max(dr) > 4 and min(dr) < 1.0, [round(v, 1) for v in dr[::3]])
print("ALL OK" if ok else "SOME CHECKS FAILED")
sys.exit(0 if ok else 1)
