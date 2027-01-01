"""before/after: default map at 484 kyr, the busiest window, drawn like the 2D map (hillshade, sea, ponds, rivers)."""
from lm import *
import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
def rgb(t,l):
    s,g,z,f=load(t); d=g('lake_depth_m'); A=g('drainage_area_m2'); r=g('receiver_index').astype(int)
    gy,gx=np.gradient(z,s.dx_m); sh=np.clip((1-0.0+(-gx+gy)*2.0)/ (np.sqrt(1+4*(gx**2+gy**2))*1.42),0,1)
    c=np.stack([(.55+.45*sh)*v for v in (.80,.84,.66)],-1)
    sea=(z<l)&(d<=0)
    c[A>=1e6]=(.45,.62,.80); c[sea]=(.62,.74,.84); c[d>=.5]=(.05,.15,.85)
    return c,d>=.5
B={t:rgb(f'b-{t}.lmsnap',-120+12*(t-480)) for t in (484,485)}
C={t:rgb(f'f-9-{t}.lmsnap',-120+12*(t-480)) for t in (484,485)}
w=B[484][1].astype(float); n=170; I=np.pad(w.cumsum(0).cumsum(1),((1,0),(1,0)))
S=I[n:,n:]-I[:-n,n:]-I[n:,:-n]+I[:-n,:-n]; j,i=np.unravel_index(S.argmax(),S.shape); print('window',i,j)
fig,ax=plt.subplots(2,2,figsize=(11,11.6),dpi=150)
for r,(name,D) in enumerate((('Today',B),('With the new rule',C))):
    for k,t in enumerate((484,485)):
        a=ax[r,k]; a.imshow(D[t][0][j:j+n,i:i+n],origin='lower',interpolation='nearest'); a.set_xticks([]);a.set_yticks([])
        a.set_title(f"{name}, year {t} 000: {label(D[t][1])[1].size} ponds on the whole map",fontsize=11)
fig.suptitle('Ponds (dark blue) while the sea rises, 17 km wide part of the default map, one step apart',fontsize=12)
fig.tight_layout(); fig.savefig('before-after.png')
