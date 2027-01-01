import re,collections,sys
steps=int(sys.argv[2]); b=collections.defaultdict(list)
for l in open(sys.argv[1]):
    m=re.match(r'\s*(\d+)\s+([\d.]+):\s+[0-9a-f]+\s+(.*)',l)
    if m: b[int(float(m[2])*400)].append((m[1],m[3]))
alone=collections.Counter(); allc=collections.Counter()
def short(s):
    s=s.strip()
    if 'Function_handler' in s:
        m=re.findall(r'lm::(?:\(anonymous namespace\)::|detail::)*([A-Za-z_:]+)\(',s); return 'task in '+(m[0] if m else '?')
    return re.sub(r'\(.*','',s.replace('(anonymous namespace)::',''))[:80]
for k,v in b.items():
    a=len({t for t,_ in v})==1
    for _,s in v: 
        allc[short(s)]+=1
        if a: alone[short(s)]+=1/len(v)
print(len(b)*2.5/steps,'ms/step, alone',sum(alone.values())*2.5/steps)
for s,n in alone.most_common(44): print(f"{n*2.5/steps:7.1f} ms/step  {s}")
