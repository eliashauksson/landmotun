#!/usr/bin/env python3
"""S49d: the middle model a second time, written from its description and not from the C++ code. Steps of RK4.
Expected values for the plan's tests. Usage: flight_model.py [steps a second, 500]"""
import math, sys
G, MASS, RHO, WING = 9.81, 1100.0, 1.225, 16.2
POWER, MOST_THRUST = 107000.0, 3200.0
CD0, CDK = 0.031, 0.054
DEG = math.pi / 180
CURVE = [(-0.09, -0.22), (0, .25), (.09, .73), (.10, .83), (.12, .92), (.14, 1.02), (.16, 1.08), (.17, 1.13), (.19, 1.19), (.21, 1.25),
         (.24, 1.35), (.26, 1.44), (.28, 1.47), (.30, 1.43), (.32, 1.38), (.34, 1.30), (.36, 1.15)]
def lift(a):
    if a < -0.09: return -min(lift(min(-0.096 - a, 0.36)), 1.1)
    if a > 0.36:
        f = min((a - 0.36) / 0.2, 1.0)
        return (1 - f) * 1.15 + f * math.sin(2 * a)
    for (x0, y0), (x1, y1) in zip(CURVE, CURVE[1:]):
        if a <= x1: return y0 + (y1 - y0) * (a - x0) / (x1 - x0)
def angle(cl):  # below the stall
    if cl >= -0.22:
        for (x0, y0), (x1, y1) in zip(CURVE[:13], CURVE[1:13]):
            if cl <= y1: return x0 + (x1 - x0) * (cl - y0) / (y1 - y0)
    lo, hi = -0.25, 0.0
    for _ in range(50):
        m = (lo + hi) / 2
        lo, hi = (m, hi) if lift(m) < cl else (lo, m)
    return lo
def dot(a, b): return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]
def cross(a, b): return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])
def add(*terms): return tuple(sum(k * v[i] for k, v in terms) for i in range(3))
def unit(a): n = math.sqrt(dot(a, a)); return tuple(x / n for x in a)
clamp = lambda x, a, b: max(a, min(b, x))
# state: x y z, vx vy vz, right (3), alpha, slip, roll rate, motor
OUT = [False]  # the last call's load was held at a limit
def slopes(s, k, kept):
    vel, right = s[3:6], s[6:9]
    alpha, slip, roll_rate, motor = s[9:]
    speed = math.sqrt(dot(vel, vel)); v = max(speed, 1.0); way = tuple(x / speed for x in vel)
    up = cross(right, way); press = 0.5 * RHO * WING * v * v
    pitch, roll, yaw, more = k
    thrust = motor * min(POWER / v, MOST_THRUST)
    climb = math.asin(clamp(way[2], -1, 1)); flat = max(math.cos(climb), 1e-6)
    s_out = OUT
    s_out[0] = False
    if pitch: load = 3.5 if pitch > 0 else -1.5
    else:
        u = math.copysign(max(abs(up[2]), 0.03), up[2])
        raw = flat * (flat + v * (kept - climb) / G) / u; load = clamp(raw, -1, 2); s_out[0] = raw != load
    need = (load * MASS * G - thrust * math.sin(alpha)) / press
    aim = 0.40 if pitch > 0 and need > 1.47 else angle(clamp(need, -0.9, 1.40))
    cl = lift(alpha)
    cd = CD0 + CDK * cl * cl + 0.17 * abs(slip) + max(abs(alpha) - 0.28, 0)
    acc = add((press * cl / MASS + thrust * math.sin(alpha) / MASS, up), (press * 0.31 * slip / MASS, right),
              ((thrust * math.cos(alpha) - press * cd) / MASS, way), (-G, (0, 0, 1)))
    turn = tuple(x / v for x in cross(way, acc))   # the path's turning
    spin = roll_rate
    if roll == 0 and flat > 0.2: spin += turn_up(way, acc, v, flat) * math.sin(climb)
    w = add((1, turn), (spin, way))
    return (*vel, *acc, *cross(w, right), (aim - alpha) / 0.25, (yaw * 14 * DEG - slip) / 0.35,
            (roll * 75 * DEG * clamp(v / 61, 0.25, 1.3) - roll_rate) / 0.15, 0.25 * more), need
def turn_up(way, acc, v, flat): return (way[0] * acc[1] - way[1] * acc[0]) / (v * flat * flat)
class Plane:
    def __init__(s, speed=61.0, motor=0.75, z=0.0):
        s.s = [0, 0, z, 0, speed, 0, 1, 0, 0, angle(MASS * G / (0.5 * RHO * WING * speed ** 2)), 0, 0, motor]; s.kept = 0.0; s.load = 1.0
    def step(s, k, dt):
        m = lambda a, b, h: [x + h * y for x, y in zip(a, b)]
        a, _ = slopes(s.s, k, s.kept); b, n = slopes(m(s.s, a, dt/2), k, s.kept); out = OUT[0]; c, _ = slopes(m(s.s, b, dt/2), k, s.kept); d, _ = slopes(m(s.s, c, dt), k, s.kept)
        s.s = [x + dt / 6 * (p + 2*q + 2*r + t) for x, p, q, r, t in zip(s.s, a, b, c, d)]
        way = unit(s.s[3:6]); r = s.s[6:9]; s.s[6:9] = unit(add((1, r), (-dot(r, way), way))); s.s[12] = clamp(s.s[12], 0, 1)
        up = cross(s.s[6:9], way)
        if k[0] or out or abs(up[2]) < 0.2 or abs(n) > 1.40 or math.cos(s.climb) < 0.2: s.kept = s.climb
        s.load = 0.5 * RHO * WING * s.speed ** 2 * lift(s.s[9]) / (MASS * G)
    speed = property(lambda s: math.sqrt(dot(s.s[3:6], s.s[3:6])))
    climb = property(lambda s: math.asin(clamp(s.s[5] / s.speed, -1, 1)))
    bank = property(lambda s: math.atan2(-s.s[8], cross(s.s[6:9], unit(s.s[3:6]))[2]))
    heading = property(lambda s: math.atan2(s.s[3], s.s[4]))
N = int(sys.argv[1]) if len(sys.argv) > 1 else 500
def hold(p, seconds, pitch=0, roll=0, yaw=0, more=0, seen=None):
    for i in range(round(seconds * N)):
        p.step((pitch, roll, yaw, more), 1 / N)
        if seen and seen((i + 1) / N): return (i + 1) / N
    return seconds
def say(name, p, z0=0.0): print(f"{name}: height {p.s[2]-z0:+.2f} speed {p.speed:.3f} climb {p.climb/DEG:.3f} bank {p.bank/DEG:.3f} heading {p.heading/DEG:.3f} angle {p.s[9]/DEG:.3f} slip {p.s[10]/DEG:.3f} load {p.load:.3f} at {p.s[0]:.2f} {p.s[1]:.2f}")
if __name__ == '__main__':
    print("angle at cruise", angle(MASS*G/(0.5*RHO*WING*61**2)) / DEG)
    p = Plane(); hold(p, 60); say("no key 60 s", p)
    for m in (0.5, 0.75, 1.0): p = Plane(motor=m); hold(p, 150 if N <= 500 else 60); say(f"steady, motor {m}", p)
    p = Plane(); hold(p, .5, roll=1); hold(p, 1); say("D 0.5 s, 1 s later", p); h = p.heading; hold(p, 5); say("5 s later", p); print("  turned", (p.heading - h) / DEG, "in 5 s; g tan(bank)/v =", 5 * G * math.tan(p.bank) / p.speed / DEG)
    p = Plane(); hold(p, 1, pitch=1); say("S 1 s", p); hold(p, 3); say("3 s later", p)
    p = Plane(); hold(p, 1, pitch=-1); say("W 1 s", p)
    p = Plane(); hold(p, 1, more=1); st = dict(top=0, low=99, load=0, turned=0.0, way=unit(p.s[3:6]))
    def loop(t):
        w = unit(p.s[3:6]); st['turned'] += math.acos(clamp(dot(w, st['way']), -1, 1)); st['way'] = w
        st['top'] = max(st['top'], p.s[2]); st['low'] = min(st['low'], p.speed); st['load'] = max(st['load'], p.load); return st['turned'] >= 2 * math.pi
    t = hold(p, 30, pitch=1, seen=loop); say(f"loop round after {t:.3f} s, top {st['top']:.2f}, slowest {st['low']:.3f}, most load {st['load']:.3f}", p)
    p = Plane(motor=1.0); r = dict(b=0.0, was=0.0)
    def rolled(t):
        d = (p.bank - r['was'] + math.pi) % (2 * math.pi) - math.pi; r['b'] += d; r['was'] = p.bank; return r['b'] >= 2 * math.pi
    t = hold(p, 20, roll=1, seen=rolled); say(f"roll round after {t:.3f} s", p)
    p = Plane(); hold(p, 3, yaw=1); say("E 3 s", p)
    p = Plane(speed=32.0, motor=0.0); hold(p, 10, pitch=1); say("stall: 32 m/s, no motor, S 10 s", p); z = p.s[2]
    t = hold(p, 5, seen=lambda t: p.s[9] < 0.28); say(f"  let go: angle below 0.28 after {t:.3f} s", p); hold(p, 5 - t); say("  5 s after", p, z)
    p = Plane(z=2000); K = lambda t: (1 if 1 < t < 14 or 28 < t < 30 else -1 if 34 < t < 35 else 0, 1 if 16 < t < 21 else -1 if 26 < t < 26.5 else 0, 0, 1 if t < 1 else 0)
    for i in range(40 * N):
        p.step(K((i + 1e-6 * N) / N), 1 / N)
        if (i + 1) % (10 * N) == 0: say(f"script {(i+1)//N} s", p)
