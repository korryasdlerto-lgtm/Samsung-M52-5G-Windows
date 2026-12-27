#!/usr/bin/env python3
"""M52 DSDT v9 (camera): Windows does not enumerate \\_SB.CAMP (QCOM0A32, camera platform) because its _DEP lists
\\_SB.PML0 (QCOM0AD3, _STA = 0, never present) and \\_SB.NSP0 (QCOM0AB0, compute DSP, fails to start on M52:
CM_PROB_FAILED_POST_START). All other camera devices depend on CAMP (MPCS, JPGE, VFE0, FLSH) or MPCS (CAMS, CAMF, CAMI).
Change: in the _DEP package of CAMP only, the names PML0 -> PEP0 and NSP0 -> PMIC (same length, so no PkgLength
changes; a dependency listed twice is harmless). Only the checksum is updated. Nothing else in the table changes.
usage: make-dsdt-cam.py <in.aml> <out.aml>"""
import sys, os
src, dst = sys.argv[1:3]
if os.path.exists(dst): sys.exit('exists: ' + dst)
d = bytearray(open(src, 'rb').read())
assert sum(d) & 0xFF == 0 and int.from_bytes(d[4:8], 'little') == len(d)
# Device (CAMP): ExtOp 0x5B 0x82, PkgLength, NameSeg "CAMP"
dev = [k for k in range(len(d) - 4) if d[k] == 0x5B and d[k + 1] == 0x82 and d.find(b'CAMP', k + 2, k + 8) > 0]
assert len(dev) == 1, dev
p = d.find(b'_DEP', dev[0], dev[0] + 64)
assert p > 0
end = d.find(b'_HID', p)
assert 0 < end - p < 80, end - p
seg = bytes(d[p:end])
want = [b'\\\x2e_SB_PEP0', b'\\\x2e_SB_PMIC', b'\\\x2e_SB_PML0', b'\\\x2e_SB_ARPC', b'\\\x2e_SB_NSP0']
for w in want: assert seg.count(w) == 1, w
a = p + seg.index(b'\\\x2e_SB_PML0') + 6; d[a:a + 4] = b'PEP0'
b = p + seg.index(b'\\\x2e_SB_NSP0') + 6; d[b:b + 4] = b'PMIC'
d[9] = 0; d[9] = (-sum(d)) & 0xFF
assert sum(d) & 0xFF == 0
open(dst, 'wb').write(d)
print('CAMP _DEP at', hex(p), 'PML0->PEP0 at', hex(a), 'NSP0->PMIC at', hex(b), 'checksum', hex(d[9]))
