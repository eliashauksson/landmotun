"""The jet: a small fighter with one engine, 15 m long and 10 m wide."""
from math import cos, pi, sin, sqrt

from shapes import lathe, loft, material


def build():
    grey = material("grey", (0.74, 0.77, 0.80))
    slate = material("slate", (0.55, 0.60, 0.66))
    glass = material("canopy", (0.13, 0.17, 0.20))
    dark = material("dark", (0.10, 0.10, 0.11))
    metal = material("nozzle", (0.42, 0.40, 0.39))
    red = material("red", (0.76, 0.17, 0.14))
    paint = [grey, slate, red, dark]

    # BODY. A station: y, half width, bottom, height of the widest place, top. Half a ring runs
    # from the bottom over the right side to the top; the part above the widest place is darker.
    def half(y, w, low, mid, top, power=2.3, points=7):
        ring = []
        for i in range(2 * points - 1):
            t = pi * i / (2 * points - 2)
            x = w * abs(sin(t)) ** (2 / power)
            c = -cos(t)
            z = mid + (top - mid if c > 0 else mid - low) * (1 if c > 0 else -1) * abs(c) ** (2 / power)
            ring.append((0.0 if i in (0, 2 * points - 2) else x, y, z))
        return ring
    stations = [
        (-5.55, .62, -.62, .00, .62), (-4.6, .74, -.76, .00, .74), (-3.0, .92, -.90, .00, .86),
        (-1.0, 1.02, -.92, .02, .95), (1.0, 1.02, -.84, .05, .98), (2.6, .86, -.66, .06, .90),
        (4.0, .66, -.52, .03, .74), (5.3, .53, -.44, -.02, .54), (6.4, .41, -.38, -.08, .30),
        (7.4, .27, -.32, -.13, .09), (8.2, .13, -.24, -.17, -.09), (8.62, .015, -.195, -.18, -.165)]
    loft([half(*s) for s in stations], "body", paint,
         lambda s, k: 3 if s >= 9 else 1 if k >= 7 else 0, mirror=True, smooth_deg=40)

    # INTAKE, under the body, open to the front.
    mouth = [(-3.2, .50, -.90, -.72, -.60), (-1.6, .66, -1.16, -.80, -.50), (.6, .72, -1.34, -.90, -.45),
             (2.5, .70, -1.36, -.92, -.50), (2.95, .68, -1.34, -.92, -.54)]
    loft([half(*m, power=3) for m in mouth], "intake", paint, caps=(True, False), mirror=True,
         smooth_deg=40)
    loft([half(2.95, .68, -1.34, -.92, -.54, 3), half(2.90, .60, -1.26, -.92, -.60, 3),
          half(1.6, .54, -1.20, -.92, -.62, 3)], "throat", [dark], mirror=True, smooth_deg=40)

    # CANOPY.
    bubble = [(1.45, .14, .5, .70, .95), (1.9, .32, .4, .74, 1.13), (2.5, .43, .4, .73, 1.29),
              (3.1, .47, .3, .68, 1.36), (3.7, .46, .2, .61, 1.32), (4.2, .42, .2, .54, 1.19),
              (4.7, .35, .1, .44, .98), (5.1, .24, .1, .36, .76), (5.45, .10, .1, .30, .53)]
    loft([half(*b, power=2) for b in bubble], "canopy", [glass], mirror=True, smooth_deg=60)

    # WINGS. A section: distance out, leading edge, trailing edge, height, thickness by the chord.
    def section(out, lead, trail, at, thick, up=False):
        chord, pts = lead - trail, []
        for i in range(12):
            t = 2 * pi * i / 12
            c = .5 * (1 + cos(t))
            off = 5 * thick * chord * (.2969 * sqrt(c) - .1260 * c - .3516 * c * c
                                       + .2843 * c**3 - .1036 * c**4) * (1 if t <= pi else -1)
            y = lead - c * chord
            pts.append((at + off, y, out) if up else (out, y, at + off))
        return pts

    def surface(name, sections, pick, up=False, mirror=True):
        loft([section(*s, up=up) for s in sections], name, paint, pick, closed=True,
             caps=(True, True), mirror=mirror, smooth_deg=50)
    # The strake in front of the wing is its innermost part.
    surface("strake", [(.45, 4.3, -1.6, .10, .030), (.95, 3.1, -1.6, .10, .028),
                       (1.25, 1.75, -1.6, .10, .032)], lambda s, k: 1 if k < 6 else 0)
    surface("wing", [(.80, 2.05, -2.15, .10, .040), (4.55, -.95, -2.05, .06, .038),
                     (4.88, -1.25, -2.04, .057, .032)],
            lambda s, k: 2 if s == 1 else 1 if k < 6 else 0)
    # A rail with a pointed nose at each wing's tip.
    lathe([(-1.55, .01), (-1.45, .075), (1.0, .075), (1.35, .045), (1.5, .005)], (4.925, -1.35, .055),
          (0, 1, 0), "rail", [grey], 8, mirror=True, smooth_deg=50)
    surface("tailplane", [(.55, -3.75, -5.75, -.05, .035), (2.75, -5.25, -6.15, -.12, .030)],
            lambda s, k: 1 if k < 6 else 0)
    surface("fin", [(.55, -2.2, -5.55, 0, .035), (1.0, -3.0, -5.65, 0, .040), (3.05, -5.0, -6.2, 0, .035),
                    (3.45, -5.40, -6.25, 0, .030)], lambda s, k: 2 if s == 2 else 1, True, False)
    surface("keel", [(-1.45, -4.75, -5.2, .52, .05), (-.60, -3.9, -5.1, .48, .05)], lambda s, k: 0, True)

    # NOZZLE, seen into from behind: petals, and the dark inside.
    lathe([(0, .66), (-.30, .665), (-.85, .50)], (0, -5.50, 0), (0, 1, 0), "nozzle", [metal], 20,
          caps=(False, False), smooth_deg=20)
    lathe([(-.85, .50), (-.80, .46), (-.10, .42)], (0, -5.50, 0), (0, 1, 0), "inside", [dark], 20,
          caps=(False, True), smooth_deg=40)
