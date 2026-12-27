#!/usr/bin/env python3
"""Runs the cave of patch 12 from the patched driver, instruction by instruction
(decoded by llvm-objdump), and checks which DCS commands go out. Usage: sim_v12.py <disassembly of +0xf9720..+0xf98a4>"""
import re, sys, random
I = {}
for l in open(sys.argv[1]):
    m = re.match(r'\s*1400([0-9a-f]+):\s+(\S+)\s*(.*)', l)
    if m: I[int(m[1], 16)] = (m[2], re.sub(r'\s*(//|<).*', '', m[3]).strip())
M64 = (1 << 64) - 1
class Sim:
    def __init__(s): s.mem = {}; s.fail = 0; s.sent = []
    def rd(s, a, n): return sum(s.mem.get(a + i, 0) << 8 * i for i in range(n))
    def wr(s, a, n, v):
        for i in range(n): s.mem[a + i] = v >> 8 * i & 255
    def level(s, v, t):
        x = {i: 0xdead0000 + i for i in range(31)}; sp = 0x800000; x[12] = v; x[22] = 0; x[25] = 0x5555
        s.wr(sp + 0x20, 4, 0x39 | 0x51 << 8 | (v >> 8) << 16 | (v & 255) << 24); s.sent = []
        def g(r): return 0 if r in ('wzr', 'xzr') else sp if r == 'sp' else x[int(r[1:])] & (M64 if r[0] == 'x' else 0xffffffff)
        def p(r, v): 
            if r not in ('wzr', 'xzr'): x[int(r[1:])] = v & (M64 if r[0] == 'x' else 0xffffffff)
        def val(o): return int(o[1:], 0) if o[0] == '#' else g(o)
        pc, Z, C, n = 0xf989c, 0, 0, 0
        while pc != 0xf98a0:
            n += 1; assert n < 200
            op, a = I[pc]; A = [y.strip() for y in re.split(r',\s*(?![^\[]*\])', a)]; nx = pc + 4
            tgt = lambda y: int(y, 16) - 0x140000000
            mm = re.search(r'\[(\w+)(?:, #(\w+))?\]', a)
            if mm: ad = g(mm[1]) + int(mm[2] or '0', 0)
            if op == 'adrp': p(A[0], tgt(A[1]))
            elif op == 'add': p(A[0], g(A[1]) + val(A[2]))
            elif op == 'sub': p(A[0], g(A[1]) - val(A[2]))
            elif op == 'lsr': p(A[0], g(A[1]) >> val(A[2]))
            elif op == 'mov': p(A[0], val(A[1]))
            elif op == 'movk': p(A[0], g(A[0]) & 0xffff | val(A[1]) << 16); assert A[2] == 'lsl #16'
            elif op == 'ldur': p(A[0], s.rd(ad, 4))
            elif op == 'bl': x[30] = pc + 4; nx = tgt(A[0])
            elif op == 'mrs': assert A[1] == 'CNTVCT_EL0'; p(A[0], int(t * 19200000) + 10**9)
            elif op == 'cmp': u, w = g(A[0]), val(A[1]); Z, C = u == w, u >= w
            elif op == 'str': s.wr(ad, 8 if A[0][0] == 'x' else 4, g(A[0]))
            elif op == 'strh': s.wr(ad, 2, g(A[0]))
            elif op == 'ldr': p(A[0], s.rd(ad, 8 if A[0][0] == 'x' else 4))
            elif op == 'ldrb': p(A[0], s.rd(ad, 1))
            elif op == 'b' and tgt(A[0]) != 0x10fc28: nx = tgt(A[0])
            elif op == 'b.eq': nx = tgt(A[0]) if Z else nx
            elif op == 'b.ls': nx = tgt(A[0]) if (not C or Z) else nx
            elif op == 'b.lo': nx = tgt(A[0]) if not C else nx
            elif op == 'cbz': nx = tgt(A[1]) if g(A[0]) == 0 else nx
            elif op == 'cbnz': nx = tgt(A[1]) if g(A[0]) else nx
            elif op == 'b':
                assert x[0] == 0 and x[1] == 0x5555 and x[5] == 0x80
                s.sent.append(bytes([x[2]] + [s.rd(x[3] + i, 1) for i in range(x[4])]).hex())
                r = 1 if s.fail and x[2] == 5 else 0; s.fail = max(0, s.fail - r)
                for i in range(19): x[i] = random.getrandbits(64)
                x[0] = r; nx = x[30]
            else: raise SystemExit('unknown ' + op)
            pc = nx
        return s.sent
V = lambda p: int(max(p, 1) / 100 * 2037 + 10.5)      # level 0 -> 1 in the driver
W = lambda v: '3951%04x' % v
OFF, ON = [['299fa5a5', c, '299f5a5a'] for c in ('0528', '0529')]
s = Sim()
assert s.level(V(53), 0) == [W(V(53))] and s.level(V(0), 1) == [W(30)] and s.level(V(53), 5) == [W(V(53))]      # slider to 0 once
r = [s.level(V(p), 10 + i * .15) for i, p in enumerate([0, 7, 0, 7, 0])]
assert r == [[W(30)], [W(V(7))], [W(30)], [W(V(7))], OFF], r
assert s.level(V(0), 11) == [W(30)] and s.level(V(53), 12) == ON + [W(V(53))] and s.level(V(53), 13) == [W(V(53))]
for i, p in enumerate([0, 7, 0, 7]): s.level(V(p), 20 + i * 1.8)                                              # too slow: no
assert s.level(V(0), 27.2) == [W(30)]; s.level(V(53), 28)
for i, p in enumerate([0, 7, 0, 60, 0, 7, 0]): q = s.level(V(p), 30 + i * .1)                                # a normal level between: no
assert q == [W(30)]; s.level(V(53), 31)
seq = [p for k in range(2) for p in (list(range(53, -1, -3)) + [0, 2, 5, 7, 5, 2])] + [0, 3, 7, 3, 0, 4, 7, 2, 0]   # smooth steps in between
q = [c for i, p in enumerate(seq) for c in s.level(V(p), 40 + i * .02)]; assert q.count('0528') == 1 and q.count('0529') == 1, q
s = Sim(); s.level(V(53), 0); [s.level(V(p), 1 + i * .15) for i, p in enumerate([0, 7, 0, 7, 0])]
s.fail = 1; a = s.level(V(53), 3); b = s.level(V(53), 3.3); assert a == b == ON + [W(V(53))] and s.level(V(53), 4) == [W(V(53))]   # lost 29h: repeated
# random sliders: 28h only as the third arrival, 29h always first after it
for k in range(300):
    s = Sim(); off = 0; t = 0
    for j in range(200):
        t += random.random() * .5; v = V(random.choice([0, 0, 3, 7, 30, 60])); c = s.level(v, t)
        if off and v > 40: assert c == ON + [W(v)]; off = 0
        elif c == OFF: assert v <= 40; off = 1
        else: assert c == [W(v)], c
print('ALL OK')
