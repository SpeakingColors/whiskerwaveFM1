#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Compares WhiskerWave FM1 renders with what the WhiskerWave plugin plays, harmonic by harmonic.

The plugin's side is computed from its own data (ww_tables.bin) the way its tableRead does: the frames
f0 and f0 + 1 around position x 31, crossfaded; the level it picks for the note (harmonics up to
1024 >> m, the cosine taper for FM and Bell tables); level 0.75 x 0.5 x master -6 dB x the centre
pan law. Our side is a real render through build/host_test. For each case it prints the overall level
difference and the largest difference of any harmonic louder than -50 dB.

  compare_plugin.py PLUGIN_DIR [--tables 0,1,...] (indices into OUR table list)
"""
import re
import subprocess
import sys
from pathlib import Path

import numpy as np

SR = 44117.647
GAIN = 0.75 * 0.5 * 10 ** (-6 / 20) * np.sqrt(0.5)


def main():
    plugin = Path(sys.argv[1])
    gen = Path("build/gen/ww_tables_gen.c").read_text()
    ours = re.findall(r'\{"([^"]+)", (\d+), (\d), \{', gen)
    names_txt = (plugin / "src/TableNames.h").read_text()
    pnames = re.findall(r'"([^"]*)"', re.search(r"kTableNames\[kNumTables\] = \{(.*?)\};", names_txt, re.S).group(1))
    raw = np.fromfile(plugin / "data/ww_tables.bin", dtype="<i2").reshape(len(pnames), 32, 2048) / 32767.0
    pick = ["Sine to Saw", "Wide Saw Stack", "Saw to Square", "Hoover PWM", "Hardstyle Screech", "Reese Base",
            "FM EP 1:1", "Vowel Choir", "Trance Pluck", "Sync Sweep"]
    worst = 0.0
    print(f"{'table':20s} {'pos':>5s} {'note':>4s}  {'level dB':>8s}  {'worst harmonic dB':>17s}")
    for name in pick:
        idx = [i for i, t in enumerate(ours) if t[0] == name]
        if not idx:
            continue
        ti, taper = idx[0], ours[idx[0]][2] == "1"
        frames = np.fft.rfft(raw[pnames.index(name)], axis=1) / 1024
        for pos in (0.0, 0.37, 1.0):
            for note in (48, 72, 96):
                f0 = 440 * 2 ** ((note - 69) / 12)
                maxh = int(SR * 0.5 / f0)
                m = min(10, int(np.ceil(np.log2(1024 / maxh)))) if maxh < 1024 else 0
                H = max(1, 1024 >> m); t0 = int(H * 0.7)
                fi = pos * 31; a = min(31, int(fi)); b = min(31, a + 1); w = fi - a
                spec = frames[a] * (1 - w) + frames[b] * w
                kk = np.arange(1, H + 1)
                g = np.where(taper & (m > 0) & (kk > t0), 0.5 + 0.5 * np.cos(np.pi * (kk - t0) / (H + 1 - t0)), 1.0)
                ref = np.abs(spec[1:H + 1]) * g * GAIN
                out = Path("build/cmp.f32")
                subprocess.run(["./build/host_test", "render", str(out), str(ti), str(pos), str(note), "1", "0", "0", "1.0"], check=True)
                x = np.fromfile(out, dtype="<f4").reshape(-1, 2)[:, 0]
                N = 16384; t = 2 * np.pi * np.arange(N) / (N - 1)
                win = 0.35875 - 0.48829 * np.cos(t) + 0.14128 * np.cos(2 * t) - 0.01168 * np.cos(3 * t)
                P = np.abs(np.fft.rfft(x[-N:] * win)) ** 2
                norm = N * np.sum(win ** 2)
                got = []
                for k in range(1, len(ref) + 1):      # each harmonic's energy over its window lobe (no bin-position loss)
                    c = int(round(k * f0 * N / SR))
                    got.append(2 * np.sqrt(P[max(0, c - 5):c + 6].sum() / norm) if c + 6 < len(P) else 0.0)
                got = np.array(got)
                lev = 20 * np.log10(np.sqrt(np.sum(got ** 2)) / np.sqrt(np.sum(ref ** 2)))
                top = ref.max()
                loud = ref > top * 10 ** (-50 / 20)
                diff = np.abs(20 * np.log10((got[loud] + 1e-12) / ref[loud])) if loud.any() else np.array([0])
                worst = max(worst, abs(lev), float(diff.max()))
                print(f"{name:20s} {pos:5.2f} {note:4d}  {lev:8.2f}  {diff.max():17.2f}")
    print(f"worst difference: {worst:.2f} dB")


if __name__ == "__main__":
    main()
