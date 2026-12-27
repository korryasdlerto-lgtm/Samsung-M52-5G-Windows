#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""(make_cat_when: copy of make_cat_any.py; the catalog time (ThisUpdate) can be fixed with M52_CAT_TIME=YYMMDDhhmmssZ,
 e.g. 240101000000Z, so the catalog is not "from the future" while the phone clock is still 2024 during Windows Setup.)
Makes the unsigned catalog of a driver package on Linux, with the same content as Inf2Cat /os:10_NI_ARM64. Sign it afterwards with osslsigncode.
Usage: make_cat.py out.cat 'ACPI\\HWID' driver.sys driver.inf     the .sys must already be signed
       make_cat.py --check reference.cat 'ACPI\\HWID' files...     rebuilds the content of an Inf2Cat catalog and compares it byte by byte"""
import datetime, hashlib, os, struct, sys, uuid

def tlv(t, *v):
    v = b''.join(v); n = len(v)
    return bytes([t]) + (bytes([n]) if n < 128 else (lambda l: bytes([0x80 | len(l)]) + l)(n.to_bytes((n.bit_length() + 7) // 8, 'big'))) + v
def oid(s):
    a = [int(x) for x in s.split('.')]; o = bytes([a[0] * 40 + a[1]])
    for x in a[2:]:
        p = [x & 127]
        while x := x >> 7: p.append(x & 127 | 128)
        o += bytes(reversed(p))
    return tlv(6, o)
seq = lambda *v: tlv(0x30, *v)
sset = lambda *v: tlv(0x31, *v)
octets = lambda v: tlv(4, v)
NULL = tlv(5); MS = '1.3.6.1.4.1.311.'; SHA256 = seq(oid('2.16.840.1.101.3.4.2.1'), NULL)
def name_value(name, value):
    return seq(tlv(0x1E, name.encode('utf-16-be')), tlv(2, bytes.fromhex('10010001')), octets((value + '\0').encode('utf-16-le')))

def pe_hash(b, alg):                            # Authenticode: without checksum, signature entry and signature
    pe = struct.unpack_from('<I', b, 60)[0]; opt = pe + 24
    magic = struct.unpack_from('<H', b, opt)[0]
    if b[pe:pe + 4] != b'PE\0\0' or magic not in (0x10B, 0x20B): raise SystemExit('not a PE file')
    d = opt + (112 if magic == 0x20B else 96) + 4 * 8; at, size = struct.unpack_from('<II', b, d); end = at if at else len(b)
    if at and at + size != len(b): raise SystemExit('data after the signature')
    return hashlib.new(alg, b[:opt + 64] + b[opt + 68:d] + b[d + 8:end]).digest()

def members(files):
    out = []
    for f in files:
        b = open(f, 'rb').read(); n = os.path.basename(f).lower(); pe = b[:2] == b'MZ'
        for alg in ('sha256', 'sha1'):
            h = pe_hash(b, alg) if pe else hashlib.new(alg, b).digest()
            a = [seq(oid(MS + '12.2.3'), sset(tlv(0x80 if pe else 0x82))), seq(oid(MS + '12.2.1'), sset(name_value('OSAttr', '2:10.0'))), seq(oid(MS + '12.2.1'), sset(name_value('File', n)))]
            if alg == 'sha256':
                kind = seq(oid(MS + '2.1.15'), seq(tlv(3, b'\x05\xa0'), tlv(0xA0, tlv(0xA2, tlv(0x80))))) if pe else seq(oid(MS + '2.1.25'), tlv(0xA2, tlv(0x80)))
                a.append(seq(oid(MS + '2.1.4'), sset(seq(kind, seq(SHA256, octets(h))))))
            out.append((h, seq(octets(h), sset(*a))))
    return [x for _, x in sorted(out)]

def ctl(files, hwid, ident, when):
    ext = [seq(oid(MS + '12.2.1'), octets(name_value('OS', '_v100_ARM64_22H2'))), seq(oid(MS + '12.2.1'), octets(name_value('HWID1', hwid.lower())))]
    return seq(seq(oid(MS + '12.1.1')), octets(ident), tlv(0x17, when), seq(oid(MS + '12.1.3'), NULL), seq(*members(files)), tlv(0xA0, seq(*ext)))

if sys.argv[1] == '--check':
    ref = open(sys.argv[2], 'rb').read(); i = ref.index(oid(MS + '12.1.1')) + 12
    ident = ref[i + 2:i + 18]; when = ref[i + 20:i + 33]
    c = ctl(sys.argv[4:], sys.argv[3], ident, when)
    if c not in ref: sys.exit('DIFFERENT')
    print('identical content,', len(c), 'bytes')
else:
    out, hwid, files = sys.argv[1], sys.argv[2], sys.argv[3:]
    c = ctl(files, hwid, uuid.uuid4().bytes, (os.environ.get('M52_CAT_TIME') or datetime.datetime.now(datetime.timezone.utc).strftime('%y%m%d%H%M%SZ')).encode())
    sd = seq(tlv(2, b'\1'), sset(), seq(oid(MS + '10.1'), tlv(0xA0, c)), sset())
    with open(out, 'xb') as f: f.write(seq(oid('1.2.840.113549.1.7.2'), tlv(0xA0, sd)))
