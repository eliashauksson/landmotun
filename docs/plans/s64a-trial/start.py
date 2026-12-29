"""Start maps under each rule: who sinks. args: width cells seeds..."""
import subprocess, sys, re, os
from pathlib import Path
import numpy as np
sys.path.insert(0,"tools/python")
from landform import cells_of
w,n,seeds=sys.argv[1],int(sys.argv[2]),[int(x) for x in sys.argv[3].split(",")]
text=Path("configs/default.toml").read_text()
def make(seed,rule):
    t=text
    for k,v in (("width_m",f"{w}.0"),("nx",n),("ny",n),("seed",seed)): t,c=re.subn(rf"(?m)^{k} = [^ #\n]+",f"{k} = {v}",t); assert c==1,k
    b=Path(f"out/h/st-{w}-{seed}-{rule}"); b.with_suffix(".toml").write_text(t)
    subprocess.run([f"out/h/{rule}.sh","route",f"{b}.toml","--save",f"{b}.lmsnap","--routing"],check=True,capture_output=True)
    c=cells_of(Path(f"{b}.lmsnap")); b.with_suffix(".lmsnap").unlink(); b.with_suffix(".toml").unlink()
    return c[1]["uplift_factor"].reshape(n,n),c[1]["filled_m"].reshape(n,n),c[2].reshape(n,n)
def step(f): return max(np.abs(np.diff(f,axis=0)).max(),np.abs(np.diff(f,axis=1)).max())
for s in seeds:
    f0,fl,z=make(s,"none"); sea=fl<=0; hol=(z<0)&~sea
    line=f"{w} s{s:2} hollow {100*hol.mean():5.2f}% inland-sinks {100*((f0<0)&~sea).mean():5.2f}% hollow-sinks {100*((f0<0)&hol).mean():5.2f}% step {step(f0):.2f} |"
    for r in ("lift","piece","clamp","inland"):
        f,_,_=make(s,r); ch=f!=f0
        line+=f" {r}: moved>.01 {100*(np.abs(f-f0)>.01).mean():5.2f}% hol-sinks {100*((f<0)&hol).mean():5.2f}% min {f[hol].min() if hol.any() else 0:5.2f} mean {f[hol].mean() if hol.any() else 0:5.2f} seaΔ {100*(np.abs(f-f0)[sea]>.01).mean():5.2f}% step {step(f):.2f} |"
    print(line,flush=True)
