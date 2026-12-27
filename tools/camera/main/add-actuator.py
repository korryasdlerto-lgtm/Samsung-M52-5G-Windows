#!/usr/bin/env python3
"""Adds the lens actuator FP5529 (0x0c, CCI1 master 1) to the V2 sensor module of S5KGW3: one more top-level symbol 'actuatorDriver'.
Values: Samsung V3.0.1 com.samsung.sensormodule.0_lsi_s5kgw3.bin, symbol actuatorDriver. Order of the V2 fields: parser of
QcDeviceMFT7280.dll d7723e5d, 0x18061f458 (slave info 0x18061ecc0, register params 0x18061ef00, settings 0x18062b4a8, regions 0x18061f170,
damping 0x18061f340 / 0x18061e250); every scalar takes 8 bytes. V3 fields unknown to V2 (activate, standby, soft landing, park lens) are
empty in the Samsung file. I2C mode 1 (400 kHz) instead of 3, as for the sensor.
usage: add-actuator.py <tools dir> <V2 module in> <V3 s5kgw3 module> <out>"""
import sys, os, struct
sys.path.insert(0, sys.argv[1])
from v2lib import V2
from v3lib import V3
src, src3, out = sys.argv[2:5]
if os.path.exists(out): sys.exit('exists: ' + out)
w = V2(src); v = V3(src3); b = w.b
assert not any(s['name'] == 'actuatorDriver' for s in w.syms) and [s['id'] for s in w.syms] == list(range(1, len(w.syms) + 1))
new, data, nid = [], bytearray(), len(w.syms) + 1
def alloc(name, d, t=0, parent=0xffffffff):
    global nid
    i = nid; nid += 1; new.append((i, name, t, parent, w.blobsize + len(data), len(d))); data.extend(d)
    while len(data) % 8: data.append(0)
    return i
q8 = lambda vals: b''.join(struct.pack('<Q', x) for x in vals)
# ---- V3 actuatorDriver: packed, 142 bytes
a = v.byid[4]; assert a['name'] == 'actuatorDriver' and a['size'] == 142
raw = b''.join(struct.pack('<I', x) for x in v.us(a['off'], 35)) ; p = 0
raw += struct.pack('<I', v.us(a['off'] + 138, 1)[0])[2:]      # last 2 bytes
def rd(f):
    global p
    x = struct.unpack_from('<' + f, raw, p)[0]; p += struct.calcsize('<' + f); return x
ver = [rd('I') for _ in range(3)]
name = (rd('I'), rd('I')); aid = (rd('I'), rd('I')); slave = rd('H'); mode = rd('I'); typ = rd('I'); bits = rd('H')
up, dn, regp, init, act, stb, unin, soft = [(rd('I'), rd('I')) for _ in range(8)]
code = rd('H'); park = (rd('I'), rd('I')); regn = (rd('I'), rd('I'))
fr = rd('H'); fs = (rd('I'), rd('I')); br = rd('H'); bs = (rd('I'), rd('I')); assert p == 142, p
assert (slave, mode, typ, bits, code) == (0x18, 3, 0, 10, 386) and not any(c[0] for c in (aid, act, stb, unin, soft, park))
def sym(i): return v.byid[i]
def u32(i, n): assert sym(i)['size'] == 4 * n, sym(i); return v.us(sym(i)['off'], n)
# ---- V2 children
def settings(c):
    assert sym(c[1])['size'] == 40 * c[0]; el = []
    for k in range(c[0]):
        sc, _, addr, dc, did, at, dt, op, lc, lid = v.us(sym(c[1])['off'] + 40 * k, 10); assert (sc, dc, lc) == (0, 1, 1)
        el.append([0, alloc('slaveAddr', b''), addr, 1, alloc('registerData', q8(u32(did, 1))), at, dt, op, 1, alloc('delayUs', q8(u32(lid, 1)))])
    return c[0], alloc('regSetting', q8(sum(el, [])))
def damping(c):
    assert c[0] == 1; n, rid = u32(c[1], 2); return 1, alloc('scenario', q8([n, alloc('region', q8(u32(rid, 3 * n)))]))
s = sym(name[1]); nm = b'fp5529\0'; assert name[0] == 7 == s['size']
NM = (7, alloc('actuatorName', nm)); AID = (0, alloc('actuatorID', b''))
UP = (up[0], alloc('powerSetting', q8(u32(up[1], 3 * up[0])))); DN = (dn[0], alloc('powerSetting', q8(u32(dn[1], 3 * dn[0]))))
RP = (regp[0], alloc('registerParam', q8(u32(regp[1], 9 * regp[0])))); IN = settings(init); DE = (0, alloc('deInitSettings', b''))
x = v.us(sym(regn[1])['off'], 3); assert regn[0] == 1 and sym(regn[1])['size'] == 12
RG = (1, alloc('region', q8([x[0] & 0xffff, x[0] >> 16, x[1], x[2]]))); FD, BD = damping(fs), damping(bs)
alloc('actuatorDriver', q8([*ver, *NM, *AID, slave, 1, typ, bits, *UP, *DN, *RP, *IN, *DE, code, *RG, fr, *FD, br, *BD]), 1, 0)
# ---- write
h = list(struct.unpack_from('<12Q', b, 0x98)); symoff, symsize, blob, blobsize, s2off, s2size = h[2], h[3], h[5], h[6], h[8], h[9]
assert symoff + symsize == blob and blob + blobsize == s2off and s2off + s2size == len(b) and blobsize % 8 == 0
st = b''.join(struct.pack('<Q', i) + n.encode().ljust(32, b'\0') + struct.pack('<4Q', t, par, off, size) for i, n, t, par, off, size in new)
nb = blob + len(st); nbs = blobsize + len(data); o = bytearray(b[:symoff])
for k, val in ((3, symsize + len(st)), (5, nb), (6, nbs), (8, nb + nbs)): struct.pack_into('<Q', o, 0x98 + 8 * k, val)
o += b[symoff:blob] + st + b[blob:s2off] + data + b[s2off:]
assert struct.unpack_from('<I', o, 0x1c)[0] == len(b); struct.pack_into('<I', o, 0x1c, len(o)); open(out, 'xb').write(o)
print('slave 0x%x bits %d initialCode %d region %s new symbols %d size %d' % (slave, bits, code, [hex(i) for i in x], len(new), len(o)))
