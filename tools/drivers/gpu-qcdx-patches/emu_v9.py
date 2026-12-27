"""Runs the DSI state function +0x127fc0 of the original driver, v8 and v9 in Unicorn.
Usage: emu_v9.py <unicorn dir> <original> <v8> <v9>"""
import sys, struct; sys.path.insert(0, sys.argv[1])
from unicorn import *; from unicorn.arm64_const import *
B, H, S, K = 0x140000000, 0x20000000, 0x30000000, 0x50000000
INC = 156250                                              # 15.625 ms tick
class Drv:
    def __init__(s, path):
        d = open(path, 'rb').read(); pe = struct.unpack_from('<I', d, 0x3c)[0]
        n, o = struct.unpack_from('<H', d, pe + 6)[0], struct.unpack_from('<H', d, pe + 20)[0]
        u = s.u = Uc(UC_ARCH_ARM64, UC_MODE_ARM); u.mem_map(B, 0x400000)
        for i in range(n):
            vs, va, rs, rp = struct.unpack_from('<IIII', d, pe + 24 + o + 40 * i + 8); u.mem_write(B + va, d[rp:rp + min(rs, vs)])
        for r in (0x11160, 0x11118, 0xf0900): u.mem_write(B + r, struct.pack('<I', 0xd65f03c0))      # log calls -> ret
        u.mem_write(B + 0x128260, struct.pack('<Q', K))                                              # tick count address
        for a in (H, S, K): u.mem_map(a, 0x10000)
        u.mem_write(B + 0x284840, struct.pack('<Q', H)); u.mem_write(B + 0x2347c0, struct.pack('<I', INC))
        s.st = H + 0xb38; s.race = None
        u.mem_write(s.st + 0x10, struct.pack('<Q', B + 0x1f3890)); s.set(0, 0)
        u.hook_add(UC_HOOK_CODE, s.hook, begin=B + 0x128070, end=B + 0x128070)
    def hook(s, u, a, sz, x):
        if s.race is not None: u.mem_write(s.st + 8, struct.pack('<I', s.race))
    def set(s, cur, ts, lock=0, credit=0xffffffff): s.u.mem_write(s.st, struct.pack('<IIII', lock, ts & 0xffffffff, cur, credit))
    def tick(s, t): s.u.mem_write(K, struct.pack('<Q', t))
    def get(s): return struct.unpack('<IIII', s.u.mem_read(s.st, 16))
    def req(s, r):
        u = s.u; u.mem_write(S + 0x100, struct.pack('<QQQI', S + 0x118, 0, 0, r)); u.mem_write(S + 0x118, struct.pack('<I', r))
        keep = {UC_ARM64_REG_X19 + i: 0x1111 * (i + 1) for i in range(10)}
        for k, v in keep.items(): u.reg_write(k, v)
        for k, v in ((UC_ARM64_REG_X0, S + 0x100), (UC_ARM64_REG_X1, 0), (UC_ARM64_REG_SP, S + 0x8000), (UC_ARM64_REG_LR, B + 0x1000)): u.reg_write(k, v)
        u.emu_start(B + 0x127fc0, B + 0x1000, count=3000)
        assert u.reg_read(UC_ARM64_REG_PC) == B + 0x1000 and u.reg_read(UC_ARM64_REG_SP) == S + 0x8000, 'did not return'
        assert all(u.reg_read(k) == v for k, v in keep.items()), 'callee-saved registers'
        return u.reg_read(UC_ARM64_REG_W0)
orig, v8, v9 = (Drv(p) for p in sys.argv[2:5])
cnt = bad = 0
def check(name, got, want):
    global cnt, bad; cnt += 1
    if got != want: bad += 1; print('BAD', name, 'got', got, 'want', want)
ms = lambda t: t * INC // 10000
def one(drv, cur, r, t, ts, lock=0):
    drv.tick(t); drv.set(cur, ts, lock); return drv.req(r), drv.get()
for t in (1000, 2 ** 33 // (INC // 10000) + 7):           # the second one is past the 32 bit wrap of the ms value
    for cur in range(5):
        for r in range(5):
            for age in (-16, 0, 15, 25 << cur):            # not expired: exactly like the original driver
                a, c = (one(x, cur, r, t, ms(t) - age) for x in (orig, v9)); check(('fresh', cur, r, age), c, a)
            for age in ((25 << cur) + 1, 5000):            # expired: like v8 (row 0)
                a, c = (one(x, cur, r, t, ms(t) - age) for x in (v8, v9)); check(('expired', cur, r, age), c, a)
            a, c = (one(x, cur, r, t, ms(t), 1) for x in (orig, v9)); check(('lock busy', cur, r), c, a)
# scenes, all within one tick
def scene(drv, steps):
    drv.tick(1000); drv.set(0, 0); return ['ok' if drv.req(r) == 0 else 'refused' for r in steps]
for name, steps, w9, w8 in (
        ('power operation during a frame, then frame done', (1, 4, 0, 4, 0), ['ok', 'refused', 'ok', 'ok', 'ok'], ['ok'] * 5),
        ('second frame during a frame, then frame done', (1, 1, 0, 1), ['ok', 'refused', 'ok', 'ok'], ['ok'] * 4),
        ('frame during a command, then command done', (2, 1, 0, 1), ['ok', 'refused', 'ok', 'ok'], ['ok'] * 4)):
    g9, g8, go = scene(v9, steps), scene(v8, steps), scene(orig, steps); print(name, steps, 'v8', g8, 'v9', g9)
    check(name, g9, w9); check(name + ' = original', g9, go); check(name + ' v8', g8, w8)
# "frame done" never comes: the next frame must pass after the limit
v9.tick(1000); v9.set(0, 0); v9.req(1); t = 1000
while v9.req(1): t += 1; v9.tick(t); assert t < 1100, 'blocked for ever'
print('lost "frame done": next frame after %d ms' % (ms(t) - ms(1000))); check('lost done', 50 < ms(t) - ms(1000) <= 70, True)
# the state changes between the first read and the lock
for x, want in ((orig, 0), (v9, 0x810)):
    x.tick(1000); x.set(0, ms(1000)); x.race = 2; got = x.req(1); x.race = None; check('race', got, want)
print('cases', cnt, 'bad', bad); sys.exit(bool(bad))
