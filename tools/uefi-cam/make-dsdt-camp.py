#!/usr/bin/env python3
"""M52 DSDT v10 (camera power for PEP), from v9 (CAMP _DEP fixed). Appends a PEP entry for \\_SB.CAMP (QCOM0A32,
qccamplatform7280) to \\_SB.PEP0.LPXC (now TSC1, AMP0 -> + CAMP). Why: the driver asks PEP (PoFx component 0) for power
and clocks and then maps camnoc registers; without a PEP entry nothing switches the camera bus on, and the M52 Linux
port showed that touching camcc with GCC_CAMERA_AHB_CLK off hangs the SoC (README 2026-10-03, stage 2).
Component 0, F0 (on), in the Linux order: gcc_camera_xo, gcc_camera_ahb, titan_top GDSC, cam_cc_gdsc, core/cpas AHB,
hf/sf AXI, camnoc AXI. F1 (off): the same in reverse, value 2. Names as in qcpep7280.sys; layout as the CAMP entry
of the Qualcomm 8250 DSDT (CLOCK name 1/2, FOOTSWITCH name 1/2). Perf state sets 0/1 = CCI0/CCI1 37.5 / 19.2 MHz as there.
No GPIOs, no rails, no bus votes yet.
usage: make-dsdt-camp.py <v9.aml> <v10.aml>"""

import sys, os
src, dst = sys.argv[1:3]
if os.path.exists(dst): sys.exit('exists: ' + dst)
d = bytearray(open(src, 'rb').read())
assert sum(d) & 0xFF == 0 and int.from_bytes(d[4:8], 'little') == len(d)

def rd_pkglen(b, p):
    lead = b[p]; n = lead >> 6
    if n == 0: return lead & 0x3F, 1
    v = lead & 0x0F
    for i in range(n): v |= b[p + 1 + i] << (4 + 8 * i)
    return v, n + 1

def enc_pkglen(body):          # body = length of everything after the PkgLength bytes
    for n in range(1, 5):
        tot = body + n
        if n == 1 and tot < 0x40: return bytes([tot])
        if n > 1 and tot < (1 << (4 + 8 * (n - 1))):
            out = [((n - 1) << 6) | (tot & 0xF)]
            for i in range(n - 1): out.append((tot >> (4 + 8 * i)) & 0xFF)
            return bytes(out)
    raise ValueError

def s(x): return b'\x0d' + x.encode() + b'\x00'
def i(v):
    if v == 0: return b'\x00'
    if v == 1: return b'\x01'
    if v < 0x100: return b'\x0a' + bytes([v])
    if v < 0x10000: return b'\x0b' + v.to_bytes(2, 'little')
    return b'\x0c' + v.to_bytes(4, 'little')
def pkg(*el):
    body = bytes([len(el)]) + b''.join(el)
    return b'\x12' + enc_pkglen(len(body)) + body


lp = d.index(b'\x08LPXC\x12'); assert d.count(b'\x08LPXC\x12') == 1
def parse(p):
    op = d[p]
    if op == 0x12:
        L, n = rd_pkglen(d, p + 1); end = p + 1 + L; cnt = d[p + 1 + n]; q = p + 2 + n; kids = []
        while q < end: k = parse(q); kids.append(k); q = k['end']
        assert q == end and len(kids) == cnt, (hex(p), cnt, len(kids))
        return {'t': 'P', 'p': p, 'end': end, 'kids': kids}
    if op == 0x0d: e = d.index(b'\x00', p); return {'t': 'S', 'p': p, 'end': e + 1, 'v': d[p + 1:e].decode()}
    if op in (0, 1): return {'t': 'I', 'p': p, 'end': p + 1, 'v': op}
    if op == 0xff: return {'t': 'I', 'p': p, 'end': p + 1, 'v': 0xFFFFFFFF}
    w = {0x0a: 1, 0x0b: 2, 0x0c: 4, 0x0e: 8}[op]
    return {'t': 'I', 'p': p, 'end': p + 1 + w, 'v': int.from_bytes(d[p + 1:p + 1 + w], 'little')}
top = parse(lp + 5)
names = [k['kids'][1]['v'] for k in top['kids']]
assert names == ['\\_SB.TSC1', '\\_SB.AMP0'], names
assert b'\\_SB.CAMP\x00' not in d[top['p']:top['end']]
on_order = [('C', 'gcc_camera_xo_clk'), ('C', 'gcc_camera_ahb_clk'), ('F', 'cam_cc_titan_top_gdsc'), ('C', 'cam_cc_gdsc_clk'),
            ('C', 'cam_cc_core_ahb_clk'), ('C', 'cam_cc_cpas_ahb_clk'), ('C', 'gcc_camera_hf_axi_clk'), ('C', 'gcc_camera_sf_axi_clk'),
            ('C', 'cam_cc_camnoc_axi_clk')]
def res(kind, name, v): return pkg(s('CLOCK' if kind == 'C' else 'FOOTSWITCH'), pkg(s(name), i(v)))
f0 = pkg(s('FSTATE'), i(0), *[res(k, n, 1) for k, n in on_order])
f1 = pkg(s('FSTATE'), i(1), *[res(k, n, 2) for k, n in reversed(on_order)])
def ps(st, clk, hz): return pkg(s('PSTATE'), i(st), pkg(s('CLOCK'), pkg(s(clk), i(3), i(hz), i(3))))
set0 = pkg(s('PSTATE_SET'), i(0), ps(0, 'cam_cc_cci_0_clk', 37500000), ps(1, 'cam_cc_cci_0_clk', 19200000))
set1 = pkg(s('PSTATE_SET'), i(1), ps(0, 'cam_cc_cci_1_clk', 37500000), ps(1, 'cam_cc_cci_1_clk', 19200000))
comp = pkg(s('COMPONENT'), i(0), f0, f1, set0, set1)
entry = pkg(s('DEVICE'), s('\\_SB.CAMP'), comp)
enc = []
q = lp
while True:
    found = None
    for p in range(q - 1, 35, -1):
        if d[p] == 0x10 and d[p + 1] >> 6 <= 3:
            L, n = rd_pkglen(d, p + 1); nm = d[p + 1 + n:p + 1 + n + 12]
            if (nm.startswith(b'\\') or nm[:1] in b'_ABCDEFGHIJKLMNOPQRSTUVWXYZ.') and p + 1 + L >= top['end'] and p + 1 + L <= len(d):
                found = p; break
        if d[p] == 0x5b and d[p + 1] == 0x82:
            L, n = rd_pkglen(d, p + 2)
            if p + 2 + L >= top['end'] and p + 2 + L <= len(d): found = p; break
    if found is None: break
    enc.append(found); q = found
print('enclosing (outer):', [(hex(p), bytes(d[p:p + 14])) for p in enc])
d[top['end']:top['end']] = entry
tp = top['p']; L, n = rd_pkglen(d, tp + 1); d[tp + 1 + n] += 1          # LPXC element count 2 -> 3
nb = enc_pkglen(L - n + len(entry)); d[tp + 1:tp + 1 + n] = nb; total = len(entry) + len(nb) - n
for p in enc:
    if d[p] == 0x10: L, n = rd_pkglen(d, p + 1); nb = enc_pkglen(L - n + total); d[p + 1:p + 1 + n] = nb; total += len(nb) - n
    else: L, n = rd_pkglen(d, p + 2); nb = enc_pkglen(L - n + total); d[p + 2:p + 2 + n] = nb; total += len(nb) - n
d[4:8] = len(d).to_bytes(4, 'little'); d[9] = 0; d[9] = -sum(d) & 0xFF
assert sum(d) & 0xFF == 0
open(dst, 'wb').write(d); print('ok', len(d), 'bytes, +', len(d) - int.from_bytes(open(src, 'rb').read()[4:8], 'little'))
