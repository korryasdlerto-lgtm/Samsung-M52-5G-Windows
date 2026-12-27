#!/usr/bin/env python3
"""IMX258 files for the rear slot + CAMP_PCFG for both cameras. Slot word: bits 0-3 orientation, 4-7 direction (0 rear, 1 front),
8 flash, 16-19 CCI master, 20-23 CSIPHY. Slot 0 = 0x220000 (IMX258 rear), slot 1 = 0x420010 (IMX616 front).
usage: make-rear-files.py <tools dir> <CAMF_RES_M52_IMX258> <SCFG_FRONT_M52_IMX258_v5> <CAMP_PCFG_M52_IMX616> <out dir>"""
import sys, os; sys.path.insert(0, sys.argv[1]); import aeob
res, scfg, pcfg, d = sys.argv[2:6]; P = lambda n: os.path.join(d, n)
assert not os.listdir(d)
r = aeob.load(res); assert r[1][1] == ('S', '\\_SB.CAMF'); r[1][1] = ('S', '\\_SB.CAMS'); aeob.save(P('CAMS_RES_M52_IMX258.bin'), r)
aeob.save(P('SCFG_REAR_M52_IMX258.bin'), aeob.load(scfg))
p = aeob.load(pcfg); assert p[1][0] == ('I', 0x1b) and p[1][1] == ('I', 0) and p[1][2] == ('I', 0x420010)
p[1][1] = ('I', 0x220000); aeob.save(P('CAMP_PCFG_M52_DUAL.bin'), p)
