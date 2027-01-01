import sys; sys.path[:0]=['/home/user/landmotun/tools/python','/home/user/landmotun/docs/plans/s65-trial']
import numpy as np
from pathlib import Path
from landform import cells_of
from drawn_ponds import label
def load(t):
    c=cells_of(Path(t)); s=c[0]; f=c[1]
    return s,(lambda k:np.asarray(f[k]).reshape(s.ny,s.nx)),np.asarray(c[2]).reshape(s.ny,s.nx),f
def nb(op,x,m,fill):
    y=np.where(m,x,fill); p=np.pad(y,1,constant_values=fill); r=np.full(x.shape,fill,float)
    for a in range(3):
        for b in range(3):
            if a==1==b: continue
            r=op(r,p[a:a+x.shape[0],b:b+x.shape[1]])
    return r
