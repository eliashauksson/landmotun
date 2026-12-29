"""Values for the tests changed after the fresh reader: the steep bank, the eye at its limit, the script of 40 s."""
import sys, math; sys.argv = [sys.argv[0], '240']
from flight_model import Plane, hold, say, DEG, unit, dot, clamp, N
p = Plane(); hold(p, .95, roll=1); hold(p, 8); print("steep: bank %.2f climb %.2f" % (p.bank/DEG, p.climb/DEG))
hold(p, 5, roll=-1, seen=lambda t: p.bank < 11.5 * DEG); hold(p, 1); print("  levelled, 1 s: bank %.2f climb %.2f" % (p.bank/DEG, p.climb/DEG)); hold(p, 10); print("  11 s: climb %.2f" % (p.climb/DEG))
p = Plane(); hold(p, .5, roll=1); hold(p, 5); a = p.climb/DEG, p.bank/DEG; hold(p, 35); print("D 0.5, 5 s: climb %.3f bank %.3f -> %.3f %.3f" % (*a, p.climb/DEG, p.bank/DEG))
p = Plane(motor=0.0); c = 80 * DEG; p.s[3:6] = [0, 61*math.cos(c), 61*math.sin(c)]; p.kept = c; most = [0, 0]; was = [unit(p.s[3:6])]
def seen(t):
    w = unit(p.s[3:6]); r = math.acos(clamp(dot(w, was[0]), -1, 1)) * N / DEG; was[0] = w
    if r > most[0]: most[:] = [r, t]
hold(p, 12, seen=seen); say("80 degrees up, no motor, no keys, 12 s: the path turns at most %.0f degrees/s, at %.2f s" % tuple(most), p)
p = Plane(z=2000); K = lambda t: (1 if 1 < t < 14 or 28 < t < 30 else -1 if 34 < t < 35 else 0, 1 if 16 < t < 21 else -1 if 26 < t < 26.5 else 0, 0, 1 if t < 1 else 0)
for i in range(40 * N):
    p.step(K((i + 1e-6 * N) / N), 1 / N)
    if (i + 1) // N in (14, 40) and (i + 1) % N == 0: say(f"script {(i+1)//N} s", p)
