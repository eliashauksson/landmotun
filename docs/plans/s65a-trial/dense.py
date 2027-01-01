import json,sys
from pathlib import Path
import numpy as np
R=Path('/home/user/landmotun')
for lab,d,n in (('S64a',R/'docs/plans/s64a-trial/results','clamp'),)+tuple(('new',R/'out/s64/results',a) for a in sys.argv[1:]):
    for f in sorted(d.glob(f'{n}-*n1024-s[1236].json'))+sorted(d.glob(f'{n}-n1024-s[1236].json')):
        r=json.loads(f.read_text())['dense']; t=np.array([int(k) for k in r]); x=np.array([v['all'][2] for v in r.values()])
        ph=t%100
        print(f.stem, 'whole cycles %.2f'%x[1:].mean(),'by phase',' '.join('%d:%.1f'%(p,x[(ph==p)&(t>200)|((ph==p)&(t==200)&(p==0))].mean()) for p in range(0,100,10)))
