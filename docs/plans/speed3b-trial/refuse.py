# refuse.py SEED: which of 200 random settings of check-64 3a's program (out/speed3/lmcli-final) and this build refuse.
# Run from the top of the checkout, with the folder out/speed3b/ref made.
import re,subprocess,itertools,concurrent.futures as cf
base=open('configs/check-64.toml').read()
def conf(**k):
    t=base
    for key,v in k.items():
        t,n=re.subn(rf'(?m)^{key}\s*=\s*\S+',f'{key} = {v}',t); assert n>=1,key
    return t
def one(a,b):
    i,(g,k,ks,dt,area,gr,nn)=a
    f=f'out/speed3b/ref/{i}.toml'; open(f,'w').write(conf(g=g,g_sediment=g,k=k,k_sediment=ks,dt_yr=dt,channel_area_m2=area,gravel_scale_m=gr,hard_fraction=0.5,n=nn,full_rise_height_m=100.0))
    r=subprocess.run([b,'run',f,'--years',str(3*float(dt)),'--save','/dev/null'],capture_output=True,text=True,timeout=60)
    m=re.search(r'passes per step ([\d.]+)',r.stdout); return a[1],m[1] if m else r.stderr.strip()[:110]

import random,sys
random.seed(int(sys.argv[1]))
P=lambda *v: random.choice(v)
cases=[(P('0.5','1.0','2.0','4.0','10.0'),P('1.0e-6','1.0e-5','1.0e-4','1.0e-3','1.0e-2'),P('1.0e-6','1.0e-5','1.0e-4','1.0e-3'),P('1000.0','5000.0','30000.0','300000.0'),P('0.0','3.0e5','3.0e6'),P('0.0','0.1','1.0','10.0'),P('0.5','1.0','2.0','4.0')) for _ in range(200)]
with cf.ThreadPoolExecutor(4) as ex:
    old=list(ex.map(lambda a:one(a,'out/speed3/lmcli-final'),enumerate(cases)))
    new=list(ex.map(lambda a:one(a,'build/release/bin/lmcli'),enumerate(cases)))
v=lambda r: float(r) if r[0].isdigit() else 999
O=[v(r) for _,r in old]; N=[v(r) for _,r in new]
print('refused old',O.count(999),'new',N.count(999)); ok=[(o,n) for o,n in zip(O,N) if max(o,n)<999]
print('mean passes where both run: old',sum(o for o,_ in ok)/len(ok),'new',sum(n for _,n in ok)/len(ok),'worst',max(o for o,_ in ok),max(n for _,n in ok))
for c,o,n in zip(cases,O,N):
    if (n==999 and c[5] in ("0.0",) ) or (n==999 and len(sys.argv)>2): print(*c,'|',o,n)
low=[float(c[2])/float(c[1]) for c,n in zip(cases,N) if n==999]; print('k_sediment / k of what the new one refuses: at most',max(low))
print('softer or equal sediment:',sum(r>=1.0 for r in low),'of',len(low)); [print('EQ',c) for c,n in zip(cases,N) if n==999 and float(c[2])>=float(c[1])]
