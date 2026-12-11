#!/usr/bin/env python3
"""ELF32 (little endian) to a flat image of its loadable segments by load address, from BASE on, with PAD zero bytes
in front (the loader's 0x120). usage: elf2bin.py in.elf out.bin BASE PAD"""
import struct, sys
d = open(sys.argv[1], 'rb').read(); base = int(sys.argv[3], 0); pad = int(sys.argv[4], 0)
print('ELF class', d[4], 'data', d[5], file=sys.stderr)
assert d[:4] == b'\x7fELF' and d[4] == 1 and d[5] == 1, 'not ELF32 LE'
phoff, = struct.unpack_from('<I', d, 28); phentsize, phnum = struct.unpack_from('<HH', d, 42)
img = bytearray()
for i in range(phnum):
    p_type, p_off, p_vaddr, p_paddr, p_filesz, p_memsz, p_flags, p_align = struct.unpack_from('<8I', d, phoff + i * phentsize)
    print(f'segment type {p_type} off {p_off:#x} vaddr {p_vaddr:#x} paddr {p_paddr:#x} filesz {p_filesz:#x} memsz {p_memsz:#x}', file=sys.stderr)
    if p_type != 1 or p_filesz == 0 or p_paddr + p_filesz <= base: continue
    skip = max(0, base - p_paddr)                      # a segment that starts with the ELF headers, below BASE
    at = p_paddr + skip - base; n = p_filesz - skip
    if len(img) < at + n: img.extend(b'\0' * (at + n - len(img)))
    img[at:at + n] = d[p_off + skip:p_off + skip + n]
open(sys.argv[2], 'wb').write(b'\0' * pad + bytes(img))
print(f'{len(img)} bytes', file=sys.stderr)
