#!/usr/bin/env python3
"""qccamavs7280-aux-front8.sys: cap of 1 buffer for pools with buffers >= 64 MiB (see avs64-v2.s; v2 also hooks the second COutPort::Config, which the develop output uses).
usage: patch-avs-64-v2.py <in> <avs64.bin> <offset of avs_pre> <offset of avs_cfg2> <out>"""
import sys, struct, os, hashlib
b = bytearray(open(sys.argv[1], 'rb').read()); c = open(sys.argv[2], 'rb').read(); pre, cfg2 = int(sys.argv[3], 16), int(sys.argv[4], 16); assert not os.path.exists(sys.argv[5])
assert hashlib.sha256(b).hexdigest().startswith('bb5c610a')
B, VA, RO, VS, RS = 0x140000000, 0x74000, 0x47800, 0x29044, 0x29200; CAVE = 0x14009d050
off = lambda v: v - B - VA + RO
def br(a, t): return struct.pack('<I', 0x14000000 | (((t - a) >> 2) & 0x3ffffff))
o = off(CAVE); assert not any(b[off(B + VA + VS):RO + RS]) and o + len(c) <= RO + RS; b[o:o + len(c)] = c
for a, old, t in ((0x14008ad18, 0x29004ffa, CAVE), (0x14008a7c8, 0xd3407c37, CAVE + pre), (0x14008b150, 0x290057f8, CAVE + cfg2)):
    assert struct.unpack_from('<I', b, off(a))[0] == old, hex(struct.unpack_from('<I', b, off(a))[0]); b[off(a):off(a) + 4] = br(a, t)
p = struct.unpack_from('<I', b, 0x3c)[0]; s = p + 24 + struct.unpack_from('<H', b, p + 20)[0]
while b[s:s + 8].rstrip(b'\0') != b'PAGE': s += 40
assert struct.unpack_from('<I', b, s + 8)[0] == VS; struct.pack_into('<I', b, s + 8, CAVE - B - VA + len(c))
# cut the old signature, it is replaced when signing
q = p + 24 + 112 + 8 * 4; so, sz = struct.unpack_from('<II', b, q)
if so: assert so + sz == len(b); del b[so:]; struct.pack_into('<II', b, q, 0, 0)
struct.pack_into('<I', b, p + 0x58, 0); x = bytes(b) + (b'\0' if len(b) & 1 else b'')
s = sum(struct.unpack(f'<{len(x)//2}H', x))
while s >> 16: s = (s & 0xffff) + (s >> 16)
struct.pack_into('<I', b, p + 0x58, s + len(b)); open(sys.argv[5], 'xb').write(b)
