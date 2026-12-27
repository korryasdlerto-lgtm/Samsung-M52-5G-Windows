#!/usr/bin/env python3
"""inject-v5.py: writes the v5 files into v1v5-win.img (a copy of v1v4-win.img on the PC) through ntfs-3g. Checks the originals first; writes image-v5.list (sha256 path) for verify-image-v5.py."""
import os,sys,subprocess,hashlib,shutil,time
os.chdir(os.path.dirname(os.path.abspath(__file__))); IMG='v1v5-win.img'; M=os.path.expanduser('~/.cache/m52-v5-mnt'); os.makedirs(M,exist_ok=True)
sha=lambda f:hashlib.sha256(open(f,'rb').read()).hexdigest()
assert os.path.getsize(IMG)==87300222976 and not os.path.ismount(M)
S='Windows/System32/'; R=S+'DriverStore/FileRepository/'
rep=[(S+'drivers/SM5714Pmic.sys','phone-now/sys/SM5714Pmic.sys','7ccffec3','cf76ea1e'),
 (R+'sm5714pmic.inf_arm64_f7e6cd06c96eb131/SM5714Pmic.sys','phone-now/sys/SM5714Pmic.sys','7ccffec3','cf76ea1e'),
 (R+'qcremotefs7280.inf_arm64_3265c51a2d287a6e/qcremotefs7280.sys','phone-now/ds/qcremotefs7280.inf_arm64_3265c51a2d287a6e/qcremotefs7280.sys','fbb2a7c2','c690626e'),
 (S+'config/SYSTEM','hives/SYSTEM.v5','d8cfd152','5a242f4d'),(S+'config/SOFTWARE','hives/SOFTWARE.v5','019d7b8d','b5686117'),
 ('m52tcm/gpu/qcdxkm7280.sys','stage/drv/qcdx7280/qcdxkm7280.sys','683afffe','caf1d179'),('m52tcm/gpu/qcdx11arm64xum7280.dll','stage/drv/qcdx7280/qcdx11arm64xum7280.dll','5c4e48c8','2457e118'),
 ('m52tcm/gpu/qcdx7280.cat','stage/drv/qcdx7280/qcdx7280.cat',None,None),('m52tcm/install-main.cmd','stage/tcm/install-main.cmd',None,None)]
rep+=[('m52tcm/m52audio/m52audio.'+x,'stage/drv/m52audio/m52audio.'+x,None,None) for x in ('sys','inf','cat')]
new=[]
for d in sorted(os.listdir('stage/drv')):
    if d in ('qcdx7280','m52audio'): continue
    new+=[(f'm52tcm/v5/drv/{d}/{f}',f'stage/drv/{d}/{f}') for f in sorted(os.listdir('stage/drv/'+d))]
new+=[(f'm52tcm/v5/app/{f}','stage/app/'+f) for f in sorted(os.listdir('stage/app'))]
for d in ('m52','macro','camera3'): new+=[(f'm52tcm/v5/cam/{d}/{f}',f'stage/cam/{d}/{f}') for f in sorted(os.listdir('stage/cam/'+d))]
new+=[('m52tcm/v5/'+f,'stage/tcm/'+f) for f in ('v5.cmd','reboot.cmd','shortcuts.ps1','audio-default-v5.ps1','audio.reg')]
for _,s,_,h in rep: assert h is None or sha(s).startswith(h),s
subprocess.run(['ntfs-3g','-o','rw,norecover',IMG,M],check=True)
try:
    for t,s,o,_ in rep:
        assert os.path.isfile(f'{M}/{t}'),t; h=sha(f'{M}/{t}'); assert o is None or h.startswith(o) or h==sha(s),(t,h)
    assert not os.path.exists(M+'/m52tcm/v5')
    for t,s,_,_ in rep:
        b=open(s,'rb').read()
        with open(f'{M}/{t}','r+b') as f: f.write(b); f.truncate(len(b)); f.flush(); os.fsync(f.fileno())   # in place: keeps hard links and access rights
    for t,s in new:
        os.makedirs(os.path.dirname(f'{M}/{t}'),exist_ok=True); shutil.copyfile(s,f'{M}/{t}')
finally:
    os.sync()
    for i in range(10):
        if subprocess.run(['fusermount3','-u',M]).returncode==0: break
        time.sleep(2)
open('image-v5.list','w').write(''.join(f'{sha(s)}  {t}\n' for t,s in [(a,b) for a,b,_,_ in rep]+new)); print('written',len(rep),'replaced',len(new),'new')
