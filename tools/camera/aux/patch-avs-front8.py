#!/usr/bin/env python3
"""qccamavs7280.sys (stock or after patch-avs-aux.py): the front camera photo list (RVA 0x350c0, 29 pointers, used on this platform)
gets 3264x2448 (8 MP), the binned mode of the IMX616. Three duplicates of small sizes at 5 fps are replaced by pointers to the descriptors
that the rear list already uses. Only pointers in .data change, in the same places, so the relocation table stays valid.
usage: patch-avs-front8.py <in> <out>"""
import sys, struct, os
b = bytearray(open(sys.argv[1], 'rb').read()); assert not os.path.exists(sys.argv[2])
base = 0x140000000; off = lambda r: r - 0x32000 + 0x30c00
q = lambda r: struct.unpack_from('<Q', b, off(r))[0] - base
#  index: (old descriptor, new descriptor, place of the new one in the rear list 0x337e0)
P = {22: (0x4ef00, 0x53000, 1),    # 320x240 5 fps -> 3264x2448 15 fps
     27: (0x52380, 0x493c0, 37),   # 480x480 5 fps -> 3264x2448 7.5 fps (the INF profiles of the front camera ask for this one)
     28: (0x53500, 0x4c200, 54)}   # 640x640 5 fps -> 3264x2448 5 fps
for i, (old, new, rear) in P.items():
    assert q(0x350c0 + 8 * i) == old and q(0x337e0 + 8 * rear) == new, i
for i, (old, new, rear) in P.items(): struct.pack_into('<Q', b, off(0x350c0 + 8 * i), base + new)
o = struct.unpack_from('<I', b, 0x3c)[0] + 0x58; struct.pack_into('<I', b, o, 0); x = bytes(b) + (b'\0' if len(b) & 1 else b'')
s = sum(struct.unpack(f'<{len(x)//2}H', x))
while s >> 16: s = (s & 0xffff) + (s >> 16)
struct.pack_into('<I', b, o, s + len(b)); open(sys.argv[2], 'xb').write(b)
