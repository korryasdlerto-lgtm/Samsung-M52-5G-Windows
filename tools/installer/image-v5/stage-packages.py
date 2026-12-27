#!/usr/bin/env python3
"""stage-packages.py: phone-now/ds -> stage/drv: clean copies of the INSTALLED packages (no .orig/.pre/.was/PNF), INF edits, new catalogs, signatures.
Edits: qccamavs (photo/video profiles and group name as in the phone registry, no HighFrameRate,0), rear/front sensor and platform_ext (file paths as in the phone registry),
qcdx7280 (kernel driver v12 instead of v13). Everything else is copied byte for byte."""
import os,re,shutil,subprocess,hashlib,sys
os.chdir(os.path.dirname(os.path.abspath(__file__)))
SRC='phone-now/ds'; OUT='stage/drv'; T='/run/media/user/m12work/m52-etw/tools/root/usr/bin/osslsigncode'; K=os.path.expanduser('~/m52-test-signing/')
sha=lambda f:hashlib.sha256(open(f,'rb').read()).hexdigest()
junk=re.compile(r'\.(PNF|orig|gw3le|nolossy|v\d+|pre.*|was-.*|preclick)$',re.I)
KEEPCAT={'qccamisp_ext7280','qccamjpege_ext7280','qccammipicsi_ext7280'}   # untouched, original Qualcomm catalog
HW={'m52audio':'ACPI\\M52A9878','m52avsaux':'VIDEO\\QCOM_AVStream_7280','m52flash':'ACPI\\QCOM0A27','m52s2mpb03':'ACPI\\M52S2B03','qccamauxsensor7280':'ACPI\\QCOM0A99','qccamavs7280':'VIDEO\\QCOM_AVStream_7280',
 'qccamfrontsensor7280':'ACPI\\QCOM0A06','qccamisp7280':'ACPI\\VEN_QCOM&DEV_0A25','qccamjpege7280':'ACPI\\VEN_QCOM&DEV_0A33','qccammipicsi7280':'ACPI\\VEN_QCOM&DEV_0A98','qccamplatform7280':'ACPI\\VEN_QCOM&DEV_0A32',
 'qccamplatform_ext7280':'ACPI\\VEN_QCOM&DEV_0A32&SUBSYS_IDP07280','qccamrearsensor7280':'ACPI\\QCOM0A26','qcdx7280':'ACPI\\VEN_QCOM&DEV_0A36&SUBSYS_IDP07280'}
M='C:\\m52phone\\cam\\m52\\'
def one(t,a,b,n=1):
    c=t.count(a)
    if c!=n: sys.exit(f'expected {n} x, found {c}: {a[:90]}')
    return t.replace(a,b)
def edit(name,t):
    nl='\r\n' if '\r\n' in t else '\n'
    if name=='qccamavs7280':
        L=t.split(nl); i=[k for k,l in enumerate(L) if re.match(r'\s*HKR.*KSCAMERAPROFILE_HighFrameRate,0"',l)]
        assert len(i)==2,i
        L=[l for k,l in enumerate(L) if k not in i]
        def sect(n): 
            a=next(k for k,l in enumerate(L) if l.strip()=='['+n+']'); b=next(k for k in range(a+1,len(L)) if L[k].lstrip().startswith('[')); return a,b
        def add(sec,prof,val,x):
            a,b=sect(sec); rows=[k for k in range(a,b) if re.match(r'\s*HKR.*'+re.escape(prof)+r'"',L[k])]
            assert rows and not any('"%s"'%val in L[k] for k in rows),(sec,prof,val)
            L.insert(rows[-1]+1,'HKR, "Profiles\\%s", "%s", 0, "%s"'%(prof,val,x))
        def chg(sec,prof,val,old,new):
            a,b=sect(sec); r=[k for k in range(a,b) if re.match(r'\s*HKR.*'+re.escape(prof)+r'"\s*,\s*"'+val+'"',L[k])]; assert len(r)==1,(prof,val,r)
            assert old in L[r[0]],L[r[0]]; L[r[0]]=L[r[0]].replace(old,new)
        B='QCCamAvs.Reg.BackSensor'; F='QCCamAvs.Reg.FrontSensor'; I='%PINNAME_IMAGE%:((RES=='; V='%PINNAME_VIDEO_CAPTURE%:((RES=='
        add(B,'KSCAMERAPROFILE_BalancedVideoAndPhoto,20','MTF19',I+'9248, 6936;FRT==50,10;SUT==NV12))')
        add(B,'KSCAMERAPROFILE_HighQualityPhoto,20','MTF16',I+'9248, 6936;FRT==50,10;SUT==NV12))')
        add(F,'KSCAMERAPROFILE_BalancedVideoAndPhoto,2000','MTF15',I+'6652, 4928;FRT==75,10;SUT==NV12))')
        add(F,'KSCAMERAPROFILE_HighQualityPhoto,2000','MTF7',I+'6652, 4928;FRT==75,10;SUT==NV12))')
        add(F,'KSCAMERAPROFILE_VideoRecording,1000','MTF5',V+'3840, 2160;FRT==30,1;SUT==NV12))')
        def res(sec,prof,val,w,h):
            a,b=sect(sec); r=[k for k in range(a,b) if re.match(r'\s*HKR.*'+re.escape(prof)+r'"\s*,\s*"'+val+'"',L[k])]; assert len(r)==1,(prof,val,r)
            n=re.sub(r'RES==[^;]+;','RES==%d, %d;'%(w,h),L[r[0]]); assert n!=L[r[0]]; L[r[0]]=n
        res(B,'KSCAMERAPROFILE_PhotoSequence,20','MTF4',4000,3000)
        for p,v in (('BalancedVideoAndPhoto','MTF4'),('HighQualityPhoto','MTF2'),('PhotoSequence','MTF4'),('VideoConferencing','MTF3')): res(F,'KSCAMERAPROFILE_%s,2000'%p,v,3264,2448)
        a,b=sect(B); g=[k for k in range(a,b) if '"FSSensorGroupId"' in L[k]]; assert len(g)==1
        L.insert(g[0]+1,'HKR,, FSSensorGroupName,         0,          "Rear facing sensor group"')
        return nl.join(L)
    if name=='qccamrearsensor7280':
        t=one(t,M+'CAMS_RES_M52_IMX258.bin',M+'CAMS_RES_M52_S5KGW3.bin'); return one(t,M+'SCFG_REAR_M52_IMX258.bin',M+'SCFG_REAR_M52_S5KGW3_64V7N.bin')
    if name=='qccamfrontsensor7280':
        L=t.split(nl); a=next(k for k,l in enumerate(L) if l.strip()=='[CameraFrontSensor_Device_Security_Reg]'); r=[k for k in range(a,a+12) if 'DeviceCharacteristics' in L[k]]; assert len(r)==1
        L[r[0]+1:r[0]+1]=['HKR,,           "CameraImagesPath", 0x00000000, "C:\\m52phone\\cam\\m52"','HKR, Resources, "BinaryPath",       0x00000000, "'+M+'CAMF_RES_M52_IMX616.bin"','HKR, Resources, "ScfgBinaryPath",   0x00000000, "'+M+'SCFG_FRONT_M52_IMX616_QSC.bin"']
        return nl.join(L)
    if name=='qccamplatform_ext7280':
        n=re.subn(r'%13%\\CAMP_PCFG_MTP\.bin',lambda m:'"'+M+'CAMP_PCFG_M52_FLASH.bin"',t); assert n[1]==1; return n[0]
    return None
if os.path.exists(OUT): sys.exit('stage/drv exists')
done=[]
for d in sorted(os.listdir(SRC)):
    n=d.split('.inf_')[0]
    if n in ('m52tcm','qcremotefs7280'): continue   # already in the image / replaced in the image itself
    o=f'{OUT}/{n}'; os.makedirs(o)
    for f in sorted(os.listdir(f'{SRC}/{d}')):
        if junk.search(f): continue
        shutil.copyfile(f'{SRC}/{d}/{f}',f'{o}/{f}')
    if n=='qcdx7280':
        s='../gpu-drvpatch-20261220-v12/'; c=[os.path.join(p,x) for p,_,q in os.walk(s) for x in q if x.endswith('.sys')]
        c=[x for x in c if sha(x).startswith('caf1d179')]; assert c,'v12 not found'; shutil.copyfile(c[0],o+'/qcdxkm7280.sys')
    inf=f'{o}/{n}.inf'; b=open(inf,'rb').read(); enc='utf-16' if b[:2]==b'\xff\xfe' else 'latin-1'
    t=edit(n,b.decode(enc))
    if t is not None:
        r=t.encode('utf-16-le') if enc=='utf-16' else t.encode(enc)
        open(inf,'wb').write((b'\xff\xfe' if enc=='utf-16' else b'')+r)
    if n in KEEPCAT: done.append((n,'original catalog')); continue
    cat=f'{o}/{n}.cat'; os.remove(cat); tmp=f'stage/{n}.unsigned.cat'
    if os.path.exists(tmp): os.remove(tmp)
    fs=[f'{o}/{f}' for f in sorted(os.listdir(o))]
    subprocess.run([sys.executable,'make_cat_v5.py',tmp,HW[n],*fs],check=True)
    subprocess.run([T,'sign','-certs',K+'cert3.pem','-key',K+'key3.pem','-h','sha256','-time','1704067200','-in',tmp,'-out',cat],check=True,stdout=subprocess.DEVNULL)
    os.remove(tmp); done.append((n,'new catalog'+(', INF edited' if t is not None else '')))
for x in done: print(*x)
