#!/usr/bin/env python3
"""QcDeviceMFT7280.dll 5f1f011f (nolossy + GC5035) -> 64 MP trial v8 (26.12.2026: the photo job waits for the raw frame, which the kernel driver has already sorted; lens shading sizes).
- 0x180619810..0x18061a600: unused built-in library "imx586" -> mft64.bin (mft64-v7.s + remo64-v5.c); thread entry 0x180619b30 is in the guard table;
- bin64, cnt64, fmt64, rdi64: same places as in v5 (remo64 is gone);
- 0x1804cd898 BPSNode::ExecuteProcessRequest: bl CSLSubmit -> bl sub64 (64 MP photo: sent by our thread after the frame);
- 0x1804d18a0 BPSNode::UpdateSensorDataInTriggerData: ldr w15,[x19,#0x900] -> bl full64 (full size 9248x6936 for the 64 MP photo);
- 0x1805a3be0 IFENode::UpdateSensorModeData: mov w8,#2 -> mov w8,#1: scale of the lens shading table when the CSID bins 2x2 (only our 64 MP mode uses that);
usage: patch-mft-64-v8.py <in dll> <mft64.bin> <nm output file> <out dll>"""
import sys, struct, hashlib
b = bytearray(open(sys.argv[1], 'rb').read()); c = open(sys.argv[2], 'rb').read()
y = {l.split()[2]: int(l.split()[0], 16) for l in open(sys.argv[3]) if len(l.split()) == 3}
assert hashlib.sha256(b).hexdigest().startswith('5f1f011f') and len(c) == 0xdf0
B = 0x180000000; off = lambda va: va - B - 0x1000 + 0x400
ins = lambda va: struct.unpack_from('<I', b, off(va))[0]
def bl(va, to): return 0x94000000 | (((to - va) >> 2) & 0x3ffffff)
A = 0x180619810
assert ins(A) == 0xd503237f and ins(A + 0x320) == 0xd503237f and y["thr"] == A + 0x320
places = [(0x1805b5cac, 0xf8776a6b, 'bin64'), (0x18014d518, 0xd2800213, 'cnt64'), (0x180149700, 0x52800188, 'fmt64'),
          (0x18015c758, bl(0x18015c758, 0x18000d528), 'rdi64'),
          (0x1804cd898, bl(0x1804cd898, 0x1800a23f0), 'sub64'), (0x1804d18a0, 0xb940026f | (0x900 >> 2) << 10, 'full64')]
pe = struct.unpack_from('<I', b, 0x3c)[0]
q = 0x1050200; end = q + 0x11028; n = 0
while q < end:
    pg, sz = struct.unpack_from('<II', b, q)
    if not sz: break
    for k in range(8, sz, 2):
        e = struct.unpack_from('<H', b, q + k)[0]
        if e >> 12:
            n += 1; r = B + pg + (e & 0xfff); assert not A - 8 < r < A + 0xdf0 and all(not p[0] - 8 < r < p[0] + 4 for p in places)
    q += sz
b[off(A):off(A) + 0xdf0] = c
for va, old, name in places:
    to = y[name]; assert ins(va) == old and A <= to < A + 0xdf0, hex(va)
    struct.pack_into('<I', b, off(va), bl(va, to) & (0x7fffffff if name == 'fmt64' else 0xffffffff))
assert ins(0x1805a3be0) == 0x52800048; struct.pack_into('<I', b, off(0x1805a3be0), 0x52800028)
struct.pack_into('<I', b, pe + 24 + 64, 0); s = 0; d = bytes(b) + b'\0' * (len(b) & 1)
for (w,) in struct.iter_unpack('<H', d): s += w
while s >> 16: s = (s & 0xffff) + (s >> 16)
struct.pack_into('<I', b, pe + 24 + 64, s + len(b))
open(sys.argv[4], 'xb').write(b); print('relocs checked', n, hashlib.sha256(b).hexdigest())
