#!/usr/bin/env python3
"""Makes the M52 IMX258 files for the Qualcomm front-sensor slot (\\_SB.CAMF) from the A52s MTP ones.
CAMF_RES_M52_IMX258.bin = CAMF_RES_MTP.bin with:
  - reset pin TLMM 78 -> 77 (CAM_RESET2 of IMX258, Linux port: XCLR gpio77, active high = run);
  - all PMIC votes removed (CAM_PMIC_CNTRL_VOTE FIXED_VREG2, PMICVREGVOTE LDO5_Q/LDO3_Q/LDO1_Q of the Qualcomm IDP/MTP board:
    on M52 the sensor supplies are on the Samsung S2MPB03 (m52s2mpb03 driver, CamPower=1: LDO3 1.8 V VIO + gpio15 VANA 2.8 V),
    and the _Q LDOs may feed other things here);
  - cam_cc_mclk3_clk 24 MHz -> cam_cc_mclk2_clk 19.2 MHz (IMX258 MCLK2 = gpio66, 19.2 MHz in the Samsung DT).
  Everything else (rail_cx, camera clocks/GDSC, the order, DELAY 10) unchanged.
SCFG_FRONT_M52_IMX258.bin = probe info: I2C 0x20 (= 0x10 << 1), flags byte 0x16 as for the 16-bit-id IMX476, id register 0x0016,
  expected id 0x0258. Module/tuning names are given as arguments (first probe test: the existing IMX476 ones).
usage: make-imx258-res.py <CAMF_RES_MTP.bin> <out RES> <out SCFG> <module name> <tuning name>"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import aeob
src, ores, oscfg, mod, tun = sys.argv[1:6]
for f in (ores, oscfg):
    if os.path.exists(f): sys.exit('exists: ' + f)
r = aeob.load(src)
dev = r[1]; assert dev[0] == ('S', 'DEVICE') and dev[1] == ('S', '\\_SB.CAMF')
removed = 0; changed = []
for st in dev[3:]:
    body = st[1]; assert body[0] == ('S', 'DSTATE')
    keep = body[:2]
    for item in body[2:]:
        name = item[1][0][1]
        if name in ('CAM_PMIC_CNTRL_VOTE', 'PMICVREGVOTE'): removed += 1; continue
        if name == 'TLMMGPIO':
            v = item[1][1][1]; assert v[0] == ('I', 78); v[0] = ('I', 77); changed.append('gpio78->77')
        if name == 'CLOCK' and item[1][1][1][0][1] == 'cam_cc_mclk3_clk':
            c = item[1][1][1]; c[0] = ('S', 'cam_cc_mclk2_clk')
            if c[2][1] == 0x16E3600: c[2] = ('I', 19200000)
            changed.append('mclk3->mclk2 %d' % c[2][1])
        keep.append(item)
    st[1][:] = keep
print('removed', removed, 'changed', changed)
aeob.save(ores, r)
aeob.save(oscfg, ('P', [('S', mod), ('S', tun), ('I', 0x00160020), ('I', 0x02580016), ('I', 0)]))
