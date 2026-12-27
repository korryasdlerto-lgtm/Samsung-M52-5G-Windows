#!/usr/bin/env python3
"""qccamisp7280-64mp.sys (signed, de96b633): the CSID 2x2 binning now starts at end pixel 8192 instead of 4656.
9248x6936 (one IFE, end pixel 9247) still gets it; the 6528x4896 frame of the front IMX616 is plain Bayer and must not get it,
also when CamX splits it between two IFEs (right half ends at 6527). usage: patch-isp-32.py <in> <out>"""
import sys, struct, hashlib
b = bytearray(open(sys.argv[1], 'rb').read()); assert hashlib.sha256(b).hexdigest().startswith('de96b633')
pe = struct.unpack_from('<I', b, 0x3c)[0]; dd = pe + 24 + 112 + 32; so, sz = struct.unpack_from('<2I', b, dd)
assert so + sz == len(b); del b[so:]; struct.pack_into('<2I', b, dd, 0, 0)
old = struct.pack('<2I', 0x5282460f, 0x6b0f01bf); assert b.count(old) == 1; o = b.find(old)
struct.pack_into('<I', b, o, 0x5284000f)          # mov w15, #8192
struct.pack_into('<I', b, pe + 24 + 64, 0); s = sum(struct.unpack('<%dH' % (len(b) // 2), bytes(b[:len(b) & ~1])))
while s >> 16: s = (s & 0xffff) + (s >> 16)
struct.pack_into('<I', b, pe + 24 + 64, s + len(b)); open(sys.argv[2], 'xb').write(b); print('patched at file offset', hex(o))
