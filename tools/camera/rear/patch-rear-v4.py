#!/usr/bin/env python3
"""v4: lens actuator on its own CCI master. The driver copies the sensor's bus info (ctx+0x184, first u32 = CCI master) for the actuator
(ctx+0x40). On the M52 the main camera S5KGW3 is on CCI0 master 0 (index 0) and its actuator FP5529 (0x0c) on CCI1 master 1 (index 3).
0x140006f00 bl memcpy_s -> bl cave2 (0x1400124e4, unused end of .text): same call, then if the actuator master is 0 it becomes 3.
IMX258 in this slot has master 2 and is not changed.
usage: patch-rear-v4.py <qccamrearsensor7280-v3-unsigned.sys> <out>"""
import sys, struct, os
b = bytearray(open(sys.argv[1], 'rb').read()); assert not os.path.exists(sys.argv[2])
off = lambda va: va - 0x140001000 + 0x400
def bl(a, t): return 0x94000000 | (((t - a) >> 2) & 0x3ffffff)
def get(a): return struct.unpack_from('<I', b, off(a))[0]
def put(a, v): struct.pack_into('<I', b, off(a), v)
site, cpy, cave = 0x140006f00, 0x14000b360, 0x1400124e4
assert get(site) == bl(site, cpy) and get(0x140006efc) == 0x91010260          # add x0, x19, #0x40
assert get(cave - 4) == 0xD65F03C0 and get(0x14000b118) == bl(0x14000b118, 0x1400124c0)   # v3 input
code = [0xD503237F, 0xA9BF7BFD, 0x910003FD, None, 0xB9404268, 0x35000068, 0x52800068, 0xB9004268, 0xA8C17BFD, 0xD50323FF, 0xD65F03C0]
#       pacibsp     stp fp,lr   mov fp,sp   bl    ldr w8,[x19,#0x40] cbnz w8,+12 mov w8,#3 str w8,[x19,#0x40] ldp autibsp ret
code[3] = bl(cave + 12, cpy)
pe = struct.unpack_from('<I', b, 0x3c)[0]; sec = pe + 24 + struct.unpack_from('<H', b, pe + 20)[0]
vs, va, rs, ro = struct.unpack_from('<4I', b, sec + 8)
end = cave + 4 * len(code); assert b[sec:sec + 5] == b'.text' and vs == 0x11500 and end - 0x140001000 <= rs, (hex(vs), hex(rs))
assert not any(b[off(cave):off(end)])
for i, c in enumerate(code): put(cave + 4 * i, c)
put(site, bl(site, cave))
struct.pack_into('<I', b, sec + 8, (end - 0x140001000 + 15) & ~15)
open(sys.argv[2], 'wb').write(b)
