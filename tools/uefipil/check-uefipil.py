#!/usr/bin/env python3
# Проверка собранного образа UEFI: есть ли внутри uefipil.cfg (FFS 21e9bdd9-...) и секция [FULL_WPSS].
# usage: python3 check-uefipil.py images/uefi-m52xq-xxx.img
import sys, struct, zlib, lzma, re, uuid
d = open(sys.argv[1], 'rb').read()
assert d[:8] == b'ANDROID!', 'not an Android boot image'
ks = struct.unpack_from('<I', d, 8)[0]
k = d[4096:4096 + ks]
fd = zlib.decompressobj(31).decompress(k) if k[:2] == b'\x1f\x8b' else k
g = uuid.UUID('21e9bdd9-6c3f-4f10-84a5-bbec322741f1').bytes_le
found = False
for m in re.finditer(rb'\x5d\x00\x00[\x00-\x80][\x00-\x04]', fd):
    try:
        x = lzma.LZMADecompressor(format=lzma.FORMAT_ALONE).decompress(fd[m.start():])
    except Exception:
        continue
    if len(x) < 0x10000:
        continue
    print('DXE volume: %d bytes' % len(x))
    print('uefipil.cfg FFS file :', 'YES' if g in x else 'NO')
    print('[FULL_WPSS] section  :', 'YES' if b'[FULL_WPSS]' in x else 'NO')
    i = x.find(b'[AUTO]')
    if i >= 0:
        print('[AUTO] list          :', x[i:i + 40].split(b'#####')[0].decode('latin-1').split())
    found = True
    break
if not found:
    print('DXE volume not found')
