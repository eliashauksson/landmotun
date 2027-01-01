# stat.py: how the land of whole runs differs, and what a map's numbers say of it
import sys,numpy as np; sys.path.insert(0,'../../tools/python'); import lmio
def f(s,w):
    a=lmio.read_snapshot(f'runs/{s}-{w}.lmsnap').fields; sed=np.asarray(a['sediment'],float); return np.asarray(a['bedrock'],float)+sed,sed,np.asarray(a['floor_width_m'],float)
import re
def num(h,sed,fl):
    land=h>-90; g=np.hypot(*np.gradient(h,100.0))[land]; x=h[land]
    return [x.mean(),x.std(),np.percentile(x,99),h.max(),100*land.mean(),100*np.median(g),100*np.percentile(g,90),sed[land].mean(),100*(sed[land]>1).mean(),100*(fl>0).mean()]
names=['mean h m','std h m','p99 h m','top m','land %','median slope %','p90 slope %','sediment m','cells >1 m sed %','floor cells %']
T={}
for s in '123':
    b=f(s,'today')
    for w in ['today','strict','loose','corr']:
        c=f(s,w); T[s,w]=num(*c); d=c[0]-b[0]; land=b[0]>-90
        if w!='today': print(f"seed {s} {w:7} rms {np.sqrt((d*d).mean()):6.2f} m  land: rms {np.sqrt((d[land]**2).mean()):5.2f}, cells >1 m {100*(abs(d[land])>1).mean():5.2f} %, max {abs(d[land]).max():4.0f}")
print(' '*18,*[f'{s}-{w}'.rjust(9) for s in '123' for w in ['today','strict','loose','corr']])
for i,n in enumerate(names): print(n.ljust(18),*[f'{T[s,w][i]:9.3f}' for s in '123' for w in ['today','strict','loose','corr']])
