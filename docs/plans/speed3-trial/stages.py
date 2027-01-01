import re,subprocess,sys,statistics as st,os
# A label that starts with "tiles" is a build whose fill runs before the routing, not beside it.
# usage: stages.py REPEATS YEARS WORLD label=cmdprefix:binary ...
rep,years,world=int(sys.argv[1]),sys.argv[2],sys.argv[3]
res={}
for _ in range(rep):
    for a in sys.argv[4:]:
        label,rest=a.split('=',1); pre,b=rest.split(':')
        t0=os.times()
        o=subprocess.run(pre.split()+[b,'run','n2048.toml','--from',world,'--years',years,'--save','t.lmsnap'],capture_output=True,text=True)
        assert o.returncode==0,o.stderr
        body=o.stdout.split('time per stage')[1].split('\n')[1:]
        d={m[1]:float(m[2])/(int(years)/1000) for l in body if (m:=re.match(r'\s+(\D+?)\s*([\d.]+)$',l))}
        d['STEP']=sum(v for k,v in d.items() if k not in('fill','routing','order'))+(d['fill']+d['routing']+d['order'] if label.startswith('tiles') else max(d['fill'],d['routing']+d['order']))
        res.setdefault(label,[]).append(d)
L=list(res); print('ms a step'.ljust(12),*[l.rjust(10) for l in L])
for k in res[L[0]][0]:
    print(k.ljust(12),*[f"{1000*st.median(d.get(k,0) for d in res[l]):10.0f}" for l in L])
