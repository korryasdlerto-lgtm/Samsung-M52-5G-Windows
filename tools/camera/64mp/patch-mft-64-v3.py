#!/usr/bin/env python3
"""QcDeviceMFT7280.dll 5f1f011f (nolossy + GC5035) -> 64 MP trial. Five places (v3, 25.12.2026: + develop output without compression):
- 0x180619810..0x180619b30: unused built-in library "imx586" -> mft64.bin (see mft64.s);
- 0x1805b5cac (IFENode::FetchSensorInfo): ldr x11,[x19,x23] -> bl bin64 (it does the same load and sets the CSID binning flag);
- 0x18015c758 (CapturePipe::ProcessRDI): the log call "ProcessRDI , requestId" -> bl raw64 (writes one raw 64 MP frame).
- 0x18014d518 (raw buffer pool): mov x19,#16 -> bl cnt64 (6 buffers for the 64 MP frame).
- 0x180149700 (CapturePipe::ConfigureBPSDevice): mov w8,#12 -> b fmt64 (format 22 = P010 for the 64 MP frame, 12 as before for others).
usage: patch-mft-64-v3.py <in dll> <mft64.bin> <bin64 va> <raw64 va> <cnt64 va> <fmt64 va> <out dll>"""
import sys, struct, hashlib
b = bytearray(open(sys.argv[1], 'rb').read()); c = open(sys.argv[2], 'rb').read(); bin64, raw64, cnt64, fmt64 = (int(x, 16) for x in sys.argv[3:7])
assert hashlib.sha256(b).hexdigest().startswith('5f1f011f') and len(c) == 0x320
B = 0x180000000; off = lambda va: va - B - 0x1000 + 0x400
ins = lambda va: struct.unpack_from('<I', b, off(va))[0]
def bl(va, to): d = (to - va) >> 2; return 0x94000000 | (d & 0x3ffffff)
A = 0x180619810
assert ins(A) == 0xd503237f and ins(A + 0x320) == 0xd503237f                     # both functions start with pacibsp
places = [(0x1805b5cac, 0xf8776a6b, bin64), (0x18015c758, bl(0x18015c758, 0x18000d528), raw64), (0x18014d518, 0xd2800213, cnt64), (0x180149700, 0x52800188, fmt64)]
pe = struct.unpack_from('<I', b, 0x3c)[0]
q = 0x1050200; end = q + 0x11028; n = 0                                          # .reloc: nothing inside the changed bytes
while q < end:
    pg, sz = struct.unpack_from('<II', b, q)
    if not sz: break
    for k in range(8, sz, 2):
        e = struct.unpack_from('<H', b, q + k)[0]
        if e >> 12:
            n += 1; r = B + pg + (e & 0xfff); assert not A - 8 < r < A + 0x320 and all(not p[0] - 8 < r < p[0] + 4 for p in places)
    q += sz
b[off(A):off(A) + 0x320] = c
for va, old, to in places:
    assert ins(va) == old and A <= to < A + 0x320, hex(va); struct.pack_into('<I', b, off(va), bl(va, to) & (0x7fffffff if to == fmt64 else 0xffffffff))   # fmt64: b, not bl
struct.pack_into('<I', b, pe + 24 + 64, 0); s = 0; d = bytes(b) + b'\0' * (len(b) & 1)
for (w,) in struct.iter_unpack('<H', d): s += w
while s >> 16: s = (s & 0xffff) + (s >> 16)
struct.pack_into('<I', b, pe + 24 + 64, s + len(b))
open(sys.argv[7], 'xb').write(b); print('relocs checked', n, hashlib.sha256(b).hexdigest())
