#!/usr/bin/env python3
"""qccamfrontsensor7280.sys (b5d58f9e): the EEPROM of the front module sits on another CCI master than the sensor.
CameraSensorDriver_EEPROMInit takes the master of the sensor (ctx+0x58). If the EEPROM address (ctx+0x5c) is 0xA2, use index 3 = CCI1 master 1.
Any other address keeps the old master. Only reading: this function has no write path.
usage: patch-front-eeprom.py <qccamfrontsensor7280.sys> <out unsigned>"""
import sys, struct, hashlib
b = bytearray(open(sys.argv[1], 'rb').read()); assert hashlib.sha256(b).hexdigest().startswith('b5d58f9e')
off = lambda va: va - 0x140001000 + 0x400
pe = struct.unpack_from('<I', b, 0x3c)[0]; opt = pe + 24; sd = opt + 112 + 32; so, sl = struct.unpack_from('<II', b, sd)
if so: assert so + sl == len(b); del b[so:]; struct.pack_into('<II', b, sd, 0, 0)
sec = opt + struct.unpack_from('<H', b, pe + 20)[0]; vs, va, rs, ro = struct.unpack_from('<4I', b, sec + 8)
assert b[sec:sec + 5] == b'.text' and va == 0x1000 and ro == 0x400
site = 0x140009714; cave = (0x140001000 + vs + 15) & ~15
code = [0xB9405B17, 0x7940BB08, 0x7102891F, 0x54000041, 0x52800077, 0xD65F03C0]
#       ldr w23,[x24,#0x58]; ldrh w8,[x24,#0x5c]; cmp w8,#0xa2; b.ne +8; mov w23,#3; ret
end = cave + 4 * len(code); assert end - 0x140001000 <= rs and not any(b[off(cave) - 4:off(end)])
assert struct.unpack_from('<I', b, off(site))[0] == code[0]
for i, c in enumerate(code): struct.pack_into('<I', b, off(cave) + 4 * i, c)
struct.pack_into('<I', b, off(site), 0x94000000 | ((cave - site) >> 2) & 0x3ffffff)
struct.pack_into('<I', b, sec + 8, end - 0x140001000)
struct.pack_into('<I', b, opt + 64, 0); s = 0; d = bytes(b) + b'\0' * (len(b) & 1)
for (w,) in struct.iter_unpack('<H', d): s += w
while s >> 16: s = (s & 0xffff) + (s >> 16)
struct.pack_into('<I', b, opt + 64, s + len(b)); open(sys.argv[2], 'xb').write(b); print('cave', hex(cave))
