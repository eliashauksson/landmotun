"""All seven seeds of hollows.py with a hollow over 3 % of the map: the lake left in it, with and without rule A. 512^2, 200 m."""
import subprocess,re,sys
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
import numpy as np
sys.path.insert(0,"tools/python")
from landform import cells_of
T=Path("configs/default.toml").read_text(); D=Path("out/h/many"); D.mkdir(exist_ok=True); n=512
def go(a):
    s,r=a; t=T
    for k,v in (("width_m","102400.0"),("nx",n),("ny",n),("seed",s)): t=re.subn(rf"(?m)^{k} = [^ #\n]+",f"{k} = {v}",t)[0]
    b=D/f"{s}-{r}"; Path(f"{b}.toml").write_text(t); L=f"out/h/{r}.sh"
    subprocess.run([L,"route",f"{b}.toml","--save",f"{b}-0.lmsnap","--routing"],check=True,capture_output=True)
    c=cells_of(Path(f"{b}-0.lmsnap")); hol=(c[2]<0)&(c[1]["filled_m"]>0); out=f"seed {s:2} {r:5} hollow {hol.sum()*.04:5.0f} km2 |"
    prev=0
    for k in (197,397,497):
        subprocess.run([L,"run",f"{b}.toml","--from",f"{b}-{prev}.lmsnap","--years",str((k-prev)*1000),"--save",f"{b}-{k}.lmsnap","--routing"],check=True,capture_output=True)
        Path(f"{b}-{prev}.lmsnap").unlink(); prev=k
        l=cells_of(Path(f"{b}-{k}.lmsnap"))[1]["lake_depth_m"]; w=(l>=.5)&hol
        out+=f" {k}: {w.sum()*.04:4.0f} km2 {l[hol].max():4.0f} m |"
    return out
with ThreadPoolExecutor(4) as e:
    for l in e.map(go,[(s,r) for s in (6,8,11,36,42,52,60) for r in ("none","clamp")]): print(l,flush=True)
