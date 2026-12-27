#!/usr/bin/env python3
# M52 18.12.2026: PmicDxeLa (M52 module) shuts the phone down on a power-key cold boot when the key is no longer held
# (our UEFI runs it a second time after ABL, seconds after the press). 0x144e8 = the shutdown helper (gRT->ResetSystem
# EfiResetShutdown), called only by the two power-key checks. It is made to return 4 at once: mov w0,#4; ret.
import sys, hashlib
p = sys.argv[1]; d = bytearray(open(p, 'rb').read())
OFF = 0x144e8; OLD = bytes.fromhex('fd7bbfa9fd030091'); NEW = bytes.fromhex('80008052c0035fd6')
if hashlib.sha256(d).hexdigest()[:16] != '6f694e26ae3b7d10': sys.exit('PmicDxeLa.efi is not the M52 module 6f694e26…')
if d[OFF:OFF+8] != OLD: sys.exit('unexpected bytes at 0x144e8')
d[OFF:OFF+8] = NEW; open(p, 'wb').write(d); print('patched', hashlib.sha256(d).hexdigest())
