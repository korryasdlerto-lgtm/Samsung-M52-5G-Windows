#!/usr/bin/env python3
"""qccamavs7280-64mp-v5.sys (signed, 27eaefc8) -> v6: front camera lists. Only two pointers in .data change, to descriptors the rear lists already use.
Photo list 0x350c0 [25]: 480x480 7.5 fps -> 6652x4928 7.5 fps. Video list 0x347e0 [36]: 704x528 10 fps -> 3840x2160 30 fps. Neither old size is in the profiles.
usage: patch-avs-32.py <v5> <out>"""
import sys, struct, hashlib
b = bytearray(open(sys.argv[1], 'rb').read()); assert hashlib.sha256(b).hexdigest().startswith('27eaefc8')
p = struct.unpack_from('<I', b, 0x3c)[0]; d = p + 24 + 112 + 32; so, sz = struct.unpack_from('<II', b, d); assert so + sz == len(b)
del b[so:]; struct.pack_into('<II', b, d, 0, 0); B = 0x140000000; off = lambda r: r - 0x32000 + 0x30c00
q = lambda r: struct.unpack_from('<Q', b, off(r))[0] - B
for l, i, old, new, rl, ri in ((0x350c0, 25, 0x48740, 0x4cac0, 0x337e0, 16), (0x347e0, 36, 0x538c0, 0x50d00, 0x32f20, 11)):
    assert q(l + 8 * i) == old and q(rl + 8 * ri) == new; struct.pack_into('<Q', b, off(l + 8 * i), B + new)
struct.pack_into('<I', b, p + 0x58, 0); x = bytes(b) + b'\0' * (len(b) & 1); t = sum(struct.unpack(f'<{len(x)//2}H', x))
while t >> 16: t = (t & 0xffff) + (t >> 16)
struct.pack_into('<I', b, p + 0x58, t + len(b)); open(sys.argv[2], 'xb').write(b)
