#!/usr/bin/env python3
"""Measures how close a WhiskerWave FM1 preset sounds to the WhiskerWave plugin's preset of the same name, and tunes it.

Both are rendered with the same notes (the plugin with its own JS engine, which is parity tested against the C++ plugin;
the FM1 with tools/render_fm1). Compared, level independent:
  spectrum  long-term 1/3-octave spectrum of the held notes (mid), shape only (dB, mean over audible bands)
  width     side against mid in three bands (dB)
  envelope  20 ms RMS over the whole render, against its peak (dB)
usage: match_presets.py report|tune [names...]   (env: WWJS = ww-dsp.js, PLUGIN = plugin checkout)"""
import json, os, re, subprocess, sys, numpy as np
from scipy.signal import welch

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PLUGIN = os.environ.get('PLUGIN', os.path.join(ROOT, '..', 'whiskerwave-vst'))
WWJS = os.environ.get('WWJS', '/tmp/wwjs/ww-dsp.js')
CACHE = os.environ.get('WWCACHE', '/tmp/targets')
SR = 44100
TABLES = [int(x) for x in re.search(r'TABLES \?= ([\d,]+)', open(os.path.join(ROOT, 'Makefile')).read()).group(1).split(',')]
ALLN = re.findall(r'"([^"]+)"', open(os.path.join(PLUGIN, 'src/TableNames.h')).read().split('{', 1)[1])
TNAMES = [ALLN[i] for i in TABLES]
FNAMES = re.findall(r'"([^"]+)"', open(os.path.join(ROOT, 'engine/ww_filter.c')).read().split('ww_filter_names[WW_NFILT] = {', 1)[1].split('};', 1)[0])
HELD = {'chord': (.15, 1.9), 'lead': (.15, 1.9), 'bass': (.15, 1.4), 'arp': (.15, 2.9), 'fx': (.15, 2.9)}
PAT = {'Lead': 'lead', 'Pad': 'chord', 'Keys': 'chord', 'Pluck': 'chord', 'Bass': 'bass', 'Arp': 'arp', 'FX': 'fx'}
BANDS = [31.5 * 2 ** (i / 3) for i in range(28)]          # 31.5 Hz .. 16 kHz

def load(path):
    return np.fromfile(path, dtype=np.float32).reshape(-1, 2).astype(np.float64)

def features(x, pat):
    a, b = HELD[pat]
    seg = x[int(a * SR):int(b * SR)]
    mid, side = (seg[:, 0] + seg[:, 1]) / 2, (seg[:, 0] - seg[:, 1]) / 2
    f, pm = welch(mid, SR, nperseg=8192); _, ps = welch(side, SR, nperseg=8192)
    tot = pm.sum() + 1e-30
    spec = []
    for c in BANDS:
        sel = (f >= c / 2 ** (1 / 6)) & (f < c * 2 ** (1 / 6))
        spec.append(10 * np.log10(pm[sel].sum() / tot + 1e-12))
    width = []
    for lo, hi in ((20, 250), (250, 2500), (2500, 20000)):
        sel = (f >= lo) & (f < hi)
        width.append(10 * np.log10((ps[sel].sum() + 1e-12) / (pm[sel].sum() + 1e-12)))
    fr = int(.02 * SR); n = len(x) // fr
    e = np.sqrt((x[:n * fr] ** 2).reshape(n, fr * 2).mean(1)) + 1e-9
    env = 20 * np.log10(e / e.max())
    lvl = 10 * np.log10((seg ** 2).mean() + 1e-12)
    return dict(spec=np.array(spec), width=np.array(width), env=np.maximum(env, -60), lvl=lvl)

def distance(A, B):
    m = (A['spec'] > -45) | (B['spec'] > -45)
    ds = np.abs(np.maximum(A['spec'], -45) - np.maximum(B['spec'], -45))[m].mean()
    lo = np.array([-20, -30, -30])        # under 250 Hz, all below -20 dB counts as mono (FM1 basses are mono there on purpose)
    dw = np.abs(np.clip(A['width'], lo, 6) - np.clip(B['width'], lo, 6)).mean()
    n = min(len(A['env']), len(B['env']))
    me = (A['env'][:n] > -45) | (B['env'][:n] > -45)
    de = np.abs(A['env'][:n] - B['env'][:n])[me].mean() if me.any() else 0
    return ds + .5 * dw + .5 * de, ds, dw, de

def target(name, pat, override=None):
    os.makedirs(CACHE, exist_ok=True)
    out = os.path.join(CACHE, re.sub(r'\W+', '_', name) + '_' + pat + ('_fix' if override else '') + '.f32')
    if not os.path.exists(out):
        subprocess.run(['node', os.path.join(ROOT, 'tools/render_plugin_preset.js'), WWJS, os.path.join(PLUGIN, 'data/presets.json'), name, pat, out]
                       + ([json.dumps(override)] if override else []), check=True, cwd=PLUGIN)
    return features(load(out), pat)

def fm1_args(p):
    args = []
    for k, v in p.items():
        if k == 'TABLE' or k == 'BTABLE': v = TNAMES.index(v)
        elif k == 'FTYPE': v = FNAMES.index(v)
        args.append(f'{k}={v}')
    return args

def render(p, pat, out=None):
    out = out or f'/tmp/fm1_try_{os.getpid()}.f32'
    subprocess.run([os.path.join(ROOT, 'build/render_fm1'), '-', pat, out] + fm1_args(p), check=True)
    x = load(out)
    if not np.isfinite(x).all(): raise FloatingPointError('bad samples with ' + ' '.join(fm1_args(p)))
    return features(x, pat)

def tune(p, pat, T, free, rounds=4, log=print):
    best = dict(p); bd = distance(render(best, pat), T)[0]
    for r in range(rounds):
        for k, (lo, hi, step, kind) in free.items():
            st = step / (2 ** r)
            for sgn in (1, -1):
                while True:
                    cur = best.get(k, None)
                    if cur is None: break
                    nv = cur * (2 ** (sgn * st)) if kind == 'log' else cur + sgn * st
                    nv = min(hi, max(lo, nv))
                    if kind == 'int': nv = int(round(nv))
                    if nv == cur: break
                    cand = dict(best); cand[k] = round(nv, 4) if kind != 'int' else nv
                    d = distance(render(cand, pat), T)[0]
                    if d < bd - 1e-3: best, bd = cand, d
                    else: break
        log(f'  round {r + 1}: {bd:.2f}')
    return best, bd

if __name__ == '__main__':
    bank = json.load(open(os.path.join(ROOT, 'presets/presets.json')))['presets']
    mode = sys.argv[1] if len(sys.argv) > 1 else 'report'
    names = sys.argv[2:]
    for pr in bank:
        if names and pr['name'] not in names: continue
        ref = pr.get('ref', pr['name'])
        pat = PAT[pr['cat']]
        try: T = target(ref, pat)
        except subprocess.CalledProcessError: print(f'{pr["name"]:24s} no plugin preset "{ref}"'); continue
        p = {k: v for k, v in pr['p'].items() if k != 'MASTER'}
        F = render(p, pat)
        d = distance(F, T)
        print(f'{pr["name"]:24s} total {d[0]:5.2f}  spectrum {d[1]:5.2f} dB  width {d[2]:5.2f} dB  envelope {d[3]:5.2f} dB')
