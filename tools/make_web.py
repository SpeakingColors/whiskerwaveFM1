#!/usr/bin/env python3
"""Builds the one-file web test page: web/index.template.html + the engine wasm -> build/web/index.html"""
import base64, sys
tpl, wasm, ver, out = sys.argv[1:5]
s = open(tpl).read()
s = s.replace('@@WASM@@', base64.b64encode(open(wasm, 'rb').read()).decode()).replace('@@VERSION@@', ver)
open(out, 'w').write(s)
print(out, len(s) // 1024, 'KiB')
