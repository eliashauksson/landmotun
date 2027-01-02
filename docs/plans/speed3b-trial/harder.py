# harder.py: how many of 144 settings of check-64 with thin rock layers, and sediment five times harder than the rock, 3a and this build refuse at 20 000 yr.
import re,subprocess,itertools,concurrent.futures as cf
base=open('configs/check-64.toml').read()
def conf(**k):
    t=base
    for key,v in k.items(): t,n=re.subn(rf'(?m)^{key}\s*=\s*\S+',f'{key} = {v}',t); assert n>=1,key
    return t
def one(a):
    i,(g,k,dt,area,gr,th,hf,n,seed)=a; f=f'out/speed3b/ref/f{i}.toml'; open(f,'w').write(conf(g=g,g_sediment=g,k=k,k_sediment=f'{float(k)/5:.3e}'.replace('e-0','e-'),dt_yr='20000.0',channel_area_m2=area,gravel_scale_m=gr,layer_thickness_m=th,hard_fraction=hf,n=n,seed=seed)); r=[]
    for b in ['out/speed3/lmcli-final','build/release/bin/lmcli']:
        o=subprocess.run([b,'run',f,'--years','100000','--save','/dev/null'],capture_output=True,text=True); m=re.search(r'passes per step ([\d.]+)',o.stdout); r.append(m[1] if m else o.stderr.strip()[-60:])
    return a[1],r
cases=list(itertools.product(['1.0','2.0','4.0'],['1.0e-5','1.0e-4','1.0e-3'],[0],['3.0e5','0.0'],['0.1','1.0'],['0.5'],['0.5'],['1.0','2.0'],[1,2]))
R=list(cf.ThreadPoolExecutor(4).map(one,enumerate(cases)))
bad=lambda x: not x[0].isdigit()
print(len(R),'refused old',sum(bad(r[0]) for _,r in R),'new',sum(bad(r[1]) for _,r in R)); [print(c,r) for c,r in R if bad(r[1]) or bad(r[0])][:5]
