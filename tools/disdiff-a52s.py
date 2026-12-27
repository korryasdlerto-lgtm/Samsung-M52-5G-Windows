# show every patched region (A52s module vs stock M52BR module, same size) as AArch64 instructions, stock -> A52s
import glob,subprocess,sys
def idx(root):
    r={}
    for d in glob.glob(root+'/**/file-*',recursive=True):
        ui=glob.glob(d+'/*.ui')
        if not ui: continue
        n=open(ui[0],'rb').read().decode('utf-16-le','ignore').strip('\0')
        pe=glob.glob(d+'/*.pe')+glob.glob(d+'/*.te')
        if pe: r[n]=pe[0]
    return r
def dis(b):
    r=subprocess.run(['llvm-mc-14','--disassemble','-triple=aarch64'],input=' '.join('0x%02x'%x for x in b),capture_output=True,text=True).stdout
    return [l.strip() for l in r.splitlines() if l.strip() and not l.strip().startswith('.')]
a=idx('ref-a52s/fd/dump'); s=idx('m52br-fw/xbl-fv-dump')
for n in sys.argv[1:]:
    x=open(a[n],'rb').read(); y=open(s[n],'rb').read()
    diff=[i for i in range(len(x)) if x[i]!=y[i]]
    regs=[]
    for i in diff:
        if regs and i-regs[-1][1]<=8: regs[-1][1]=i
        else: regs.append([i,i])
    for lo,hi in regs:
        st=lo&~3; en=(hi|3)+1
        print('%s 0x%x: %s  ->  %s'%(n,st,' ; '.join(dis(y[st:en])),' ; '.join(dis(x[st:en]))))
