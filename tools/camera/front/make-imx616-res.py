#!/usr/bin/env python3
"""IMX616 files for the front slot \\_SB.CAMF: RES (power/clocks/pins), SCFG (probe) and CAMP_PCFG (CCI/PHY).
RES = CAMF_RES_MTP.bin with: reset gpio78 -> 79; Qualcomm PMIC votes removed (supplies come from m52s2mpb03 1.2, CamPowerFront=1);
cam_cc_mclk3_clk -> cam_cc_mclk4_clk 24 MHz; gpio68 (CAM_MCLK4) pin entry before MCLK on (D0) and after MCLK off (D3).
PCFG slot 1: 0x330010 -> 0x420010 (CCI1 master 0 = index 2, CSIPHY4). SCFG: I2C 0x34, 400 kHz, id 0x0616 at 0x0016.
usage: make-imx616-res.py <tools dir> <CAMF_RES_MTP> <CAMP_PCFG_MTP> <module name> <tuning name> <out RES> <out SCFG> <out PCFG>"""
import sys, os
sys.path.insert(0, sys.argv[1]); import aeob
src, spcfg, mod, tun, ores, oscfg, opcfg = sys.argv[2:9]
for f in (ores, oscfg, opcfg):
    if os.path.exists(f): sys.exit('exists: ' + f)
def pin(v): return ('P', [('S', 'TLMMGPIO'), ('P', [('I', x) for x in v])])
r = aeob.load(src); dev = r[1]; assert dev[1] == ('S', '\\_SB.CAMF')
n = dict(vote=0, reset=0, mclk=0)
for st in dev[3:]:
    body = st[1]; assert body[0] == ('S', 'DSTATE'); d0 = body[1][1] == 0
    keep = body[:2]
    for it in body[2:]:
        name = it[1][0][1]
        if name in ('CAM_PMIC_CNTRL_VOTE', 'PMICVREGVOTE'): n['vote'] += 1; continue
        if name == 'TLMMGPIO':
            a = it[1][1][1]; assert a[0] == ('I', 78); a[0] = ('I', 79); n['reset'] += 1
        mclk = name == 'CLOCK' and it[1][1][1][0][1] == 'cam_cc_mclk3_clk'
        if mclk: it[1][1][1][0] = ('S', 'cam_cc_mclk4_clk'); n['mclk'] += 1
        if mclk and d0: keep.append(pin([68, 1, 1, 1, 0, 2]))
        keep.append(it)
        if mclk and not d0: keep.append(pin([68, 0, 0, 0, 1, 2]))
    body[:] = keep
assert n == dict(vote=8, reset=3, mclk=2), n
aeob.save(ores, r)
aeob.save(oscfg, ('P', [('S', mod), ('S', tun), ('I', 0x150034), ('I', 0x06160016), ('I', 0)]))
p = aeob.load(spcfg); assert p[1][2] == ('I', 0x330010); p[1][2] = ('I', 0x420010); aeob.save(opcfg, p)
