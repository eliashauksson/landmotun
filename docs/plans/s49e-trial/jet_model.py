#!/usr/bin/env python3
"""S49e: the jet, by the second writing of the flight (../s49d-trial/stick/stick_model.py) with the jet's numbers.
Expected values for tests/test_flight.cpp. Usage: jet_model.py [STEPS A SECOND, 240]"""
import math, os, re, sys
here = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(here, "../s49d-trial/stick"), os.path.join(here, "../s49d-trial/check")]
N = sys.argv[1] if len(sys.argv) > 1 else "240"
source = open(os.path.join(here, "../s49d-trial/stick/stick_model.py")).read().split('if __name__ == "__main__":')[0]
def swap(old, new, times):
    global source
    assert source.count(old) == times, (old, source.count(old))
    source = source.replace(old, new)
swap("import G, MASS, RHO, WING, POWER, MOST_THRUST, CD0, CDK,", "import G, RHO,", 1)
swap("W = MASS * G", "MASS, WING, POWER, MOST_THRUST, CD0, CDK = 12000.0, 27.87, math.inf, 76300.0, 0.035, 0.03\nW = MASS * G", 1)
swap("2.8 if pitch > 0 else 4.8", "11.0 if pitch > 0 else 13.0", 1); swap("low = angle(max(-3.8 * W", "low = angle(max(-12.0 * W", 1); swap("top = 3.8 * W", "top = 12.0 * W", 1)
swap("bank * 75 * DEG * clamp(v / 61,", "bank * 180 * DEG * clamp(v / 250,", 1)
swap("speed=61.0, motor=0.75", "speed=250.0, motor=0.5", 1); swap("61.0 ** 2", "250.0 ** 2", 1)
swap("clamp(raw, -1, 2)", "clamp(raw, -1, 6)", 1)
swap("else 0.40 if pitch", "else 0.27 if pitch", 1)
swap("low=99,", "low=999,", 1)
sys.argv = ["stick_model.py", N]
model = {"__file__": os.path.join(here, "../s49d-trial/stick/stick_model.py")}
exec(source, model)
Plane, hold, say, DEG = (model[k] for k in ("Plane", "hold", "say", "DEG"))
for motor, slope in ((.5, 0), (1, 0), (.5, -10), (1, 10)):
    p = Plane(motor=motor, slope=slope); hold(p, 200); say(f"steady, motor {motor}, slope {slope}", p)
# By hand: thrust = drag with lift = weight, the thrust along the path.
q = 0.5 * 1.225 * 27.87
for motor in (.5, 1):
    v = 200.0
    for _ in range(200): v = math.sqrt(motor * 76300 / (q * (0.035 + 0.03 * (12000 * 9.81 / (q * v * v)) ** 2)))
    print(f"by hand, motor {motor}: {v:.2f}")
print("stall speed by hand", math.sqrt(12000 * 9.81 / (q * 1.47)))
for name, k, s in (("D 0.3", dict(roll=1), .3), ("S 0.5", dict(pitch=1), .5), ("W 0.5", dict(pitch=-1), .5)):
    p = Plane(); hold(p, s, **k); hold(p, 5); say(f"{name} s, 5 s after", p)
model["loops"]()
SCRIPT = model["SCRIPT"]; n = int(N); p = Plane(z=2000)
for i in range(40 * n):
    p.step(SCRIPT((i + .5) / n), 1 / n)
    if i + 1 in (14 * n, 40 * n): say(f"script {(i + 1) // n} s", p)
