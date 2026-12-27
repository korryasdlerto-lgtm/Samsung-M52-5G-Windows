#!/usr/bin/env python3
"""Builds a Qualcomm 'Parameter Parser V2.0.0' sensor module for the M52 macro camera GC5035 (CCI1 master 0, 0x3f, CSIPHY3, 2 lanes)
from the A52s truly_imx476 V2 module (layout) + Samsung V3.0.1 com.samsung.sensormodule.4_lsi_gc5035_macro.bin (values).
Derived from ../camera-main-20261219/make-s5kgw3.py. Differences:
- one mode, 2576x1932 at 30 fps, one stream;
- sensorName imx476 -> ov2740: in our QcDeviceMFT7280-gc5035.dll this name is the GC5035 library (patch-mft-gc5035.py). It writes a digital
  gain, so the digital gain limit is 2.0 as in V3;
- 8-bit registers; the exposure registers are fixed in the library, the addresses here only follow V3;
- the chip id is read as in V3: 16-bit read at 0xf0f1 = 0x3540 (the second address byte is a write to a read-only register);
- group hold: V3 has a dummy 16-bit register 0x104 that its own library never sends. Here "fe=0" (select page 0) instead.
usage: make-gc5035.py <tools dir> <V2 imx476 module> <V3 gc5035 module> <out>"""
import sys, os, struct
sys.path.insert(0, sys.argv[1])
from v2lib import V2
from v3lib import V3

src2, src3, out = sys.argv[2:5]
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
assert sdd(5) == 0x34 and sdd(8) == 0x16 and sdd(9) == 0x476 and a3[7] == 0x7e and a3[10] == 0xf0f1 and a3[11] == 0x3540
assert (a3[8], a3[9]) == (2, 2) == (sdd(6), sdd(7))
sdd_set(5, 0x7e); sdd_set(8, 0xf0f1); sdd_set(9, 0x3540); sdd_set(11, 1); log.append('slave 0x7e id 0x3540 at 0xf0f1 i2cmode 1')
# --- sensor name (same length)
for sid in (4, 3001):
    s = w.byid[sid]; assert s['name'] == 'sensorName' and bytes(w.b[w.blob + s['off']:w.blob + s['off'] + 6]) == b'imx476'
    w.b[w.blob + s['off']:w.blob + s['off'] + 6] = b'ov2740'
# --- power up / down: V3 elements [type, value, delay] -> V2 3 x u64
assert (sdd(12), sdd(13), sdd(14), sdd(15)) == (6, 5, 5, 6)
for cidx, (c3, i3) in ((12, (a3[15], a3[16])), (14, (a3[17], a3[18]))):
    vals = v3vals(i3, 3 * c3)
    nid, _ = alloc('powerSetting', q8(vals))
    sdd_set(cidx, c3); sdd_set(cidx + 1, nid); log.append('power %d elems %s' % (c3, [hex(x) for x in vals]))
# --- exposure/gain register addresses
assert [a3[i] for i in (21, 23, 28, 33)] == [0x41, 3, 0xb6, 1] and v3vals(a3[34], 1) == [0xb1]
for i2, i3 in zip((16, 17, 18, 19, 20, 23), (19, 20, 21, 22, 23, 28)): sdd_set(i2, a3[i3])
s = w.byid[sdd(27)]; assert s['name'] == 'digitalGlobalGainAddr' and s['size'] == 8; w.setq(s['off'], 0xb1)
# --- scalars
assert sdd(42) == 0x4030000000000000 and sdd(43) == 0x3ff0000000000000   # max analog gain 16, digital 1
assert sdd(46) == 0x3d and sdd(49) == 0xfff5
assert (a3[55], a3[56], a3[57], a3[58]) == (0, 0x40300000, 0, 0x40000000) and a3[64] == 0x1d85
sdd_set(43, 0x4000000000000000); sdd_set(46, a3[61]); sdd_set(49, a3[64])
s = w.byid[sdd(51)]; assert s['name'] == 'minLineCount' and s['size'] == 8 and a3[65] == 1; w.setq(s['off'], v3vals(a3[66], 1)[0])
log.append('digital 2.0 lineOffset %d maxLineCount %d minLineCount %d' % (a3[61], a3[64], v3vals(a3[66], 1)[0]))
# --- MIPI lanes: V3 0x0010 (2 lanes) instead of 0x3210
l3 = [x for x in v.syms if x['name'] == 'laneAssign']; l2 = [x for x in w.syms if x['name'] == 'laneAssign']; assert len(l2) == len(l3) == 1
lane = struct.unpack_from('<H', v.b, v.blob + l3[0]['off'])[0]; assert lane == 0x0010 and w.q(l2[0]['off']) == 0x3210
w.setq(l2[0]['off'], lane); log.append('laneAssign %#x' % lane)
# --- group hold on/off, stream on/off (4 single-register arrays)
for k, (ci, ii) in enumerate(((85, 86), (87, 88), (89, 90), (91, 92))):
    assert a3[ci] == (2, 2, 1, 1)[k] and sdd(67 + 2 * k) == 1
    rr = v3regs(a3[ii], a3[ci])
    if k > 1: assert rr[0][0] == 0x104; rr = [(0xfe, [0], 1, 1, 0, 0, 0)]
    c, nid = v2regs(rr); sdd_set(67 + 2 * k, c); sdd_set(68 + 2 * k, nid); log.append('array %d %s' % (k, [(hex(x[0]), [hex(y) for y in x[1]]) for x in rr]))
# --- init settings
init3 = v.us(v.byid[a3[102]]['off'], 3)            # [0, count, id]
c, nid = v2regs(v3regs(init3[2], init3[1]))
s = w.byid[sdd(82)]; assert s['name'] == 'initSettings'
w.setq(s['off'] + 8, c); w.setq(s['off'] + 16, nid); log.append('init %d regs' % c)
# --- pixel array / dimension
sdd_set(92, a3[116]); sdd_set(93, a3[117])
d = w.byid[sdd(91)]; assert d['name'] == 'dimension'
assert v3vals(a3[115], 4) == [0, 0, 0, 0] and (a3[116], a3[117]) == (2592, 1944)
for k, x in enumerate((0, 0, 2592, 1944)): w.setq(d['off'] + 8 * k, x)
sdd_set(100, dbl3(a3[124], a3[125])); sdd_set(101, dbl3(a3[126], a3[127]))
# --- resolutions (v5): same tree order as the IMX476 original - resolutionData first, then for every mode its OWN
# sub-objects in this order: streamConfiguration, downScaleFactor, integrationInfo, regSetting (+ slaveAddr/registerData/
# delayUs per register), ZZHDRInfo, HDR3ExposureInfo, RemosaicTypeInfo, capability, ADCReadoutTime, mipiFlags,
# maxAnalogGain. v2..v4 shared the IMX476 mode-0 sub-objects and put resolutionData after its children: the user-mode
# CamX parser (QcDeviceMFT7280.dll) rejected that ("Failed to parser binary header data ... sensorDriverData").
ri3 = v.us(v.byid[a3[52]]['off'], 4)                # [1, sensorVersion id, count, resolutionData id]
modes = (0,); nres = len(modes); r3 = v.byid[ri3[3]]
ri2 = w.byid[sdd(41)]; assert ri2['name'] == 'resolutionInfo'
r2 = w.byid[w.q(ri2['off'] + 24)]; tmpl = w.qs(r2['off'], 38)   # IMX476 mode 0 as template
def tq(i): s = w.byid[tmpl[i]]; return bytes(w.b[w.blob + s['off']:w.blob + s['off'] + s['size']])
names = [w.byid[tmpl[i]]['name'] for i in (13, 17, 25, 27, 29, 31, 33, 35, 37)]
assert names == ['downScaleFactor', 'integrationInfo', 'ZZHDRInfo', 'HDR3ExposureInfo', 'RemosaicTypeInfo',
                 'capability', 'ADCReadoutTime', 'mipiFlags', 'maxAnalogGain'], names
assert [tmpl[i] for i in (12, 16, 24, 26, 28, 30, 32, 34, 36)] == [1, 1, 0, 0, 0, 1, 1, 0, 1]
rid, roff = alloc('resolutionData', bytes(304 * nres))
for k, m in enumerate(modes):
    e = v.us(r3['off'] + 192 * m, 48); assert e[1] == 1 and e[0] == 3 and e[12] == 2   # image only, RGGB, 2 lanes
    assert v.byid[e[40]]['name'] == 'ADCReadoutTime' and e[39] in (0, 1)
    adcq = dbl3(*v3vals(e[40], 2)) if e[39] else struct.unpack('<Q', tq(33))[0]   # V3 value, else IMX476 template
    n = list(tmpl)
    sc = v3vals(e[2], 8); n[0] = e[0]; n[1] = 1; n[2], _ = alloc('streamConfiguration', q8(sc))
    n[3:8] = e[3:8]; n[8] = 1; n[9] = 1; n[10] = dbl3(e[10], e[11]); n[11] = e[12]
    n[13], _ = alloc('downScaleFactor', tq(13))
    n[14] = e[15]
    n[17], _ = alloc('integrationInfo', tq(17))
    c, regid = v2regs(v3regs(e[20], e[19])); n[18] = c; n[19] = regid
    n[25], _ = alloc('ZZHDRInfo', tq(25)); n[27], _ = alloc('HDR3ExposureInfo', tq(27))
    n[29], _ = alloc('RemosaicTypeInfo', tq(29)); n[31], _ = alloc('capability', tq(31))
    n[33], _ = alloc('ADCReadoutTime', q8([adcq]))
    n[35], _ = alloc('mipiFlags', tq(35)); n[37], _ = alloc('maxAnalogGain', tq(37))
    patch_new(roff + 304 * k, q8(n))
    log.append('cfa %d ' % e[0] + 'res%d %dx%d llpck %d fll %d opclk %d fps %.3f lanes %d regs %d adc %.1f' % (k, sc[4], sc[5], e[3], e[4],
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
