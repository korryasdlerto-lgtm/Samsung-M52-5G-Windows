#!/usr/bin/env python3
"""make-hives-v5.py: hives/SYSTEM.v4, SOFTWARE.v4 -> SYSTEM.v5, SOFTWARE.v5 (local files only)
SYSTEM: SM5714Pmic\\Parameters OtgEnable=1, AfcEnable=1 (PhoneSvc stays manual: SMS need it). SOFTWARE: device install policy also denies the Voice Clarity component."""
import hivex,shutil,struct,os
os.chdir(os.path.dirname(os.path.abspath(__file__))+'/hives'); dw=lambda x:struct.pack('<I',x)
def go(h,p):
    n=h.root()
    for x in p.split('\\'):
        n=h.node_get_child(n,x); assert n is not None,x
    return n
shutil.copyfile('SYSTEM.v4','SYSTEM.v5'); h=hivex.Hivex('SYSTEM.v5',write=True)
s=go(h,'ControlSet001\\Services\\SM5714Pmic'); assert h.node_get_child(s,'Parameters') is None
p=h.node_add_child(s,'Parameters'); h.node_set_values(p,[{'key':k,'t':4,'value':dw(1)} for k in ('OtgEnable','AfcEnable')])
h.commit(None)
shutil.copyfile('SOFTWARE.v4','SOFTWARE.v5'); h=hivex.Hivex('SOFTWARE.v5',write=True)
n=go(h,r'Policies\Microsoft\Windows\DeviceInstall\Restrictions\DenyDeviceIDs'); assert len(h.node_values(n))==3
h.node_set_value(n,{'key':'4','t':1,'value':('SWC\\VEN_MSFT&AUDIO_EFFECTPACK_VOICECLARITY\0').encode('utf-16-le')}); h.commit(None)
def flat(f):
    h=hivex.Hivex(f); d={}; st=[(h.root(),'')]
    while st:
        n,p=st.pop(); d[p]=None
        for v in h.node_values(n): d[p+'|'+h.value_key(v)]=h.value_value(v)
        st+=[(c,p+'\\'+h.node_name(c)) for c in h.node_children(n)]
    return d
for x in ('SYSTEM','SOFTWARE'):
    a,b=flat(x+'.v4'),flat(x+'.v5'); print(x,len(a),len(b))
    for k in sorted(set(a)|set(b)):
        if a.get(k,0)!=b.get(k,0): print('  ',k,a.get(k,'-'),'->',b.get(k,'-'))
