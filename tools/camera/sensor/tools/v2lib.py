"""Reader for Qualcomm 'Parameter Parser V2.0.0' sensor module binaries (layout inferred from data).
symbol table at 0xe8, 0x48 per entry: id u64, name[32], type, parent, offset, size (u64); blob at hdr[5] (0x98+5*8)."""
import struct
class V2:
    def __init__(s, fn):
        s.b = bytearray(open(fn, 'rb').read())
        h = struct.unpack_from('<12Q', s.b, 0x98)
        s.symoff, s.symsize, s.blob, s.blobsize = h[2], h[3], h[5], h[6]
        s.syms = []
        for k in range(s.symsize // 0x48):
            e = s.symoff + k * 0x48
            i = struct.unpack_from('<Q', s.b, e)[0]
            name = bytes(s.b[e+8:e+0x28]).split(b'\0')[0].decode('latin1')
            t, p, o, sz = struct.unpack_from('<4q', s.b, e + 0x28)
            s.syms.append(dict(id=i, name=name, type=t, parent=p, off=o, size=sz, ent=e))
        s.byid = {x['id']: x for x in s.syms}
    def q(s, o): return struct.unpack_from('<Q', s.b, s.blob + o)[0]
    def setq(s, o, v): struct.pack_into('<Q', s.b, s.blob + o, v)
    def qs(s, o, n): return [s.q(o + 8 * k) for k in range(n)]
