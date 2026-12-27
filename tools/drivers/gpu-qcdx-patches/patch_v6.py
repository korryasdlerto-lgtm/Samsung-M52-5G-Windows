#!/usr/bin/env python3
r"""M52: qcdxkm7280.sys v5 -> v6. Patch 8: 120 Hz.
The UEFI panel XML has <DSIRefreshRate>0x3C0000</DSIRefreshRate> (60.0). The generic hex-value parser
(+0xf2580..+0xf2684) stores the parsed value at [sp+0x10] (+0xf265c) and memcpy's it to the tag's storage.
Patch: +0xf265c branches to a code cave at the end of .text (RVA 0x17a9a0) which replaces 0x3C0000 with
0x780000 (120.0), stores it and branches back to +0xf2660. 0x3C0000 occurs only in DSIRefreshRate in this XML.
.text VirtualSize 0x178990 -> 0x178a00 so the cave (raw bytes, inside SizeOfRawData) is mapped.
Verified live 08.12.2026 (WinDbg boot114: DSIRefreshRate 0x3c0000 -> 0x780000, Windows offers 120 Hz)."""
import hashlib, struct, sys
src, dst = sys.argv[1:3]
d = bytearray(open(src, 'rb').read())
assert hashlib.sha256(d).hexdigest().startswith('1c7f53e7de868aaa'), 'unexpected input (need v5 unsigned)'
pe = struct.unpack_from('<I', d, 0x3c)[0]
nsec = struct.unpack_from('<H', d, pe + 6)[0]; opt = struct.unpack_from('<H', d, pe + 20)[0]
secs = []
for i in range(nsec):
    o = pe + 24 + opt + 40 * i
    nm = d[o:o + 8].rstrip(b'\0').decode()
    vs, va, rs, rp = struct.unpack_from('<IIII', d, o + 8)
    secs.append((nm, o, va, vs, rs, rp))
txt = [s for s in secs if s[0] == '.text'][0]
assert txt[3] == 0x178990 and txt[4] == 0x178a00
struct.pack_into('<I', d, txt[1] + 8, 0x178a00)
print('.text VirtualSize 0x178990 -> 0x178a00')
def off(rva):
    for nm, o, va, vs, rs, rp in secs:
        if va <= rva < va + max(vs, rs):
            return rp + rva - va
    raise ValueError(hex(rva))
def b(frm, to):
    return 0x14000000 | (((to - frm) >> 2) & 0x3ffffff)
CAVE = 0x17a9a0
cave = [0x52a00789,              # movz w9,#0x3c,lsl#16
        0x6b0901df,              # cmp  w14,w9
        0x54000041,              # b.ne +8
        0x52a00f0e,              # movz w14,#0x78,lsl#16
        0xb90013ee,              # str  w14,[sp,#0x10]
        b(CAVE + 20, 0xf2660)]   # b    +0xf2660
co = off(CAVE)
assert d[co:co + 4 * len(cave)] == bytes(4 * len(cave)), 'cave not empty'
for k, w in enumerate(cave):
    struct.pack_into('<I', d, co + 4 * k, w)
o = off(0xf265c)
assert struct.unpack_from('<I', d, o)[0] == 0xb90013ee   # str w14,[sp,#0x10]
struct.pack_into('<I', d, o, b(0xf265c, CAVE))
print('RVA 0x0f265c str w14,[sp,#0x10] -> b 0x17a9a0; cave at RVA 0x17a9a0 file %#x' % co)
open(dst, 'wb').write(d)
print('written', dst, hashlib.sha256(d).hexdigest())
