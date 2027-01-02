# err.py CFG WORLD: the error of one step of each program against a near-exact solve
import subprocess,sys,re,numpy as np
sys.path.insert(0,'../../tools/python'); import lmio
cfg,w=sys.argv[1:3]
def run(b):
    f=f'/tmp/err{b}.lmsnap'; o=subprocess.run([f'./{b}','run',cfg,'--from',w,'--years','1000','--save',f],capture_output=True,text=True)
    assert o.returncode==0,o.stderr
    s=lmio.read_snapshot(f); import os; os.remove(f)
    return re.search(r'passes per step ([\d.]+)',o.stdout)[1],re.search(r'erosion +([\d.]+)',o.stdout.split('time per stage')[1])[1],s.fields['bedrock'].astype(float)+s.fields['sediment']
n,_,ref=run('new10'); n2,_,r2=run('old9'); d=abs(r2-ref); print(f'references: {n} and {n2} passes, apart {d.max():.2g} m')
for b in ['old','new']:
    n,t,h=run(b); d=abs(h-ref); print(f'{b}: {n} passes, erosion {t} s, largest {d.max():.2g} m, rms {np.sqrt((d*d).mean()):.2g} m, over 1 mm {(d>1e-3).sum()}')
