#!/usr/bin/env python3
"""Writes the masters from tools/level_presets output (stdin) into presets/presets.json."""
import json, sys
path = 'presets/presets.json'
d = json.load(open(path))
lv = {l.split('\t')[0]: float(l.split('\t')[1]) for l in sys.stdin if '\t' in l}
for p in d['presets']:
    if p['name'] in lv: p['p']['MASTER'] = lv[p['name']]
txt = json.dumps(d, indent=1, ensure_ascii=False)
open(path, 'w').write(txt + '\n')
print(f'{len(lv)} masters written')
