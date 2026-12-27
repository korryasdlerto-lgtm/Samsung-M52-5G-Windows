#!/usr/bin/env python3
"""M52 camera platform config + SCFG v2 for IMX258 probe on the front-sensor slot (slot 1).
CAMP_PCFG word per slot (decoded from qccamplatform7280.sys): bits 16-19 = CCI master index (core = idx/2, master = idx%2),
bits 20-23 = CSIPHY index (probably); other bits unchanged.
MTP slot 1 = 0x330010 (CCI1 master 1, PHY 3). IMX258 on M52 (Linux port): CCI1 i2c-bus@0 = index 2, CSIPHY2 -> 0x220010.
SCFG word 3 bits 16-17 = I2C speed (0 = 100 kHz, 1 = 400 kHz, 2 = 1 MHz): 0x16 -> 0x15 (400 kHz as in Linux).
usage: make-m52-pcfg.py <CAMP_PCFG_MTP.bin> <SCFG_FRONT_M52_IMX258.bin> <out PCFG> <out SCFG>"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import aeob
src, scfg, opcfg, oscfg = sys.argv[1:5]
for f in (opcfg, oscfg):
    if os.path.exists(f): sys.exit('exists: ' + f)
p = aeob.load(src)
assert p[0] == 'P' and p[1][2] == ('I', 0x330010), p
p[1][2] = ('I', 0x220010)
aeob.save(opcfg, p)
s = aeob.load(scfg)
assert s[1][2] == ('I', 0x160020), s
s[1][2] = ('I', 0x150020)
aeob.save(oscfg, s)
