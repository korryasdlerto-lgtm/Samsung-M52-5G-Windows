#!/usr/bin/env python3
"""M52: vote PPP_RESOURCE_ID_LDO17_B (pm7325 L17, WCD9385 vdd-buck) together with the touch device \\_SB.TSC1.
D0 of TSC1 (screen on): L17B on at 1.7 V (stock Samsung init-voltage and Linux minimum), mode 7 like the other votes.
D3 of TSC1: L17B vote 0 V (off), like the existing LDO7_C vote.
Binary insertion: package element counts and every enclosing PkgLength, table length and checksum are updated.
usage: make-dsdt-l17b.py <in.aml> <out.aml>"""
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

# --- find LPXC and parse its data objects (strings, integers, packages)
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
dev = top['kids'][0]; assert [k['v'] for k in dev['kids'][:2]] == ['DEVICE', '\\_SB.TSC1'], dev['kids'][:2]
d0, d3 = dev['kids'][2], dev['kids'][3]
assert d0['kids'][0]['v'] == 'DSTATE' and d0['kids'][1]['v'] == 0 and d3['kids'][0]['v'] == 'DSTATE' and d3['kids'][1]['v'] == 3
v0 = d0['kids'][2]; v3 = d3['kids'][3]
assert v0['kids'][0]['v'] == 'PMICVREGVOTE' and v0['kids'][1]['kids'][0]['v'] == 'PPP_RESOURCE_ID_LDO7_C'
assert v3['kids'][0]['v'] == 'PMICVREGVOTE' and v3['kids'][1]['kids'][0]['v'] == 'PPP_RESOURCE_ID_LDO7_C'
# encoder check: rebuild the existing LDO7_C votes and compare bytes
assert pkg(s('PMICVREGVOTE'), pkg(s('PPP_RESOURCE_ID_LDO7_C'), i(1), i(3000000), i(1), i(7), i(0), s('HLOS_DRV'), s('REQUIRED'))) == bytes(d[v0['p']:v0['end']])
assert pkg(s('PMICVREGVOTE'), pkg(s('PPP_RESOURCE_ID_LDO7_C'), i(1), i(0), i(1), i(7), i(0), s('REQUIRED'))) == bytes(d[v3['p']:v3['end']])
on = pkg(s('PMICVREGVOTE'), pkg(s('PPP_RESOURCE_ID_LDO17_B'), i(1), i(1700000), i(1), i(7), i(0), s('HLOS_DRV'), s('REQUIRED')))
off = pkg(s('PMICVREGVOTE'), pkg(s('PPP_RESOURCE_ID_LDO17_B'), i(1), i(0), i(1), i(7), i(0), s('REQUIRED')))

# --- enclosing objects with PkgLength: the packages above, Scope(\_SB.PEP0), and outer scopes found by range
chain = [d3, d0, dev, top]          # positions of opcodes 0x12 (PkgLength at p+1)
def covers(p, at):
    L, n = rd_pkglen(d, p + 1); return p < at and p + 1 + L >= at
enc = []                             # outer objects: (opcode pos, pkglen pos)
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

# --- apply: insert, then fix lengths from the inside out (positions after an insertion shift)
ins = [(v0['end'], on, d0), (v3['end'], off, d3)]
for pos, blob, _ in sorted(ins, key=lambda x: -x[0]): d[pos:pos] = blob
grow_d3 = len(off); grow_d0 = len(on)
def fix_pkg(p, grow, at_list):    # p = opcode pos (before any shift of p itself), returns extra bytes from re-encoding
    L, n = rd_pkglen(d, p + 1); nb = enc_pkglen(L - n + grow)
    d[p + 1:p + 1 + n] = nb; return len(nb) - n
# d3 is after d0 in the file; fix d3 first (its position is shifted by the d0 insertion)
p3 = d3['p'] + grow_d0; d[p3 + 1 + rd_pkglen(d, p3 + 1)[1]] += 1     # element count 4 -> 5
e3 = fix_pkg(p3, grow_d3, None)
p0 = d0['p']; d[p0 + 1 + rd_pkglen(d, p0 + 1)[1]] += 1               # element count 6 -> 7
e0 = fix_pkg(p0, grow_d0, None)
total = grow_d0 + grow_d3 + e3 + e0
e = fix_pkg(dev['p'], total, None); total += e
e = fix_pkg(top['p'], total, None); total += e
for p in enc:
    if d[p] == 0x10: L, n = rd_pkglen(d, p + 1); nb = enc_pkglen(L - n + total); d[p + 1:p + 1 + n] = nb; total += len(nb) - n
    else: L, n = rd_pkglen(d, p + 2); nb = enc_pkglen(L - n + total); d[p + 2:p + 2 + n] = nb; total += len(nb) - n
d[4:8] = len(d).to_bytes(4, 'little'); d[9] = 0; d[9] = -sum(d) & 0xFF
assert sum(d) & 0xFF == 0
open(dst, 'wb').write(d); print('ok', len(d), 'bytes, +', len(d) - int.from_bytes(open(src, 'rb').read()[4:8], 'little'))
