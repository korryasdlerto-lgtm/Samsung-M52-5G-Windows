#!/usr/bin/env python3
"""qccamrearsensor7280.sys 1.0.3.0 (signed, e1d0d3ce) -> no lens click: park.s at 0x140012510, three hooks.
usage: patch-rear-v5.py <sys> <p.bin> <skipinit> <track> <park> <out unsigned>"""
import sys, struct, hashlib
b = bytearray(open(sys.argv[1], 'rb').read()); c = open(sys.argv[2], 'rb').read(); S, T, P = (int(x, 16) for x in sys.argv[3:6])
assert hashlib.sha256(b).hexdigest().startswith('e1d0d3ce')
off = lambda va: va - 0x140001000 + 0x400; bl = lambda a, t: 0x94000000 | ((t - a) >> 2) & 0x3ffffff
pe = struct.unpack_from('<I', b, 0x3c)[0]; opt = pe + 24; sd = opt + 112 + 32; so, sl = struct.unpack_from('<II', b, sd)
assert so + sl == len(b); del b[so:]; struct.pack_into('<II', b, sd, 0, 0)
sec = opt + struct.unpack_from('<H', b, pe + 20)[0]; vs, va, rs, ro = struct.unpack_from('<4I', b, sec + 8); A = 0x140012510
assert b[sec:sec + 5] == b'.text' and (vs, va, rs, ro) == (0x11510, 0x1000, 0x11600, 0x400) and len(c) <= rs - vs and not any(b[off(A):0x400 + rs])
dv, da = struct.unpack_from('<2I', b, sec + 80 + 8); assert 0x140000000 + da + dv == 0x140032b38      # .data ends before POS, same page
b[off(A):off(A) + len(c)] = c; struct.pack_into('<I', b, sec + 8, vs + len(c)); struct.pack_into('<I', b, sec + 80 + 8, dv + 16)
for a, old, t in ((0x140007848, bl(0x140007848, 0x140007f88), S), (0x1400080f8, bl(0x1400080f8, 0x14000a7b8), T), (0x1400059a0, 0xf9419e68, P)):
    v = struct.unpack_from('<I', b, off(a))[0]; assert v == old, (hex(a), hex(v)); struct.pack_into('<I', b, off(a), bl(a, t))
struct.pack_into('<I', b, opt + 64, 0); s = 0; d = bytes(b) + b'\0' * (len(b) & 1)
for (w,) in struct.iter_unpack('<H', d): s += w
while s >> 16: s = (s & 0xffff) + (s >> 16)
struct.pack_into('<I', b, opt + 64, s + len(b)); open(sys.argv[6], 'xb').write(b)
