#!/usr/bin/env python3
"""Check the WAV files made by ym_synth_host: chord pitches, silence after release, bend, drums, velocity."""
import sys, wave
import numpy as np
d = sys.argv[1]
ok = True
def check(name, cond, info):
    global ok
    print(("  ok   " if cond else "  FAIL ") + name + "  " + str(info)); ok &= bool(cond)
def load(n):
    w = wave.open(f"{d}/{n}.wav"); r = w.getframerate()
    x = np.frombuffer(w.readframes(w.getnframes()), np.int16).reshape(-1, 2).astype(float)
    return x[:, 0], r
def spectrum(x, r, t0, t1):
    s = x[int(t0 * r):int(t1 * r)]; s = s - s.mean()
    X = np.abs(np.fft.rfft(s * np.hanning(len(s)))); return X, np.fft.rfftfreq(len(s), 1 / r)
def has(x, r, t0, t1, hz, tol=0.03):                      # a spectral peak (local max, > 5 % of the max) near hz
    X, f = spectrum(x, r, t0, t1); m = (f > hz * (1 - tol)) & (f < hz * (1 + tol))
    return X[m].max() > X.max() * 0.05
def rms(x, r, a, b): s = x[int(a * r):int(b * r)]; return float(np.sqrt((s ** 2).mean()))
names = {0: "e-piano", 1: "lead", 2: "pad", 3: "bass", 4: "bell"}
for p in range(5):
    x, r = load(f"ys{p}"); print(f"patch {p} ({names[p]}): {len(x)/r:.2f} s @ {r} Hz")
    # the bell patch has inharmonic partials, the others have the fundamental
    for n, hz in (("C4", 261.6), ("E4", 329.6), ("G4", 392.0), ("C5", 523.3)):
        check(f"chord {n}", has(x, r, 0.2, 0.9, hz), hz)
    # timeline (ym_synth_host.cpp): chord 0-1 s, release 1-2.2, A3 2.2-2.7, bend 2.7-3.2, drums 4.2-5.25,
    # soft note 5.25-5.65, loud note 5.95-6.35
    check("A3 220 Hz", has(x, r, 2.3, 2.65, 220.0), "")
    check("bend up: 247 Hz", has(x, r, 2.85, 3.15, 246.9), "")
    quiet = rms(x, r, 2.0, 2.2); ref = rms(x, r, 0.3, 0.9)
    check("silence after the release", quiet < (0.2 if p in (2, 4) else 0.05) * ref, round(quiet, 1))
    dr = [rms(x, r, 4.2 + i * 0.05, 4.25 + i * 0.05) for i in range(12)]
    check("drums sound", max(dr) > 300, round(max(dr)))
    soft = rms(x, r, 5.3, 5.55); loud = rms(x, r, 6.0, 6.25)
    check("velocity: loud > soft x2", loud > 2 * soft, (round(soft), round(loud)))
print("ALL OK" if ok else "SOME CHECKS FAILED"); sys.exit(0 if ok else 1)
