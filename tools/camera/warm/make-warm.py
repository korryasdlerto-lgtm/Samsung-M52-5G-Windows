#!/usr/bin/env python3
"""Tuning copy for the main camera without the warm white balance correction, and the slot file that points to it.
usage: make-warm.py <com.qti.tuned.truly_imx476.bin> <SCFG_REAR_M52_S5KGW3_64V7.bin> <out dir>"""
import sys, struct, hashlib, os
t = bytearray(open(sys.argv[1], 'rb').read()); s = open(sys.argv[2], 'rb').read(); D = 0x6fec8
assert hashlib.sha256(t).hexdigest().startswith('ee6ba30b') and hashlib.sha256(s).hexdigest().startswith('fe76757e')
g = []                                                     # module table: name, branch, offset, size, id
for p in range(0xf0, 0xe8 + 0x6fde0 - 0x47, 0x48):
    if t[p:p + 0x28].split(b'\0')[0] == b'triglGAV1':
        br, _, of, sz, _ = struct.unpack_from('<iIQQQ', t, p + 0x28); g.append((br, D + of, sz))
assert [(x[0], x[2]) for x in g] == [(5, 136), (773, 136)]  # 5 = common branch, 773 = sensor mode 0
en = [struct.unpack_from('<I', t, a + 0x28)[0] for _, a, _ in g]; assert en == [1, 0]
struct.pack_into('<I', t, g[0][1] + 0x28, 0)               # "Adjust gain Enable" = 0
old, new = b'com.qti.tuned.truly_imx476.bin', b'com.qti.tuned.m52_s5kgw3v1.bin'
assert len(old) == len(new) and s.count(old) == 1
for n, d in ((new.decode(), bytes(t)), ('SCFG_REAR_M52_S5KGW3_64V7N.bin', s.replace(old, new))): open(os.path.join(sys.argv[3], n), 'xb').write(d)
