#!/usr/bin/env python3
"""GC5035 files for the third slot \\_SB.CAMI, from the IMX258 ones: reset gpio77 -> gpio78, mclk2 19.2 -> mclk3 24 MHz, gpio14 = enable of the 2.8 V
LDO (AVDD). Order as in Samsung's powerSetting: rails, reset high, clock. gpio67 (MCLK3) and the CCI1 pins are driven by CAMP_RES_MTP.
SCFG: I2C 0x7e, 400 kHz, id 0x3540 at 0xf0f1. PCFG slot 2: 0x220000 -> 0x320000 (CCI1 master 0, CSIPHY3)."""
import sys, os; sys.path.insert(0, '../camera-sensor-20261214/tools'); import aeob
I = lambda *a: ('P', [('I', x) for x in a])
gpio = lambda pin, v: ('P', [('S', 'TLMMGPIO'), I(pin, v, 0, 1, 0, 0)])
delay = lambda ms: ('P', [('S', 'DELAY'), I(ms)])
clk = lambda on, hz: ('P', [('S', 'CLOCK'), ('P', [('S', 'cam_cc_mclk3_clk'), ('I', on), ('I', hz), ('I', 3)])])
r = aeob.load('../camera-aux-20261220/files/CAMI_RES_M52_IMX258.bin'); on, off = r[1][3][1], r[1][4][1]
assert on[1] == ('I', 0) and off[1] == ('I', 3)
is_ = lambda e, n: e[0] == 'P' and e[1][0] == ('S', n)
a = next(k for k, e in enumerate(on) if is_(e, 'TLMMGPIO')); assert on[a] == gpio(77, 0) and on[a + 2] == gpio(77, 1) and on[a + 3] == delay(10) and len(on) == a + 4
on[a:] = [gpio(78, 0), gpio(14, 1), delay(2), gpio(78, 1), delay(1), clk(8, 24000000), delay(10)]
assert off[2] == gpio(77, 0) and off[3] == delay(1) and off[4][1][1][1][0] == ('S', 'cam_cc_mclk2_clk') and off[5][1][1][1][0] == ('S', 'cam_cc_cpas_ahb_clk')
off[2:5] = [clk(12, 0), gpio(78, 0), delay(1), gpio(14, 0)]
def save(n, t): assert not os.path.exists('files/' + n); aeob.save('files/' + n, t); assert aeob.load('files/' + n) == t
save('CAMI_RES_M52_GC5035.bin', r)
s = aeob.load('../camera-rear-20261219/files/SCFG_REAR_M52_IMX258.bin'); print(s)
s[1][0] = ('S', 'com.qti.sensormodule.m52_gc5035v1.bin'); s[1][2] = ('I', 0x15007e); s[1][3] = ('I', 0x3540f0f1); save('SCFG_AUX_M52_GC5035.bin', s)
p = aeob.load('../flash-20261221/kit-0.1/pcfg/CAMP_PCFG_M52_FLASH.bin'); assert p[1][3] == ('I', 0x220000); p[1][3] = ('I', 0x320000); save('CAMP_PCFG_M52_FLASH_MACRO.bin', p)
print(on, off, s, p, sep='\n')
