"""Steady speeds on a slope, and bank and climb after a key is let go. Expected values for the plan's tests."""
import sys, math
sys.argv = [sys.argv[0], '120']
from flight_model import Plane, hold, say, DEG
for motor, climb in ((.75, -5), (.75, -10), (1.0, 4), (1.0, 6)):
    p = Plane(motor=motor); c = climb * DEG
    p.s[3:6] = [0, 61 * math.cos(c), 61 * math.sin(c)]; p.kept = c; hold(p, 200); say(f"steady, motor {motor}, slope {climb}", p)
for name, k in (("S 0.5 s", dict(pitch=1)), ("W 0.5 s", dict(pitch=-1)), ("D 0.5 s", dict(roll=1))):
    p = Plane(); hold(p, .5, **k); a = (p.climb / DEG, p.bank / DEG); out = []; t = 0
    for wait in (1, 5, 20, 40): hold(p, wait - t); t = wait; out.append(f"{wait} s: {p.climb/DEG:.3f} {p.bank/DEG:.3f}")
    print(name, "climb, bank when let go %.3f %.3f;" % a, "; ".join(out))
