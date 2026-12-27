#!/usr/bin/env python3
"""v3: 30 ms pause after the sensor power-on. CameraSensorPowerOn (0x14000b0e8) returns before the PEP has finished the DELAY of the RES file;
IMX258 answers at once, S5KGW3 returned 0x9019 instead of 0x7309 about 1 ms after the power-on (m52probe17.etl). Linux waits 20 ms.
0x14000b118 bl 0x140001718 -> bl cave; cave (0x1400124c0, unused end of .text) = same call + 0x140003f38(30), the driver's own sleep in ms.
usage: patch-rear-v3.py <qccamrearsensor7280-v2-unsigned.sys> <out>"""
import sys, struct, os
b = bytearray(open(sys.argv[1], 'rb').read()); assert not os.path.exists(sys.argv[2])
off = lambda va: va - 0x140001000 + 0x400
def bl(a, t): return 0x94000000 | (((t - a) >> 2) & 0x3ffffff)
def get(a): return struct.unpack_from('<I', b, off(a))[0]
def put(a, v): struct.pack_into('<I', b, off(a), v)
site, dev, slp, cave = 0x14000b118, 0x140001718, 0x140003f38, 0x1400124c0
assert get(site) == bl(site, dev) and get(slp) == 0xD503237F and get(0x140001f38) == 0xB94063E8   # v2 input
code = [0xD503237F, 0xA9BF7BFD, 0x910003FD, None, 0x52800000 | 30 << 5, None, 0xA8C17BFD, 0xD50323FF, 0xD65F03C0]
code[3] = bl(cave + 12, dev); code[5] = bl(cave + 20, slp)
assert not any(b[off(cave):off(cave) + 4 * len(code)])
for i, c in enumerate(code): put(cave + 4 * i, c)
put(site, bl(site, cave))
pe = struct.unpack_from('<I', b, 0x3c)[0]; sec = pe + 24 + struct.unpack_from('<H', b, pe + 20)[0]
assert b[sec:sec + 5] == b'.text' and struct.unpack_from('<I', b, sec + 8)[0] == 0x114bc
struct.pack_into('<I', b, sec + 8, 0x11500)
open(sys.argv[2], 'wb').write(b)
