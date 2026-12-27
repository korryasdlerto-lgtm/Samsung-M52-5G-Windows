#!/usr/bin/env python3
"""Changes initialCode of the lens actuator (start of lens travel) in the V2 sensor module of S5KGW3, and makes the matching SCFG.
EEPROM of this camera: infinity 335, macro 621; the Samsung module has 386, so the far range is out of reach.
usage: patch-initcode.py <tools dir> <module in> <SCFG in> <new code> <module out> <SCFG out>"""
import sys, os, struct
sys.path.insert(0, sys.argv[1])
from v2lib import V2
src, sc, code, out, sout = sys.argv[2], sys.argv[3], int(sys.argv[4]), sys.argv[5], sys.argv[6]
assert not os.path.exists(out) and not os.path.exists(sout)
w = V2(src); s = [x for x in w.syms if x['name'] == 'actuatorDriver']; assert len(s) == 1 and s[0]['size'] == 240
o = s[0]['off'] + 8 * 21; assert w.q(o) == 386, w.q(o)
w.setq(o, code); open(out, 'xb').write(w.b)
b = open(sc, 'rb').read(); a, n = os.path.basename(src).encode(), os.path.basename(out).encode()
assert len(a) == len(n) and b.count(a) == 1, (b)
open(sout, 'xb').write(b.replace(a, n))
