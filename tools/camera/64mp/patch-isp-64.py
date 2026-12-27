#!/usr/bin/env python3
"""qccamisp7280.sys (UBWC8, 99ebaeb3) + CSID quad-CFA binning on the IPP path.
Function 0x14001e008 programs CSID IPP; IPP_CFG0 (+0x200) never gets bit 2 (horizontal_bin_en) and bit 30 (quad_cfa_bin_en), although the CSID of
SC7280 has them (Linux cam_ife_csid175_200.h). New: both bits are set when the end pixel of the crop (config +0x2e) is 4656 or more:
only a full 9248 frame, also when CamX splits it between two IFEs (left half ends near 4700). All other modes write exactly the same register values, in the same order.
Room: the compiler reads the register base [x19,#0x188] again before every write; the base is constant, so 6 of these loads go.
usage: patch-isp-64.py <in sys> <out sys>"""
import sys, struct, hashlib
b = bytearray(open(sys.argv[1], 'rb').read()); assert hashlib.sha256(b).hexdigest().startswith('99ebaeb3')
pe = struct.unpack_from('<I', b, 0x3c)[0]; no = pe + 24 + struct.unpack_from('<H', b, pe + 20)[0]
sec = [struct.unpack_from('<8s4I', b, no + 40 * i) for i in range(struct.unpack_from('<H', b, pe + 6)[0])]
def off(va):
    r = va - 0x140000000
    for n, vs, rva, rs, ro in sec:
        if rva <= r < rva + min(vs, rs): return ro + r - rva
    raise SystemExit(hex(va))
# old code 0x14001e090..0x14001e0bc: 6 x (ldr base; str value)
old1 = [0xf940c668, 0xb902151f, 0xf940c669, 0xb902192b, 0xf940c668, 0xb902251f, 0xf940c669, 0xb902292b, 0xf940c668, 0xb9022d1f, 0xf940c669, 0xb902312b]
new1 = [0xf940c66e,              # ldr  x14, [x19, #0x188]    register base
        0xb90215df,              # str  wzr, [x14, #0x214]
        0xb90219cb,              # str  w11, [x14, #0x218]
        0xb90225df,              # str  wzr, [x14, #0x224]
        0xb90229cb,              # str  w11, [x14, #0x228]
        0xb9022ddf,              # str  wzr, [x14, #0x22c]
        0xb90231cb,              # str  w11, [x14, #0x230]
        0x79405e8d,              # ldrh w13, [x20, #0x2e]     end pixel
        0x5282460f,              # mov  w15, #4656            all current modes are at most 4624 wide (end pixel 4623)
        0x6b0f01bf,              # cmp  w13, w15
        0x1a9f37ed,              # cset w13, hs
        0x2a0d71ad]              # orr  w13, w13, w13, lsl #28
# old code 0x14001e148..0x14001e150: ldr x8,[x19,#0x188]; orr w10,w10,w9,lsl #5; str w10,[x8,#0x200]
old2 = [0xf940c668, 0x2a09154a, 0xb902010a]
new2 = [0x2a0d094a,              # orr  w10, w10, w13, lsl #2   bits 2 and 30
        0x2a09154a,              # orr  w10, w10, w9, lsl #5
        0xb90201ca]              # str  w10, [x14, #0x200]
for va, old, new in ((0x14001e090, old1, new1), (0x14001e148, old2, new2)):
    o = off(va); n = len(old); assert list(struct.unpack_from('<%dI' % n, b, o)) == old, [hex(x) for x in struct.unpack_from('<%dI' % n, b, o)]
    struct.pack_into('<%dI' % n, b, o, *new)
# drop the old signature, new checksum
dd = pe + 24 + 112 + 8 * 4; so, sz = struct.unpack_from('<2I', b, dd)
if so: assert so + sz == len(b); b = b[:so]; struct.pack_into('<2I', b, dd, 0, 0)
struct.pack_into('<I', b, pe + 24 + 64, 0); s = 0; d = bytes(b) + b'\0' * (len(b) & 1)
for (w,) in struct.iter_unpack('<H', d): s += w
while s >> 16: s = (s & 0xffff) + (s >> 16)
struct.pack_into('<I', b, pe + 24 + 64, s + len(b)); open(sys.argv[2], 'xb').write(b); print(hashlib.sha256(b).hexdigest())
