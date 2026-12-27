#!/usr/bin/env python3
"""qccamfrontsensor7280.sys (A52s, b5d58f9e) -> driver of the third slot \\_SB.CAMI (QCOM0A99) without the infrared flash code.
Same method as patch-rear.py + patch-rear-v2.py; every new instruction is compared with the original qccamauxsensor7280.sys:
interface GUID front -> aux, slot number 1 -> 2, platform table entry sp+192/sp+0xac -> sp+288/sp+0x10c.
usage: patch-aux-slot.py <qccamfrontsensor7280.sys> <qccamauxsensor7280.sys> <out>"""
import sys, uuid, hashlib, os
b = bytearray(open(sys.argv[1], 'rb').read()); a = open(sys.argv[2], 'rb').read()
assert hashlib.sha256(b).hexdigest().startswith('b5d58f9e') and hashlib.sha256(a).hexdigest().startswith('7af555c0') and not os.path.exists(sys.argv[3])
f = uuid.UUID('f27170b8-7b88-4f4a-b505-1d065616aadc').bytes_le; x = uuid.UUID('65528936-042e-4693-bb4f-96c419453ccb').bytes_le
assert b.count(f) == 1 and a.count(x) == 1; o = b.index(f); b[o:o+16] = x
for rva, old, new in ((0x1f18, 0x52800034, 0x52800054), (0x1f38, 0xB940C3E8, 0xB94123E8), (0x1f3c, 0x9102B3EC, 0x910433EC)):
    o = rva - 0x1000 + 0x400; n = new.to_bytes(4, 'little')
    assert b[o:o+4] == old.to_bytes(4, 'little'), hex(rva)
    assert n in a[o - 0x400:o + 0x400], 'not in the aux driver: %#x' % rva
    b[o:o+4] = n
open(sys.argv[3], 'xb').write(b)
