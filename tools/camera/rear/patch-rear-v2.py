#!/usr/bin/env python3
"""v2 of patch-rear.py. Input: its result (qccamrearsensor7280-unsigned.sys, 6822f8f7). The driver reads its platform table entry at a
fixed stack offset (0x60 per slot: front sp+192/sp+0xac, aux sp+288/sp+0x10c), so v1 still read slot 1 (IMX616, CSIPHY4).
0x140001f38 ldr w8,[sp,#192] -> #96 (CCI master); 0x140001f3c add x12,sp,#0xac -> #0x4c (whole entry, with the CSIPHY number).
usage: patch-rear-v2.py <in> <out>"""
import sys, hashlib, os
b = bytearray(open(sys.argv[1], 'rb').read())
assert hashlib.sha256(b).hexdigest().startswith('6822f8f7') and not os.path.exists(sys.argv[2])
for va, old, new in ((0x1f38, 0xB940C3E8, 0xB94063E8), (0x1f3c, 0x9102B3EC, 0x910133EC)):
    o = va - 0x1000 + 0x400
    assert b[o:o+4] == old.to_bytes(4, 'little'); b[o:o+4] = new.to_bytes(4, 'little')
open(sys.argv[2], 'wb').write(b)
