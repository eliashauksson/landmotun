# var.py WORLD YEARS: what each change does to passes, time and land
import subprocess,sys,os,re,numpy as np
sys.path.insert(0,'../../tools/python'); import lmio
w,y=sys.argv[1:3]
V=[('today',{},'n2048.toml','./lmcli-h'),('tol 1e-3',{'LM_TOL':'1e-3'},'n2048.toml','./lmcli-h'),('tol 1e-2',{'LM_TOL':'1e-2'},'n2048.toml','./lmcli-h'),('tol 1e-6',{'LM_TOL':'1e-6'},'n2048.toml','./lmcli-h'),('start h_up',{'LM_START':'1'},'n2048.toml','./lmcli-h'),('2000 yr',{},'n2048d2.toml','./lmcli-h')]
if os.path.exists('lmcli-f32'): V.append(('float32 part',{},'n2048.toml','./lmcli-f32'))
ref=None
for name,e,cfg,b in V:
    r=subprocess.run([b,'run',cfg,'--from',w,'--years',y,'--save','v.lmsnap'],env=os.environ|e,capture_output=True,text=True)
    if r.returncode: print(name,'FAILED',r.stderr[-300:]); continue
    f=lmio.read_snapshot('v.lmsnap').fields; h=f['bedrock']+f['sediment']
    t={m[1]:float(m[2]) for l in r.stdout.split('time per stage')[1].split('\n')[1:] if (m:=re.match(r'\s+(\D+?)\s*([\d.]+)$',l))}
    k=int(y)/1000; total=sum(t.values())/k
    p=re.search(r'passes per step ([\d.]+) on average',r.stdout)[1]
    if ref is None: ref=h
    d=np.abs(h-ref); print(f"{name:13s} passes {p:>5s}  erosion {1000*t['erosion']/k:4.0f}  step {1000*total:5.0f} ms per 1000 yr | land: max {d.max():8.3g} m, rms {np.sqrt((d**2).mean()):.2g}, over 0.1 m {int((d>.1).sum())}, over 1 m {int((d>1).sum())}, mean height {h.mean()-ref.mean():+.3g}",flush=True)
