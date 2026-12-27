#!/usr/bin/env python3
"""QcDeviceMFT7280-v15.dll (signed, 9a3fc421) -> v16: qsc16.s at 0x180619a20.
- two calls that take "sensor mode 0" for the viewfinder go through ife32 (squares in the 6528x4896 mode);
- the EEPROM at 0xA2 is kept as raw bytes (eepraw);
- the raw EEPROM dump of the library is always on: it writes C:\\DPP\\QCOM\\<name>_kbuffer_OTP.txt, and only if that folder exists.
usage: patch-mft-qsc16.py <v15> <l.bin> <ife32> <eepraw> <out>"""
import sys, struct, hashlib
b = bytearray(open(sys.argv[1], 'rb').read()); c = open(sys.argv[2], 'rb').read(); I, E = (int(x, 16) for x in sys.argv[3:5])
assert hashlib.sha256(b).hexdigest().startswith('9a3fc421')
pe = struct.unpack_from('<I', b, 0x3c)[0]; sec = pe + 24 + 112 + 32; so, sl = struct.unpack_from('<II', b, sec)
assert so + sl == len(b); del b[so:]; struct.pack_into('<II', b, sec, 0, 0)
off = lambda va: va - 0x180001000 + 0x400; A = 0x180619a20; br = lambda op, a, t: op | ((t - a) >> 2) & 0x3ffffff
assert not any(b[off(A):off(A) + len(c)]) and len(c) < 0x200
b[off(A):off(A) + len(c)] = c
for a, old, new in ((0x1805b5978, br(0x94000000, 0x1805b5978, 0x1803d1038), br(0x94000000, 0x1805b5978, I)),
                    (0x1805b5c1c, br(0x94000000, 0x1805b5c1c, 0x1803d1038), br(0x94000000, 0x1805b5c1c, I)),
                    (0x180568f64, 0xaa1403e0, br(0x14000000, 0x180568f64, E)),      # mov x0, x20
                    (0x1801a8c04, 0x36b80128, 0xd503201f)):                         # tbz w8, #23, +0x24 -> nop
    v = struct.unpack_from('<I', b, off(a))[0]; assert v == old, (hex(a), hex(v), hex(old)); struct.pack_into('<I', b, off(a), new)
struct.pack_into('<I', b, pe + 24 + 64, 0); s = 0; d = bytes(b) + b'\0' * (len(b) & 1)
for (w,) in struct.iter_unpack('<H', d): s += w
while s >> 16: s = (s & 0xffff) + (s >> 16)
struct.pack_into('<I', b, pe + 24 + 64, s + len(b)); open(sys.argv[5], 'xb').write(b)
