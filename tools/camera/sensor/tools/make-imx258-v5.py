#!/usr/bin/env python3
"""Builds a Qualcomm 'Parameter Parser V2.0.0' sensor module for the M52 IMX258 (ultra-wide, CCI1 0x10)
from the A52s truly_imx476 V2 module (base layout) + the Samsung V3.0.1 module com.samsung.sensormodule.2_sony_imx258.bin (values).

V2 layout (inferred): every struct field is 8 bytes (u64 / double); an array is a (count, symbol id) pair; the symbol table
(0x48 per entry: id, name[32], type, parent, offset, size) gives the blob offset. V3 is the same schema with 4-byte fields,
a few extra fields (moduleType, middle*/short*, exposureInfo, frameOffsetInfo, HDRExposureType, modeName, ...).

Method: keep the whole IMX476 file, append new symbols (ids max+1..) and new blob data for IMX258 arrays, re-point the
(count, id) pairs, patch scalars. Old IMX476 arrays stay in the file but are no longer referenced.
Changed: slave addr 0x20, sensor id 0x0258, I2C mode 1, sensor name, power up/down (V3), group hold / stream on/off regs,
init regs (233), 3 resolutions (V3 scalars + stream config + 87 regs each), pixel array 4000x3000, few sensor scalars.
Not changed: EEPROM/OTP (IMX476 OTP), gain formulas (empty in both), module/lens config, tuning (separate file).
v5: resolutions rebuilt in tree order with own sub-objects per mode (see below).
usage: make-imx258-v5.py <V2 imx476 module> <V3 imx258 module> <out>"""
import sys, os, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from v2lib import V2
from v3lib import V3

src2, src3, out = sys.argv[1:4]
if os.path.exists(out): sys.exit('exists: ' + out)
w = V2(src2); v = V3(src3)
assert bytes(w.b[0x28:0x3f]) == b'Parameter Parser V2.0.0' and v.b[0x28:0x3f] == b'Parameter Parser V3.0.1'

next_id = max(x['id'] for x in w.syms) + 1
new_syms = []          # (id, name, off, size)
new_data = bytearray()
base = w.blobsize      # appended data starts at the old blob end (blob-relative)

def alloc(name, data):
    global next_id, new_data
    sid = next_id; next_id += 1
    off = base + len(new_data)
    new_data += data
    while len(new_data) % 8: new_data += b'\0'
    new_syms.append((sid, name, off, len(data)))
    return sid, off

def patch_new(off, data):
    o = off - base; new_data[o:o + len(data)] = data

def q8(vals): return b''.join(struct.pack('<Q', x & 0xffffffffffffffff) for x in vals)

# ---------- V3 readers ----------
def v3sym(i): return v.byid[i]
def v3vals(i, n):
    s = v3sym(i); assert s['size'] >= 4 * n, (s, n)
    return v.us(s['off'], n)
def v3regs(rid, count):
    s = v3sym(rid); assert s['size'] == 40 * count, (s, count)
    regs = []
    for k in range(count):
        e = v.us(s['off'] + 40 * k, 10)
        sc, sid_, addr, dc, did, at, dt, op, lc, lid = e
        assert sc == 0 and dc >= 1, e
        data = v3vals(did, dc)
        delay = v3vals(lid, 1)[0] if lc else 0
        assert lc in (0, 1), e
        regs.append((addr, data, at, dt, op, delay, lc))
    return regs

# ---------- V2 writer for a register array ----------
def v2regs(regs):
    arr_id, arr_off = alloc('regSetting', bytes(80 * len(regs)))
    elems = []
    for addr, data, at, dt, op, delay, lc in regs:
        sa, _ = alloc('slaveAddr', b'')
        rd, _ = alloc('registerData', q8(data))
        dl, _ = alloc('delayUs', q8([delay]))
        elems.append(q8([0, sa, addr, len(data), rd, at, dt, op, 1, dl]))
    patch_new(arr_off, b''.join(elems))
    return len(regs), arr_id

def sdd_set(idx, val): w.setq(w.byid[1]['off'] + 8 * idx, val)
def sdd(idx): return w.q(w.byid[1]['off'] + 8 * idx)
def dbl3(lo, hi): return lo | (hi << 32)

a3 = v.us(v.byid[1]['off'], 141)   # V3 sensorDriverData
log = []

# --- slave info / id
assert sdd(5) == 0x34 and sdd(8) == 0x16 and sdd(9) == 0x476 and a3[7] == 0x20 and a3[10] == 0x16 and a3[11] == 0x258
sdd_set(5, 0x20); sdd_set(9, 0x258); sdd_set(11, a3[14]); log.append('slave 0x20 id 0x258 i2cmode %d' % a3[14])
# --- sensor name
for sid in (4, 3001):
    s = w.byid[sid]; assert s['name'] == 'sensorName' and bytes(w.b[w.blob + s['off']:w.blob + s['off'] + 6]) == b'imx476'
    w.b[w.blob + s['off']:w.blob + s['off'] + 8] = b'imx258\0\0'
# --- power up / down: V3 elements [type, value, delay] -> V2 3 x u64
assert (sdd(12), sdd(13), sdd(14), sdd(15)) == (6, 5, 5, 6)
for cidx, (c3, i3) in ((12, (a3[15], a3[16])), (14, (a3[17], a3[18]))):
    vals = v3vals(i3, 3 * c3)
    nid, _ = alloc('powerSetting', q8(vals))
    sdd_set(cidx, c3); sdd_set(cidx + 1, nid); log.append('power %d elems %s' % (c3, [hex(x) for x in vals]))
# --- exposure/gain register addresses must already match (Sony CCS)
assert [sdd(i) for i in (16, 17, 18, 19, 20, 23)] == [a3[i] for i in (19, 20, 21, 22, 23, 28)]
# --- scalars
assert sdd(42) == dbl3(a3[55], a3[56]) if False else True
sdd_set(43, dbl3(a3[57], a3[58]) if a3[57] or a3[58] else sdd(43))
assert sdd(46) == 0x3d and sdd(49) == 0xfff5
sdd_set(46, a3[61]); sdd_set(49, a3[64]); log.append('lineOffset %d maxLineCount 0x%x' % (a3[61], a3[64]))
# --- group hold on/off, stream on/off (4 single-register arrays)
for k, (ci, ii) in enumerate(((85, 86), (87, 88), (89, 90), (91, 92))):
    assert a3[ci] == 1 and sdd(67 + 2 * k) == 1
    c, nid = v2regs(v3regs(a3[ii], 1)); sdd_set(68 + 2 * k, nid)
# --- init settings
init3 = v.us(v.byid[a3[102]]['off'], 3)            # [0, count, id]
c, nid = v2regs(v3regs(init3[2], init3[1]))
s = w.byid[sdd(82)]; assert s['name'] == 'initSettings'
w.setq(s['off'] + 8, c); w.setq(s['off'] + 16, nid); log.append('init %d regs' % c)
# --- pixel array / dimension
sdd_set(92, a3[116]); sdd_set(93, a3[117])
d = w.byid[sdd(91)]; assert d['name'] == 'dimension'
for k, x in enumerate(v3vals(a3[115], 4)): w.setq(d['off'] + 8 * k, x)
sdd_set(100, dbl3(a3[124], a3[125])); sdd_set(101, dbl3(a3[126], a3[127]))
# --- resolutions (v5): same tree order as the IMX476 original - resolutionData first, then for every mode its OWN
# sub-objects in this order: streamConfiguration, downScaleFactor, integrationInfo, regSetting (+ slaveAddr/registerData/
# delayUs per register), ZZHDRInfo, HDR3ExposureInfo, RemosaicTypeInfo, capability, ADCReadoutTime, mipiFlags,
# maxAnalogGain. v2..v4 shared the IMX476 mode-0 sub-objects and put resolutionData after its children: the user-mode
# CamX parser (QcDeviceMFT7280.dll) rejected that ("Failed to parser binary header data ... sensorDriverData").
ri3 = v.us(v.byid[a3[52]]['off'], 4)                # [1, sensorVersion id, count, resolutionData id]
nres = ri3[2]; r3 = v.byid[ri3[3]]
ri2 = w.byid[sdd(41)]; assert ri2['name'] == 'resolutionInfo'
r2 = w.byid[w.q(ri2['off'] + 24)]; tmpl = w.qs(r2['off'], 38)   # IMX476 mode 0 as template
def tq(i): s = w.byid[tmpl[i]]; return bytes(w.b[w.blob + s['off']:w.blob + s['off'] + s['size']])
names = [w.byid[tmpl[i]]['name'] for i in (13, 17, 25, 27, 29, 31, 33, 35, 37)]
assert names == ['downScaleFactor', 'integrationInfo', 'ZZHDRInfo', 'HDR3ExposureInfo', 'RemosaicTypeInfo',
                 'capability', 'ADCReadoutTime', 'mipiFlags', 'maxAnalogGain'], names
assert [tmpl[i] for i in (12, 16, 24, 26, 28, 30, 32, 34, 36)] == [1, 1, 0, 0, 0, 1, 1, 0, 1]
rid, roff = alloc('resolutionData', bytes(304 * nres))
for k in range(nres):
    e = v.us(r3['off'] + 192 * k, 48)
    assert v.byid[e[40]]['name'] == 'ADCReadoutTime' and e[39] in (0, 1)
    adcq = dbl3(*v3vals(e[40], 2)) if e[39] else struct.unpack('<Q', tq(33))[0]   # V3 value, else IMX476 template
    n = list(tmpl)
    sc = v3vals(e[2], 8); n[0] = e[0]; n[1] = 1; n[2], _ = alloc('streamConfiguration', q8(sc))
    n[3:8] = e[3:8]; n[8] = e[8]; n[9] = e[9]; n[10] = dbl3(e[10], e[11]); n[11] = e[12]
    n[13], _ = alloc('downScaleFactor', tq(13))
    n[14] = e[15]
    n[17], _ = alloc('integrationInfo', tq(17))
    c, regid = v2regs(v3regs(e[20], e[19])); n[18] = c; n[19] = regid
    n[25], _ = alloc('ZZHDRInfo', tq(25)); n[27], _ = alloc('HDR3ExposureInfo', tq(27))
    n[29], _ = alloc('RemosaicTypeInfo', tq(29)); n[31], _ = alloc('capability', tq(31))
    n[33], _ = alloc('ADCReadoutTime', q8([adcq]))
    n[35], _ = alloc('mipiFlags', tq(35)); n[37], _ = alloc('maxAnalogGain', tq(37))
    patch_new(roff + 304 * k, q8(n))
    log.append('res%d %dx%d llpck %d fll %d opclk %d fps %.3f lanes %d regs %d adc %.1f' % (k, sc[4], sc[5], e[3], e[4],
               e[7], struct.unpack('<d', struct.pack('<Q', n[10]))[0], e[12], c,
               struct.unpack('<d', struct.pack('<Q', adcq))[0]))
w.setq(ri2['off'] + 16, nres); w.setq(ri2['off'] + 24, rid)

# ---------- write file: header + old symtab + new symbols + blob(old+new) + section 2 ----------
b = w.b
h = list(struct.unpack_from('<12Q', b, 0x98))
symoff, symsize, blob, blobsize, s2off, s2size = h[2], h[3], h[5], h[6], h[8], h[9]
assert symoff + symsize == blob and blob + blobsize == s2off and s2off + s2size == len(b)
syms = bytearray()
for sid, name, off, size in new_syms:
    nb = name.encode(); assert len(nb) < 32
    syms += struct.pack('<Q', sid) + nb.ljust(32, b'\0') + struct.pack('<4Q', 0, 0xffffffff, off, size)
nsymsize = symsize + len(syms); nblob = symoff + nsymsize; nblobsize = blobsize + len(new_data)
ns2 = nblob + nblobsize
o = bytearray(b[:0xe8])
struct.pack_into('<Q', o, 0x98 + 3 * 8, nsymsize)
struct.pack_into('<Q', o, 0x98 + 5 * 8, nblob); struct.pack_into('<Q', o, 0x98 + 6 * 8, nblobsize)
struct.pack_into('<Q', o, 0x98 + 8 * 8, ns2)
o += b[symoff:symoff + symsize] + syms + b[blob:blob + blobsize] + new_data + b[s2off:s2off + s2size]
assert struct.unpack_from('<I', o, 0x1c)[0] == len(b)
struct.pack_into('<I', o, 0x1c, len(o))
open(out, 'wb').write(o)
print('\n'.join(log)); print('new symbols', len(new_syms), 'new data', len(new_data), 'size', len(o))
