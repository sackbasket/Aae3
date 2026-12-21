#!/usr/bin/env python3
"""Aae3's own drum synthesizer: renders one-shots for the factory library.

Every sound here is generated from scratch (seeded, so builds are repeatable),
so the project owns them outright (GPL-3.0 with the rest of the plug-in).
    python3 tools/drumsynth.py <out_dir>
Writes <out_dir>/<type>_<name>.wav (44.1 kHz, 24-bit float) and prints a count.
"""
import os
import sys

import numpy as np
from scipy.signal import butter, sosfilt
import soundfile as sf

SR = 44100
rng = np.random.default_rng(20261115)


def t_axis(sec):
    return np.arange(int(SR * sec)) / SR


def env_exp(sec, decay, attack=0.0005):
    t = t_axis(sec)
    e = np.exp(-t / max(decay, 1e-4))
    if attack > 0:
        e *= np.clip(t / attack, 0, 1)
    return e


def bp(x, lo, hi, order=2):
    hi = min(hi, SR * 0.45)
    lo = max(lo, 10)
    return sosfilt(butter(order, [lo, hi], btype="band", fs=SR, output="sos"), x)


def hp(x, f, order=2):
    return sosfilt(butter(order, min(f, SR * 0.45), btype="high", fs=SR, output="sos"), x)


def lp(x, f, order=2):
    return sosfilt(butter(order, min(f, SR * 0.45), btype="low", fs=SR, output="sos"), x)


def osc_sweep(sec, f0, f1, tau, shape="sine"):
    t = t_axis(sec)
    f = f1 + (f0 - f1) * np.exp(-t / tau)
    ph = 2 * np.pi * np.cumsum(f) / SR
    if shape == "sine":
        return np.sin(ph)
    if shape == "tri":
        return 2 / np.pi * np.arcsin(np.sin(ph))
    return np.sign(np.sin(ph))


def noise(sec):
    return rng.standard_normal(int(SR * sec))


def drive(x, amt):
    if amt <= 1.0:
        return x
    return np.tanh(x * amt) / np.tanh(amt)


def metal(sec, base, ratios=(2, 3, 4.16, 5.43, 6.79, 8.21)):
    t = t_axis(sec)
    out = np.zeros_like(t)
    for r in ratios:
        ph = rng.uniform(0, 1)
        out += np.sign(np.sin(2 * np.pi * (base * r * t + ph)))
    return out / len(ratios)


def r(a, b):
    return float(rng.uniform(a, b))


def kick():
    sec = r(0.35, 1.3)
    f0, f1 = r(110, 320), r(38, 62)
    body = osc_sweep(sec, f0, f1, r(0.012, 0.07), "sine" if rng.random() < 0.75 else "tri")
    x = body * env_exp(sec, r(0.08, 0.6))
    click = hp(noise(sec), r(1500, 5000)) * env_exp(sec, r(0.002, 0.008)) * r(0.0, 0.5)
    x = drive(x + click, r(1.0, 5.0))
    return x


def snare():
    sec = r(0.25, 0.6)
    f = r(160, 260)
    tone = (np.sin(2 * np.pi * f * t_axis(sec)) + 0.6 * np.sin(2 * np.pi * f * r(1.5, 1.9) * t_axis(sec)))
    tone *= env_exp(sec, r(0.03, 0.12))
    nz = bp(noise(sec), r(800, 2500), r(6000, 12000)) * env_exp(sec, r(0.06, 0.25))
    mix = r(0.3, 0.8)
    return drive((1 - mix) * tone + mix * nz * 2.0, r(1.0, 3.0))


def clap():
    sec = r(0.3, 0.7)
    n = noise(sec)
    e = np.zeros(int(SR * sec))
    gap = r(0.007, 0.014)
    bursts = int(rng.integers(3, 5))
    for k in range(bursts):
        start = int(k * gap * SR)
        seg = env_exp(sec, 0.004)[: len(e) - start]
        e[start:] = np.maximum(e[start:], seg)
    tail_start = int(bursts * gap * SR)
    tail = env_exp(sec, r(0.06, 0.25))[: len(e) - tail_start] * 0.6
    e[tail_start:] = np.maximum(e[tail_start:], tail)
    c = r(900, 1700)
    return bp(n, c * 0.6, c * r(2.0, 4.0)) * e * 2.5


def hat(open_=False):
    sec = r(0.5, 1.0) if open_ else r(0.12, 0.3)
    if rng.random() < 0.6:
        src = metal(sec, r(280, 520))
    else:
        src = noise(sec)
    x = hp(bp(src, r(6000, 8000), r(11000, 16000)), r(6000, 8500))
    d = r(0.12, 0.45) if open_ else r(0.012, 0.06)
    return x * env_exp(sec, d) * 3.0


def cymbal():
    sec = r(1.5, 3.0)
    src = metal(sec, r(250, 450)) + 0.4 * noise(sec)
    x = hp(bp(src, r(3000, 5000), 15000), r(2500, 5000))
    return x * env_exp(sec, r(0.4, 1.0), attack=0.001) * 2.5


def tom():
    sec = r(0.4, 0.9)
    f = r(70, 260)
    x = osc_sweep(sec, f * r(1.4, 2.2), f, r(0.02, 0.08)) * env_exp(sec, r(0.12, 0.4))
    x += 0.15 * bp(noise(sec), 500, 4000) * env_exp(sec, 0.02)
    return drive(x, r(1.0, 2.5))


def perc():
    kind = rng.integers(0, 6)
    if kind == 0:  # rim / clave
        sec = 0.2
        f = r(1200, 2600)
        return np.sin(2 * np.pi * f * t_axis(sec)) * env_exp(sec, r(0.008, 0.03)) + 0.3 * hp(noise(sec), 3000) * env_exp(sec, 0.002)
    if kind == 1:  # cowbell
        sec = 0.6
        a, b = r(520, 600), r(780, 860)
        x = (np.sign(np.sin(2 * np.pi * a * t_axis(sec))) + np.sign(np.sin(2 * np.pi * b * t_axis(sec)))) * 0.5
        return bp(x, 400, 3000) * env_exp(sec, r(0.05, 0.2))
    if kind == 2:  # wood block
        sec = 0.25
        f = r(500, 1200)
        return osc_sweep(sec, f * 1.1, f, 0.005) * env_exp(sec, r(0.01, 0.05))
    if kind == 3:  # shaker
        sec = r(0.15, 0.35)
        e = np.clip(t_axis(sec) / r(0.01, 0.05), 0, 1) * env_exp(sec, r(0.02, 0.08), 0)
        return hp(noise(sec), r(4000, 7000)) * e * 2
    if kind == 4:  # FM blip
        sec = r(0.1, 0.4)
        t = t_axis(sec)
        fc, fm = r(300, 1500), r(100, 2000)
        idx = r(1, 8) * env_exp(sec, 0.03)
        return np.sin(2 * np.pi * fc * t + idx * np.sin(2 * np.pi * fm * t)) * env_exp(sec, r(0.02, 0.12))
    sec = r(0.3, 0.8)  # conga-ish
    f = r(180, 420)
    return osc_sweep(sec, f * 1.3, f, 0.01) * env_exp(sec, r(0.06, 0.2))


def fx():
    kind = rng.integers(0, 3)
    if kind == 0:  # zap
        sec = r(0.15, 0.5)
        return osc_sweep(sec, r(1500, 5000), r(40, 120), r(0.01, 0.06), "square" if rng.random() < 0.4 else "sine") * env_exp(sec, r(0.05, 0.2)) * 0.7
    if kind == 1:  # noise sweep
        sec = r(0.4, 1.2)
        n = noise(sec)
        out = np.zeros_like(n)
        hop = 1024
        f_start, f_end = r(4000, 9000), r(200, 600)
        for i in range(0, len(n), hop):
            frac = i / len(n)
            c = f_start * (f_end / f_start) ** frac
            out[i:i + hop] = bp(n[max(0, i - 2048):i + hop], c * 0.7, c * 1.4)[-len(n[i:i + hop]):]
        return out * env_exp(sec, r(0.1, 0.4)) * 3
    sec = r(0.1, 0.3)  # bit blip
    t = t_axis(sec)
    x = np.sign(np.sin(2 * np.pi * r(200, 1200) * t * (1 + 3 * t)))
    return np.round(x * 4) / 4 * env_exp(sec, r(0.03, 0.1)) * 0.6


RECIPES = [
    ("kick", kick, 32), ("snare", snare, 24), ("clap", clap, 16), ("hat", lambda: hat(False), 20),
    ("openhat", lambda: hat(True), 12), ("tom", tom, 14), ("perc", perc, 26), ("cymbal", cymbal, 8), ("fx", fx, 12),
]


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    count = 0
    for typ, fn, n in RECIPES:
        for i in range(n):
            x = fn()
            x = x / (np.max(np.abs(x)) + 1e-9) * 0.9
            fade = min(len(x), int(0.01 * SR))
            x[-fade:] *= np.linspace(1, 0, fade)
            sf.write(os.path.join(out, f"{typ}_syn{i + 1:02d}.wav"), x.astype(np.float32), SR, subtype="FLOAT")
            count += 1
    print(count)


if __name__ == "__main__":
    main()
