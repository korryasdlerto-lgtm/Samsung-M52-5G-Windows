#!/usr/bin/env python3
"""com.qti.sensormodule.m52_imx616v2.bin -> v3: the EEPROM description points to the QSC table of the front module instead of the A52s memory map.
Was: address 0xA0, from 0, 1800 bytes, 1 MHz. Now: 0xA2 (7-bit 0x51), from 0x0970, 1560 bytes, 400 kHz (the supply is 1.8 V). Same file size.
The CCI master is chosen by the driver (patch-front-eeprom.py). Also writes the slot file that names v3.
usage: make-qsc-module.py <v2lib dir> <v2 module> <old SCFG> <out module> <out SCFG>"""
import sys, os
sys.path.insert(0, sys.argv[1]); from v2lib import V2
w = V2(sys.argv[2]); e = [s for s in w.syms if s['name'] == 'EEPROMDriverData'][0]; q = lambda i: w.q(e['off'] + 8 * i)
assert not os.path.exists(sys.argv[4]) and not os.path.exists(sys.argv[5])
assert [q(i) for i in range(5, 9)] == [0xa0, 2, 1, 2] and q(13) == 1      # address, 16-bit register, 8-bit data, 1 MHz; one memory block
w.setq(e['off'] + 40, 0xa2); w.setq(e['off'] + 64, 1)
r = w.byid[q(14)]; v = w.qs(r['off'], 10); assert r['name'] == 'regSetting' and v[0] == 1 and v[2] == 0 and v[3] == 1 and v[7] == 3    # 3 = read
a, d = w.byid[v[1]], w.byid[v[4]]; assert w.qs(a['off'], 1) == [0xa0] or list(w.qs(a['off'], 1)) == [0xa0]; assert w.q(d['off']) == 1800
w.setq(a['off'], 0xa2); w.setq(r['off'] + 16, 0x970); w.setq(d['off'], 1560)
open(sys.argv[4], 'xb').write(bytes(w.b))
s = open(sys.argv[3], 'rb').read(); assert s.count(b'm52_imx616v2.bin') == 1
open(sys.argv[5], 'xb').write(s.replace(b'm52_imx616v2.bin', b'm52_imx616v3.bin'))
