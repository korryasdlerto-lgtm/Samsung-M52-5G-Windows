#!/usr/bin/env python3
r"""M52: add the SM5714 MUIC (I2C 0x25 on \_SB.I2C4) as third I2C resource of \_SB.PM3P (binary AML patch, the table does not
round-trip through iasl). Usage: patch_muic.py <DSDT in> <DSDT out>"""
import sys
d = bytearray(open(sys.argv[1], 'rb').read())
assert d[:4] == b'DSDT' and int.from_bytes(d[4:8], 'little') == len(d) and sum(d) & 0xFF == 0

def dec(o):
    n = d[o] >> 6
    if n == 0:
        return d[o] & 0x3F, 1
    return (d[o] & 0x0F) | sum(d[o + 1 + i] << (4 + 8 * i) for i in range(n)), n + 1

def enc(body, least):
    for n in range(least, 5):
        t = body + n
        if n == 1 and t < 0x40:
            return bytes([t])
        if n > 1 and t < 1 << (4 + 8 * (n - 1)):
            return bytes([(n - 1) << 6 | t & 0x0F] + [t >> (4 + 8 * i) & 0xFF for i in range(n - 1)])
    raise ValueError

def find(op, name, lo, hi, around=None):
    """position of the PkgLength of the only object `op` PkgLength `name` inside lo..hi (that contains `around`)"""
    r, i = [], d.find(op, lo, hi)
    while i >= 0:
        p = i + len(op)
        if d[p + dec(p)[1]:].startswith(name) or d[p + dec(p)[1]:].startswith(b'\\' + name):
            if around is None or p < around < p + dec(p)[0]:
                r.append(p)
        i = d.find(op, i + 1, hi)
    assert len(r) == 1, (name, r)
    return r[0]

end = lambda p: p + dec(p)[0]
dev = find(b'\x5b\x82', b'PM3P', 36, len(d))
sb = find(b'\x10', b'_SB_', 36, len(d), dev); assert end(dev) <= end(sb)
crs = find(b'\x14', b'_CRS', dev, end(dev))
nm = d.find(b'\x08RBUF\x11', crs, end(crs)); assert nm > 0
buf = nm + 6
q = buf + dec(buf)[1]                       # BufferSize constant
assert d[q] in (0x0A, 0x0B)
w = 1 if d[q] == 0x0A else 2
size = int.from_bytes(d[q + 1:q + 1 + w], 'little'); data = q + 1 + w
assert data + size == end(buf) and d[end(buf) - 2] == 0x79
# resource descriptors: 0x8E = GenericSerialBus, slave address at offset 16 (after 12 common bytes and speed)
o, i2c = data, []
while d[o] == 0x8E:
    ln = 3 + int.from_bytes(d[o + 1:o + 3], 'little'); i2c.append((o, ln)); o += ln
addr = lambda x: int.from_bytes(d[x + 16:x + 18], 'little')
assert [addr(x) for x, _ in i2c] == [0x49, 0x33], [hex(addr(x)) for x, _ in i2c]
new = bytearray(d[i2c[0][0]:i2c[0][0] + i2c[0][1]]); assert b'\\_SB.I2C4\0' in new
new[16:18] = (0x25).to_bytes(2, 'little')
d[o:o] = new; delta = len(new); size += delta
if w == 1 and size > 0xFF:
    d[q:q + 2] = b'\x0b' + size.to_bytes(2, 'little'); delta += 1
else:
    d[q + 1:q + 1 + w] = size.to_bytes(w, 'little')
for p in (buf, crs, dev, sb):               # innermost first; a longer PkgLength adds to the outer ones
    ln, nb = dec(p); e = enc(ln - nb + delta, nb); d[p:p + nb] = e; delta += len(e) - nb
d[4:8] = len(d).to_bytes(4, 'little'); d[9] = 0; d[9] = -sum(d) & 0xFF
open(sys.argv[2], 'wb').write(d); print('added', len(new), 'bytes descriptor, table +%d, now %d' % (delta, len(d)))
