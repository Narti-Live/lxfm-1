#!/usr/bin/env python3
"""Generate CHORDWAVE's wavetables.

Every table here comes from a formula written for this project: spectra,
pulse widths, hard sync, FM and stepped waves. Nothing is copied or
sampled from any commercial instrument. The tables are in the spirit of
early 8-bit wavetable synths: a few keyframes per table that the
oscillator crossfades between, swept by the SHAPE knob.

Output: chordwave_tables.h with two band-limited sets (mip levels):
  mip 0: 128 samples per cycle, harmonics up to 32 (as many as the classic 64-sample waves)
  mip 1:  64 samples per cycle, harmonics up to 10 (for high notes)
"""
import numpy as np, sys

NT, NF = 8, 6                      # tables, keyframes per table
N0, H0 = 128, 32
N1, H1 = 64, 10
OVS = 4096                         # oversampled length for time-domain shapes

NAMES = ["BASIC", "RESO", "SYNC", "VOX", "PWM", "METAL", "DIGI", "STACK"]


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


def t_basic():
    k = k_arr()
    out = []
    out.append(from_amps([1.0]))                                         # sine
    tri = np.where(k % 2 == 1, (8 / np.pi**2) / k**2 * (-1) ** ((k - 1) // 2), 0)
    out.append(from_amps(tri))                                           # triangle
    out.append(from_amps((2 / np.pi) / k * np.exp(-k / 6)))              # soft saw
    out.append(from_amps((2 / np.pi) / k))                               # saw
    out.append(from_amps(np.where(k % 2 == 1, (4 / np.pi) / k, 0)))      # square
    x = np.arange(OVS) / OVS
    out.append(from_wave(np.where(x < 0.18, 1.0, -0.22)))                # narrow pulse
    return out


def t_reso():
    k = k_arr()
    out = []
    for kc, q in [(1.4, 3), (2.6, 4), (4.5, 5), (7.5, 6), (12, 7), (19, 8)]:
        lp = 1 / np.sqrt((1 - (k / kc) ** 2) ** 2 + (k / (kc * q)) ** 2)
        out.append(from_amps((1 / k) * lp))
    return out


def t_sync():
    x = np.arange(OVS) / OVS
    out = []
    for r in [1.0, 1.55, 2.25, 3.1, 4.4, 6.3]:
        slave = (x * r) % 1.0
        win = 1 - x * 0.35                    # slight fade keeps the reset edge softer
        out.append(from_wave((2 * slave - 1) * win))
    return out


def t_vox():
    k = k_arr()
    out = []
    # two formant bumps (in harmonic numbers) over a falling slope
    for f1, f2 in [(3, 8), (2, 12), (2, 17), (4, 7), (2.5, 5), (3, 14)]:
        env = 1.1 * np.exp(-((k - f1) / 1.2) ** 2) + 0.8 * np.exp(-((k - f2) / 2.0) ** 2)
        env += 0.25 / k
        ph = np.zeros_like(k)
        ph[1::2] = np.pi                      # alternate phases: rounder, less peaky
        out.append(from_amps(env, ph - np.pi / 2))
    return out


def t_pwm():
    x = np.arange(OVS) / OVS
    return [from_wave(np.where(x < d, 1.0, -1.0) - (2 * d - 1)) for d in [0.5, 0.4, 0.3, 0.2, 0.12, 0.06]]


def t_metal():
    x = np.arange(OVS) / OVS * 2 * np.pi
    out = []
    for r, i in [(2, 0.4), (2, 1.6), (3, 2.0), (4, 2.4), (5, 2.8), (7, 3.0)]:
        out.append(from_wave(np.sin(x + i * np.sin(r * x))))
    return out


def t_digi():
    x = np.arange(OVS) / OVS
    out = []
    for steps in [24, 12, 8, 6, 4, 3]:
        s = np.sin(2 * np.pi * x)
        q = np.round(s * steps / 2) / (steps / 2)
        out.append(from_wave(q))
    return out


def t_stack():
    out = []
    bars = [
        {1: 1},
        {1: 1, 2: 0.5},
        {1: 1, 2: 0.6, 3: 0.5},
        {1: 1, 2: 0.7, 3: 0.55, 4: 0.5, 6: 0.35},
        {1: 1, 2: 0.8, 3: 0.7, 4: 0.6, 6: 0.5, 8: 0.45, 12: 0.3},
        {k: 0.9 for k in range(1, 17)},
    ]
    for b in bars:
        a = np.zeros(32)
        for k, v in b.items():
            a[k - 1] = v
        out.append(from_amps(a))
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
    tables = [t_basic(), t_reso(), t_sync(), t_vox(), t_pwm(), t_metal(), t_digi(), t_stack()]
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
            m0.append(np.clip(np.round(a * 32767), -32767, 32767).astype(int))
            m1.append(np.clip(np.round(b * 32767), -32767, 32767).astype(int))
    with open(path, "w") as f:
        f.write("/* Generated by gen_tables.py: original tables, formulas only. */\n")
        f.write("#pragma once\n#include <stdint.h>\n")
        f.write(f"#define CW_NT {NT}\n#define CW_NF {NF}\n#define CW_N0 {N0}\n#define CW_N1 {N1}\n")
        for name, arr, n in [("cw_mip0", m0, N0), ("cw_mip1", m1, N1)]:
            f.write(f"static const int16_t {name}[{NT * NF}][{n}] = {{\n")
            for i, w in enumerate(arr):
                f.write("  {" + ",".join(str(v) for v in w) + "},")
                f.write(f" /* {NAMES[i // NF]} {i % NF + 1} */\n")
            f.write("};\n")
    np.save(path.replace(".h", "_preview.npy"), np.array(m0))
    print("tables", NT, "x", NF, "bytes", NT * NF * (N0 + N1) * 2)


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "chordwave_tables.h")
