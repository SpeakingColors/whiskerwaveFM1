#!/usr/bin/env python3
"""Prints -Wl,--export=... for every wa_ function in web/wasm_api.c."""
import re
print(' '.join(sorted({'-Wl,--export=' + n for n in re.findall(r'\b(wa_\w+)\(', open('web/wasm_api.c').read())})))
