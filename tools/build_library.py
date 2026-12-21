#!/usr/bin/env python3
"""Builds Aae3's factory sample library from openly licensed sources.

    python3 tools/build_library.py <sources_dir> <out_dir>

<sources_dir> must contain:
  sonicpi/etc/samples           (CC0, github.com/sonic-pi-net/sonic-pi)
  hydrogen/data/drumkits/...    (GPL, github.com/hydrogen-music/hydrogen)
  lmms/data/samples/drums       (GPL-2+, github.com/LMMS/lmms)
  synth/                        (rendered by tools/drumsynth.py, GPL-3 / this project)

Every sound is trimmed (leading silence, tail), length-capped with a fade,
level-matched (loudness of the first 150 ms, like XO's loudness compensation)
and written as 16-bit FLAC at 44.1 kHz. A JSON index lists id, name, type,
source and licence; tools/make_map.py later adds the map coordinates.
"""
import json
import os
import re
import sys

import numpy as np
import soundfile as sf
from scipy.signal import resample_poly

SR = 44100
TYPES = ["kick", "snare", "clap", "hat", "openhat", "tom", "perc", "cymbal", "fx"]
MAXLEN = {"kick": 1.6, "snare": 1.2, "clap": 1.2, "hat": 0.8, "openhat": 1.8, "tom": 1.5,
          "perc": 1.5, "cymbal": 3.5, "fx": 2.5}


def sonicpi_type(n):
    if n.startswith("bd_") or n in ("drum_bass_hard", "drum_bass_soft", "drum_heavy_kick", "elec_soft_kick", "elec_hollow_kick"):
        return "kick"
    if n.startswith("sn_") or n.startswith("drum_snare") or n.endswith("_snare"):
        return "snare"
    if n in ("perc_snap", "perc_snap2"):
        return "clap"
    if n.startswith("hat_") or n in ("drum_cymbal_closed", "drum_cymbal_pedal", "tbd_perc_hat"):
        return "hat"
    if n == "drum_cymbal_open":
        return "openhat"
    if n.startswith("drum_tom") or n == "elec_fuzz_tom":
        return "tom"
    if n.startswith("drum_cymbal") or n.startswith("drum_splash") or n.startswith("ride_") or n == "elec_cymbal":
        return "cymbal"
    if n.startswith("glitch_perc") or n in ("misc_cineboom", "vinyl_scratch", "perc_swoosh", "perc_swash", "drum_roll", "perc_impact1", "perc_impact2"):
        return "fx"
    if n.startswith("elec_") or n.startswith("perc_") or n.startswith("tabla_") or n in ("drum_cowbell", "tbd_perc_blip", "tbd_perc_tap_1", "tbd_perc_tap_2"):
        return "perc"
    return None


TABLA_KEEP = {"tabla_dhec", "tabla_ghe1", "tabla_ghe4", "tabla_ke1", "tabla_na", "tabla_na_o", "tabla_re",
              "tabla_tas1", "tabla_te1", "tabla_te_ne", "tabla_tun1", "tabla_tun3"}


def lmms_type(n):
    if n.startswith("kick") or n.startswith("bassdrum"):
        return "kick"
    if n in ("snare_rim01", "nasty_rim01", "rim01", "sidestick01", "clav01", "clav02", "wood01") or n.startswith("shaker"):
        return "perc"
    if n.startswith("snare") or n == "nasty_snare01":
        return "snare"
    if n.startswith("clap"):
        return "clap"
    if n.startswith("hihat_closed") or n.startswith("hihat_foot"):
        return "hat"
    if n.startswith("hihat_opened"):
        return "openhat"
    if n.startswith("crash") or n.startswith("ride"):
        return "cymbal"
    if n.startswith("tom"):
        return "tom"
    if n.startswith("zap"):
        return "fx"
    return None


def h808_type(n):
    m = {"Clap": "clap", "Clave": "perc", "Conga": "perc", "Cowbell": "perc", "Cymbal": "cymbal",
         "Hat_Closed": "hat", "Hat_Pedal": "hat", "Hat_Open": "openhat", "Kick": "kick", "Shaker": "perc",
         "Snare": "snare", "Tom": "tom"}
    for k, v in m.items():
        if k in n:
            return v
    return None


def rock_type(n):
    base = n.split("-")[0]
    m = {"Kick": "kick", "Snare": "snare", "SnareRimshot": "snare", "SideStick": "perc", "HandClap": "clap",
         "HatClosed": "hat", "HatPedal": "hat", "HatSemiOpen": "openhat", "HatOpen": "openhat",
         "Tom1": "tom", "Tom2": "tom", "TomFloor": "tom", "Ride": "cymbal", "24Ride": "cymbal",
         "Bell": "perc", "Crash": "cymbal", "Splash": "cymbal", "Cowbell": "perc"}
    return m.get(base)


def pretty(name):
    name = re.sub(r"[_\-]+", " ", name).strip()
    return name[:1].upper() + name[1:]


def collect(src):
    items = []
    sp = os.path.join(src, "sonicpi/etc/samples")
    for f in sorted(os.listdir(sp)):
        n, ext = os.path.splitext(f)
        if ext != ".flac":
            continue
        if n.startswith("tabla_") and n not in TABLA_KEEP:
            continue
        t = sonicpi_type(n)
        if t:
            items.append((os.path.join(sp, f), "sonicpi", n, t, "CC0-1.0"))
    h = os.path.join(src, "hydrogen/data/drumkits/TR808EmulationKit")
    for f in sorted(os.listdir(h)):
        n, ext = os.path.splitext(f)
        t = h808_type(n) if ext == ".flac" else None
        if t:
            items.append((os.path.join(h, f), "808emu", n.replace("808_", "Emu "), t, "GPL"))
    g = os.path.join(src, "hydrogen/data/drumkits/GMRockKit")
    for f in sorted(os.listdir(g)):
        n, ext = os.path.splitext(f)
        if ext != ".wav" or not (n.endswith("-Med") or n.endswith("-Hardest") or n == "HandClap"):
            continue
        t = rock_type(n)
        if t:
            items.append((os.path.join(g, f), "rockkit", n, t, "GPL"))
    lm = os.path.join(src, "lmms/data/samples/drums")
    for f in sorted(os.listdir(lm)):
        n, ext = os.path.splitext(f)
        t = lmms_type(n) if ext == ".ogg" else None
        if t:
            items.append((os.path.join(lm, f), "lmms", n, t, "GPL-2.0-or-later"))
    sy = os.path.join(src, "synth")
    for f in sorted(os.listdir(sy)):
        n, ext = os.path.splitext(f)
        if ext == ".wav":
            t, rest = n.split("_", 1)
            items.append((os.path.join(sy, f), "aae3", f"{t} {rest}", t, "GPL-3.0-or-later"))
    return items


def process(path, typ):
    x, sr = sf.read(path, always_2d=True, dtype="float64")
    if sr != SR:
        g = np.gcd(int(sr), SR)
        x = resample_poly(x, SR // g, int(sr) // g, axis=0)
    if x.shape[1] > 2:
        x = x[:, :2]
    if x.shape[1] == 2 and np.max(np.abs(x[:, 0] - x[:, 1])) < 1e-4:
        x = x[:, :1]
    mono = np.max(np.abs(x), axis=1)
    peak = mono.max()
    if peak <= 1e-6:
        return None
    thr = peak * 10 ** (-50 / 20)
    idx = np.nonzero(mono > thr)[0]
    start = max(0, idx[0] - 16)
    end_thr = peak * 10 ** (-60 / 20)
    idx2 = np.nonzero(mono > end_thr)[0]
    end = idx2[-1] + 1
    x = x[start:end]
    cap = int(MAXLEN[typ] * SR)
    if len(x) > cap:
        x = x[:cap]
        fl = int(0.15 * SR)
        x[-fl:] *= np.linspace(1, 0, fl)[:, None] ** 2
    fl = min(len(x), 64)
    x[-fl:] *= np.linspace(1, 0, fl)[:, None]
    # loudness match: RMS of the first 150 ms -> -14 dBFS, peak limited to -0.5 dBFS
    head = x[: int(0.15 * SR)]
    rms = np.sqrt(np.mean(head ** 2)) + 1e-9
    gain = 10 ** (-14 / 20) / rms
    gain = min(gain, 10 ** (-0.5 / 20) / np.max(np.abs(x)))
    return x * gain


def main():
    src, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    index = []
    used = set()
    for path, source, name, typ, lic in collect(src):
        y = process(path, typ)
        if y is None or len(y) < 256:
            continue
        sid = re.sub(r"[^a-z0-9]+", "_", f"{source}_{name}".lower()).strip("_")
        if sid in used:
            continue
        used.add(sid)
        sf.write(os.path.join(out, sid + ".flac"), y.astype(np.float32), SR, subtype="PCM_16")
        index.append({"id": sid, "name": pretty(name), "type": typ, "source": source, "license": lic,
                      "file": sid + ".flac", "seconds": round(len(y) / SR, 3), "channels": int(y.shape[1])})
    with open(os.path.join(out, "library.json"), "w") as f:
        json.dump({"samples": index}, f, indent=1)
    counts = {t: sum(1 for s in index if s["type"] == t) for t in TYPES}
    print(len(index), counts)


if __name__ == "__main__":
    main()
