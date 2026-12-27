#!/usr/bin/env python3
"""S5KGW3 files for the rear slot \\_SB.CAMS. RES = CAMS_RES_M52_IMX258 with reset gpio77 -> gpio20 and mclk2 -> mclk0 (both 19.2 MHz);
pins 64 (MCLK0) and 69/70 (CCI0) are already driven by CAMP_RES_MTP. SCFG: I2C 0x5a, 400 kHz, id 0x7309 at register 0x0000.
PCFG slot 0: 0x220000 -> 0 (rear, CCI0 master 0, CSIPHY0; the same value as in the stock CAMP_PCFG_MTP).
usage: make-main-files.py <tools dir> <CAMS_RES_M52_IMX258> <CAMP_PCFG_M52_DUAL> <out dir>"""
import sys, os; sys.path.insert(0, sys.argv[1]); import aeob
res, pcfg, d = sys.argv[2:5]; P = lambda n: os.path.join(d, n); n = dict(rst=0, mclk=0)
for f in ('CAMS_RES_M52_S5KGW3.bin', 'SCFG_REAR_M52_S5KGW3.bin', 'CAMP_PCFG_M52_MAIN.bin'): assert not os.path.exists(P(f)), f
r = aeob.load(res); assert r[1][1] == ('S', '\\_SB.CAMS')
for st in r[1][3:]:
    for it in st[1]:
        if it[0] != 'P' or len(it[1]) < 2 or it[1][1][0] != 'P': continue
        a = it[1][1][1]
        if it[1][0] == ('S', 'TLMMGPIO'): assert a[0] == ('I', 77); a[0] = ('I', 20); n['rst'] += 1
        if it[1][0] == ('S', 'CLOCK') and a[0] == ('S', 'cam_cc_mclk2_clk'): a[0] = ('S', 'cam_cc_mclk0_clk'); n['mclk'] += 1
assert n == dict(rst=3, mclk=2), n
aeob.save(P('CAMS_RES_M52_S5KGW3.bin'), r)
aeob.save(P('SCFG_REAR_M52_S5KGW3.bin'), ('P', [('S', 'com.qti.sensormodule.m52_s5kgw3v1.bin'), ('S', 'com.qti.tuned.truly_imx476.bin'), ('I', 0x15005a), ('I', 0x73090000), ('I', 0)]))
p = aeob.load(pcfg); assert p[1][1] == ('I', 0x220000) and p[1][2] == ('I', 0x420010); p[1][1] = ('I', 0); aeob.save(P('CAMP_PCFG_M52_MAIN.bin'), p)
