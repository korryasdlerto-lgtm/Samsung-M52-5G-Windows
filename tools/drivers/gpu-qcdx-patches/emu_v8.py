"""Runs +0x126da0 of v7 and v8 in Unicorn and compares the DSI writes. Usage: emu_v8.py <unicorn dir> <v7> <v8>"""
import sys, struct; sys.path.insert(0, sys.argv[1])
from unicorn import *; from unicorn.arm64_const import *
def run(path, ctl, mode, te, dma):
    d = open(path, 'rb').read(); pe = struct.unpack_from('<I', d, 0x3c)[0]
    n, o = struct.unpack_from('<H', d, pe + 6)[0], struct.unpack_from('<H', d, pe + 20)[0]
    u = Uc(UC_ARCH_ARM64, UC_MODE_ARM); B = 0x140000000; u.mem_map(B, 0x400000)
    for i in range(n):
        vs, va, rs, rp = struct.unpack_from('<IIII', d, pe + 24 + o + 40 * i + 8); u.mem_write(B + va, d[rp:rp + min(rs, vs)])
    for r in (0x2000, 0x2020): u.mem_write(B + r, struct.pack('<I', 0xd65f03c0))   # stack cookie helpers -> ret
    H, S, M = 0x20000000, 0x30000000, 0x40000000
    u.mem_map(H, 0x10000); u.mem_map(S, 0x10000); u.mem_map(M, 0x100000)
    u.mem_write(B + 0x284840, struct.pack('<Q', H)); u.mem_write(B + 0x227558, struct.pack('<Q', M))
    s = H + ctl * 0x598 + 0xa4
    u.mem_write(s + 4, struct.pack('<I', 0x70)); u.mem_write(s + 0x98, struct.pack('<I', te)); u.mem_write(s + 0xac, struct.pack('<II', mode, dma))
    w = []
    u.hook_add(UC_HOOK_MEM_WRITE, lambda u, a, ad, sz, v, x: w.append((hex(ad - M), hex(v & 0xffffffff))), begin=M, end=M + 0xfffff)
    for r, v in ((UC_ARM64_REG_X0, 0), (UC_ARM64_REG_X1, ctl), (UC_ARM64_REG_X2, 0), (UC_ARM64_REG_SP, S + 0x8000), (UC_ARM64_REG_LR, B + 0x1000)): u.reg_write(r, v)
    u.emu_start(B + 0x126da0, B + 0x1000, count=2000)
    assert u.reg_read(UC_ARM64_REG_PC) == B + 0x1000 and u.reg_read(UC_ARM64_REG_SP) == S + 0x8000
    return u.reg_read(UC_ARM64_REG_W0), struct.unpack('<I', u.mem_read(s + 4, 4))[0], w
bad = 0; cnt = 0
for ctl in (0, 1):
    for mode in range(5):
        for te in (0, 1):
            for dma in range(7):
                a, c = run(sys.argv[2], ctl, mode, te, dma), run(sys.argv[3], ctl, mode, te, dma); cnt += 1
                exp = [(r, hex(int(v, 16) | 0x1000)) for r, v in a[2]]
                if mode < 4: exp.insert(0, (hex(0x940c4 + ctl * 0x2000), '0x1921'))
                if (a[0], a[1], exp) != c: bad += 1; print('DIFF', ctl, mode, te, dma, a, c)
                if (ctl, mode, te, dma) == (0, 0, 0, 3): print('our panel v7', a); print('our panel v8', c)
print('cases', cnt, 'bad', bad); sys.exit(bool(bad))
