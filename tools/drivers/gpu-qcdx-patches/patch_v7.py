#!/usr/bin/env python3
r"""M52: qcdxkm7280.sys v6 -> v7. Patch 9: DSC compression in DSI/INTF after display power-on.
Driver never enables DSI command-mode compression (its flag is 0, +0x126b3c skips the write and would
write CTRL2=0 anyway); at boot the values left by UEFI (DSI 0x2a8=0x3901, 0x2ac=0x21c, INTF1 0x60=0x1111)
keep the screen alive. After display off/on the block is reset -> no DSC slices -> TDR 0x117 loop + garbage.
Patch: +0xdd5d4 (str w10,[x9,#0x100], DSC DF_CTRL write) -> b cave; cave re-does the store, then writes
DSI0 0x2a8=0x3901, 0x2ac=0x21c, INTF1 0x60 |= 0x1001 via MDSS VA poi(+0x227558), and branches to +0xdd5d8.
Verified live 09.12.2026 with WinDbg (disp189): picture restored after display off/on, no 0x117."""
import hashlib, struct, sys
src, dst = sys.argv[1:3]
d = bytearray(open(src, 'rb').read())
assert hashlib.sha256(d).hexdigest().startswith('85a2ee28cdea7075'), 'unexpected input (need v6 unsigned)'
pe = struct.unpack_from('<I', d, 0x3c)[0]
nsec = struct.unpack_from('<H', d, pe + 6)[0]; opt = struct.unpack_from('<H', d, pe + 20)[0]
secs = []
for i in range(nsec):
    o = pe + 24 + opt + 40 * i
    nm = d[o:o + 8].rstrip(b'\0').decode()
    vs, va, rs, rp = struct.unpack_from('<IIII', d, o + 8)
    secs.append((nm, o, va, vs, rs, rp))
def off(rva):
    for nm, o, va, vs, rs, rp in secs:
        if va <= rva < va + max(vs, rs):
            return rp + rva - va
    raise ValueError(hex(rva))
def b(frm, to):
    return 0x14000000 | (((to - frm) >> 2) & 0x3ffffff)
def adrp(pc, target, rd):
    imm = ((target & ~0xfff) - (pc & ~0xfff)) >> 12
    return 0x90000000 | ((imm & 3) << 29) | (((imm >> 2) & 0x7ffff) << 5) | rd
def str32(rt, rn, ofs): return 0xB9000000 | ((ofs // 4) << 10) | (rn << 5) | rt
def ldr32(rt, rn, ofs): return 0xB9400000 | ((ofs // 4) << 10) | (rn << 5) | rt
def ldr64(rt, rn, ofs): return 0xF9400000 | ((ofs // 8) << 10) | (rn << 5) | rt
def addlsl12(rd, rn, imm): return 0x91400000 | (imm << 10) | (rn << 5) | rd
def movz32(rd, imm): return 0x52800000 | (imm << 5) | rd
SITE, BACK, CAVE = 0xdd5d4, 0xdd5d8, 0x17a9b8
cave = [str32(10, 9, 0x100),          # str  w10,[x9,#0x100]   (original)
        adrp(CAVE + 4, 0x227558, 16), # adrp x16, global page
        ldr64(16, 16, 0x558),         # ldr  x16,[x16,#0x558]  MDSS VA
        addlsl12(17, 16, 0x94),       # add  x17,x16,#0x94000  DSI0
        movz32(8, 0x3901),
        str32(8, 17, 0x2a8),
        movz32(8, 0x21c),
        str32(8, 17, 0x2ac),
        addlsl12(17, 16, 0x36),       # add  x17,x16,#0x36000  INTF1
        ldr32(8, 17, 0x60),
        movz32(9, 0x1001),
        0x2A090108,                   # orr  w8,w8,w9
        str32(8, 17, 0x60),
        None]
cave[-1] = b(CAVE + 4 * (len(cave) - 1), BACK)
txt = [s for s in secs if s[0] == '.text'][0]
assert txt[3] == 0x178a00, 'expected v6 .text VirtualSize'
assert CAVE + 4 * len(cave) <= txt[2] + txt[4], 'cave beyond raw data'
co = off(CAVE)
assert d[co:co + 4 * len(cave)] == bytes(4 * len(cave)), 'cave not empty'
so = off(SITE)
assert struct.unpack_from('<I', d, so)[0] == cave[0], 'site mismatch'
for k, w in enumerate(cave):
    struct.pack_into('<I', d, co + 4 * k, w)
struct.pack_into('<I', d, so, b(SITE, CAVE))
print('RVA %#x -> b %#x; cave %d instr at file %#x' % (SITE, CAVE, len(cave), co))
open(dst, 'wb').write(d)
print('written', dst, hashlib.sha256(d).hexdigest())
