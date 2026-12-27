#!/usr/bin/env python3
"""QcWICEncoder7280.dll: allow thumbnails of images wider than 8191 pixels (9248x6936).
jpege_engine_hybrid_check_start_param, 0x18000ea9c: mov w9,#0x1fff -> mov w9,#0x3fff
usage: patch-jpeg-64.py <original dll> <new file>"""
import sys, struct, hashlib
SRC = '3cba19eb8469c6f9'
b = bytearray(open(sys.argv[1], 'rb').read())
if not hashlib.sha256(b).hexdigest().startswith(SRC): sys.exit('wrong source file')
p = struct.unpack_from('<I', b, 60)[0]; o = 0xea9c - 0x1000 + 0x400
if struct.unpack_from('<I', b, o)[0] != 0x5283ffe9: sys.exit('unexpected code')
struct.pack_into('<I', b, o, 0x5287ffe9)
so, sz = struct.unpack_from('<II', b, p + 24 + 112 + 32)          # drop the old signature
struct.pack_into('<II', b, p + 24 + 112 + 32, 0, 0); del b[so:]
struct.pack_into('<I', b, p + 88, 0); s = 0                        # PE checksum
for i in range(0, len(b) + len(b) % 2, 2): s += int.from_bytes(b[i:i + 2], 'little'); s = (s & 0xffff) + (s >> 16)
struct.pack_into('<I', b, p + 88, s + len(b))
with open(sys.argv[2], 'xb') as f: f.write(b)
print(hashlib.sha256(b).hexdigest()[:16], len(b))
