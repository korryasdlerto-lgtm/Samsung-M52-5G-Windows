import sys,struct,re
vals={0x7073,0x707b,0x161cf,0x161ef,0x1f1f,0x1026,0x1036}
for f in sys.argv[1:]:
    d=open(f,'rb').read(); print('##',f.split('/')[-1],len(d))
    for v in sorted(vals):
        if v>0xffff or v in(0x7073,0x707b):
            print(hex(v),'data',[hex(m.start()) for m in re.finditer(re.escape(struct.pack('<I',v)),d)][:12])
    regs={}
    for o in range(0,len(d)-3,4):
        w=struct.unpack_from('<I',d,o)[0]
        if (w>>23)&0xff in(0xa5,0xe5):
            rd=w&31; imm=(w>>5)&0xffff; hw=(w>>21)&3; op=(w>>29)&3
            if op==2:
                regs[rd]=(o,imm<<(16*hw))
            elif op==3 and rd in regs and o-regs[rd][0]<=64:
                b=regs[rd][1]; s=16*hw; regs[rd]=(o,(b&~(0xffff<<s))|(imm<<s))
            else: continue
            if rd in regs and regs[rd][1] in vals: print('  mov',hex(regs[rd][1]),'at',hex(o),'reg',rd)
