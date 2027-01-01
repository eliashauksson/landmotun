# Can the routing surface be made from the filled one, with a queue only over the lifted cells?
import sys,heapq,numpy as np,time
sys.path.insert(0,'../../tools/python'); import lmio
EPS=None
for l in open('../../src/sim/flow.hpp'):
    if 'routing_epsilon_m =' in l: EPS=float(l.split('=')[1].split(';')[0])
def lowest(s):
    p=np.pad(s,1,constant_values=np.inf); H,W=s.shape; m=np.full_like(s,np.inf)
    for dj in(-1,0,1):
        for di in(-1,0,1):
            if di or dj: np.minimum(m,p[1+dj:1+dj+H,1+di:1+di+W],out=m)
    return m
for f in sys.argv[1:]:
    S=lmio.read_snapshot(f); g=S.fields
    F=g['filled_m']; want=g['routing_surface_m']; z=g['bedrock']+g['sediment']
    r=g['receiver_index'].ravel(); base=(r==np.arange(r.size)).reshape(F.shape)
    H,W=F.shape
    s=np.where(base,F,z)             # a lower bound of the answer but on base level
    lifted=~base&~(z>lowest(np.where(base,F,F)))   # no neighbour has a lower filled level
    rounds=0; total=0
    while True:
        rounds+=1
        s=np.where(base,F,z); s[lifted]=np.inf
        q=[]; m=lowest(s)
        js,is_=np.nonzero(lifted&np.isfinite(m))
        q=[(m[j,i]+EPS,j,i) for j,i in zip(js.tolist(),is_.tolist())]; heapq.heapify(q); done=set()
        while q:
            v,j,i=heapq.heappop(q)
            if (j,i) in done: continue
            done.add((j,i)); s[j,i]=v
            for b in range(max(j-1,0),min(j+2,H)):
                for a in range(max(i-1,0),min(i+2,W)):
                    if lifted[b,a] and (b,a) not in done: heapq.heappush(q,(v+EPS,b,a))
        total+=len(done)
        more=~base&~lifted&~(z>lowest(s))
        if not more.any(): break
        lifted|=more
    print(f,'eps',EPS,'cells differing',int((s!=want).sum()),'lifted %.2f %% of dry'%(100*lifted.sum()/(~base).sum()),'rounds',rounds,'added after the first',total and int(lifted.sum()))
