#!/usr/bin/env python3
"""M52: qcdxkm7280.sys v7 -> v8. Patch 10, DSI settings at frame start, values as in the Linux msm driver.
Usage: patch_v8.py <v7 unsigned> <output>. Windows DSI offsets = Linux offsets + 4.
Function +0x126da0 writes DSI TRIG_CTRL (0x94084) whenever a command mode stream is configured.
 10a: +0x126e5c  and w9,w8,#7 -> orr w9,w8,#0x100. w8 is 0/2/4/6 from the table, so the mask did nothing.
      After the existing lsl #4 this sets bit 12, BLOCK_DMA_WITHIN_FRAME: no panel command inside a frame.
 10b: +0x126e7c  str w11,[x10,#0x84] -> b cave. The cave writes CLKOUT_TIMING_CTRL (0x940c4) = 0x1921
      (T_CLK_PRE 33, T_CLK_POST 25: msm_dsi_dphy_timing_calc_v4 at 1108 Mbit/s), repeats the store, returns.
Only for this panel and this bit rate."""
import hashlib, struct, sys
src, dst = sys.argv[1:3]
d = bytearray(open(src, 'rb').read())
assert hashlib.sha256(d).hexdigest().startswith('4ff4ca29d91db8d6'), 'unexpected input (need v7 unsigned)'
pe = struct.unpack_from('<I', d, 0x3c)[0]
n, opt = struct.unpack_from('<H', d, pe + 6)[0], struct.unpack_from('<H', d, pe + 20)[0]
for i in range(n):
    o = pe + 24 + opt + 40 * i
    if d[o:o + 8].rstrip(b'\0') == b'.text':
        vs, va, rs, rp = struct.unpack_from('<IIII', d, o + 8)
assert (vs, va, rs) == (0x178a00, 0x2000, 0x178a00), 'unexpected .text'
off = lambda rva: rp + rva - va
b = lambda frm, to: 0x14000000 | (((to - frm) >> 2) & 0x3ffffff)
CAVE, SITE, BACK = 0x17a9f0, 0x126e7c, 0x126e80
cave = [0x52800009 | (0x1921 << 5),                        # movz w9,#0x1921
        0xB9000000 | ((0xc4 // 4) << 10) | (10 << 5) | 9,  # str  w9,[x10,#0xc4]
        0xB900854B,                                        # str  w11,[x10,#0x84]  (original)
        b(CAVE + 12, BACK)]
assert CAVE + 16 == va + vs and d[off(CAVE):off(CAVE) + 16] == bytes(16), 'cave not free'
for rva, old, new in [(0x126e5c, 0x12000909, 0x32180109), (SITE, 0xB900854B, b(SITE, CAVE))]:
    assert struct.unpack_from('<I', d, off(rva))[0] == old, 'site mismatch %#x' % rva
    struct.pack_into('<I', d, off(rva), new)
    print('RVA %#x: %08x -> %08x' % (rva, old, new))
struct.pack_into('<4I', d, off(CAVE), *cave)
open(dst, 'wb').write(d)
print('written', dst, hashlib.sha256(d).hexdigest())
