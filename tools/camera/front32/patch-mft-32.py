#!/usr/bin/env python3
"""QcDeviceMFT7280-64mp-v14.dll (signed, 9d88aac0) -> v15: front32.s at 0x1806199b0, three existing hook calls point to it.
usage: patch-mft-32.py <v14> <l.bin> <cnt32> <full32> <fmt32> <out>"""
import sys, struct, hashlib
b = bytearray(open(sys.argv[1], 'rb').read()); c = open(sys.argv[2], 'rb').read(); C, F, M = (int(x, 16) for x in sys.argv[3:6])
assert hashlib.sha256(b).hexdigest().startswith('9d88aac0')
pe = struct.unpack_from('<I', b, 0x3c)[0]; sec = pe + 24 + 112 + 32; so, sl = struct.unpack_from('<II', b, sec)
assert so + sl == len(b); del b[so:]; struct.pack_into('<II', b, sec, 0, 0)
off = lambda va: va - 0x180001000 + 0x400; A = 0x1806199b0; br = lambda op, a, t: op | ((t - a) >> 2) & 0x3ffffff
assert not any(b[off(A) - 8:off(A) + len(c)]) and len(c) < 0x200
b[off(A):off(A) + len(c)] = c
for a, op, old, new in ((0x18014d518, 0x94000000, 0x180619858, C), (0x1804d18a0, 0x94000000, 0x180619834, F), (0x180149700, 0x14000000, 0x180619878, M)):
    assert struct.unpack_from('<I', b, off(a))[0] == br(op, a, old) and A <= new < A + len(c), hex(a); struct.pack_into('<I', b, off(a), br(op, a, new))
struct.pack_into('<I', b, pe + 24 + 64, 0); s = 0; d = bytes(b) + b'\0' * (len(b) & 1)
for (w,) in struct.iter_unpack('<H', d): s += w
while s >> 16: s = (s & 0xffff) + (s >> 16)
struct.pack_into('<I', b, pe + 24 + 64, s + len(b)); open(sys.argv[6], 'xb').write(b)
