"""The hollow's fate: lakes inland at kept moments. args: folders' cases"""
import sys
from pathlib import Path
import numpy as np
sys.path.insert(0,"tools/python")
from landform import cells_of
start={}
for case in sys.argv[1:]:
    d=next(Path("out/s64").rglob(case+"/t0.lmsnap"),None)
    if d is None: print(case,"?"); continue
    d=d.parent; row=case
    c0=cells_of(d/"t0.lmsnap"); n=int(len(c0[2])**.5); z0=c0[2]; hol=(z0<0)&(c0[1]["filled_m"]>0); a=(102.4/n)**2
    row+=f" hollow {hol.sum()*a:.0f} km2 |"
    for t in ("t40","t48","h497"):
        c=cells_of(d/f"{t}.lmsnap"); lake=c[1]["lake_depth_m"]; wet=lake>.5; z=c[2]
        row+=f" {t}: lakes {wet.sum()*a:.0f} km2 max {lake.max():.0f} m, in hollow {(wet&hol).sum()*a:.0f} max {lake[hol].max() if hol.any() else 0:.0f}, mean z {z[hol].mean():.0f} sed {c[1]['sediment'][hol].mean() if 'sediment' in c[1] else -1:.0f} |"
    print(row,flush=True)
