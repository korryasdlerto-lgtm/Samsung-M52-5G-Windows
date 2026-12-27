#!/usr/bin/env python3
"""Third step after patch-avs-64-v4.py: the photo list of the main camera gets 9248x6936 (64 MP) at 5 fps. Input: signed qccamavs7280-64mp-v4.sys 41526f35 (the old signature is cut off).
The list is built by code at start (0x14000bfc8). The list has 6652x4928 twice, 7.5 fps (builder 0x14001303c) and 5 fps (builder 0x1400117d0). Only the 5 fps one is changed:
- 0x140011824 mov w9,#6652 -> #9248; 0x14001182c mov w10,#4928 -> #6936;
- 0x14001a568 bit rate, used only here: 9248*6936*1.5*8*5;
- 0x140011880 ldr w8,<image size>: the constant is shared with the 7.5 fps entry, so it now reads 0x14001a5b4, which gets 9248*6936*1.5.
  0x14001a5b4 was a second copy of the 7.5 fps bit rate; its only reader 0x1400130d8 now reads the first copy 0x14001a5b0.
usage: patch-avs-64-v5.py <signed v4> <out>"""
import sys, struct, os, hashlib
b = bytearray(open(sys.argv[1], 'rb').read()); assert not os.path.exists(sys.argv[2]) and hashlib.sha256(b).hexdigest().startswith('41526f35')
p = struct.unpack_from('<I', b, 0x3c)[0]; d = p + 24 + 112 + 32
so, sz = struct.unpack_from('<II', b, d); assert so + sz == len(b); del b[so:]; struct.pack_into('<II', b, d, 0, 0)
off = lambda va: va - 0x140001000 + 0x400
def put(va, old, new): o = off(va); assert struct.unpack_from('<I', b, o)[0] == old, hex(va); struct.pack_into('<I', b, o, new)
mov = lambda r, v: 0x52800000 | v << 5 | r
ldr = lambda r, a, t: 0x18000000 | ((t - a) >> 2 & 0x7ffff) << 5 | r
S = 9248 * 6936 * 3 // 2
put(0x140011824, mov(9, 6652), mov(9, 9248)); put(0x14001182c, mov(10, 4928), mov(10, 6936))
put(0x14001a568, 0x753bf400, S * 8 * 5)
put(0x140011880, ldr(8, 0x140011880, 0x14001a56c), ldr(8, 0x140011880, 0x14001a5b4))
put(0x1400130d8, ldr(8, 0x1400130d8, 0x14001a5b4), ldr(8, 0x1400130d8, 0x14001a5b0)); assert struct.unpack_from('<I', b, off(0x14001a5b0))[0] == 0xafda0acf
put(0x14001a5b4, 0xafda0acf, S)
struct.pack_into('<I', b, p + 0x58, 0); x = bytes(b) + (b'\0' if len(b) & 1 else b''); t = sum(struct.unpack(f'<{len(x)//2}H', x))
while t >> 16: t = (t & 0xffff) + (t >> 16)
struct.pack_into('<I', b, p + 0x58, t + len(b)); open(sys.argv[2], 'xb').write(b)
