"""Part 2 inside and outside the starting hollow, at the kept moments (400, 480, 500 kyr)."""
import sys
from pathlib import Path
import numpy as np
sys.path.insert(0,"tools/python")
import study_valleys as v
from study_plains import classify
from landform import cells_of
for case in sys.argv[1:]:
    d=Path("out/s64/runs")/case; c0=cells_of(d/"t0.lmsnap"); hol=(c0[2]<0)&(c0[1]["filled_m"]>0); row=case
    for t in ("t40","t48","t50"):
        c=cells_of(d/f"{t}.lmsnap"); r=v.river_reaches(c); cl=classify(c)
        low=np.isin(cl,[v.CLASSES.index(k) for k in v.NOT_DRAWN])&~np.isnan(r); s=r>=v.STRAIGHT_M[0]
        f=lambda m:(f"{100*s[m].mean():.1f}%/{m.sum()}" if m.any() else "-")
        row+=f" | {t}: all {f(low)} hollow {f(low&hol)} rest {f(low&~hol)}"
    print(row,flush=True)
