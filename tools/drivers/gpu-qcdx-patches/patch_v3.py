#!/usr/bin/env python3
r"""M52: qcdxkm7280.sys v1 (patches 1-3, unsigned) -> v3 (patches 4 and 5). Written from the WinDbg reports of 07-08.12.2026;
the output is byte-identical to the unsigned v3 that was then signed and installed.
  4. RVA 0x1112c8/cc : the DSC factor of this board's table is stored x1000, but the fps calculation does not scale the width
                       (1080/3000 = 0 -> 302 fps -> MDP clock 782 MHz, limit 380). width * 1000 replaces the divide-by-zero check.
  5. RVA 0x1269f4..fc: the DSI line width (CMD_MDP_STREAM0_TOTAL) ignores widebus (48 bit per clock): 360 -> 180.
                       Always divides by 2, so it only suits a DSC + widebus panel such as this one."""
import hashlib, struct, sys
src, dst = sys.argv[1:3]
d = bytearray(open(src, 'rb').read())
assert hashlib.sha256(d).hexdigest().startswith('732de04127f339fa'), 'unexpected input (need v1 unsigned)'
pe = struct.unpack_from('<I', d, 0x3c)[0]
nsec = struct.unpack_from('<H', d, pe + 6)[0]; opt = struct.unpack_from('<H', d, pe + 20)[0]
secs = []
for i in range(nsec):
    o = pe + 24 + opt + 40 * i
    vs, va, rs, rp = struct.unpack_from('<IIII', d, o + 8)
    secs.append((va, max(vs, rs), rp))
def off(rva):
    for va, sz, rp in secs:
        if va <= rva < va + sz:
            return rp + rva - va
    raise ValueError(hex(rva))
P = [(0x1112c8, '48000035', '0b7d8052', 'cbnz w8,+8 -> mov w11,#1000'),
     (0x1112cc, '80003ed4', '8c7d0b1b', 'brk #0xf004 -> mul w12,w12,w11'),
     (0x1269f4, '2b41082a', '297d0153', 'orr w11,w9,w8,lsl#16 -> lsr w9,w9,#1'),
     (0x1269f8, 'a8020c8b', '2b41082a', 'add x8,x21,x12 -> orr w11,w9,w8,lsl#16'),
     (0x1269fc, '09514291', '49514291', 'add x9,x8,#0x94,lsl#12 -> add x9,x10,#0x94,lsl#12')]
for rva, old, new, txt in P:
    o = off(rva)
    assert d[o:o + 4].hex() == old, (hex(rva), d[o:o + 4].hex())
    d[o:o + 4] = bytes.fromhex(new)
    print('RVA %#08x file %#08x  %s -> %s  %s' % (rva, o, old, new, txt))
# drop the old (now invalid) signature: certificate table at the end of the file + its data directory entry
sd = pe + 24 + 112 + 4 * 8
co, cs = struct.unpack_from('<II', d, sd)
assert co and co + cs == len(d), 'certificate table is not at the end'
del d[co:]
struct.pack_into('<II', d, sd, 0, 0)
open(dst, 'wb').write(d)
print('written', dst, hashlib.sha256(d).hexdigest())
