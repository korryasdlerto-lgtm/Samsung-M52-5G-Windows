#!/usr/bin/env python3
"""QcDeviceMFT7280.dll (nolossy, d7723e5d): the unused built-in library "ov2740" becomes the GC5035 library (gc5035-gain.s).
Only its two own functions change: calc 0x18061ae50..0x18061af30 and fill 0x18061af30..0x18061b1a0. Both are leaf functions without unwind data,
both addresses are already in the CFG table, no relocations inside. usage: patch-mft-gc5035.py <in dll> <code bin> <out dll>"""
import sys, struct, hashlib
b = bytearray(open(sys.argv[1], 'rb').read()); c = open(sys.argv[2], 'rb').read()
assert hashlib.sha256(b).hexdigest().startswith('d7723e5d') and len(c) == 0x350
B = 0x180000000; rva = 0x61ae50; o = rva - 0x1000 + 0x400
pe = struct.unpack_from('<I', b, 0x3c)[0]
q = 0x1050200; end = q + 0x11028; n = 0                      # .reloc
while q < end:
    pg, sz = struct.unpack_from('<II', b, q)
    if not sz: break
    for k in range(8, sz, 2):
        e = struct.unpack_from('<H', b, q + k)[0]
        if e >> 12: n += 1; assert not rva - 8 < pg + (e & 0xfff) < rva + 0x350, 'reloc inside'
    q += sz
q = 0x1028a00                                                # .pdata
for i in range(0, 0x27028, 8): assert not rva <= struct.unpack_from('<I', b, q + i)[0] < rva + 0x350, 'unwind data inside'
b[o:o + 0x350] = c
struct.pack_into('<I', b, pe + 24 + 64, 0); s = 0            # PE checksum
d = bytes(b) + b'\0' * (len(b) & 1)
for (w,) in struct.iter_unpack('<H', d): s += w
while s >> 16: s = (s & 0xffff) + (s >> 16)
struct.pack_into('<I', b, pe + 24 + 64, s + len(b))
open(sys.argv[3], 'xb').write(b); print('relocs checked', n, hashlib.sha256(b).hexdigest())
