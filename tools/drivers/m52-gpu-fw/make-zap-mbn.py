#!/usr/bin/env python3
"""make-zap-mbn.py DIR OUT
Builds qcdxkmsuc7280.mbn (GPU zap shader, Windows qcdx7280 package) for the Samsung Galaxy M52 5G
from the phone's own split firmware a660_zap.mdt / .b00 / .b01 / .b02 (Android: /vendor/firmware_mnt/image/).
Layout = what was installed on the working phone since 04.12.2026 (sha256 37eb5f5d...):
  a660_zap.mdt copied at offset 0, then every segment .bNN written at its ELF p_offset, gaps = zero bytes.
The A52s file from the driver package (b45da876...) is NOT accepted by the M52 TrustZone."""
import struct, sys, os, hashlib
d, out = sys.argv[1:3]
mdt = open(os.path.join(d, 'a660_zap.mdt'), 'rb').read()
assert mdt[:4] == b'\x7fELF' and mdt[4] == 1, 'expected 32-bit ELF mdt'
phoff = struct.unpack_from('<I', mdt, 0x1c)[0]; phsz, phnum = struct.unpack_from('<HH', mdt, 0x2a)
segs = []
for i in range(phnum):
    _, off, _, _, fsz, _ = struct.unpack_from('<IIIIII', mdt, phoff + i * phsz)
    segs.append((i, off, fsz))
o = bytearray(max(off + fsz for _, off, fsz in segs))
o[:len(mdt)] = mdt
for i, off, fsz in segs:
    p = os.path.join(d, f'a660_zap.b{i:02d}')
    if fsz:
        b = open(p, 'rb').read(); assert len(b) == fsz, p
        o[off:off + fsz] = b
open(out, 'xb').write(o)
h = hashlib.sha256(o).hexdigest()
print(out, len(o), h, '(= working M52 phone)' if h.startswith('37eb5f5d') else '(DIFFERENT from the working phone 37eb5f5d!)')
