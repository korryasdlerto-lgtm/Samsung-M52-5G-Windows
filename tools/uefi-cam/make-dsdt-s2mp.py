#!/usr/bin/env python3
"""M52 DSDT v11 (camera sensor power), from v9 (CAMP _DEP fixed; NOT from v10 - its PEP entry for CAMP duplicated the
Qualcomm CAMP_RES_MTP.bin and crashed Windows, BugCheck 0x3B, 14.12.2026).
Adds two devices to \\_SB, right after I2C2:
  I2C1  QCOM0A10 UID 1, QUP_0_SE_0, 0x980000, GIC SPI 601 (=0x279). Copy of I2C2 (SE1, 0x984000, SPI 602). Its PEP
        config (clocks gcc_qupv3_wrap0_s0, bus votes, TLMM gpio 0/1) already ships in qci2c7280 BSRC_I2CR.bin.
  S2MP  M52S2B03, Samsung S2MPB03 camera-sensor PMIC: I2C 0x56 on I2C1 400 kHz (Linux port: qupv3_se0_i2c, 0x56),
        plus TLMM gpio 15 = CAM_VANA2 (enable of the external 2.8 V LDO for IMX258 VANA), output, Exclusive.
No PEP entries, no camera clocks. Driver for S2MP is our own (m52s2mpb03.sys).
usage: make-dsdt-s2mp.py <v9.aml> <v11.aml> <workdir>"""

import sys, os, subprocess
src, dst, wd = sys.argv[1:4]
if os.path.exists(dst): sys.exit('exists: ' + dst)
d = bytearray(open(src, 'rb').read())
assert sum(d) & 0xFF == 0 and int.from_bytes(d[4:8], 'little') == len(d)

SNIP = r'''DefinitionBlock ("", "SSDT", 2, "M52", "S2MP", 1)
{
    External (\_SB.PEP0, DeviceObj)
    External (\_SB.QGP0, DeviceObj)
    External (\_SB.MMU0, DeviceObj)
    External (\_SB.GIO0, DeviceObj)
    External (\_SB.PSUB, UnknownObj)
    Scope (\_SB)
    {
        Device (I2C1)
        {
            Name (_HID, "QCOM0A10")
            Alias (\_SB.PSUB, _SUB)
            Name (_UID, One)
            Name (_DEP, Package (0x03) { \_SB.PEP0, \_SB.QGP0, \_SB.MMU0 })
            Name (_CCA, Zero)
            Name (_STR, Unicode ("QUP_0_SE_0,Shared"))
            Method (_CRS, 0, NotSerialized)
            {
                Name (RBUF, ResourceTemplate ()
                {
                    Memory32Fixed (ReadWrite, 0x00980000, 0x00004000, )
                    Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, ) { 0x00000279 }
                })
                Return (RBUF)
            }
        }
        Device (S2MP)
        {
            Name (_HID, "M52S2B03")
            Name (_UID, One)
            Name (_DEP, Package (0x01) { \_SB.I2C1 })
            Method (_STA, 0, NotSerialized) { Return (0x0F) }
            Method (_CRS, 0, NotSerialized)
            {
                Name (RBUF, ResourceTemplate ()
                {
                    I2cSerialBusV2 (0x0056, ControllerInitiated, 0x00061A80, AddressingMode7Bit, "\\_SB.I2C1",
                        0x00, ResourceConsumer, , Exclusive, )
                    GpioIo (Exclusive, PullNone, 0x0000, 0x0000, IoRestrictionOutputOnly, "\\_SB.GIO0", 0x00,
                        ResourceConsumer, , ) { 0x000F }
                })
                Return (RBUF)
            }
        }
    }
}
'''
asl = os.path.join(wd, 's2mp.asl'); open(asl, 'w').write(SNIP)
subprocess.run(['iasl', '-p', os.path.join(wd, 's2mp'), asl], check=True, stdout=subprocess.DEVNULL)
s = open(os.path.join(wd, 's2mp.aml'), 'rb').read()

def rd_pkglen(b, p):
    lead = b[p]; n = lead >> 6
    if n == 0: return lead & 0x3F, 1
    v = lead & 0x0F
    for i in range(n): v |= b[p + 1 + i] << (4 + 8 * i)
    return v, n + 1

def enc_pkglen(body):
    for n in range(1, 5):
        tot = body + n
        if n == 1 and tot < 0x40: return bytes([tot])
        if n > 1 and tot < (1 << (4 + 8 * (n - 1))):
            out = [((n - 1) << 6) | (tot & 0xF)]
            for i in range(n - 1): out.append((tot >> (4 + 8 * i)) & 0xFF)
            return bytes(out)
    raise ValueError

# the snippet: header 36 bytes, External ops (0x15), then Scope(\_SB) 0x10 PkgLength '\_SB_' then the two Devices
p = s.index(b'\x10', 36)
while s[p] != 0x10: p += 1
L, n = rd_pkglen(s, p + 1); body = s[p + 1 + n:p + 1 + L]
assert body[:5] == b'\\_SB_', body[:8]
devs = body[5:]
assert devs[:2] == b'\x5b\x82' and b'I2C1' in devs[:8] and b'S2MP' in devs, devs[:16]

# where: right after Device (I2C2) in the DSDT
i2 = d.index(b'\x5b\x82'); q = None
for k in range(len(d) - 6):
    if d[k] == 0x5b and d[k + 1] == 0x82:
        L, n = rd_pkglen(d, k + 2)
        if d[k + 2 + n:k + 2 + n + 4] == b'I2C2': q = k; break
assert q is not None and b'I2C1' not in [bytes(d[k + 3:k + 7]) for k in range(0)]
L, n = rd_pkglen(d, q + 2); ins = q + 2 + L
assert d.count(b'\x82\x43\x49\x32\x43\x31') == 0  # no other Device(I2C1) with 1-byte PkgLength

enc = []
for k in range(36, q):
    if d[k] == 0x10 or (d[k] == 0x5b and d[k + 1] == 0x82):
        o = k + 1 if d[k] == 0x10 else k + 2
        try: L2, n2 = rd_pkglen(d, o)
        except IndexError: continue
        if o + L2 >= ins and o + L2 <= len(d) and o + L2 > q:
            nm = d[o + n2:o + n2 + 5]
            if d[k] == 0x10 and nm != b'\\_SB_': continue
            enc.append(k)
assert len(enc) == 1 and d[enc[0]] == 0x10, [(hex(k), bytes(d[k:k + 10])) for k in enc]
d[ins:ins] = devs
total = len(devs)
k = enc[0]; L2, n2 = rd_pkglen(d, k + 1); nb = enc_pkglen(L2 - n2 + total); d[k + 1:k + 1 + n2] = nb
d[4:8] = len(d).to_bytes(4, 'little'); d[9] = 0; d[9] = -sum(d) & 0xFF
assert sum(d) & 0xFF == 0
open(dst, 'wb').write(d); print('ok', len(d), 'bytes, +', len(d) - int.from_bytes(open(src, 'rb').read()[4:8], 'little'), 'inserted at', hex(ins))
