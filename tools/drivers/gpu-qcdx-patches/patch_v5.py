#!/usr/bin/env python3
r"""M52: qcdxkm7280.sys v4 -> v5. Patch 7: DCS backlight (default path in +0xf96a8, used when ACPI BLCP is absent)
sent a DCS short write 15 51 XX (8 bit); S6E3HAB needs 11 bit in 2 bytes -> brightness "waves".
New: DCS long write 39 51 HI LO, value = ratio*2037 + 10.5 (10..2047, like Linux; never fully dark).
Verified live 08.12.2026 (WinDbg bright104)."""
import hashlib, struct, sys
src, dst = sys.argv[1:3]
d = bytearray(open(src, 'rb').read())
assert hashlib.sha256(d).hexdigest().startswith('e6c4189bd7520173'), 'unexpected input (need v4 unsigned)'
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
P = [(0xf981c, 0x528002a8, 0x52800728, 'mov w8,#0x15 -> mov w8,#0x39 (DCS long write)'),
     (0xf9828, 0x1e2c1010, 0x1e24b010, 'fmov s16,#0.5 -> fmov s16,#10.5 (min 10)'),
     (0xf9850, 0xb900093f, 0x1e39022c, 'str wzr,[x9,#8] -> fcvtzu w12,s17'),
     (0xf985c, 0x7900193f, 0x5280ffed, 'strh wzr,[x9,#0xc] -> mov w13,#0x7ff'),
     (0xf986c, 0x52800044, 0x52800064, 'mov w4,#2 -> mov w4,#3'),
     (0xf9884, 0x52801fea, 0x1a8d318c, 'mov w10,#0xff -> csel w12,w12,w13,lo'),
     (0xf988c, 0x1e390228, 0x53087d88, 'fcvtzu w8,s17 -> lsr w8,w12,#8'),
     (0xf9890, 0x53001d09, 0x39008fec, 'uxtb w9,w8 -> strb w12,[sp,#0x23]'),
     (0xf9894, 0x1a8a3128, 0xd503201f, 'csel w8,w9,w10,lo -> nop'),
     (0xf98f8, 0x437f0000, 0x44fea000, 'literal 255.0 -> 2037.0')]
for rva, old, new, txt in P:
    o = off(rva)
    cur = struct.unpack_from('<I', d, o)[0]
    assert cur == old, (hex(rva), hex(cur))
    struct.pack_into('<I', d, o, new)
    print('RVA %#08x file %#08x  %08x -> %08x  %s' % (rva, o, old, new, txt))
open(dst, 'wb').write(d)
print('written', dst, hashlib.sha256(d).hexdigest())
