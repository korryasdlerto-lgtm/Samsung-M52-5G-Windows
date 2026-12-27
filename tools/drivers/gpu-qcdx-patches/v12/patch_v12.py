#!/usr/bin/env python3
"""M52: qcdxkm7280.sys v9 -> v12. Patch 12: panel off with the power kept (DCS 28h / 29h) for the ear in a call.
Usage: patch_v12.py <v9 unsigned> <cave12.bin: assembled cave12.s> <output>.
Brightness 0 sends DCS 51h = 10 and black still glows. Power off would silence the proximity sensor. The Linux port sends 28h
with the panel powered (boot v229). Here 28h goes out when the level arrives at the lowest one 3 times within 3.5 s (the
signal of m52phone-ui 1.7.3: 0, 7, 0, 7, 0); one move of the slider to 0 does not do it. Any higher level sends 29h, then 51h.
v10 did not react on the phone (20.12): Windows level 0 becomes level 1 (+0x3609c0: 51h = 30, v10 waited for 10), and every change
is a ramp of 500 ms, longer than the steps of the window. v11: lowest = up to 40, ramp 100 ms (12e: +0xc0384).
v11 did not switch off either (20.12): 28h/29h need the key 9F A5 A5 before and 9F 5A 5A after. v12 sends it.
 12a: +0xf9720 cbnz w0 -> b +0xf981c : the ACPI BLCP path (not in our DSDT, never taken) gives its 61 words to the cave
 12b: +0xf9724 cave12.s;  12c: +0xf989c bl +0x10fc28 -> b cave
 12d: .data VirtualSize + 0x18 rounded: state at +0x2ede30 (zeroed by the loader, same page)"""
import hashlib, struct, sys
src, cavef, dst = sys.argv[1:4]
d = bytearray(open(src, 'rb').read()); cave = list(struct.unpack('<%dI' % (len(open(cavef, 'rb').read()) // 4), open(cavef, 'rb').read()))
assert hashlib.sha256(d).hexdigest().startswith('032f1285'), 'unexpected input (need v9 unsigned)'
pe = struct.unpack_from('<I', d, 0x3c)[0]; n, opt = struct.unpack_from('<H', d, pe + 6)[0], struct.unpack_from('<H', d, pe + 20)[0]
for i in range(n):
    o = pe + 24 + opt + 40 * i; nm = d[o:o + 8].rstrip(b'\0')
    if nm == b'.text': _, va, _, rp = struct.unpack_from('<IIII', d, o + 8)
    if nm == b'.data': dh, (dvs, dva) = o + 8, struct.unpack_from('<II', d, o + 8)
off = lambda r: rp + r - va
get = lambda r: struct.unpack_from('<I', d, off(r))[0]
put = lambda r, w: struct.pack_into('<I', d, off(r), w)
b = lambda f, t: 0x14000000 | (((t - f) >> 2) & 0x3ffffff)
bl = lambda f, t: b(f, t) | 0x80000000
CBNZ, CAVE, END, CALL, RET, SEND, STATE, NOP = 0xf9720, 0xf9724, 0xf9818, 0xf989c, 0xf98a0, 0x10fc28, 0x2ede30, 0xd503201f
assert (dvs, dva) == (0xefe28, 0x1fe000) and dva + dvs <= STATE and STATE + 0x18 <= 0x2ee000, '.data layout'
assert get(CBNZ) == 0x35000000 | (((0xf981c - CBNZ) >> 2) << 5) and get(CALL) == bl(CALL, SEND), 'site mismatch'
ext = [i for i, w in enumerate(cave) if w == NOP]
assert len(ext) == 4 and ext[:2] == [0, 1] and CAVE + 4 * len(cave) <= END, (ext, len(cave))
imm = (STATE >> 12) - (CAVE >> 12)
cave[0] = 0x90000000 | ((imm & 3) << 29) | (((imm >> 2) & 0x7ffff) << 5) | 19
cave[1] = 0x91000000 | ((STATE & 0xfff) << 10) | (19 << 5) | 19
cave[ext[2]] = b(CAVE + 4 * ext[2], RET)
cave[ext[3]] = b(CAVE + 4 * ext[3], SEND)
for i, w in enumerate(cave): put(CAVE + 4 * i, w)
for r in range(CAVE + 4 * len(cave), END, 4): put(r, NOP)
put(CBNZ, b(CBNZ, 0xf981c)); put(CALL, b(CALL, CAVE))
struct.pack_into('<I', d, dh, STATE + 0x18 - dva)
assert get(0xc0384) == 0x52803e88 and get(0xc0388) == 0xb9004e88, 'ramp site'
put(0xc0384, 0x52800000 | (100 << 5) | 8)                   # 12e: mov w8,#500 -> #100
open(dst, 'wb').write(d)
print('cave', len(cave), 'words of', (END - CAVE) // 4); print('written', dst, hashlib.sha256(d).hexdigest())
