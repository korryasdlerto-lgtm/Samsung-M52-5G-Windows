#!/usr/bin/env python3
"""Test G: copy of the v5 IMX258 module where the numeric mode fields [3]..[11] and [14] of every resolutionData element
(LLPCK, FLL, min H/V blanking, outputPixelClock, binning, fps, lanes, field 14) come from IMX476 mode 0; frame sizes
(streamConfiguration) and registers stay IMX258. Purpose: find whether these numbers make the AVStream pipeline-config
KS property (set {cf8be61e-...} id 8) hang. usage: make-imx258-G.py <v5 module> <imx476 module> <out>"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from v2lib import V2
src, ref, out = sys.argv[1:4]
if os.path.exists(out): sys.exit('exists: ' + out)
w = V2(src); r = V2(ref)
def res(v):
    ri = v.byid[v.q(v.byid[1]['off'] + 8 * 41)]; return v.q(ri['off'] + 16), v.byid[v.q(ri['off'] + 24)]['off']
n476, o476 = res(r); t = r.qs(o476, 38)
cnt, off = res(w)
for k in range(cnt):
    e = off + 304 * k; before = w.qs(e, 15)
    for i in list(range(3, 12)) + [14]: w.setq(e + 8 * i, t[i])
    print('mode', k, [hex(x) for x in before[3:15]], '->', [hex(x) for x in w.qs(e, 15)[3:15]])
open(out, 'wb').write(w.b)
