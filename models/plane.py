"""The small plane: a high-wing bush plane, 11 m wide and 8.3 m long."""
from math import cos, pi, sin, sqrt

from mathutils import Vector
from shapes import lathe, loft, paint, strut, turning

# Where the app's camera is in flight (eye_behind_m, eye_over_line_m in core/flight.hpp), for
# the picture at the size it has there.
SEEN_FROM = (0, -30.0, 4.2)


def build():
    white = paint("white", (0.93, 0.93, 0.90))
    red = paint("red", (0.76, 0.17, 0.14))
    glass = paint("glass", (0.16, 0.24, 0.32))
    dark = paint("dark", (0.12, 0.12, 0.13))
    metal = paint("metal", (0.62, 0.64, 0.66))
    paints = [white, red, glass, dark]

    # BODY. A station: y, half width, bottom, stripe foot, sill, roof half width, roof, kind of
    # its faces up to the next one: b body, w side window, f windscreen, r rear window, n nose.
    stations = [
        (-4.85, .04, .16, .24, .30, .03, .36, "b"), (-3.6, .17, .00, .18, .27, .13, .44, "b"),
        (-2.5, .34, -.20, .10, .24, .26, .54, "b"), (-1.95, .43, -.32, .06, .23, .33, .60, "r"),
        (-1.15, .52, -.46, .02, .22, .44, .93, "b"), (-1.05, .53, -.47, .02, .22, .45, .95, "w"),
        (-.28, .56, -.55, .00, .22, .48, 1.0, "b"), (-.18, .56, -.56, .00, .22, .48, 1.0, "w"),
        (.80, .57, -.60, -.01, .22, .48, .99, "b"), (.90, .57, -.60, -.01, .22, .48, .97, "f"),
        (1.62, .56, -.60, -.02, .22, .44, .44, "b"), (2.35, .52, -.57, -.03, .17, .40, .38, "b"),
        (2.95, .46, -.50, -.05, .12, .34, .30, "b"), (3.12, .38, -.42, -.06, .08, .28, .22, "n"),
        (3.15, .20, -.22, -.08, .00, .15, .05, "n")]

    def half(y, w, zb, zs, sill, wr, top, _):
        h = sill - zb
        return [(0, y, zb), (.50 * w, y, zb + .02 * h), (.80 * w, y, zb + .12 * h),
                (.96 * w, y, zb + .32 * h), (w, y, zs), (w, y, sill),
                (wr + .25 * (w - wr), y, sill + .74 * (top - sill)),
                (.86 * wr, y, sill + .93 * (top - sill)), (.5 * wr, y, top), (0, y, top + .01)]

    def body_paint(s, k):
        kind = stations[s][7]
        if kind == "n":
            return 3
        if (kind in "wf" and k == 5) or (kind in "fr" and k >= 5):
            return 2
        return 1 if k == 4 else 0
    loft([half(*s) for s in stations], "body", paints, body_paint, mirror=True, smooth_deg=32)

    # WINGS. A section: x, leading edge, chord, height, thickness as a share of the chord. up
    # makes one of the fin, which is as thick on both sides: there x is the height.
    def section(x, lead, chord, z, thick, up=False):
        pts = []
        for i in range(17):
            t = 2 * pi * i / 16
            c = .5 * (1 + cos(t))
            yt = 5 * thick * (.2969 * sqrt(c) - .1260 * c - .3516 * c * c + .2843 * c**3
                              - .1036 * c**4)
            off = (yt if t <= pi else -yt if up else -.75 * yt) * chord
            pts.append((off, lead - c * chord, x) if up else (x, lead - c * chord, z + off))
        return pts[:-1]

    wing = [section(x, l, c, z, t) for x, l, c, z, t in (
        (0, 1.15, 1.70, 1.03, .13), (2.6, 1.15, 1.70, 1.10, .13), (4.55, 1.03, 1.40, 1.155, .12),
        (4.75, 1.015, 1.37, 1.16, .12), (5.2, .95, 1.22, 1.175, .11), (5.42, .84, .95, 1.185, .09),
        (5.5, .66, .55, 1.19, .06))]
    loft(wing, "wing", paints, lambda s, k: 1 if s >= 3 else 0, closed=True, caps=(False, True),
         mirror=True, smooth_deg=50)
    # The bracing.
    strut((.46, .55, -.38), (2.65, .50, 1.03), .075, .06, "strut", white, 8, .4, mirror=True)

    # TAIL.
    tail = [section(x, l, c, .33, t) for x, l, c, t in (
        (0, -3.72, 1.10, .09), (1.35, -3.95, .86, .09), (1.65, -4.06, .66, .08), (1.75, -4.2, .38, .06))]
    loft(tail, "tailplane", paints, lambda s, k: 1 if s >= 1 else 0, closed=True,
         caps=(False, True), mirror=True, smooth_deg=50)
    fin = [section(z, l, c, 0, t, up=True) for z, l, c, t in (
        (.25, -2.75, 2.10, .04), (.52, -3.35, 1.52, .055), (.80, -3.62, 1.28, .07),
        (1.60, -4.10, .80, .08), (1.76, -4.27, .60, .07), (1.82, -4.45, .30, .05))]
    loft(fin, "fin", paints, lambda s, k: 0 if s == 3 else 1, closed=True, smooth_deg=50)

    # GEAR.
    def wheel(x, y, z, r, w, mirror):
        lathe([(-w, .35 * r), (-w, .72 * r), (-.6 * w, r), (.6 * w, r), (w, .72 * r), (w, .35 * r)],
              (x, y, z), (1, 0, 0), "wheel", [dark, metal], 18, mirror=mirror, smooth_deg=40)
        lathe([(-w - .01, .5 * r), (w + .01, .5 * r)], (x, y, z), (1, 0, 0), "hub", [metal], 12,
              mirror=mirror)

    def spat(x, y, z, length, w, mirror):
        lathe([(-.62 * length, .015), (-.42 * length, .45 * w), (-.1 * length, .92 * w),
               (.15 * length, w), (.32 * length, .8 * w), (.40 * length, .02)],
              (x, y, z), (0, 1, .04), "spat", [red], 12, mirror=mirror, smooth_deg=60)
    strut((.40, -.25, -.43), (1.22, -.32, -1.18), .085, .055, "leg", white, 8, .4, mirror=True)
    wheel(1.27, -.32, -1.24, .23, .08, True)
    spat(1.27, -.32, -1.13, .95, .16, True)
    strut((0, 2.35, -.5), (0, 2.50, -1.05), .05, .045, "nose leg", metal, 8)
    wheel(0, 2.50, -1.28, .19, .07, False)
    spat(0, 2.48, -1.17, .80, .14, False)

    # MOTOR.
    strut((.22, 2.55, -.50), (.24, 2.30, -.72), .045, .045, "exhaust", metal, 8, mirror=True)
    hub = Vector((0, 3.13, -.08))
    propeller = [lathe([(0, .17), (.07, .165), (.16, .125), (.24, .06), (.27, .005)], hub,
                       (0, 1, 0), "spinner", [red], 16, smooth_deg=50)]
    for turn in (0, pi):
        out = Vector((cos(turn + .5), 0, sin(turn + .5)))
        side = Vector((-out.z, 0, out.x))
        outlines = []
        for r, chord, twist in ((.10, .10, 1.0), (.35, .17, .75), (.70, .15, .45), (.95, .08, .32)):
            # It turns towards -side, so that edge is the one further forwards.
            across = cos(twist) * side - sin(twist) * Vector((0, 1, 0))
            thick = .018 * across.cross(out)
            mid = hub + Vector((0, .09, 0)) + r * out
            outlines.append([mid - .5 * chord * across, mid + thick, mid + .5 * chord * across,
                             mid - thick])
        propeller.append(loft(outlines, "blade", [dark], closed=True))
    turning(propeller, "propeller", hub, (0, 1, 0))
