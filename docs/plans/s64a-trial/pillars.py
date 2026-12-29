"""Do held cells stand as pillars over the ground that sank beside them? None-rule world of the same seed would be the control."""
import sys
from pathlib import Path
import numpy as np
from scipy import ndimage
sys.path.insert(0,"tools/python")
from landform import cells_of
for case in sys.argv[1:]:
    d=Path("out/s64/runs")/case; c0=cells_of(d/"t0.lmsnap"); n=int(len(c0[2])**.5); R=lambda a:a.reshape(n,n)
    z0=R(c0[2]); h0=(z0<0)&(R(c0[1]["filled_m"])>0); f=R(c0[1]["uplift_factor"]); held=h0&(f==0.0)
    c=cells_of(d/"h497.lmsnap"); z=R(c[2]); fl=R(c[1]["filled_m"])
    lab,k=ndimage.label(held,np.ones((3,3))); res=[]
    for i in range(1,k+1):
        m=lab==i; ring=ndimage.binary_dilation(m,np.ones((3,3)),2)&~ndimage.binary_dilation(m,np.ones((3,3)),1)&(f<0)
        if not ring.any(): continue
        res.append((float(np.median(z[m])-np.median(z[ring])),float(f[ring].min()),int(m.sum()),float(np.median(z[m])),float((fl[m]<=0).mean())))
    res.sort(reverse=True)
    print(case,"pieces",k,"over 20 m:",sum(r[0]>20 for r in res),"over 50 m:",sum(r[0]>50 for r in res),"cells in those",sum(r[2] for r in res if r[0]>20)); [print("   +%.0f m, ring factor %.2f, %d cells, z %.0f, sea %.0f%%"%(r[0],r[1],r[2],r[3],100*r[4])) for r in res[:6]]
