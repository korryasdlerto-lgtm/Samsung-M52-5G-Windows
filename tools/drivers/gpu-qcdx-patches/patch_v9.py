#!/usr/bin/env python3
"""M52: qcdxkm7280.sys v8 -> v9. Patch 11: the driver's own frame/command queue works again.
Usage: patch_v9.py <v8 unsigned> <output>.
The driver keeps one DSI state: 0 free, 1 frame, 2 panel command, 4 power operation, and a 5x5 table of allowed changes
(+0x1f3890). Frame, command and power operation may start only from 0 (4 also from 4); whoever is refused tries again.
Patch 2 (v1) made +0x127fc0 look only at row 0, because "frame done" never came. The reason was the DSI line width, fixed by
patch 5 (v3), but patch 2 stayed: a frame could start inside a command and a power operation inside a frame.
 11a: +0x1280b4  mov w8,#0 -> b +0x128158
 11b: +0x128154  cmp w20,#3 -> b +0x1281f4 : a refused request skips the log calls; their code space is used by 11c
 11c: +0x128158  new code: read the state again under the lock, take its row (as in the original driver). If the state is
      older than 25 ms << state (frame 50, command 100, power 400 ms), use row 0, so a lost "done" cannot block for ever."""
import hashlib, struct, sys
src, dst = sys.argv[1:3]
d = bytearray(open(src, 'rb').read())
assert hashlib.sha256(d).hexdigest().startswith('35311ce5f51c46c0'), 'unexpected input (need v8 unsigned)'
pe = struct.unpack_from('<I', d, 0x3c)[0]
n, opt = struct.unpack_from('<H', d, pe + 6)[0], struct.unpack_from('<H', d, pe + 20)[0]
for i in range(n):
    o = pe + 24 + opt + 40 * i
    if d[o:o + 8].rstrip(b'\0') == b'.text':
        vs, va, rs, rp = struct.unpack_from('<IIII', d, o + 8)
off = lambda rva: rp + rva - va
get = lambda rva: struct.unpack_from('<I', d, off(rva))[0]
b = lambda frm, to: 0x14000000 | (((to - frm) >> 2) & 0x3ffffff)
SITE, FAIL, CAVE, END, LIT = 0x1280b4, 0x128154, 0x128158, 0x1281f4, 0x128260
assert struct.unpack_from('<Q', d, off(LIT))[0] == 0xfffff78000000320, 'tick count literal'
adrp = get(0x12812c); assert adrp & 0x9f00001f == 0x90000009, 'adrp x9'      # same page, so only the register changes
code = [0xB9400A75,                                        # ldr  w21,[x19,#8]      state, now under the lock
        0x0B150AA8,                                        # add  w8,w21,w21,lsl #2 row (original instruction)
        0x34000000 | (14 << 5) | 21,                       # cbz  w21,out
        0x58000000 | (((LIT - (CAVE + 12)) >> 2) << 5) | 10,  # ldr x10,=TickCount
        0xF940014A,                                        # ldr  x10,[x10]
        (adrp & ~0x1f) | 11,                               # adrp x11,+0x234000
        0xB9400000 | ((0x7c0 // 4) << 10) | (11 << 5) | 11,  # ldr w11,[x11,#0x7c0]  time increment
        0x9B0B7D4A,                                        # mul  x10,x10,x11
        0xD2800000 | (0x2710 << 5) | 11,                   # mov  x11,#10000
        0x9ACB0D4A,                                        # sdiv x10,x10,x11       now, ms
        0xB9400000 | (1 << 10) | (19 << 5) | 11,           # ldr  w11,[x19,#4]      time of the last change, ms
        0x4B0B014A,                                        # sub  w10,w10,w11
        0x52800000 | (25 << 5) | 11,                       # mov  w11,#25
        0x1AC02000 | (21 << 16) | (11 << 5) | 11,          # lsl  w11,w11,w21
        0x6B0B015F,                                        # cmp  w10,w11
        0x1A800000 | (8 << 16) | (0xC << 12) | (31 << 5) | 8]  # csel w8,wzr,w8,gt
code.append(b(CAVE + 4 * len(code), SITE + 4))             # out: b +0x1280b8
assert CAVE + 4 * len(code) <= END
for rva, old, new in [(SITE, 0x52800008, b(SITE, CAVE)), (FAIL, 0x71000E9F, b(FAIL, END))]:
    assert get(rva) == old, 'site mismatch %#x %08x' % (rva, get(rva))
    struct.pack_into('<I', d, off(rva), new)
    print('RVA %#x: %08x -> %08x' % (rva, old, new))
assert get(CAVE) == 0x54000101, 'b.ne +0x128178 expected, got %08x' % get(CAVE)
struct.pack_into('<%dI' % len(code), d, off(CAVE), *code)
print('RVA %#x: %d instructions' % (CAVE, len(code)))
open(dst, 'wb').write(d)
print('written', dst, hashlib.sha256(d).hexdigest())
