# err.py CFG WORLD: true one-step error of each way, against a near-exact solve; lake beds and sea included
import subprocess,sys,os,re,numpy as np
sys.path.insert(0,'../../tools/python'); import lmio
cfg,w=sys.argv[1:3]
def run(**e):
    f='/tmp/err.lmsnap'
    o=subprocess.run(['./lmcli-n','run',cfg,'--from',w,'--years','1000','--save',f],capture_output=True,text=True,env={**os.environ,'LM_TALK':'1',**{k:str(v) for k,v in e.items()}})
    assert o.returncode==0,o.stderr
    t=o.stdout+o.stderr; s=lmio.read_snapshot(f)
    n=len(re.findall(r'^  pass \d',t,re.M)); ms=re.search(r'packing (\d+) ms, passes (\d+)',t)
    return n,int(ms[2]) if ms else 0,s.fields['bedrock'].astype(float)+s.fields['sediment']
A=dict(LM_ACC='aitken',LM_CAP=0)
n,_,ref=run(**A,LM_LOW=0.9,LM_TOL=1e-10); print('ref passes',n)
n,_,r2=run(LM_TOL=1e-9); d=abs(r2-ref); print(f'plain 1e-9: {n} passes, max diff to ref {d.max():.2g} m')
for name,e in [('plain 1e-4',{}),('plain 1e-3',dict(LM_TOL=1e-3)),('plain 1e-5',dict(LM_TOL=1e-5)),
  ('aitken .9 1e-4',dict(**A,LM_LOW=.9)),('aitken .9 3e-5',dict(**A,LM_LOW=.9,LM_TOL=3e-5)),('aitken .9 1e-5',dict(**A,LM_LOW=.9,LM_TOL=1e-5)),
  ('damp .2 1e-4',dict(LM_ACC='damp',LM_LOW=.2)),('damp .25 1e-4',dict(LM_ACC='damp',LM_LOW=.25)),('anderson1 1e-4',dict(LM_ACC='anderson1'))]:
    n,ms,h=run(**e); d=abs(h-ref)
    print(f'{name:16} {n:3} passes {ms:5} ms  max {d.max():.2g} m, rms {np.sqrt((d*d).mean()):.2g}, cells > 1 cm {(d>.01).sum()}, mean {(h-ref).mean():.2g}')
