"""Where the new pits of a step lie: what each cell was in the step that made it."""
import sys; ARGV=sys.argv[1:]
from lm import *
from collections import deque
PFX=ARGV[0]; T=[int(x) for x in ARGV[1:]]
def level(t): return -120+12*(t-480) if t<=490 else 0.
def sea(z,b_edge,l):
    # below the level and joined to the map's edge sea, 8 neighbours
    m=z<l; s=np.zeros(z.shape,bool); s[0]=m[0];s[-1]=m[-1];s[:,0]=m[:,0];s[:,-1]=m[:,-1]
    st=list(zip(*np.where(s))); ny,nx=z.shape
    while st:
        j,i=st.pop()
        for a in range(max(j-1,0),min(j+2,ny)):
            for b in range(max(i-1,0),min(i+2,nx)):
                if m[a,b] and not s[a,b]: s[a,b]=True; st.append((a,b))
    return s
for t in T:
    s,g0,z0,f=load(f'{PFX}-{t-1}.lmsnap'); d0=g0('lake_depth_m'); A0=g0('drainage_area_m2')
    s,g,z,f=load(f'{PFX}-{t}.lmsnap'); d=g('lake_depth_m')
    S=sea(z0,None,level(t)); S1=sea(z0,None,level(t-1))
    lab,sz=label(d>=.5); w=d>=.5; new=w&~(d0>=.5)
    small=np.zeros_like(w); small[w]=sz[lab[w]]<=3
    n=new.sum(); lake=d0>0
    dz=z-z0
    drowned=S&~S1
    print(t,'level',level(t),'drawn cells',w.sum(),'new',n,'| of new: sea before %d, drowned in this step %d, lake %d, river %d, hillside %d'%(
       (new&S1).sum(),(new&drowned).sum(),(new&~S&lake).sum(),(new&~S&~lake&(A0>=5e4)).sum(),(new&~S&~lake&(A0<5e4)).sum()),
       '| median depth of drowned %.1f other %.1f'%(np.median(d[new&drowned]) if (new&drowned).any() else 0,np.median(d[new&~drowned]) if (new&~drowned).any() else 0),
       '| rise of pit cells drowned %.1f'%(np.median(dz[new&drowned]) if (new&drowned).any() else 0),
       'vol Mm3 drowned %.2f other %.2f'%(d[new&drowned].sum()/100,d[new&~drowned].sum()/100),
       '| land cells raised >5m: drowned %d not %d'%((drowned&(dz>5)).sum(),(~S&(dz>5)).sum()))
