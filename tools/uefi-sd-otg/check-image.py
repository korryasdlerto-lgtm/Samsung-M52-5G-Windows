# Unpacks the DXE volume of two UEFI boot images and compares the modules. Usage: check-image.py <old img> <new img> <SdccDxe.efi> <DSDT.aml>
import sys, zlib, lzma, uuid, hashlib
LZ = uuid.UUID('ee4e5898-3914-4259-9d6e-dc7bd79403cf').bytes_le
def fd(p):
    b = open(p, 'rb').read(); r = [b]; i = b.find(b'\x1f\x8b\x08')
    while i >= 0:
        try: r.append(zlib.decompressobj(31).decompress(b[i:]))
        except zlib.error: pass
        i = b.find(b'\x1f\x8b\x08', i + 1)
    for x in r:
        j = x.find(LZ)
        while j >= 0:
            off = int.from_bytes(x[j + 16:j + 18], 'little'); hdr = j - 4
            for s in (hdr, hdr - 4):
                try: return lzma.LZMADecompressor(lzma.FORMAT_ALONE).decompress(x[s + off:])
                except (lzma.LZMAError, ValueError): pass
            j = x.find(LZ, j + 1)
    sys.exit('no DXE volume in ' + p)
def mods(v):
    s = v.find(b'_FVH') - 40; hl = int.from_bytes(v[s + 48:s + 50], 'little'); end = s + int.from_bytes(v[s + 32:s + 40], 'little')
    ext = int.from_bytes(v[s + 52:s + 54], 'little'); o = s + hl
    if ext: o = s + ext + int.from_bytes(v[s + ext + 16:s + ext + 20], 'little')
    r = {}; ap = None
    while True:
        o = s + ((o - s + 7) & ~7)
        if o + 24 > end or v[o:o + 16] == b'\xff' * 16: break
        g = str(uuid.UUID(bytes_le=v[o:o + 16])); big = v[o + 19] & 1
        n = int.from_bytes(v[o + 24:o + 32], 'little') if big else int.from_bytes(v[o + 20:o + 23], 'little')
        body = v[o + (32 if big else 24):o + n]; name = g; q = 0
        while q + 4 <= len(body):
            l = int.from_bytes(body[q:q + 3], 'little')
            if l < 4: break
            if body[q + 3] == 0x15: name = body[q + 4:q + l].decode('utf-16-le', 'ignore').strip('\0')
            q = (q + l + 3) & ~3
        if g.startswith('fc510ee7'): ap = body[4:]
        r[g] = (name, hashlib.sha256(body).hexdigest(), body); o += n
    return r, [r.get(str(uuid.UUID(bytes_le=ap[i:i + 16])), ('?',))[0] for i in range(0, len(ap) - 15, 16)]
a, la = mods(fd(sys.argv[1])); b, lb = mods(fd(sys.argv[2]))
print('modules', len(a), '->', len(b)); print('added', [b[g][0] for g in b.keys() - a.keys()], 'removed', [a[g][0] for g in a.keys() - b.keys()])
print('changed', [b[g][0] for g in a.keys() & b.keys() if a[g][1] != b[g][1]])
i = lb.index('SdccDxe') if 'SdccDxe' in lb else None; print('apriori', i, lb[i - 2:i + 3] if i else None, '| rest of order unchanged:', [x for x in lb if x != 'SdccDxe'] == la)
for f, n in ((sys.argv[3], 'SdccDxe'), (sys.argv[4], 'DSDT')):
    d = open(f, 'rb').read(); print(n, 'in new image:', any(d in x[2] for x in b.values()), '| in old image:', any(d in x[2] for x in a.values()))
