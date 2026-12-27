#!/usr/bin/env python3
"""Second step after patch-avs-64-v2.py: adds the kernel remosaic (avs64-v4.c, avs64-v4.s) to the signed file qccamavs7280-64mp-v2.sys 510fb518 (the old signature is cut off).
The code goes behind the cave of v2 (0x14009d100); the PAGE section gets 0x800 more bytes in the file (its last memory page is large enough), later sections move in the file only.
Hook: 0x140006f48 in CCaptureFilter::WriteRDI0, bl 0x140006cf8 -> bl raw64; 0x14008c878 in IfeNode::ProcessRequest, str x8,[x20,#72] -> bl hidejmp.
usage: patch-avs-64-v4.py <signed v2> <avs64k.bin> <va of raw64> <va of hidejmp> <out>"""
import sys, struct, os, hashlib
b = bytearray(open(sys.argv[1], 'rb').read()); c = open(sys.argv[2], 'rb').read(); raw, hide = int(sys.argv[3], 16), int(sys.argv[4], 16); assert not os.path.exists(sys.argv[5])
B, VA, RO, RS, CODE, HOOK, ADD = 0x140000000, 0x74000, 0x47800, 0x29200, 0x14009d100, 0x140006f48, 0x800
p = struct.unpack_from('<I', b, 0x3c)[0]; n = struct.unpack_from('<H', b, p + 6)[0]; s = p + 24 + struct.unpack_from('<H', b, p + 20)[0]
assert hashlib.sha256(b).hexdigest().startswith('510fb518')
so, sz = struct.unpack_from('<II', b, p + 24 + 112 + 32); assert so + sz == len(b) and so == 0x72e00; del b[so:]; struct.pack_into('<II', b, p + 24 + 112 + 32, 0, 0)
def bl(a, t): return 0x94000000 | (((t - a) >> 2) & 0x3ffffff)
for k in range(n):
    q = s + 40 * k; name = b[q:q + 8].rstrip(b'\0'); vs, va, rs, ro = struct.unpack_from('<4I', b, q + 8)
    if name == b'PAGE':
        assert (va, rs, ro) == (VA, RS, RO) and B + va + vs <= CODE; end = CODE - B - VA + len(c); assert end <= RS + ADD and end <= 0x2a000
        struct.pack_into('<II', b, q + 8, end, VA); struct.pack_into('<I', b, q + 16, RS + ADD)
    elif ro > RO: assert ro >= RO + RS; struct.pack_into('<I', b, q + 20, ro + ADD)
cut = RO + RS; assert not any(b[RO + CODE - B - VA:cut]); b[cut:cut] = bytes(ADD); o = RO + CODE - B - VA; b[o:o + len(c)] = c
h = HOOK - B - 0x1000 + 0x400; assert struct.unpack_from('<I', b, h)[0] == bl(HOOK, 0x140006cf8); assert CODE <= raw < CODE + len(c); struct.pack_into('<I', b, h, bl(HOOK, raw))
h = RO + 0x14008c878 - B - VA; assert struct.unpack_from('<I', b, h)[0] == 0xf9002688 and CODE <= hide < CODE + len(c); struct.pack_into('<I', b, h, bl(0x14008c878, hide))
i = p + 24 + 4; struct.pack_into('<I', b, i, struct.unpack_from('<I', b, i)[0] + ADD)            # SizeOfCode
struct.pack_into('<I', b, p + 0x58, 0); x = bytes(b) + (b'\0' if len(b) & 1 else b''); t = sum(struct.unpack(f'<{len(x)//2}H', x))
while t >> 16: t = (t & 0xffff) + (t >> 16)
struct.pack_into('<I', b, p + 0x58, t + len(b)); open(sys.argv[5], 'xb').write(b)
