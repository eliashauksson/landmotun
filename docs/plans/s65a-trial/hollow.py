import sys; A=sys.argv[1:]
from lm import *
s,g,z,f=load('h-0-497.lmsnap'); hol=g('uplift_factor')==0
print('held cells km2',hol.sum()/100)
for t in A:
    s,g,z,f=load(t); w=g('lake_depth_m')>=.5; lab,sz=label(w)
    if not sz.size: continue
    inh=np.array([0]*len(sz)); np.add.at(inh,lab[w&hol],1); k=inh*2>sz
    print(t,'in hollow: ponds',k.sum(),'km2 %.1f largest %.1f'%(sz[k].sum()/100,sz[k].max()/100 if k.any() else 0),'| elsewhere: ponds',(~k).sum(),'km2 %.1f largest %.1f'%(sz[~k].sum()/100,sz[~k].max()/100))
