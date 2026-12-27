#!/usr/bin/env python3
"""qccamfrontsensor7280.sys (A52s, b5d58f9e) -> rear-slot copy for \\_SB.CAMS (QCOM0A26). Two changes:
1) sensor interface GUID front -> rear {5e34e1c5-...} (the one qccamavs7280.sys registers for the RFC / BackSensor);
2) VA 0x140001f18 mov w20,#1 -> #0: slot number given to the platform driver (front 1, aux 2, rear 0 as in qccamrearsensor7180.sys).
usage: patch-rear.py <qccamfrontsensor7280.sys> <out>"""
import sys, uuid, hashlib, os
b = bytearray(open(sys.argv[1], 'rb').read())
assert hashlib.sha256(b).hexdigest().startswith('b5d58f9e') and not os.path.exists(sys.argv[2])
f = uuid.UUID('f27170b8-7b88-4f4a-b505-1d065616aadc').bytes_le; r = uuid.UUID('5e34e1c5-c5bc-4c7f-b6fc-e2443e45be67').bytes_le
assert b.count(f) == 1; o = b.index(f); b[o:o+16] = r
o = 0x1f18 - 0x1000 + 0x400          # .text: RVA 0x1000, raw 0x400
assert b[o:o+4] == (0x52800034).to_bytes(4, 'little'); b[o:o+4] = (0x52800014).to_bytes(4, 'little')
open(sys.argv[2], 'wb').write(b)
