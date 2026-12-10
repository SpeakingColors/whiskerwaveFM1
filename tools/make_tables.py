#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""WhiskerWave FM1 wavetables, made from the WhiskerWave plugin's own tables (ww_tables.bin).

The plugin holds 41 tables of 32 frames x 2048 int16 samples (5.37 MB) and builds 11 band-limited
levels of every frame at run time. The FM-1 stores frames as their harmonics and builds the levels
in RAM when a table is chosen (engine/ww_build.c), the way the plugin's TableCache does:

  - SPECTRA: each stored frame is harmonics 1..256 (the plugin keeps up to 1024 for notes under
    86 Hz; from 86 Hz up the two hold the same harmonics below Nyquist), as int16 real and
    imaginary parts with one scale for every table: 1 KB a frame.
  - KEYFRAMES: the plugin morphs between neighbouring frames with a linear crossfade; a frame left out
    is rebuilt as the crossfade of the stored frames around it. Frames are added worst first, shared
    across the tables, until --budget-kib is used (or every frame is within --key-db).
  - FM and Bell tables get the plugin's cosine taper on each level (a flag per table).

  make_tables.py ww_tables.bin TableNames.h OUT_DIR [--budget-kib 640] [--tables 0,1,2]
  Writes OUT_DIR/ww_tables_gen.c and prints the size.
"""
import argparse
import re
import sys
from pathlib import Path

import numpy as np

NFR, NLEN, NH = 32, 2048, 256


def parse_names(path):
    txt = Path(path).read_text()
    names = re.findall(r'"([^"]*)"', re.search(r"kTableNames\[kNumTables\] = \{(.*?)\};", txt, re.S).group(1))
    cats = re.findall(r'"([^"]*)"', re.search(r"kTableCats\[kNumTables\] = \{(.*?)\};", txt, re.S).group(1))
    return names, cats


def frame_err_db(spec, keys, f):
    """how far the crossfade of the stored frames around f is from frame f (RMS of the harmonics, dB)"""
    a = max(k for k in keys if k <= f); b = min(k for k in keys if k >= f)
    rec = spec[a] if a == b else spec[a] * (1 - (f - a) / (b - a)) + spec[b] * ((f - a) / (b - a))
    e = np.sqrt(np.sum(np.abs(spec[f] - rec) ** 2)) / max(1e-12, np.sqrt(np.sum(np.abs(spec[f]) ** 2)))
    return max(-200.0, 20 * np.log10(max(e, 1e-12)))


def key_sequence(spec):
    """greedy order: [(keys, worst error dB)] from 2 keys to 32"""
    keys = [0, NFR - 1]; seq = []
    while True:
        errs = [(frame_err_db(spec, keys, f), f) for f in range(NFR) if f not in keys]
        worst, wf = max(errs) if errs else (-200.0, None)
        seq.append((list(keys), worst))
        if wf is None or worst <= -200.0:
            return seq
        keys.append(wf); keys.sort()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("bin"); ap.add_argument("names"); ap.add_argument("out")
    ap.add_argument("--budget-kib", type=float, default=640)
    ap.add_argument("--key-db", type=float, default=-200, help="stop adding frames to a table once all are within this")
    ap.add_argument("--tables", default="")
    a = ap.parse_args()

    raw = np.fromfile(a.bin, dtype="<i2")
    names, cats = parse_names(a.names)
    ntab = len(names)
    assert raw.size == ntab * NFR * NLEN, f"{a.bin}: {raw.size} samples, expected {ntab} x {NFR} x {NLEN}"
    raw = raw.reshape(ntab, NFR, NLEN).astype(np.float64) / 32767.0
    sel = [int(x) for x in a.tables.split(",")] if a.tables else list(range(ntab))

    specs, seqs = {}, {}
    for ti in sel:
        sp = np.fft.rfft(raw[ti], axis=1) / (NLEN / 2)          # amplitude per harmonic (a sine of peak 1 -> 1)
        specs[ti] = sp[:, 1:NH + 1]
        seqs[ti] = key_sequence(specs[ti])
    frame_bytes = NH * 4
    budget = int(a.budget_kib * 1024 / frame_bytes)
    step = {ti: 0 for ti in sel}
    used = sum(len(seqs[ti][0][0]) for ti in sel)
    while used < budget:
        cand = [t for t in sel if step[t] + 1 < len(seqs[t]) and seqs[t][step[t]][1] > a.key_db]
        if not cand:
            break
        ti = max(cand, key=lambda t: seqs[t][step[t]][1])
        step[ti] += 1; used += 1

    peak = max(np.max(np.abs(np.concatenate([specs[ti].real.ravel(), specs[ti].imag.ravel()]))) for ti in sel)
    # the loudest any built frame gets (all 32 of every table, as the engine rebuilds them; level 0 is the loudest)
    tpeak = 0.0
    for ti in sel:
        keys = seqs[ti][step[ti]][0]; sp = specs[ti]
        for f in range(NFR):
            a_ = max(k for k in keys if k <= f); b_ = min(k for k in keys if k >= f)
            c = sp[a_] if a_ == b_ else sp[a_] * (1 - (f - a_) / (b_ - a_)) + sp[b_] * ((f - a_) / (b_ - a_))
            full = np.zeros(2048 // 2 + 1, dtype=complex); full[1:NH + 1] = c * 1024
            tpeak = max(tpeak, float(np.max(np.abs(np.fft.irfft(full, 2048)))))
    scale = 32767.0 / peak
    out = Path(a.out); out.mkdir(parents=True, exist_ok=True)
    data, desc, off = [], [], 0
    for ti in sel:
        keys, worst = seqs[ti][step[ti]]
        desc.append((names[ti], keys, off, 1 if cats[ti] in ("FM", "Bell") else 0, worst))
        for k in keys:
            c = specs[ti][k]
            q = np.stack([np.round(c.real * scale), np.round(c.imag * scale)], axis=1).ravel()
            data.extend(np.clip(q, -32767, 32767).astype(int).tolist())
            off += NH * 2
    nbytes = len(data) * 2

    L = ["/* Generated by tools/make_tables.py from the WhiskerWave plugin's ww_tables.bin. Do not edit. */",
         '#include "ww_tables.h"', "",
         f"const float ww_spec_scale = {peak / 32767.0:.12e}f;   /* an int16 harmonic times this = its amplitude (the plugin's 1.0) */",
         f"const float ww_wt_peak = {tpeak * 1.01:.6f}f;   /* built tables: int16 32767 = this much of the plugin's 1.0 */",
         f"const int ww_num_tables = {len(sel)};", ""]
    L.append(f"const int16_t ww_spec[{len(data)}] = {{   /* per stored frame: harmonics 1..{NH}, real then imaginary */")
    for i in range(0, len(data), 24):
        L.append("    " + ",".join(map(str, data[i:i + 24])) + ",")
    L.append("};"); L.append("")
    L.append("const ww_table_t ww_tables[] = {")
    for name, keys, o, taper, _ in desc:
        L.append(f'    {{"{name}", {len(keys)}, {taper}, {{' + ", ".join(map(str, keys)) + f"}}, {o}u}},")
    L.append("};")
    (out / "ww_tables_gen.c").write_text("\n".join(L) + "\n")

    for ti, (name, keys, _, _, worst) in zip(sel, desc):
        print(f"{ti:2d} {name:20s} frames {len(keys):2d}  worst {worst:7.1f} dB")
    errs = sorted(w for _, _, _, _, w in desc)
    print(f"tables {len(sel)}, stored frames {sum(len(k) for _, k, _, _, _ in desc)}, data {nbytes} B ({nbytes / 1024:.1f} KiB), "
          f"worst {errs[-1]:.1f} dB, median {errs[len(errs) // 2]:.1f} dB")


if __name__ == "__main__":
    sys.exit(main())
