# same.py WORLD YEARS A B: every field's bits, and the report but times
import subprocess,sys,re
sys.path.insert(0,'../../tools/python'); import lmio
w,y,*bs=sys.argv[1:]; out=[]
for b in bs:
    r=subprocess.run([b,'run','n2048.toml','--from',w,'--years',y,'--save','s.lmsnap'],capture_output=True,text=True); assert r.returncode==0,r.stderr
    s=lmio.read_snapshot('s.lmsnap'); out.append((s,re.sub(r'time per stage.*','',r.stdout,flags=re.S).split('\n')))
a,b=out
print('fields differing:',[k for k in a[0].fields if a[0].fields[k].tobytes()!=b[0].fields[k].tobytes()],'of',len(a[0].fields))
for x,y in zip(a[1],b[1]):
    if x!=y: print('-',x,'\n+',y)
