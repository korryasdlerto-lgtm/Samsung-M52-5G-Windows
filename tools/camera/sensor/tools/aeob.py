#!/usr/bin/env python3
"""AeoB (Qualcomm camera/PEP resource binary) reader/writer. Element = u16 type, u16 length, data.
type 0 = integer (8 bytes LE), 1 = string (NUL-terminated), 3 = package (children). File = 'AeoB' u32 total_size u32 1 + one package.
usage: aeob.py dump <file>"""
import sys, struct
def parse(b, p):
    t, n = struct.unpack_from('<HH', b, p); d = b[p + 4:p + 4 + n]
    if t == 0: return ('I', int.from_bytes(d, 'little')), p + 4 + n
    if t == 1: return ('S', d.rstrip(b'\0').decode('latin1')), p + 4 + n
    if t == 3:
        kids = []; q = p + 4
        while q < p + 4 + n: k, q = parse(b, q); kids.append(k)
        assert q == p + 4 + n
        return ('P', kids), q
    raise ValueError('type %d at %#x' % (t, p))
def load(fn):
    b = open(fn, 'rb').read(); assert b[:4] == b'AeoB'
    tot, one = struct.unpack_from('<II', b, 4); assert tot == len(b), (tot, len(b))
    root, q = parse(b, 12); assert q == len(b)
    return root
def enc(e):
    t, v = e
    if t == 'I': return struct.pack('<HH', 0, 8) + v.to_bytes(8, 'little')
    if t == 'S': d = v.encode('latin1') + b'\0'; return struct.pack('<HH', 1, len(d)) + d
    d = b''.join(enc(k) for k in v); return struct.pack('<HH', 3, len(d)) + d
def save(fn, root):
    body = enc(root); open(fn, 'wb').write(b'AeoB' + struct.pack('<II', 12 + len(body), 1) + body)
def show(e, ind=0):
    t, v = e
    if t == 'P':
        if all(k[0] != 'P' for k in v): print(' ' * ind + '[' + ', '.join(repr(k[1]) if k[0] == 'S' else hex(k[1]) for k in v) + ']'); return
        print(' ' * ind + '['); [show(k, ind + 2) for k in v]; print(' ' * ind + ']')
    else: print(' ' * ind + (repr(v) if t == 'S' else hex(v)))
if __name__ == '__main__' and sys.argv[1] == 'dump':
    r = load(sys.argv[2]); show(r)
    b = open(sys.argv[2], 'rb').read(); assert b'AeoB' + struct.pack('<II', 12 + len(enc(r)), 1) + enc(r) == b, 'round trip differs'
    print('round trip OK')
