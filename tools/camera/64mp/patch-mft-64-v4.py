#!/usr/bin/env python3
"""QcDeviceMFT7280.dll 5f1f011f (nolossy + GC5035) -> 64 MP trial v4 (26.12.2026: + remosaic of the photo frame).
- 0x180619810..0x180619b30: unused built-in library "imx586" -> mft64.bin (mft64-v4.s + remo64.c);
- 0x1805b5cac IFENode::FetchSensorInfo -> bl bin64;  0x18014d518 raw buffer pool -> bl cnt64;  0x180149700 ConfigureBPSDevice -> b fmt64 (as in v3);
- 0x1804d1f30, 0x1804d1f88 BPSNode::SetDependencies: ldr w8,[x10,#0x18] -> bl dep64 (wait for the raw frame, 64 MP only);
- 0x1804cd144 BPSNode::ExecuteProcessRequest: ldr x19,[x9,#0x10] -> bl remo64 (remosaic before the packet is sent).
CapturePipe::ProcessRDI is no longer changed.
usage: patch-mft-64-v4.py <in dll> <mft64.bin> <nm output file> <out dll>"""
import sys, struct, hashlib
b = bytearray(open(sys.argv[1], 'rb').read()); c = open(sys.argv[2], 'rb').read()
y = {l.split()[2]: int(l.split()[0], 16) for l in open(sys.argv[3]) if len(l.split()) == 3}
assert hashlib.sha256(b).hexdigest().startswith('5f1f011f') and len(c) == 0x320
B = 0x180000000; off = lambda va: va - B - 0x1000 + 0x400
ins = lambda va: struct.unpack_from('<I', b, off(va))[0]
def bl(va, to): return 0x94000000 | (((to - va) >> 2) & 0x3ffffff)
A = 0x180619810
assert ins(A) == 0xd503237f and ins(A + 0x320) == 0xd503237f
places = [(0x1805b5cac, 0xf8776a6b, 'bin64'), (0x18014d518, 0xd2800213, 'cnt64'), (0x180149700, 0x52800188, 'fmt64'),
          (0x1804d1f30, 0xb9401948, 'dep64'), (0x1804d1f88, 0xb9401948, 'dep64'), (0x1804cd144, 0xf9400933, 'remo64')]
pe = struct.unpack_from('<I', b, 0x3c)[0]
q = 0x1050200; end = q + 0x11028; n = 0
while q < end:
    pg, sz = struct.unpack_from('<II', b, q)
    if not sz: break
    for k in range(8, sz, 2):
        e = struct.unpack_from('<H', b, q + k)[0]
        if e >> 12:
            n += 1; r = B + pg + (e & 0xfff); assert not A - 8 < r < A + 0x320 and all(not p[0] - 8 < r < p[0] + 4 for p in places)
    q += sz
b[off(A):off(A) + 0x320] = c
for va, old, name in places:
    to = y[name]; assert ins(va) == old and A <= to < A + 0x320, hex(va)
    struct.pack_into('<I', b, off(va), bl(va, to) & (0x7fffffff if name == 'fmt64' else 0xffffffff))
struct.pack_into('<I', b, pe + 24 + 64, 0); s = 0; d = bytes(b) + b'\0' * (len(b) & 1)
for (w,) in struct.iter_unpack('<H', d): s += w
while s >> 16: s = (s & 0xffff) + (s >> 16)
struct.pack_into('<I', b, pe + 24 + 64, s + len(b))
open(sys.argv[4], 'xb').write(b); print('relocs checked', n, hashlib.sha256(b).hexdigest())
