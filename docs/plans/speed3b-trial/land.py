# land.py: eight maps of 300 kyr. How far the corrected (new) and the strict (old6) runs lie from today's (old)
import sys,re,numpy as np; sys.path.insert(0,'../../tools/python'); import lmio
W=['old','new','old6']; S=range(1,9)
def f(s,w):
    a=lmio.read_snapshot(f'runs/{s}-{w}.lmsnap'); F=a.fields; sed=np.asarray(F['sediment'],float); return np.asarray(F['bedrock'],float)+sed,sed,np.asarray(F['floor_width_m'],float)
def num(h,sed,fl):
    land=h>-90; g=np.hypot(*np.gradient(h,100.0))[land]; x=h[land]
    return [x.mean(),x.std(),np.percentile(x,99),h.max(),100*land.mean(),100*np.median(g),100*np.percentile(g,90),sed[land].mean(),100*(sed[land]>1).mean(),100*(fl>0).mean()]
names=['mean h m','std h m','p99 h m','top m','land %','median slope %','p90 slope %','sediment m','cells >1 m sed %','floor cells %']
T={w:[] for w in W}; 
for s in S:
    b=f(s,'old'); T['old'].append(num(*b)); row=[]
    for w in W[1:]:
        c=f(s,w); T[w].append(num(*c)); d=(c[0]-b[0])[b[0]>-90]; row.append(f"{w}: rms {np.sqrt((d*d).mean()):5.2f} m, >1 m {100*(abs(d)>1).mean():4.1f} %, max {abs(d).max():4.0f}")
    print('seed',s,' | '.join(row))
T={w:np.array(v) for w,v in T.items()}
print(f"{'':18}{'today':>9} {'sd maps':>8} | new-today: mean, sd, mean/SE, largest | strict-today: mean, sd, mean/SE, largest")
for i,n in enumerate(names):
    out=f"{n:18}{T['old'][:,i].mean():9.3f} {T['old'][:,i].std(ddof=1):8.3f}"
    for w in W[1:]:
        d=T[w][:,i]-T['old'][:,i]; sd=d.std(ddof=1); out+=f" | {d.mean():+8.4f} {sd:7.4f} {d.mean()/(sd/8**.5) if sd else 0:+5.1f} {abs(d).max():7.4f}"
    print(out)
for w in W:
    t=[open(f'runs/{s}-{w}.txt').read() for s in S]; print(w,'passes',[re.search(r'passes per step ([\d.]+)',x)[1] for x in t],'most',[ (re.search(r'passes per step.*?(\d+) at most',x) or [0,'?'])[1] for x in t],'erosion s',[round(float(re.search(r'erosion +([\d.]+)',x.split('time per stage')[1])[1]),1) for x in t])
