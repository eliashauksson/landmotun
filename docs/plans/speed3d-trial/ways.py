import sys,re
ways=[]
for l in open(sys.argv[1]):
    m=re.match(r'\s+way (\d): +([\d.]+) ms, (\d+) pix',l)
    if m: ways.append((int(m[1]),float(m[2]),int(m[3])))
    elif re.search(r'(scenic|accurate)\s+(on|off)',l):
        d={}
        for w,t,_ in ways: d.setdefault(w,[]).append(t)
        other={w:x for w,t,x in ways if w!=9 and x}
        print(l[:60],' '.join(f'{w}:{min(t):6.1f}' for w,t in d.items()),'differ',other,'none:',[x for w,t,x in ways if w==9][0]); ways=[]
