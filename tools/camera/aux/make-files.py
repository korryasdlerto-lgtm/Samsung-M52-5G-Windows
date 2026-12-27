#!/usr/bin/env python3
"""Resource file and platform slot map for IMX258 in the third slot, the two INF files. usage: make-files.py (from this folder)"""
import sys, re
sys.path.insert(0, '../camera-sensor-20261214/tools'); import aeob
r = aeob.load('../camera-rear-20261219/files/CAMS_RES_M52_IMX258.bin'); hit = 0
for k, e in enumerate(r[1]):
    if e == ('S', '\\_SB.CAMS'): r[1][k] = ('S', '\\_SB.CAMI'); hit += 1
assert hit == 1; aeob.save('files/CAMI_RES_M52_IMX258.bin', r)
p = aeob.load('../camera-main-20261219/files/CAMP_PCFG_M52_MAIN.bin'); d = aeob.load('../camera-rear-20261219/files/CAMP_PCFG_M52_DUAL.bin')
ints = [e for e in p[1]]; i0 = 1                                   # element 0 = header 0x1b, then slots 0..7
assert p[1][0][1] == 0x1b and p[1][i0 + 1][1] == 0x420010 and p[1][i0 + 2][1] == 0xffffffff and d[1][i0][1] == 0x220000
p[1][i0 + 2] = ('I', 0x220000); aeob.save('files/CAMP_PCFG_M52_TRIPLE.bin', p)
u16 = lambda f: open(f, 'rb').read().decode('utf-16')
def w(f, t): open(f, 'xb').write(b'\xff\xfe' + t.replace('\r', '').replace('\n', '\r\n').encode('utf-16-le'))
t = u16('../camera-rear-20261219/package/qccamrearsensor7280.inf').replace('\r', '')
t = t.split('\n', 1)[1]
for a, b in (('CAMS_RES_M52_IMX258', 'CAMI_RES_M52_IMX258'), ('qccamrearsensor7280', 'qccamauxsensor7280'), ('CameraRearSensor', 'CameraAuxSensor'), ('QCOM0A26', 'QCOM0A99'),
             ('M52 rear camera', 'M52 third camera'), ('Camera Rear Sensor', 'Camera Third Sensor'), ('12/19/2026, 1.0.0.0', '12/20/2026, 1.0.0.0')):
    assert a in t, a; t = t.replace(a, b)
w('slot-drv/qccamauxsensor7280.inf', '; m52 third camera slot (\\_SB.CAMI): IMX258 ultrawide. Driver = A52s qccamfrontsensor7280.sys with the aux interface GUID and slot 2.\n' + t)
L = [l.rstrip() for l in open(sys.argv[1]).read().split('\n')]      # AVStream INF text without comments
def sec(n):
    i = L.index('[%s]' % n) + 1; o = []
    while i < len(L) and not L[i].startswith('['): o.append(L[i]); i += 1
    return o
back = [re.sub(r'\s+;.*$', '', l) for l in sec('QCCamAvs.Reg.BackSensor')]
drop = ('FSSensorGroupId', 'KSCAMERAPROFILE_HighFrameRate,0')
reg = [l.replace('%BackSensor.', '%AuxColor.').replace('%BackSensor.RefGuid%', '%AuxColor.RefGuid%') for l in back if l and not any(x in l for x in drop)]
st = [l for l in sec('Strings') if l and not re.match(r'(qccamavs\.|BackSensor|FrontSensor|AuxSensor|QC\s|SENSORGROUP)', l)]
cats = ('VIDEO_CAMERA', 'CAPTURE', 'VIDEO')
t = '''; m52: the third camera slot of qccamavs7280.sys as a normal colour camera. Needs the patched driver (patch-avs-aux.py).
[Version]
Signature   = "$WINDOWS NT$"
Class       = Extension
ClassGuid   = {e2f84ce7-8efa-411c-aa69-97454ca4cb57}
ExtensionId = {7d1c1f0e-52a5-4c0b-9b7e-0a9952a3c2d1}
Provider    = %Mfg%
CatalogFile = m52avsaux.cat
DriverVer   = 12/20/2026, 1.0.0.0
PnpLockDown = 1

[Manufacturer]
%Mfg% = M52, NTARM64.10.0...16299

[M52.NTARM64.10.0...16299]
%Desc% = M52AvsAux, VIDEO\\QCOM_AVStream_7280

[M52AvsAux.NT]

[M52AvsAux.NT.Interfaces]
''' + ''.join('AddInterface = %%KSCATEGORY_%s%%, "%%AuxColor.RefGuid%%", AuxColor.Interface,\n' % c for c in cats) + '''
[AuxColor.Interface]
AddReg = AuxColor.Reg

[AuxColor.Reg]
''' + '\n'.join(reg) + '''

[Strings]
Mfg  = "M52 port"
Desc = "Camera AVStream third camera (M52)"
AuxColor.FriendlyName = "QC Ultrawide Camera"
AuxColor.RefGuid      = "{193F2ACD-143D-4440-A3C4-0A2B8E5539E0}"
''' + '\n'.join(st) + '\n'
for tok in set(re.findall(r'%([A-Za-z][\w.]*)%', t)): assert re.search(r'(?m)^%s\s*=' % re.escape(tok), t), tok
w('avs-ext/m52avsaux.inf', t); print('reg lines', len(reg))
