"""More expected values for the plan's tests, and random pilots. Usage: more.py values | more.py pilots SEED"""
import sys, math, random
sys.argv, args = [sys.argv[0], '240'], sys.argv[1:]
import flight_model as m
from flight_model import Plane, hold, say, DEG
if args[0] == 'values':
    p = Plane(z=2000); K = lambda t: (1 if 1 < t < 14 or 28 < t < 30 else -1 if 34 < t < 35 else 0, 1 if 16 < t < 21 else -1 if 26 < t < 26.5 else 0, 0, 1 if t < 1 else 0)
    for i in range(15 * m.N):
        p.step(K((i + 1e-6 * m.N) / m.N), 1 / m.N)
        if (i + 1) % m.N == 0 and (i + 1) // m.N in (5, 14, 15): say(f"script {(i+1)//m.N} s", p)
    for side in (1, -1):
        p = Plane(); hold(p, .5, roll=side); hold(p, 1.5); say(f"roll key {side} 0.5 s, 1.5 s later", p); hold(p, 38); say("  40 s after the start", p)
    p = Plane(); hold(p, .5, pitch=1); hold(p, 2); say("S 0.5 s, 2 s later", p); hold(p, 30); say("  30 s later", p)
    p = Plane(); hold(p, .5, pitch=-1); hold(p, 2); say("W 0.5 s, 2 s later", p); hold(p, 30); say("  30 s later", p)
    p = Plane(); hold(p, 2.4, roll=1); say("D 2.4 s", p); hold(p, 5); say("  5 s later, no key", p)
    p = Plane(); hold(p, 1.0, roll=1); print("roll rate after 1 s", p.s[11] / DEG)
    p = Plane(); hold(p, 3, yaw=1); hold(p, 3); say("E 3 s, 3 s later", p)
    p = Plane(speed=50.0); p.s[12] = 0.5; top = [0]; hold(p, 14, pitch=1, more=1, seen=lambda t: top.append(p.climb / DEG)); say(f"from 50 m/s: steepest {max(top):.1f}", p)
    for s in (32.0, 40.0): p = Plane(speed=s, motor=0.0); hold(p, 5, pitch=1); say(f"S 5 s from {s} without motor", p)
else:
    rnd = random.Random(int(args[1])); lo = 9; hi = -9; slow = 99; fast = 0
    for _ in range(5):
        p = Plane(motor=rnd.random()); t = 0
        while t < 60:
            k = (rnd.choice((-1, 0, 1, 1)), rnd.choice((-1, 0, 1)), rnd.choice((-1, 0, 0, 1)), rnd.choice((-1, 0, 1))); d = rnd.uniform(.1, 3)
            for i in range(round(d * 120)):
                p.step(k, 1 / 120); lo = min(lo, p.load); hi = max(hi, p.load); slow = min(slow, p.speed); fast = max(fast, p.speed)
            t += d
    print(f"seed {args[1]}: load {lo:.2f} .. {hi:.2f}, speed {slow:.1f} .. {fast:.1f}")
