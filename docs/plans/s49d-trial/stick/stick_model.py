#!/usr/bin/env python3
"""S49d round 2: the stick with help, a second time, from its description in the plan and not from the C++ code.
Runge-Kutta steps of 4th order. Since S49e with W as strong as S, which the user asked for. Expected values for the plan's tests.
Usage: stick_model.py [STEPS A SECOND, 480]  |  stick_model.py pilots SEED"""
import math, os, random, sys
args = sys.argv[1:]; sys.argv = sys.argv[:1]
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "check"))
from flight_model import G, MASS, RHO, WING, POWER, MOST_THRUST, CD0, CDK, DEG, lift, angle, dot, cross, add, unit, clamp
N = int(args[0]) if args and args[0].isdigit() else 480
W = MASS * G

def moved_stick(stick, key, dt):
    """Away from the middle in 0.30 s, back to it in 0.08 s; a stick on the wrong side goes back first."""
    if key == 0 or key * stick < 0:
        back = dt / 0.08
        if abs(stick) > back: return stick - math.copysign(back, stick)
        dt -= abs(stick) * 0.08; stick = 0.0
        if key == 0: return 0.0
    return clamp(stick + key * dt / 0.30, -1, 1)

class Info: pass
def slopes(s, sticks, keys, kept):
    """State: place 3, velocity 3, right 3, angle of attack, slip, roll rate, nose rate, motor."""
    vel, right = s[3:6], s[6:9]; a, slip, roll, nose, motor = s[9:14]
    pitch, bank, yaw = sticks
    speed = math.sqrt(dot(vel, vel)); v = max(speed, 1.0); way = tuple(x / speed for x in vel); up = cross(right, way)
    qs = 0.5 * RHO * WING * v * v; thrust = motor * min(POWER / v, MOST_THRUST)
    cl = lift(a); cd = CD0 + CDK * cl * cl + 0.17 * abs(slip) + max(abs(a) - 0.28, 0)
    acc = add((qs * cl / MASS + thrust * math.sin(a) / MASS, up), (qs * 0.31 * slip / MASS, right), ((thrust * math.cos(a) - qs * cd) / MASS, way), (-G, (0, 0, 1)))
    path = tuple(x / v for x in cross(way, acc)); path_up = dot(path, right)
    climb = math.asin(clamp(way[2], -1, 1)); flat = math.cos(climb)
    h = (way[0] * acc[1] - way[1] * acc[0]) / (v * flat * flat) if flat > 0.2 else 0.0
    # the angle that keeps the climb as it is
    raw = flat * flat / up[2] if up[2] else math.inf; load = clamp(raw, -1, 2)
    need = (load * W - thrust * math.sin(a)) / qs
    i = Info(); i.level = angle(clamp(need, -1.05, 1.40)); i.out = load != raw or abs(need) > 1.40
    # the nose
    turning = h * right[2]; u = math.copysign(max(abs(up[2]), 0.2), up[2])
    if pitch: want = turning + pitch * min(45 * DEG, (2.8 if pitch > 0 else 4.8) * G / v)
    else: want = turning + (i.level + (kept - climb) / u - a) / 0.25
    top = 3.8 * W / qs
    high = angle(top) if top <= 1.40 else 0.40 if pitch > 0 and keys[0] > 0 else 0.24
    low = angle(max(-3.8 * W / qs, -1.05))
    want = clamp(want, path_up + (low - a) / 0.20, path_up + (high - a) / 0.20)
    i.rest = climb + (a + (nose - turning) * 0.07 - i.level) * u
    spin = roll + (h * math.sin(climb) if bank == 0 else 0.0)
    w = add((1, path), (spin, way))
    return [*vel, *acc, *cross(w, right), nose - path_up, (yaw * 14 * DEG - slip) / 0.35,
            (bank * 75 * DEG * clamp(v / 61, 0.25, 1.3) - roll) / 0.10, (want - nose) / 0.07, 0.25 * keys[3]], i

def turned(v, axis, t): return add((math.cos(t), v), (math.sin(t), cross(axis, v)), ((1 - math.cos(t)) * dot(axis, v), axis))
class Plane:
    def __init__(p, speed=61.0, motor=0.75, slope=0.0, z=0.0):
        c = slope * DEG; a = angle(W / (0.5 * RHO * WING * 61.0 ** 2))
        p.s = [0, 0, z, 0, speed * math.cos(c), speed * math.sin(c), 1, 0, 0, a, 0, 0, 0, motor]
        p.sticks = (0.0, 0.0, 0.0); p.kept = c; p.eye = p.nose_way
    def step(p, keys, dt):
        on = lambda t: tuple(moved_stick(x, k, t) for x, k in zip(p.sticks, keys))
        m = lambda y, h: [x + h * z for x, z in zip(p.s, y)]
        a, _ = slopes(p.s, on(0), keys, p.kept); b, i = slopes(m(a, dt / 2), on(dt / 2), keys, p.kept)
        c, _ = slopes(m(b, dt / 2), on(dt / 2), keys, p.kept); d, _ = slopes(m(c, dt), on(dt), keys, p.kept)
        p.s = [x + dt / 6 * (e + 2 * f + 2 * g + h) for x, e, f, g, h in zip(p.s, a, b, c, d)]
        way = p.way; r = p.s[6:9]; p.s[6:9] = unit(add((1, r), (-dot(r, way), way))); p.s[13] = clamp(p.s[13], 0, 1); p.sticks = on(dt)
        if i.out or abs(p.up[2]) < 0.2: p.kept = p.climb
        elif p.sticks[0]: p.kept = slopes(p.s, p.sticks, keys, p.kept)[1].rest
        # the eye
        to = p.nose_way; axis = cross(p.eye, to); sine = math.sqrt(dot(axis, axis)); off = math.atan2(sine, dot(p.eye, to))
        if sine > 1e-14: p.eye = unit(turned(p.eye, tuple(x / sine for x in axis), min(off * (1 - math.exp(-dt / 0.10)), 90 * DEG * dt)))
    way = property(lambda p: unit(p.s[3:6])); up = property(lambda p: cross(p.s[6:9], p.way))
    speed = property(lambda p: math.sqrt(dot(p.s[3:6], p.s[3:6]))); climb = property(lambda p: math.asin(clamp(p.way[2], -1, 1)))
    bank = property(lambda p: math.atan2(-p.s[8], p.up[2])); heading = property(lambda p: math.atan2(p.s[3], p.s[4]))
    nose_way = property(lambda p: add((math.cos(p.s[9]), p.way), (math.sin(p.s[9]), p.up)))
    picture = property(lambda p: math.asin(clamp(p.eye[2], -1, 1))); load = property(lambda p: 0.5 * RHO * WING * max(p.speed, 1) ** 2 * lift(p.s[9]) / W)
def hold(p, seconds, pitch=0, roll=0, yaw=0, more=0, seen=None):
    for i in range(round(seconds * N)):
        p.step((pitch, roll, yaw, more), 1 / N)
        if seen and seen(): return (i + 1) / N
    return seconds
def say(name, p): print(f"{name}: at {p.s[0]:.2f} {p.s[1]:.2f} {p.s[2]:.2f} speed {p.speed:.3f} climb {p.climb/DEG:.3f} bank {p.bank/DEG:.3f} heading {p.heading/DEG:.3f} attack {p.s[9]/DEG:.3f} slip {p.s[10]/DEG:.3f} picture {p.picture/DEG:.3f}", flush=True)
SCRIPT = lambda t: (1 if 1 < t < 14 or 28 < t < 30 else -1 if 34 < t < 35 else 0, 1 if 16 < t < 21 else -1 if 26 < t < 26.5 else 0, 0, 1 if t < 1 else 0)

def steady():
    for motor, slope in ((.5, 0), (.75, 0), (1, 0), (.75, -5), (.75, -10), (1, 4), (1, 6)):
        p = Plane(motor=motor, slope=slope); hold(p, 200); say(f"steady, motor {motor}, slope {slope}", p)
def presses():
    for name, k, s in (("D 0.5", dict(roll=1), .5), ("D 0.1", dict(roll=1), .1), ("S 0.5", dict(pitch=1), .5), ("W 0.5", dict(pitch=-1), .5), ("S 0.1", dict(pitch=1), .1), ("S 1", dict(pitch=1), 1)):
        p = Plane(); hold(p, s, **k); say(f"{name} s", p); t = 0
        for w in (.5, 1, 5, 40): hold(p, w - t); t = w; say(f"  {w} s after", p)
    p = Plane(motor=1); hold(p, .5, pitch=1); hold(p, .5, roll=1); hold(p, 5); say("climbing turn", p); hold(p, 35); say("  35 s after", p)
def steep():
    p = Plane(); hold(p, 1.1, roll=1); hold(p, 8); say("D 1.1 s, 8 s", p); hold(p, 5, roll=-1, seen=lambda: p.bank < 11.5 * DEG); say("  levelled", p)
    hold(p, 1); say("  1 s", p); hold(p, 10); say("  10 s more", p)
    p = Plane(); hold(p, .5, roll=1); hold(p, 1); h = p.heading; hold(p, 5); print("turned in 5 s", (p.heading - h) / DEG, "by hand", 5 * G * math.tan(p.bank) / p.speed / DEG)
def loops():
    p = Plane(); hold(p, 1, more=1); st = dict(top=0, low=99, load=0, t=0.0, way=p.way)
    def seen():
        w = p.way; c = cross(st['way'], w); st['t'] += math.atan2(math.sqrt(dot(c, c)), dot(st['way'], w)); st['way'] = w; st['top'] = max(st['top'], p.s[2]); st['low'] = min(st['low'], p.speed); st['load'] = max(st['load'], p.load); return st['t'] >= 2 * math.pi
    t = hold(p, 30, pitch=1, seen=seen); say(f"loop {t:.3f} s, top {st['top']:.2f}, slowest {st['low']:.3f}, load {st['load']:.3f}", p)
    p = Plane(speed=50, motor=.5); top = [0]; hold(p, 14, pitch=1, more=1, seen=lambda: top.append(p.climb / DEG)); say(f"from 50 m/s, steepest {max(top):.1f}", p)
    p = Plane(motor=1); r = dict(b=0.0, was=0.0)
    def rolled(): r['b'] += math.remainder(p.bank - r['was'], 2 * math.pi); r['was'] = p.bank; return r['b'] >= 2 * math.pi
    t = hold(p, 20, roll=1, seen=rolled); say(f"roll {t:.3f} s", p)
    p = Plane(z=3000); st = dict(low=3000.0, load=0.0, t=0.0, way=p.way)
    def under():  # W held from level flight, all the way round
        w = p.way; c = cross(st['way'], w); st['t'] += math.atan2(math.sqrt(dot(c, c)), dot(st['way'], w)); st['way'] = w; st['low'] = min(st['low'], p.s[2]); st['load'] = min(st['load'], p.load); return st['t'] >= 2 * math.pi
    t = hold(p, 40, pitch=-1, seen=under); say(f"reverse loop {t:.3f} s, lowest {st['low']:.2f}, load {st['load']:.3f}", p)
def rest():
    p = Plane(speed=32, motor=0); hold(p, 10, pitch=1); say("stall, S 10 s", p); t = hold(p, 5, seen=lambda: p.s[9] < .28); say(f"  let go, below 0.28 after {t:.3f} s", p); hold(p, 5 - t); say("  5 s after", p)
    p = Plane(); hold(p, 3, yaw=1); say("E 3 s", p); hold(p, 3); say("  3 s after", p)
    p = Plane(motor=0, slope=80); before = [p.way]; most = [0]
    def fast(): c = cross(before[0], p.way); most[0] = max(most[0], math.atan2(math.sqrt(dot(c, c)), dot(before[0], p.way)) * N / DEG); before[0] = p.way
    hold(p, 12, seen=fast); print("falls over from 80 degrees: the path turns at most", most[0], "degrees a second")
    p = Plane(speed=.5, motor=0); hold(p, .1); say("hardly moving, 0.1 s", p)
def more():
    p = Plane(speed=20, motor=0); fast = [0]; hold(p, 1, pitch=-1, seen=lambda: fast.append(-p.s[12] / DEG)); say(f"20 m/s, no motor, W 1 s: the nose turns down at most {max(fast):.3f} degrees a second", p)
    p = Plane(); hold(p, .25, roll=1); print("D 0.25 s: roll rate", p.s[11] / DEG)
    for slope in (70, 75, 80, 85):
        p = Plane(speed=85, motor=1); hold(p, 9, pitch=1, seen=lambda: p.climb > slope * DEG); say(f"85 m/s, S until {slope} degrees", p)
        for w in (1, 1, 2): hold(p, w); say(f"  {w} s on", p)
def script():
    p = Plane(z=2000)
    for i in range(40 * N):
        p.step(SCRIPT((i + .5) / N), 1 / N)
        if i + 1 in (14 * N, 15 * N, 40 * N): say(f"script {(i + 1) // N} s", p)
def pilots(seed):
    rnd = random.Random(seed); lo = hi = 0
    for _ in range(4):
        p = Plane(motor=rnd.random()); t = 0
        while t < 60:
            k = (rnd.choice((-1, 0, 1, 1)), rnd.choice((-1, 0, 1)), rnd.choice((-1, 0, 0, 1)), rnd.choice((-1, 0, 1))); d = rnd.uniform(.1, 3); t += d
            for _ in range(round(d * 120)): p.step(k, 1 / 120); lo = min(lo, p.load); hi = max(hi, p.load)
    print(f"pilots, seed {seed}: load {lo:.2f} .. {hi:.2f}")
if __name__ == "__main__":
    if args and args[0] == "pilots": pilots(int(args[1]))
    else:
        parts = [steady, presses, steep, loops, rest, more, script]
        kids = []
        for part in parts:
            r, w = os.pipe(); pid = os.fork()
            if pid == 0:
                os.dup2(w, 1); part(); sys.stdout.flush(); os._exit(0)
            os.close(w); kids.append(r)
        for r in kids: sys.stdout.write(os.fdopen(r).read())
