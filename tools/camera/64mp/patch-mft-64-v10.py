#!/usr/bin/env python3
"""QcDeviceMFT7280-64mp-v9.dll 6153c5b5 -> v10 (26.12.2026): flash photo no longer black.
Use case table 0x18012e578 of CaptureDevice::ConfigureUseCase, entry of use case 4 (HQ_STILL): capture intent 1 (preview) instead of 2 (snapshot).
The snapshot intent is then set only after PhotoTrigger, by CapturePipe::ProcessStats, so the preflash is always measured first.
usage: patch-mft-64-v10.py <v9 dll> <out dll>"""
import sys, struct, hashlib
b = bytearray(open(sys.argv[1], 'rb').read())
assert hashlib.sha256(b).hexdigest().startswith('6153c5b5')
pe = struct.unpack_from('<I', b, 0x3c)[0]
sec = pe + 24 + 112 + 32
so, sl = struct.unpack_from('<II', b, sec)       # the signature is at the end of the file: drop it, sign the result again
if so: assert so + sl == len(b); del b[so:]; struct.pack_into('<II', b, sec, 0, 0)
o = 0x12e578 - 0x1000 + 0x400
assert b[o:o + 15].hex() == 'd6ccd6ced6ccd6d4d6d6d4d6d6d6d6'
b[o + 3] = 0xd6                                   # 0x18012e4b0 -> 0x18012e4d0
struct.pack_into('<I', b, pe + 24 + 64, 0); s = 0; d = bytes(b) + b'\0' * (len(b) & 1)
for (w,) in struct.iter_unpack('<H', d): s += w
while s >> 16: s = (s & 0xffff) + (s >> 16)
struct.pack_into('<I', b, pe + 24 + 64, s + len(b))
open(sys.argv[2], 'xb').write(b); print(hashlib.sha256(b).hexdigest())
