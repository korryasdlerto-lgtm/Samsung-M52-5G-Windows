#!/usr/bin/env python3
"""Adds the flash description to the V2 sensor module of S5KGW3: one more top-level symbol 'flashDriverData'.
Without it CamX logs "FlashData is NULL, flash is not support on cameraId %d" and never asks the flash device (m52flash) for anything.
Values: Samsung V3.0.1 com.samsung.sensormodule.0_lsi_s5kgw3.bin, symbol 5 flashDriverData (58 bytes): version 1,0,0, flashName "pmic",
flashDriverType 0 (PMIC), powerUpSequence / powerDownSequence / i2cInfo / flashInformation empty, last u16 field = 1.
Order of the V2 fields: parser of QcDeviceMFT7280.dll d7723e5d at 0x61e3b0 (load 0x61e980, structure 296 bytes), same order as V3,
every scalar takes 8 bytes, lists are (count, symbol id); i2cInfo is parsed only when its count is not 0.
cameraModuleData.moduleConfiguration.flashName stays empty, as actuatorName (autofocus works with it empty).
usage: add-flash.py <tools dir> <V2 module in> <V3 s5kgw3 module> <out>"""
import sys, os, struct
sys.path.insert(0, sys.argv[1])
from v2lib import V2
from v3lib import V3
src, src3, out = sys.argv[2:5]
if os.path.exists(out): sys.exit('exists: ' + out)
w = V2(src); v = V3(src3); b = w.b
assert not any(s['name'] == 'flashDriverData' for s in w.syms) and [s['id'] for s in w.syms] == list(range(1, len(w.syms) + 1))
# ---- check the Samsung values instead of trusting the description above
f = v.byid[5]; assert f['name'] == 'flashDriverData' and f['size'] == 58 and f['type'] == 1
raw = v.b[v.blob + f['off']: v.blob + f['off'] + 58]
u = struct.unpack_from('<14I', raw, 0); last = struct.unpack_from('<H', raw, 56)[0]
ver, name, typ, pu, pd, i2c, fi = u[0:3], u[3:5], u[5], u[6:8], u[8:10], u[10:12], u[12:14]
assert ver == (1, 0, 0) and typ == 0 and last == 1 and name[0] == 5, (ver, typ, last, name)
sn = v.byid[name[1]]; assert sn['name'] == 'flashName' and v.b[v.blob + sn['off']: v.blob + sn['off'] + 5] == b'pmic\0'
for (c, i), nm in ((pu, 'powerUpSequence'), (pd, 'powerDownSequence'), (i2c, 'i2cInfo'), (fi, 'flashInformation')):
    assert c == 0 and v.byid[i]['name'] == nm and v.byid[i]['size'] == 0, (nm, c, v.byid[i])
new, data, nid = [], bytearray(), len(w.syms) + 1
def alloc(name, d, t=0, parent=0xffffffff):
    global nid
    i = nid; nid += 1; new.append((i, name, t, parent, w.blobsize + len(data), len(d))); data.extend(d)
    while len(data) % 8: data.append(0)
    return i
q8 = lambda vals: b''.join(struct.pack('<Q', x) for x in vals)
NM = (5, alloc('flashName', b'pmic\0'))
PU = (0, alloc('powerUpSequence', b'')); PD = (0, alloc('powerDownSequence', b''))
I2C = (0, alloc('i2cInfo', b'')); FI = (0, alloc('flashInformation', b''))
alloc('flashDriverData', q8([*ver, *NM, typ, *PU, *PD, *I2C, *FI, last]), 1, 0)
# ---- write (same as add-actuator.py)
h = list(struct.unpack_from('<12Q', b, 0x98)); symoff, symsize, blob, blobsize, s2off, s2size = h[2], h[3], h[5], h[6], h[8], h[9]
assert symoff + symsize == blob and blob + blobsize == s2off and s2off + s2size == len(b) and blobsize % 8 == 0
st = b''.join(struct.pack('<Q', i) + n.encode().ljust(32, b'\0') + struct.pack('<4Q', t, par, off, size) for i, n, t, par, off, size in new)
nb = blob + len(st); nbs = blobsize + len(data); o = bytearray(b[:symoff])
for k, val in ((3, symsize + len(st)), (5, nb), (6, nbs), (8, nb + nbs)): struct.pack_into('<Q', o, 0x98 + 8 * k, val)
o += b[symoff:blob] + st + b[blob:s2off] + data + b[s2off:]
assert struct.unpack_from('<I', o, 0x1c)[0] == len(b); struct.pack_into('<I', o, 0x1c, len(o)); open(out, 'xb').write(o)
print('flashDriverData: type %d last %d, new symbols %d (ids %d..%d), size %d -> %d' % (typ, last, len(new), new[0][0], new[-1][0], len(b), len(o)))
