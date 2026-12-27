#!/usr/bin/env python3
"""qccamavs7280.sys: the third slot (AUX) becomes a normal colour camera. Only data in .rdata is changed, the pointers stay in the same places,
so the relocation table stays valid.
1) filter descriptor AUX (RVA 0x2d1c0): categories 1 {SENSOR_CAMERA} -> 3 {VIDEO_CAMERA, VIDEO, CAPTURE}, the list of the rear and front cameras
2) format methods of CCaptureFilter_AUX (RVA 0x2f2b8, 4 pointers) -> the methods of CCaptureFilter_RFC (RVA 0x2f0e0)
usage: patch-avs-aux.py <qccamavs7280.sys> <out>"""
import sys, struct, hashlib, os
b = bytearray(open(sys.argv[1], 'rb').read()); assert not os.path.exists(sys.argv[2])
pe = struct.unpack_from('<I', b, 60)[0]; n = struct.unpack_from('<H', b, pe + 6)[0]; t = pe + 24 + struct.unpack_from('<H', b, pe + 20)[0]
base = struct.unpack_from('<Q', b, pe + 48)[0]
def off(r):
    for i in range(n):
        vs, va, rs, ro = struct.unpack_from('<4I', b, t + 40 * i + 8)
        if va <= r < va + rs: return ro + r - va
    raise SystemExit('rva')
q = lambda r: struct.unpack_from('<Q', b, off(r))[0] - base
def setq(r, v): struct.pack_into('<Q', b, off(r), v + base)
d = 0x2d1c0; cnt = lambda r: struct.unpack_from('<I', b, off(r))[0]
assert q(d + 16 + 8) == 0x2fd70 and cnt(d + 0x30) == 1 and q(d + 0x38) == 0x2dd58          # AUX: reference GUID, 1 category
assert q(0x2d9c0 + 0x38) == 0x2d940 and cnt(0x2d9c0 + 0x30) == 3                            # rear: 3 categories
struct.pack_into('<I', b, off(d + 0x30), 3); setq(d + 0x38, 0x2d940)
old = (0x76380, 0x76440, 0x763e0, 0x764a0); new = (0x759d0, 0x75c50, 0x75b10, 0x75d80)
for i in range(4):
    assert q(0x2f2b8 + 8 * i) == old[i] and q(0x2f0e0 + 8 * i) == new[i]; setq(0x2f2b8 + 8 * i, new[i])
open(sys.argv[2], 'xb').write(b)
