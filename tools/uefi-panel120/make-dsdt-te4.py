#!/usr/bin/env python3
"""M52: add DSITEvSyncStartLineDivisor=600 to the panel XML inside a DSDT (tear check start window 2400/600 = 4 lines, default 2400/4 = 600).
The XML keeps its length (the description is shortened), so only the XML and the table checksum change.
usage: make-dsdt-te4.py <in.aml> <out.aml> <out.xml>"""
import sys, os
src, dst, xmlout = sys.argv[1:4]
for p in (dst, xmlout):
    if os.path.exists(p): sys.exit('exists: ' + p)
d = bytearray(open(src, 'rb').read())
assert sum(d) & 0xFF == 0 and int.from_bytes(d[4:8], 'little') == len(d)
a = d.index(b'<?xml'); z = d.index(b'\0', a); old = bytes(d[a:z]); x = old
assert b'StartLineDivisor' not in x and b' 29 60 20\r\n' in x and b'<VerticalActive>2400<' in x
k = x.index(b'<DSITEvSyncStartPos>'); ls = x.rindex(b'\n', 0, k) + 1
x = x[:ls] + x[ls:k] + b'<DSITEvSyncStartLineDivisor>600</DSITEvSyncStartLineDivisor>\r\n' + x[ls:]
s = x.index(b'<PanelDescription>') + 18; e = x.index(b'</PanelDescription>')
t = b'S6E3HAB AMB667AN01 120 Hz'
room = e - s - (len(x) - len(old)); assert room >= len(t), room
x = x[:s] + t.ljust(room) + x[e:]
assert len(x) == len(old)
d[a:z] = x; d[9] = 0; d[9] = -sum(d) & 0xFF
open(dst, 'wb').write(d); open(xmlout, 'wb').write(x)
print('ok', len(d), 'bytes')
