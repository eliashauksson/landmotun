"""Each --expect flag of the default's step test, with the rule it asks for switched off: the check must fail with that flag alone."""
import re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
R=Path.cwd(); O=R/"out/s64/flags"; O.mkdir(parents=True,exist_ok=True); base=(R/"configs/default.toml").read_text()
def cfg(**k):
    t=base
    for a,v in ({"width_m":25600.0,"nx":256,"ny":256}|k).items():
        t,n=re.subn(rf"(?m)^{a} = \S+", f"{a} = {v}", t); assert n==1,(a,n)
    return t
def lm(*a):
    p=subprocess.run([str(R/"build/release/bin/lmcli"),*map(str,a)],capture_output=True,text=True)
    return p.stderr.strip()[-200:] if p.returncode else ""
nofl=dict(soft_rate_per_yr=0.0,hard_rate_per_yr=0.0)
off_river=dict(channel_area_m2=0.0,gravel_scale_m=0.0,**nofl)
# flag: (settings, whether the world itself must be made again)
cases={"none":({},0),"floors":(nofl,0),"slides":(dict(sediment_slope=0.0),0),"lake-fan":(dict(lake_topset_slope=0.0),0),
"handover-creep":(off_river,0),"load":(off_river,0),"marsh":(dict(kept_share=1.0),0),"sinking-outlet":(dict(sinking_share=0.0),1),
"hard-rock":(dict(hard_fraction=0.0),1),"soft-rock":(dict(hard_fraction=1.0),1),"gravel":(dict(gravel_scale_m=0.0),0),"moved-sea":(dict(fall_m=0.0),1)}
ran=O/"none-b.lmsnap"; (O/"none.toml").write_text(cfg()); e=lm("run",O/"none.toml","--years",110000,"--save",ran); assert not e,e
def one(name):
    s,new=cases[name]; c=O/f"{name}.toml"; c.write_text(cfg(**s)); b=ran
    if new:
        b=O/f"{name}-b.lmsnap"; e=lm("run",c,"--years",110000,"--save",b)
        if e: return name,"RUN",e
    a=O/f"{name}-a.lmsnap"; e=lm("run",c,"--from",b,"--years",1000,"--save",a)
    if e: return name,"RUN",e
    flags=[f"--expect-{name}"] if name!="none" else [f"--expect-{n}" for n in cases if n!="none"]
    chk=lambda f: subprocess.run([sys.executable,"tools/python/check_step.py",*f,str(b),str(a)],capture_output=True,text=True)
    p=chk(flags); q=chk([])
    return name,p.returncode,(p.stdout+p.stderr).strip().splitlines()[-1],"without the flag:",q.returncode
with ThreadPoolExecutor(2) as ex:
    for r in ex.map(one,cases): print(*r,flush=True)
