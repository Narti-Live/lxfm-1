#!/usr/bin/env python3
"""Generate CHORDWAVE 4's wavetables.

Every wave comes from a formula written for this project: spectra, formants, drawbars, FM and stepped shapes. Nothing
is copied or sampled from any instrument.

24 waves in a row, eight families of three, from sad to hard; the WAVE knob travels the whole row. What makes the trip
smooth and safe on a big system:
  - every harmonic of every wave is a sine that starts at zero. Between two waves nothing can cancel: a morph is only
    harmonics getting louder or softer
  - the fundamental is the same in all of them, in phase and level, and the harmonics above it together never more than
    MAXUP of it
  - no DC: the sum of each stored wave is zero
  - no harmonic sticks out: each is held under a line that falls 4 dB an octave
Two band-limited sets, 16 bit, 8 and 6.4 times oversampled:
  mip 0: 256 points, 32 harmonics, up to 480 Hz        mip 1: 128 points, 20 harmonics, up to 1150 Hz
and the four-point interpolator that reads them, least squares for just those harmonics: better than cubic Hermite at
the same cost. A wave is stored from the point before its start to two after its end.
"""
import sys
import numpy as np

NT, NF = 8, 3
N0, H0, N1, H1 = 256, 32, 128, 20
NAMES = ["TAPE", "DUB", "STRING", "VOX", "HOLLOW", "POLY", "REESE", "RUST"]
MAXUP = 0.95
k = np.arange(1, 33, dtype=float)


def saw(r): return np.exp(-k / r) / k
def bump(c, w): return np.exp(-((k - c) / w) ** 2)
def bars(d): return np.array([d.get(int(h), 0.) for h in k])
def spec(w): return np.abs(np.fft.rfft(w) / (len(w) / 2))[1:33]


x = np.arange(4096) / 4096
WAVES = [
    # TAPE: a worn, round tone that has been copied too often
    bars({1: 1, 2: .20, 3: .12, 4: .03}), bars({1: 1, 2: .40, 3: .34, 4: .14, 5: .10, 6: .05, 7: .03}),
    saw(4) * (1 + .5 * bump(3, 1.4)),
    # DUB: the stab's saw, muffled to open
    saw(2.6), saw(7), saw(24),
    # STRING: saws with the weight on the 2nd to 5th
    saw(6) * (1 + .5 * bump(2.5, 1.5)), saw(13) * (1 + .7 * bump(3, 2)), saw(40) * (1 + .9 * bump(4, 2.5)),
    # VOX: a choir behind a wall, oh - ah - eh
    .5 * saw(8) + .55 * bump(2, 1.1) + .14 * bump(4.5, 1.5), .5 * saw(8) + .5 * bump(3, 1.2) + .22 * bump(6, 1.8),
    .5 * saw(10) + .42 * bump(2.5, 1.2) + .26 * bump(8, 2.2),
    # HOLLOW: only the odd harmonics, then peaks that climb through them
    np.where(k % 2 == 1, 1 / k ** 1.4, .04 / k), np.where(k % 2 == 1, 1 / k ** 1.1 + .3 * bump(5, 1.5), .08 / k),
    np.where(k % 2 == 1, 1 / k + .4 * bump(9, 2.5), .16 / k),
    # POLY: the oscillator takes a shifted copy away: a pulse that breathes
    saw(6), saw(16), saw(60),
    # REESE: full saws, far apart
    saw(9) * (1 + .5 * bump(2, 1)), saw(20) * (1 + .6 * bump(3, 1.5)), saw(50) * (1 + .8 * bump(5, 2.5)),
    # RUST: stepped and synced shapes, the cold room
    spec(np.round(6 * np.sin(2 * np.pi * ((x * 1.5) % 1)) * (1 - .5 * x)) / 6),
    spec(np.round(5 * np.sin(2 * np.pi * ((x * 2.6) % 1)) * (1 - .5 * x)) / 5),
    spec(np.round(5 * np.sin(2 * np.pi * ((x * 4.4) % 1)) * (1 - .5 * x)) / 5),
]


def shape(a):
    a = np.abs(np.array(a, float))
    a = a / max(a[0], .35 * a.max())
    a[0] = 1.
    a = np.minimum(a, .62 * k ** -.66 + 1. * (k == 1))      # (.62 at the 2nd, falling 4 dB an octave)
    up = np.sqrt(np.sum(a[1:] ** 2))
    if up > MAXUP:
        a[1:] *= MAXUP / up
    return a


def render(a, n, hmax):
    t = np.arange(n) / n * 2 * np.pi
    taper = np.where(k > hmax, 0, np.where(k > hmax - 5, .5 + .5 * np.cos(np.pi * (k - (hmax - 5)) / 6), 1.))
    return sum(a[h] * taper[h] * np.sin((h + 1) * t) for h in range(32))


def to16(w, scale):
    q = np.round(w * scale).astype(int)
    d = q.sum()                                             # the rounding's own DC, taken out a unit at a time
    order = np.argsort(-(w * scale - q) * -np.sign(d))
    for i in range(abs(d)):
        q[order[i % len(q)]] -= np.sign(d)
    assert q.sum() == 0 and np.abs(q).max() < 32700
    return q


def interpolator():
    """4 points, 128 places between the middle two: least squares over 0 .. 0.157 cycles a point, weighted to the lows"""
    f = np.linspace(0, .157, 120)
    wt = 1 / (1 + (f / .03) ** 1.0)
    out = []
    for p in range(128):
        d = p / 128
        A = np.array([[np.exp(2j * np.pi * fr * m) for m in (-1, 0, 1, 2)] for fr in f]) * wt[:, None]
        b = np.exp(2j * np.pi * f * d) * wt
        c = np.linalg.lstsq(np.vstack([A.real, A.imag]), np.concatenate([b.real, b.imag]), rcond=None)[0]
        q = np.round(c * 16384).astype(int)
        q[1 if d < .5 else 2] += 16384 - q.sum()            # (exactly 1 at DC)
        out.append(q)
    return np.array(out)


def main(path):
    waves = [shape(w) for w in WAVES]
    assert len(waves) == NT * NF
    pk = max(np.abs(render(a, 2048, h)).max() for a in waves for h in (H0, H1))
    sc = 32000 / pk
    m = [("cw_mip0", N0, [to16(render(a, N0, H0), sc) for a in waves]),
         ("cw_mip1", N1, [to16(render(a, N1, H1), sc) for a in waves])]
    ip = interpolator()
    with open(path, "w") as f:
        f.write("/* Generated by gen_tables.py: original waves, formulas only. */\n#pragma once\n#include <stdint.h>\n")
        f.write(f"#define CW_NT {NT}\n#define CW_NF {NF}\n#define CW_NW {NT * NF}\n")
        for name, n, arr in m:
            f.write(f"static const int16_t {name}[CW_NW][{n + 3}] = {{\n")
            for i, w in enumerate(arr):
                w = [w[-1]] + list(w) + [w[0], w[1]]
                f.write(f"  {{{','.join(map(str, w))}}}, /* {NAMES[i // NF]} {i % NF + 1} */\n")
            f.write("};\n")
        f.write("static const int16_t cw_ip[128][4] = {\n")
        for i in range(0, 128, 8):
            f.write("  " + "".join("{%d,%d,%d,%d}," % tuple(r) for r in ip[i:i + 8]) + "\n")
        f.write("};\n")
    np.save("/tmp/cw_waves.npy", np.array(waves))
    # how clean the reading is: the worst error over a full read, against the wave
    for name, n, arr in m:
        e = []
        for a, w in zip(waves, arr):
            t = np.arange(0, 1, 1 / 65536)
            i = (t * n).astype(int); p = ((t * n - i) * 128).astype(int)
            g = sum(ip[p, j] * w[(i + j - 1) % n] for j in range(4)) / 16384
            tp = 2 * np.pi * t
            hm = H0 if n == N0 else H1
            tr = np.where(k > hm, 0, np.where(k > hm - 5, .5 + .5 * np.cos(np.pi * (k - (hm - 5)) / 6), 1.)) * a * sc
            true = sum(tr[h] * np.sin((h + 1) * tp) for h in range(32))
            e.append(20 * np.log10(np.std(g - true) / np.std(true)))
        print(name, "reading error %.0f dB at worst" % max(e))
    r = [np.sqrt((a ** 2).sum()) for a in waves]
    print("bytes", NW * (N0 + N1 + 6) * 2 + 1024 if (NW := NT * NF) else 0, "rms spread %.1f dB" % (20 * np.log10(max(r) / min(r))),
          "peak/fundamental %.2f" % pk)


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "chordwave_tables.h")
