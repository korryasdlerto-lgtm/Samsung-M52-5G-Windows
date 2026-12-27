#!/usr/bin/env python3
"""QcDeviceMFT7280-64mp-v11.dll dff2e406 -> v12 (26.12.2026): the photo with flash uses the white balance found during the preflash (flashwb-v12.s).
Code goes to 0x1806198a0 (free, behind mft64), the call to 0x180537020.
usage: patch-mft-64-v12.py <v11 dll> <flashwb.bin> <out dll>"""
import sys, struct, hashlib
b = bytearray(open(sys.argv[1], 'rb').read()); c = open(sys.argv[2], 'rb').read()
assert hashlib.sha256(b).hexdigest().startswith('dff2e406')
pe = struct.unpack_from('<I', b, 0x3c)[0]; sec = pe + 24 + 112 + 32
so, sl = struct.unpack_from('<II', b, sec); assert so and so + sl == len(b); del b[so:]; struct.pack_into('<II', b, sec, 0, 0)
off = lambda va: va - 0x180001000 + 0x400
A, H = 0x1806198a0, 0x180537020
assert not any(b[off(A) - 4:off(A) + len(c)]) and len(c) < 0x200 and len(c) % 4 == 0
assert struct.unpack_from('<I', b, off(H))[0] == 0xb9400108
b[off(A):off(A) + len(c)] = c; struct.pack_into('<I', b, off(H), 0x94000000 | ((A - H) >> 2) & 0x3ffffff)
struct.pack_into('<I', b, pe + 24 + 64, 0); s = 0; d = bytes(b) + b'\0' * (len(b) & 1)
for (w,) in struct.iter_unpack('<H', d): s += w
while s >> 16: s = (s & 0xffff) + (s >> 16)
struct.pack_into('<I', b, pe + 24 + 64, s + len(b))
open(sys.argv[3], 'xb').write(b)
