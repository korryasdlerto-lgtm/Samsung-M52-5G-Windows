#!/usr/bin/env python3
"""QcDeviceMFT7280-v17.dll (signed, 24f00f98) -> v18: tint18.s at 0x180619c20, called from TintlessAlgoProcess (0x1806fbba0).
usage: patch-mft-tint18.py <v17> <tint.bin> <out unsigned>"""
import sys, struct, hashlib
b = bytearray(open(sys.argv[1], 'rb').read()); c = open(sys.argv[2], 'rb').read()
assert hashlib.sha256(b).hexdigest().startswith('24f00f98')
pe = struct.unpack_from('<I', b, 0x3c)[0]; opt = pe + 24; sd = opt + 112 + 32; so, sl = struct.unpack_from('<II', b, sd)
assert so + sl == len(b); del b[so:]; struct.pack_into('<II', b, sd, 0, 0)
off = lambda va: va - 0x180001000 + 0x400; bl = lambda a, t: 0x94000000 | ((t - a) >> 2) & 0x3ffffff; A = 0x180619c20; C = 0x1806fbba0
assert not any(b[off(A):off(A) + len(c) + 64]); b[off(A):off(A) + len(c)] = c
assert struct.unpack_from('<I', b, off(C))[0] == bl(C, 0x1806fcf88); struct.pack_into('<I', b, off(C), bl(C, A))
struct.pack_into('<I', b, opt + 64, 0); t = 0; d = bytes(b) + b'\0' * (len(b) & 1)
for (w,) in struct.iter_unpack('<H', d): t += w
while t >> 16: t = (t & 0xffff) + (t >> 16)
struct.pack_into('<I', b, opt + 64, t + len(b)); open(sys.argv[3], 'xb').write(b)
