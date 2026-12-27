#!/usr/bin/env python3
"""QcDeviceMFT7280.dll (nolossy, d7723e5d): the built-in library 's5k3m5' writes frame length, line length, exposure and gain low byte first.
S5KGW3 is switched to little-endian 16-bit registers by its init table (the V3 module stores width 4624 = 0x1210 as 0x1012), while the
library writes (addr, high byte), (addr+1, low byte). Only its fill-exposure function (VA 0x180618eb0..0x180619170) is changed:
in its four pairs 'ldrb w,[x1,#N+1]' / 'ldrb w,[x1,#N]' the offsets are swapped. The function is shared with 'imx563' only (not on the M52);
imx476 (IMX258, IMX616) has its own copy and is not touched.
usage: patch-mft-s5k3m5.py <in> <out>"""
import sys, struct, hashlib
b = bytearray(open(sys.argv[1], 'rb').read()); assert hashlib.sha256(b).hexdigest().startswith('d7723e5d')
lo, hi = 0x180618eb0, 0x180619170; swap = {21: 20, 20: 21, 17: 16, 16: 17, 9: 8, 8: 9, 13: 12, 12: 13}; seen = []
for va in range(lo, hi, 4):
    o = va - 0x180001000 + 0x400; w = struct.unpack_from('<I', b, o)[0]
    if w & 0xffc003e0 == 0x39400020:      # ldrb wT,[x1,#imm]
        imm = w >> 10 & 0xfff; seen.append(imm); struct.pack_into('<I', b, o, (w & ~(0xfff << 10)) | swap[imm] << 10)
assert seen == [21, 20, 17, 16, 9, 8, 13, 12], seen
open(sys.argv[2], 'xb').write(b); print('patched', seen, hashlib.sha256(b).hexdigest()[:8])
