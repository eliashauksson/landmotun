"""Do the plan's rules, broken on purpose, move the tested values? Each break is a change in the Python model's text."""
import sys, math
from pathlib import Path
src = Path(__file__).with_name('flight_model.py').read_text().split("if __name__")[0].replace("N = int(sys.argv[1]) if len(sys.argv) > 1 else 500", "N = 120")
def model(*swaps):
    s = src
    for a, b in swaps: assert s.count(a) >= 1, a; s = s.replace(a, b)
    m = {}; exec(s, m); return m
def loop(m):
    p = m['Plane'](); m['hold'](p, 1, more=1); st = dict(top=0, low=99, load=0, turned=0.0, way=m['unit'](p.s[3:6]))
    def seen(t):
        w = m['unit'](p.s[3:6]); st['turned'] += math.acos(m['clamp'](m['dot'](w, st['way']), -1, 1)); st['way'] = w
        st['top'] = max(st['top'], p.s[2]); st['low'] = min(st['low'], p.speed); st['load'] = max(st['load'], p.load); return st['turned'] >= 2 * math.pi
    t = m['hold'](p, 20, pitch=1, seen=seen); return f"loop {t:.2f} s top {st['top']:.1f} low {st['low']:.2f} load {st['load']:.3f}"
def slow(m):
    p = m['Plane'](speed=50.0, motor=0.5); top = [0]; m['hold'](p, 14, pitch=1, more=1, seen=lambda t: top.append(p.climb / m['DEG'])); return f"from 50: steepest {max(top):.1f}"
def roll(m):
    p = m['Plane'](motor=1.0); r = dict(b=0.0, was=0.0)
    def seen(t): d = (p.bank - r['was'] + math.pi) % (2 * math.pi) - math.pi; r['b'] += d; r['was'] = p.bank; return r['b'] >= 2 * math.pi
    t = m['hold'](p, 20, roll=1, seen=seen); return f"roll {t:.3f} s height {p.s[2]:.1f}"
def keep(m):
    out = []
    for k in (dict(roll=1), dict(pitch=1), dict(pitch=-1)):
        p = m['Plane'](); m['hold'](p, .5, **k); m['hold'](p, 1 if 'roll' in k else 5); a = p.climb / m['DEG'], p.bank / m['DEG']; m['hold'](p, 35); out.append(f"{a[0]:.2f}/{a[1]:.2f} -> {p.climb/m['DEG']:.2f}/{p.bank/m['DEG']:.2f}")
    return "keep " + ", ".join(out)
def turn(m):
    p = m['Plane'](); m['hold'](p, .5, roll=1); m['hold'](p, 1); h = p.heading; m['hold'](p, 5); return f"turned {(p.heading-h)/m['DEG']:.2f}"
def rudder(m):
    p = m['Plane'](); m['hold'](p, 3, yaw=1); return f"rudder {p.heading/m['DEG']:.2f} {p.speed:.2f}"
def stall(m):
    p = m['Plane'](speed=32.0, motor=0.0); m['hold'](p, 10, pitch=1); a = p.s[2]; m['hold'](p, 5); return f"stall {a:.1f} then {p.speed:.2f}"
def say(name, m, *what): print(f"{name:34s}", "; ".join(w(m) for w in what), flush=True)
nostall = ("0.40 if pitch > 0 and need > 1.47 else ", "")
jobs = {
 'as it is': ((), (loop, slow, roll, keep, turn, rudder, stall)),
 'pull 3.0': ((("load = 3.5", "load = 3.0"),), (loop,)), 'stall from 1.40': ((("need > 1.47", "need > 1.40"),), (loop, slow)),
 'no stall': ((nostall,), (loop, slow, stall)), 'no roll lag': ((("- roll_rate) / 0.15", "- roll_rate) / 0.02"),), (roll,)),
 'roll not scaled': ((("* clamp(v / 61, 0.25, 1.3)", ""),), (roll, keep)), 'k left out': ((("if roll == 0 and flat > 0.2: spin", "if False: spin"),), (keep,)),
 'no feedback of kept climb': ((("+ v * (kept - climb) / G", ""),), (keep,)), 'load not over u': ((("/ G) / u, -1, 2)", "/ G), -1, 2)"),), (turn, keep)),
 'no side force': ((("press * 0.31 * slip / MASS", "0.0"),), (rudder,)), 'no slip drag': ((("0.17 * abs(slip)", "0.0"),), (rudder,)), 'no stall drag': ((("max(abs(alpha) - 0.28, 0)", "0.0"),), (stall, loop))}
if len(sys.argv) > 1: n = sys.argv[1]; say(n, model(*jobs[n][0]), *jobs[n][1])
else: print("\n".join(jobs))
