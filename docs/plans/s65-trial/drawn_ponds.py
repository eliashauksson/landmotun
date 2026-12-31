"""Lakes as the app draws them (deeper than MIN metres), and how many small ones change from one snapshot to the next.

Usage: tools/.venv/bin/python docs/plans/s65-trial/drawn_ponds.py MIN SNAPSHOT...
The snapshots need their routing (`lmcli run --routing`).
"""
import sys; sys.path.insert(0, 'tools/python')
import numpy as np
from pathlib import Path
from landform import cells_of
sys.argv, args = sys.argv[:1], sys.argv[1:]
def load(t):
    c=cells_of(Path(t)); s=c[0]; g=lambda k:np.asarray(c[1][k]).reshape(s.ny,s.nx)
    return s,g('lake_depth_m'),np.asarray(c[2]).reshape(s.ny,s.nx),g
def label(m):
    from collections import deque
    ny,nx=m.shape; lab=-np.ones((ny,nx),int); sizes=[]
    for s in zip(*np.where(m)):
        if lab[s]>=0: continue
        k=len(sizes); st=[s]; lab[s]=k; n=0
        while st:
            j,i=st.pop(); n+=1
            for a in range(max(j-1,0),min(j+2,ny)):
                for b in range(max(i-1,0),min(i+2,nx)):
                    if m[a,b] and lab[a,b]<0: lab[a,b]=k; st.append((a,b))
        sizes.append(n)
    return lab,np.array(sizes,int)
if __name__=='__main__':
    MIN=float(args.pop(0)); prev=None
    for t in args:
        s,d,z,g=load(t); w=d>=MIN; lab,sz=label(w); a=(s.dx_m/1000)**2
        small=w.copy(); small[w]=sz[lab[w]]<=3
        r=f"{Path(t).stem:14s} drawn lakes {len(sz):4d}, {w.sum()*a:6.1f} km2, largest {sz.max()*a if len(sz) else 0:5.1f}; of 1-3 cells {int((sz<=3).sum()):4d} (median depth {np.median(d[small]) if small.any() else 0:.1f} m)"
        if prev is not None and prev.shape==small.shape: r+=f"; small cells new {int((w&small&~prev).sum())}, gone {int((prev&~w).sum())}, kept {int((prev&w).sum())}"
        print(r); prev=w
