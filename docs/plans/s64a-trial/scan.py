import subprocess,re,sys
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
T=Path("configs/check-64.toml").read_text(); D=Path("out/h/scan"); D.mkdir(exist_ok=True)
def cfg(name,ch):
    t=T
    for k,x in ch.items(): t,c=re.subn(rf"(?m)^{k} = [^ #\n]+",f"{k} = {x}",t); assert c==1,k
    p=D/f"{name}.toml"; p.write_text(t); return str(p)
L=str(Path("out/h/clamp.sh").resolve())
base={"sinking_share":0.5,"g":1.0,"g_sediment":1.0}
def go(seed):
    out=[]
    r=lambda *a:subprocess.run(a,capture_output=True,text=True)
    a=cfg(f"{seed}-a",{**base,"kept_share":0.5,"seed":seed}); r(L,"route",a,"--save",f"{D}/{seed}-0.lmsnap","--routing"); r(L,"run",a,"--from",f"{D}/{seed}-0.lmsnap","--years","20000","--save",f"{D}/{seed}-1.lmsnap","--routing")
    for ks in ("0.999","0.9999","0.99999"):
        b=cfg(f"{seed}-{ks}",{**base,"kept_share":ks,"seed":seed}); r(L,"run",b,"--from",f"{D}/{seed}-1.lmsnap","--years","1000","--save",f"{D}/{seed}-{ks}.lmsnap","--routing")
        s=r("tools/.venv/bin/python","tools/python/check_step.py",f"{D}/{seed}-1.lmsnap",f"{D}/{seed}-{ks}.lmsnap").stdout
        out.append(ks+" "+" ".join(re.findall(r"marsh cells[a-z ]*?\s+(\d+)",s))+(" OK" if "OK" in s else " ?"+s[-80:]))
    return f"seed {seed} (all short lake top): "+" | ".join(out)
with ThreadPoolExecutor(3) as e:
    for l in e.map(go,range(1,25)): print(l,flush=True)
