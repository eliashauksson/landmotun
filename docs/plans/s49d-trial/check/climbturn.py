"""A banked turn while climbing, then 35 s without a key: as it is, and with the bank's rule k left out."""
import sys; sys.argv = [sys.argv[0]]
from pathlib import Path
src = Path('flight_model.py').read_text().split("if __name__")[0].replace("N = int(sys.argv[1]) if len(sys.argv) > 1 else 500", "N = 240")
for name, a, b in (("as it is", "", ""), ("k left out", "if roll == 0 and flat > 0.2: spin", "if False: spin")):
    m = {}; exec(src.replace(a, b) if a else src, m); p = m['Plane'](motor=1.0); D = m['DEG']
    m['hold'](p, .5, pitch=1); m['hold'](p, .5, roll=1); m['hold'](p, 5); a = p.climb / D, p.bank / D; m['hold'](p, 35)
    print(name, "climb, bank %.3f %.3f -> %.3f %.3f, speed %.2f" % (*a, p.climb / D, p.bank / D, p.speed))
