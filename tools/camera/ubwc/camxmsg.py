import re,sys
t=open(sys.argv[1],encoding='utf-8',errors='replace').read()
want=sys.argv[2] if len(sys.argv)>2 else ''
for ev in re.findall(r'<Event .*?</Event>',t,re.S):
    g=re.search(r'Provider Guid="\{(\w+)',ev)
    if not g: continue
    g=g.group(1)
    if want and not g.startswith(want): continue
    ts=re.search(r'SystemTime="[^T]*T([\d:.]{12})',ev)
    b=re.search(r'<BinaryEventData>([0-9A-Fa-f]*)</BinaryEventData>',ev)
    if b:
        raw=bytes.fromhex(b.group(1))
        if len(raw)>3 and raw[1]==0 and raw[3]==0: s=raw.decode('utf-16le','replace')
        else: s=raw.decode('latin1')
        s=''.join(c if c.isprintable() else ' ' for c in s)
    else:
        s=' | '.join(f'{k}={v.strip()}' for k,v in re.findall(r'<Data Name="([^"]*)">(.*?)</Data>',ev,re.S))
    print(g[:4],ts.group(1) if ts else '',s.strip()[:900])
