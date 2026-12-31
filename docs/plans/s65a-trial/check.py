import json,sys
from pathlib import Path
R=Path('/home/user/landmotun'); sys.path.insert(0,str(R/'tools/python'))
import study_sea as s, study_valleys as v
for lab,d,n in (('S64a',R/'docs/plans/s64a-trial/results','clamp'),*(('new',R/'out/s64/results',n) for n in ('fan13','fan13-a','fan9','fan9-a','final')),('S64a',R/'docs/plans/s64a-trial/results','clamp-a')):
    for seed in (1,2,3,6):
        f=d/f'{n}-n1024-s{seed}.json'
        if not f.exists(): print(lab,seed,'-'); continue
        r=json.loads(f.read_text()); l=s.later_shares([r['sea'][str(k)] for k in s.HIGH_KYR])
        de=[x['all'] for x in r['dense'].values()]
        print(lab,n,seed,'sea %.0f-%.0f'%(min(l),max(l)),'p1 %.1f'%v.checked_floors(r['valleys'])[0],'p2 %.2f'%v.mean_straight(r['valleys']),'p3',v.counted_shares(r['valleys']) and '%.1f (%d)'%(sum(v.counted_shares(r['valleys']))/len(v.counted_shares(r['valleys'])),len(v.counted_shares(r['valleys']))),'p4 %.1f'%r['valleys']['braiding']['gravel'],'crossings %.2f'%r['valleys']['plains']['crossings'],'dense',str(de[0])[:40])
