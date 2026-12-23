#!/usr/bin/env python3
"""Generate CHORDWAVE's wavetables.

Every table here comes from a formula written for this project: spectra,
pulse widths, hard sync, FM and stepped waves. Nothing is copied or
sampled from any commercial instrument. The tables are in the spirit of
early 8-bit wavetable synths: a few keyframes per table that the
oscillator crossfades between, swept by the SHAPE knob.

Output: chordwave_tables.h with two band-limited sets (mip levels):
  mip 0: 256 samples per cycle, harmonics up to 32
  mip 1: 128 samples per cycle, harmonics up to 11 (for high notes)
in 8 bits, as those synths had them. 8 times oversampled, so two points are enough to read them cleanly.
Each wave has its first point again at the end.
"""
import numpy as np, sys

NT, NF = 8, 6                      # tables, keyframes per table
N0, H0 = 256, 32
N1, H1 = 128, 11
OVS = 4096                         # oversampled length for time-domain shapes

NAMES = ["DUB", "POLY", "BRASS", "STRING", "WAVE", "VOX", "GLASS", "METAL"]


def from_wave(w):
    """Harmonic amplitudes/phases (complex) of one oversampled cycle."""
    c = np.fft.rfft(w) / (len(w) / 2)
    return c[: 160]


def from_amps(a, phase=None):
    c = np.zeros(160, complex)
    for k, v in enumerate(a, start=1):
        if k < 160:
            # sine phase: sum v * sin(k x)
            c[k] = -1j * v if phase is None else v * np.exp(1j * phase[k - 1])
    return c


def k_arr(n=159):
    return np.arange(1, n + 1, dtype=float)


def saw(k, roll):
    return (1 / k) * np.exp(-k / roll)


def t_dub():
    """the dub stab's saw, from nearly a sine to open, then with its octave"""
    k = k_arr()
    out = [from_amps(saw(k, r)) for r in (1.2, 2.6, 6, 16, 90)]
    a = saw(k, 90)
    a[1::2] += 0.8 * saw(k[: len(a[1::2])], 60)
    return out + [from_amps(a)]


def t_poly():
    """saws: the oscillator subtracts a second, shifted read, which makes a pulse whose width moves"""
    k = k_arr()
    return [from_amps(saw(k, r)) for r in (2.0, 5, 11, 24, 60, 400)]


def t_brass():
    """saw with a narrow pulse: a small formant that climbs, as a big poly's brass does"""
    k = k_arr()
    out = []
    for r, kc, g in ((2.5, 2, .2), (5, 3, .35), (9, 4, .5), (16, 6, .6), (30, 8, .7), (80, 11, .8)):
        out.append(from_amps(saw(k, r) * (1 + g * 2.2 * np.exp(-((k - kc) / (0.5 * kc)) ** 2))))
    return out


def t_string():
    """thin saws, little fundamental: made for the ensemble"""
    k = k_arr()
    out = []
    for r, lo in ((3, .9), (6, .8), (12, .65), (24, .55), (60, .45), (300, .35)):
        a = saw(k, r)
        a[0] *= lo
        out.append(from_amps(a))
    return out


def t_wave():
    """a sweep in the spirit of the first 8-bit wavetable synths: a hollow start, then peaks that travel up
    through the harmonics, never a plain filter sweep"""
    k = k_arr()
    out = [from_amps(np.where(k % 2 == 1, 1 / k ** 1.6, 0.08 / k))]
    for p1, p2, w in ((3, 5, .9), (5, 9, 1.1), (4, 13, 1.4), (7, 18, 1.8), (10, 25, 2.4)):
        a = 0.55 / k * np.exp(-k / 9) + 0.55 * np.exp(-((k - p1) / w) ** 2) + 0.4 * np.exp(-((k - p2) / w) ** 2)
        ph = -np.pi / 2 + np.pi * ((k * (k - 1) / 2) % 2)
        out.append(from_amps(a, ph))
    return out


def t_vox():
    k = k_arr()
    out = []
    for f1, f2, g in ((1.6, 3, .25), (2, 4, .4), (3, 6, .5), (2.5, 9, .55), (4, 8, .6), (3, 12, .7)):
        a = 0.5 / k * np.exp(-k / 8) + np.exp(-((k - f1) / 1.1) ** 2) + g * np.exp(-((k - f2) / 1.7) ** 2)
        ph = np.zeros_like(k)
        ph[1::2] = np.pi
        out.append(from_amps(a, ph - np.pi / 2))
    return out


def t_glass():
    """drawbars into soft FM: house organ, then glassy keys"""
    out = []
    for b in ({1: 1}, {1: 1, 2: .45, 3: .22}, {1: 1, 2: .6, 3: .5, 4: .2, 6: .15}):
        a = np.zeros(32)
        for h, v in b.items():
            a[h - 1] = v
        out.append(from_amps(a))
    x = np.arange(OVS) / OVS * 2 * np.pi
    for r, i in ((3, .9), (5, 1.0), (7, 1.5)):
        out.append(from_wave(np.sin(x + i * np.sin(r * x)) + 0.25 * np.sin(2 * x)))
    return out


def t_metal():
    """hard sync and stepped waves: the cold room"""
    x = np.arange(OVS) / OVS
    out = []
    for r, steps in ((1.0, 6), (1.5, 6), (2.3, 5), (3.2, 5), (4.6, 4), (6.4, 4)):
        s = np.sin(2 * np.pi * ((x * r) % 1.0)) * (1 - 0.5 * x)
        s = np.round(s * steps) / steps + 0.75 * np.sin(2 * np.pi * x)   # (its own note stays the strongest)
        out.append(from_wave(s))
    return out


def render(c, n, hmax):
    """Band-limited cycle of n samples from harmonic coefficients c."""
    x = np.arange(n) / n * 2 * np.pi
    w = np.zeros(n)
    for k in range(1, hmax + 1):
        taper = 1.0
        if k > hmax - 5:                     # raised-cosine roll-off near the limit
            taper = 0.5 + 0.5 * np.cos(np.pi * (k - (hmax - 5)) / 6)
        w += taper * (c[k].real * np.cos(k * x) - c[k].imag * np.sin(k * x))
    return w


def main(path):
    tables = [t_dub(), t_poly(), t_brass(), t_string(), t_wave(), t_vox(), t_glass(), t_metal()]
    assert len(tables) == NT and all(len(t) == NF for t in tables)
    m0, m1 = [], []
    for t in tables:
        for c in t:
            w0 = render(c, 2048, H0)
            rms = np.sqrt(np.mean(w0**2))
            g = 0.42 / rms
            pk = np.max(np.abs(w0)) * g
            if pk > 0.98:
                g *= 0.98 / pk
            a = render(c, N0, H0) * g
            b = render(c, N1, H1) * g
            # mip 1 keeps the same loudness as mip 0 for the same frame
            m0.append(np.clip(np.round(a * 127), -127, 127).astype(int))
            m1.append(np.clip(np.round(b * 127), -127, 127).astype(int))
    with open(path, "w") as f:
        f.write("/* Generated by gen_tables.py: original tables, formulas only. */\n")
        f.write("#pragma once\n#include <stdint.h>\n")
        f.write(f"#define CW_NT {NT}\n#define CW_NF {NF}\n#define CW_N0 {N0}\n#define CW_N1 {N1}\n")
        for name, arr, n in [("cw_mip0", m0, N0), ("cw_mip1", m1, N1)]:
            f.write(f"static const int8_t {name}[{NT * NF}][{n + 1}] = {{\n")
            for i, w in enumerate(arr):
                f.write("  {" + ",".join(str(v) for v in list(w) + [w[0]]) + "},")
                f.write(f" /* {NAMES[i // NF]} {i % NF + 1} */\n")
            f.write("};\n")
    np.save(path.replace(".h", "_preview.npy"), np.array(m0))
    print("tables", NT, "x", NF, "bytes", NT * NF * (N0 + N1 + 2))


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "chordwave_tables.h")
