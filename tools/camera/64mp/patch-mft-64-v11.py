#!/usr/bin/env python3
"""QcDeviceMFT7280-64mp-v10.dll f5f19a44 -> v11 (26.12.2026): white balance learns about the flash.
CAWBIOUtil::RetrieveFlashInfo gave up because FlashMode (0x40002) is never published on Windows. It is only used for "torch mode" (value 2):
0x180534a98 cbz x9, fail -> mov w8, wzr;  0x180534a9c ldr w8, [x9] -> nop.
usage: patch-mft-64-v11.py <v10 dll> <out dll>"""
import sys, struct, hashlib
b = bytearray(open(sys.argv[1], 'rb').read())
assert hashlib.sha256(b).hexdigest().startswith('f5f19a44')
pe = struct.unpack_from('<I', b, 0x3c)[0]; sec = pe + 24 + 112 + 32
so, sl = struct.unpack_from('<II', b, sec)
assert so and so + sl == len(b); del b[so:]; struct.pack_into('<II', b, sec, 0, 0)
o = 0x534a98 - 0x1000 + 0x400
cbz = 0xb4000009 | ((0x534d68 - 0x534a98) >> 2) << 5
assert struct.unpack_from('<II', b, o) == (cbz, 0xb9400128)
struct.pack_into('<II', b, o, 0x2a1f03e8, 0xd503201f)
struct.pack_into('<I', b, pe + 24 + 64, 0); s = 0; d = bytes(b) + b'\0' * (len(b) & 1)
for (w,) in struct.iter_unpack('<H', d): s += w
while s >> 16: s = (s & 0xffff) + (s >> 16)
struct.pack_into('<I', b, pe + 24 + 64, s + len(b))
open(sys.argv[2], 'xb').write(b)
