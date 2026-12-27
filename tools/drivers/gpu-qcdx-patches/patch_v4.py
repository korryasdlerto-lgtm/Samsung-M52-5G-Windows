#!/usr/bin/env python3
r"""M52: qcdxkm7280.sys v3 -> v4. Patch 6: GetPossibleBrightness (+0x301a40) uses 100 backlight steps
instead of [obj+0x2C] (=1, the UEFI panel XML has no BacklightSteps) -> Windows gets levels 0..100, not {0,100}.
  RVA 0x301af8  ldr w9,[x8,#0x2C]  -> mov w9,#100
  RVA 0x301bc4  ldr w10,[x8,#0x2C] -> mov w10,#100
Verified live 08.12.2026 (WinDbg bright99: forced level 20 dims the panel)."""
import hashlib, struct, sys
src, dst = sys.argv[1:3]
d = bytearray(open(src, 'rb').read())
assert hashlib.sha256(d).hexdigest().startswith('73e5bb2149563f09'), 'unexpected input (need v3 unsigned)'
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
P = [(0x301af8, '092d40b9', '890c8052', 'ldr w9,[x8,#0x2C] -> mov w9,#100'),
     (0x301bc4, '0a2d40b9', '8a0c8052', 'ldr w10,[x8,#0x2C] -> mov w10,#100')]
for rva, old, new, txt in P:
    o = off(rva)
    assert d[o:o + 4].hex() == old, (hex(rva), d[o:o + 4].hex())
    d[o:o + 4] = bytes.fromhex(new)
    print('RVA %#08x file %#08x  %s -> %s  %s' % (rva, o, old, new, txt))
open(dst, 'wb').write(d)
print('written', dst, hashlib.sha256(d).hexdigest())
