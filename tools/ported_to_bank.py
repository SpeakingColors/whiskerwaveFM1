#!/usr/bin/env python3
"""presets/ported.json (tools/port_plugin_presets.py) -> presets/presets.json, the factory bank, in the BANK order;
keeps each preset's MASTER from the current bank when it has one (make levels sets them)."""
import json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from port_plugin_presets import BANK
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ported = {p['name']: p for p in json.load(open(os.path.join(ROOT, 'presets/ported.json')))}
old = {p['name']: p for p in json.load(open(os.path.join(ROOT, 'presets/presets.json')))['presets']}
out = []
for name, cat in BANK:
    if name not in ported: print('missing', name); continue
    p = dict(ported[name]['p'])
    p.pop('MASTER', None)
    if name in old and 'MASTER' in old[name]['p']: p['MASTER'] = old[name]['p']['MASTER']
    # the tuner compares shapes, not levels, so it may leave the oscillators very quiet: scale the layers together so the
    # louder one sits at the default 0.75 (the sub follows LEVEL; fold and clip depend on LEVEL, so those are left alone)
    if p.get('WARP', 0) not in (4, 5):
        top = max(p.get('LEVEL', .75), p.get('BLEVEL', 0) if p.get('BON') else 0)
        if top > 0:
            s = .75 / top
            for k in ('LEVEL', 'BLEVEL', 'NOISE'):
                if k in p: p[k] = min(1.0, p[k] * s)
    p = {k: (round(v, 4) if isinstance(v, float) else v) for k, v in p.items()}
    out.append(dict(name=name, cat=cat, ref=name, match=ported[name]['after'], p=p))
about = ("WhiskerWave FM1 factory presets: the WhiskerWave plugin's presets of the same names, ported to the FM1 engine and "
         "tuned until they measure close to the plugin's own render (tools/port_plugin_presets.py; 'match' is that distance, "
         "lower is closer: spectrum, width and envelope in dB). TABLE, BTABLE and FTYPE are names; every other key is a "
         "parameter key from engine/ww_params.h. MASTER is set by make levels (peak -2 dBFS, basses -5.5 dBFS).")
json.dump({'_about': about, 'presets': out}, open(os.path.join(ROOT, 'presets/presets.json'), 'w'), indent=1)
print(len(out), 'presets')
