# the water's fields of a world after one more step, both ways
import subprocess,sys,os
sys.path.insert(0,'../../tools/python'); import lmio
for cmd in (['route','n1024.toml'],['run','n2048.toml','--from','w90.lmsnap','--years','1000'],['run','n2048.toml','--from','w60.lmsnap','--years','1000']):
    F=[]
    for e in ({},{'LM_OLDFLOOD':'1'}):
        subprocess.run(['./lmcli-d',*cmd,'--save','x.lmsnap','--routing'],env=os.environ|e,check=True,capture_output=True); F.append(lmio.read_snapshot('x.lmsnap').fields)
    print(cmd[:2],{k:F[0][k].tobytes()==F[1][k].tobytes() for k in ('filled_m','routing_surface_m','receiver_index')})
