#!/usr/bin/env python3
"""QcDeviceMFT7280-v16.dll (signed, b6490fae) -> v17: qscload.s at 0x180619a90; .data grows inside its last page for the table (0x18133e940).
usage: patch-mft-qsc17.py <v16> <l.bin> <keep> <sizeq> <writeq> <out unsigned>"""
import sys, struct, hashlib
b = bytearray(open(sys.argv[1], 'rb').read()); c = open(sys.argv[2], 'rb').read(); KE, SZ, WR = (int(x, 16) for x in sys.argv[3:6])
assert hashlib.sha256(b).hexdigest().startswith('b6490fae')
pe = struct.unpack_from('<I', b, 0x3c)[0]; opt = pe + 24; sd = opt + 112 + 32; so, sl = struct.unpack_from('<II', b, sd)
assert so + sl == len(b); del b[so:]; struct.pack_into('<II', b, sd, 0, 0)
off = lambda va: va - 0x180001000 + 0x400; br = lambda a, t: 0x14000000 | ((t - a) >> 2) & 0x3ffffff; A = 0x180619a90
assert not any(b[off(A):off(A) + len(c) + 64]); b[off(A):off(A) + len(c)] = c
s = opt + struct.unpack_from('<H', b, pe + 20)[0] + 80; assert b[s:s + 5] == b'.data'
vs, va, rs, _ = struct.unpack_from('<4I', b, s + 8); nx = struct.unpack_from('<I', b, s + 40 + 12)[0]
assert (vs, va) == (0x387938, 0xfb7000) and rs < vs and nx == 0x133f000
nv = 0x133e940 + 16 + 1560 - va; assert va + nv <= nx; struct.pack_into('<I', b, s + 8, nv)
beq = lambda a, t: 0x54000000 | (((t - a) >> 2) & 0x7ffff) << 5
for a, old, new in ((0x180619a84, beq(0x180619a84, 0x180569260), beq(0x180619a84, KE)),
                    (0x1805732a0, br(0x1805732a0, 0x180573314), br(0x1805732a0, SZ)),
                    (0x1805735d0, 0xb9403668, br(0x1805735d0, WR))):       # ldr w8, [x19, #0x34]
    v = struct.unpack_from('<I', b, off(a))[0]; assert v == old, (hex(a), hex(v), hex(old)); struct.pack_into('<I', b, off(a), new)
struct.pack_into('<I', b, opt + 64, 0); t = 0; d = bytes(b) + b'\0' * (len(b) & 1)
for (w,) in struct.iter_unpack('<H', d): t += w
while t >> 16: t = (t & 0xffff) + (t >> 16)
struct.pack_into('<I', b, opt + 64, t + len(b)); open(sys.argv[6], 'xb').write(b)
