#!/usr/bin/env python3
r"""M52: patch qcdxkm7280.sys (A52s pkg 30.0.4056.4400, re-signed 03.12.2026, sha256 3faa4014...) with the three
fixes found in WinDbg (REPORT-GPU-WINDBG-05-06DEC.txt, traces 17, 26, 28). The output must be signed again (signtool).
  1. RVA 0xaf598  csel w12,w9,w12,hi  -> nop   : no DSC width limit capC (=0 on M52 -> width 0 -> blinking loop);
                                                  w12 = min(capA, capB) = 0x1000; w12 is only used by the check at 0xaf640.
  2. RVA 0x1280b4 add w8,w21,w21,lsl#2 -> mov w8,#0 : DSI state machine checks every request against row 0 of the 5x5
                                                  table ("frame done" 1->0 never comes); same as the trace-26 workaround.
  3. RVA 0x1241ec cbz w0,+0xc -> b +0xc         : power op 0x11 ignores the result of DSI sub-command 4 (not implemented
                                                  in this driver, returns 1 -> error 0x80f); same as trace 28."""
import hashlib, struct, sys
src, dst = sys.argv[1:3]
d = bytearray(open(src, 'rb').read())
assert hashlib.sha256(d).hexdigest().startswith('3faa401458624a73'), 'unexpected input file'
pe = struct.unpack_from('<I', d, 0x3c)[0]
nsec = struct.unpack_from('<H', d, pe + 6)[0]; opt = struct.unpack_from('<H', d, pe + 20)[0]
secs = []
for i in range(nsec):
    o = pe + 24 + opt + 40 * i
    name = d[o:o + 8].rstrip(b'\0').decode(); vs, va, rs, rp = struct.unpack_from('<IIII', d, o + 8)
    secs.append((name, va, max(vs, rs), rp))
def off(rva):
    for n, va, sz, rp in secs:
        if va <= rva < va + sz:
            return rp + rva - va
    raise ValueError(hex(rva))
P = [(0xaf598,  '2c818c1a', '1f2003d5', 'csel w12,w9,w12,hi -> nop'),
     (0x1280b4, 'a80a150b', '08008052', 'add w8,w21,w21,lsl#2 -> mov w8,#0'),
     (0x1241ec, '60000034', '03000014', 'cbz w0,+0xc -> b +0xc')]
for rva, old, new, txt in P:
    o = off(rva)
    assert d[o:o + 4].hex() == old, (hex(rva), d[o:o + 4].hex())
    d[o:o + 4] = bytes.fromhex(new)
    print('RVA %#08x file %#08x  %s -> %s  %s' % (rva, o, old, new, txt))
open(dst, 'wb').write(d)
print('written', dst, hashlib.sha256(d).hexdigest())
