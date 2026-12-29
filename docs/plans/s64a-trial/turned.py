import sys; sys.path.insert(0,"tools/python")
import numpy as np
from check_uplift_map import broad_pattern
from check_routing import find_sea,neighbour_lists,outlet_cells
b=dict.fromkeys(("west","east","south","north"),"outlet")
def held(z,dx,sm,bd=b,le=True):
    ny,nx=z.shape; f=broad_pattern(z,dx,dict(smoothing_m=sm,full_rise_height_m=100.,full_sinking_depth_m=200.,sinking_share=.5))
    s=np.array(find_sea(z.reshape(-1).tolist(),outlet_cells(nx,ny,bd),neighbour_lists(nx,ny),0.0)).reshape(ny,nx)
    return ((z<=0)&~s&(f<0)).sum(),f,s
for dx,sm in ((100.,700.),(400.,700.),(100.,2000.)):
    z=600*np.random.default_rng(61).random((29,41))-300; n0=held(z,dx,sm)[0]
    z[8:20,12:28]=50.0; z[9:19,13:27]=-1000+0.5*z[0:10,0:14]
    n,f,s=held(z,dx,sm); print(dx,sm,"held before",n0,"with a walled hollow",n,"between",((f>-.5)&(f<1)&(f!=0)).sum())
z=np.full((21,21),-100.); z[9:12,9:12]=5.; z[10,10]=0.
for dx in (100.,400.):
  n,f,s=held(z,dx,500.,dict(west="outlet",east="closed",south="closed",north="closed")); print("zero cell",dx,n,f[10,10],f[9,9])
