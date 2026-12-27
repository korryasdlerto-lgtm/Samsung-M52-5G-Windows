"""Reader for Samsung 'Parameter Parser V3.0.1' sensor modules: symtab at 0xcc (size 0x181a8 for imx258), 0x38 per entry
(id u32, name[32], type, parent, pad, offset, size u32); blob after symtab."""
import struct
class V3:
    def __init__(s, fn):
        s.b = open(fn, 'rb').read()
        h = struct.unpack_from('<10I', s.b, 0x98)
        s.symoff, s.symsize, s.blob, s.blobsize = h[5], h[6], h[8], h[9]
        s.syms = []
        for k in range(s.symsize // 0x38):
            e = s.symoff + k * 0x38
            i = struct.unpack_from('<I', s.b, e)[0]
            name = s.b[e+4:e+0x24].split(b'\0')[0].decode('latin1')
            t, p, pad, o, sz = struct.unpack_from('<5i', s.b, e + 0x24)
            s.syms.append(dict(id=i, name=name, type=t, parent=p, off=o, size=sz, pad=pad))
        s.byid = {x['id']: x for x in s.syms}
    def u(s, o): return struct.unpack_from('<I', s.b, s.blob + o)[0]
    def us(s, o, n): return [s.u(o + 4 * k) for k in range(n)]
