#!/usr/bin/env python3
"""M52: switch the panel XML inside a DSDT from the stock fhd60 init commands to the stock fhd120 ones.
The XML keeps its length (the description is shortened), so only these bytes and the table checksum change.
usage: make-dsdt-120.py <in.aml> <out.aml> <out.xml>"""
import sys, os
src, dst, xmlout = sys.argv[1:4]
for p in (dst, xmlout):
    if os.path.exists(p): sys.exit('exists: ' + p)
d = bytearray(open(src, 'rb').read())
assert sum(d) & 0xFF == 0 and int.from_bytes(d[4:8], 'little') == len(d)
a = d.index(b'<?xml'); z = d.index(b'\0', a); old = bytes(d[a:z]); x = old
def rep(o, n):
    global x
    assert x.count(o) == 1, (o, x.count(o)); x = x.replace(o, n)
assert b'<DSIRefreshRate>0x780000<' in x
rep(b' 29 35 00\r\n', b' 29 f0 5a 5a\r\n 29 b0 0c ef\r\n 29 ef 46\r\n 29 f0 a5 a5\r\n 29 35 00\r\n')
rep(b' 29 60 00\r\n', b' 29 60 20\r\n')
rep(b' 29 b0 18 f6\r\n 29 f6 41\r\n', b' 29 b0 18 f6\r\n 29 f6 01\r\n')
s = x.index(b'<PanelDescription>') + 18; e = x.index(b'</PanelDescription>')
t = b'Samsung S6E3HAB AMB667AN01 DSC Command Mode AMOLED (1080x2400, 120 Hz), stock fhd120 init'
room = e - s - (len(x) - len(old)); assert room >= len(t), room
x = x[:s] + t.ljust(room) + x[e:]
assert len(x) == len(old)
d[a:z] = x; d[9] = 0; d[9] = -sum(d) & 0xFF
open(dst, 'wb').write(d); open(xmlout, 'wb').write(x)
print('ok', len(d), 'bytes')
