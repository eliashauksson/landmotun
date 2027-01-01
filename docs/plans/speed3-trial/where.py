import sys,numpy as np; sys.path.insert(0,'../../tools/python'); import lmio
a,b=(lmio.read_snapshot(p) for p in sys.argv[1:3])
for k in a.fields:
    d=np.asarray(a.fields[k],float)-np.asarray(b.fields[k],float); n=np.count_nonzero(d)
    if n: y,x=np.nonzero(d); i=abs(d).argmax(); print(k,n,'cells, max',abs(d).max(),'at',np.unravel_index(i,d.shape),'box',y.min(),y.max(),x.min(),x.max())
