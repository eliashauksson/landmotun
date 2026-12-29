import subprocess,re,sys
from pathlib import Path
import numpy as np
sys.path.insert(0,"tools/python")
from landform import cells_of
T=Path("configs/default.toml").read_text()
for w,n,s in ((51200,512,1),(51200,512,2),(51200,512,3),(102400,1024,1),(102400,1024,2),(102400,1024,3),(102400,1024,6),(102400,1024,8),(102400,1024,52)):
  t=T
  for k,v in (("width_m",f"{w}.0"),("nx",n),("ny",n),("seed",s)): t=re.subn(rf"(?m)^{k} = [^ #\n]+",f"{k} = {v}",t)[0]
  Path("out/h/e.toml").write_text(t); F={}
  for r in ("none","clamp"):
    subprocess.run([f"out/h/{r}.sh","route","out/h/e.toml","--save","out/h/e.lmsnap","--routing"],check=True,capture_output=True)
    c=cells_of(Path("out/h/e.lmsnap")); F[r]=c[1]["uplift_factor"].reshape(n,n)
  z=c[2].reshape(n,n); fl=c[1]["filled_m"].reshape(n,n); h=(z<0)&(fl>0); a=(w/n)**2/1e6
  # rim: cells not hollow that still sink, beside a hollow cell
  f=F["clamp"]; near=np.zeros_like(h); 
  for dj in(-1,0,1):
    for di in(-1,0,1): near|=np.roll(h&(F["none"]<0),(dj,di),(0,1))
  rim=near&~h&(f<0)
  print(w,n,"seed",s,"hollow km2 %.1f"%(h.sum()*a),"held cells",int((f!=F["none"]).sum()),"km2 %.1f"%((f!=F["none"]).sum()*a),"%% %.3f"%(100*(f!=F["none"]).mean()),"| rim cells",int(rim.sum()),"median %.2f lowest %.2f"%((np.median(f[rim]),f[rim].min()) if rim.any() else (0,0)),flush=True)
