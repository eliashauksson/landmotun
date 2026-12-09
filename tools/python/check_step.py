"""Check one C++ step against a naive Python version.

Usage: tools/.venv/bin/python tools/python/check_step.py [--expect-bisection]
           [--expect-substeps] [--expect-deposits] [--expect-sediment-cut]
           [--expect-lake-river] [--expect-lake-creep] [--expect-full-lake]
           [--expect-base-exit-lake] [--expect-delta] [--expect-delta-land]
           [--expect-delta-edge]
           [--expect-delta-floor] [--expect-full-cover] [--expect-part-cover]
           [--expect-hard-rock] [--expect-soft-rock] [--expect-hard-rock-part-cover]
           [--expect-cover-split] [--expect-split-into-harder] [--expect-split-into-softer]
           [--expect-split-twice] [--expect-split-deposit]
           [--expect-slides] [--expect-slide-sweeps] [--expect-slide-hard-rock] [--expect-slide-lake]
           [--expect-slide-sea]
           BEFORE AFTER

BEFORE is any snapshot that holds the ground at the start of the step: from
`lmcli route <config> --save BEFORE` or from a run. AFTER must come from
`lmcli run <config> --from BEFORE --years <one step> --save AFTER`, so that it is
exactly one step later and no command changed the forcing. Prints OK and exits with
0 if bedrock and sediment after the step match bit for bit, else prints the first
differences and exits with 1. Pure Python, meant for small grids such as 64 x 64.

This is a second implementation of ONE STEP, written from the header comments of
src/sim/evolution.hpp (steps 1 to 5 and TWO LAYERS), src/sim/erosion.hpp
(ONE EROSION: FLUX, ONE PASS, THE TWO MATERIALS, THE COLUMN, THE SPLIT, THE HELD COEFFICIENT, PASSES,
SLOPE EXPONENT),
src/sim/geology.hpp
(THE ROCK AT THE SURFACE, UPLIFT), src/sim/diffusion.hpp (ONE
DIFFUSION), src/sim/landslides.hpp (LIMITS, THE STAGE, CUT, RUNOUT, SWEEPS, GATHERING),
src/sim/lakes.hpp (GROUPS, ROOM, RIVER CAPTURE, CREEP, FILLING) and
src/sim/deltas.hpp (SOURCES, ORDER, SHAPE, FILL, DEPOSITS), not translated from
the C++. It reuses the fill, the D8 routing and
the drainage of check_routing.py, which is itself a second implementation (see its
docstring). What it does differently from the headers' wording:

  ORDER. The header walks the routing stack. Here a pass takes the cells in
  ascending order of the routing surface instead. A receiver is strictly lower on
  that surface than its donor, so it is done first, and a cell's result in a pass
  depends only on its receiver's new height and on the flux, so any such order
  gives the same heights. The flux adds up each cell's donors in decreasing index
  order, which is the order the header's backward walk of the stack adds them in.
  Neither uses the stack, so a wrong stack walk would show.

  LAKES. The exit of a lake cell is found by following receivers (the header
  finds it in one walk of the stack), the capacity is the compensated sum of the
  rooms in increasing cell index, and the creep is added up in the order of the
  contacts, as the header says. The capture sits in the same pull-style flux as the
  other additions, at the exit.

  LANDSLIDES. CUT's greatest solution is found by trying every free cell again and
  again from the surface before the cut until none changes (the header uses a
  queue), RUNOUT takes all free cells from the highest down (the header only
  those debris reaches), and a sweep looks at every cell (the header only at those
  that something changed).

  POWER. math.pow on Python floats, which calls the C library's pow as the C++ does.
  numpy's power may use a different vectorised pow and differ in the last bit. Python
  raises where C returns infinity, so cpow below returns it.

For n = 1 the direct formula is used; for any other n, SLOPE EXPONENT's bracketed
Newton iteration, step by step as the header writes it (same operations, same order,
so the heights can match bit for bit).

What it reads: the layers from BEFORE; the step length from [time] dt_yr in AFTER's
config text, which is the run's config, checked against the two times; the uplift
and the rain from AFTER's saved forcing (no command can have changed them in a
one-step run); the uplift map from BEFORE's field "uplift_factor" (it is not made
again here: only the step has a second version; a file without it rises by M3's
rule); the rock layers from BEFORE's field "geology_offset_m" and geology_*
scalars (not from [geology], which only Generate reads; a file without them has
uniform rock), with the offsets that uplift moved also checked in AFTER; the edges,
[erosion], [hillslope], [delta] and [landslides] from AFTER's config text.
"""

from __future__ import annotations

import argparse
import heapq
import math
import sys
import tomllib
from dataclasses import dataclass
from pathlib import Path

from check_routing import (
    EPSILON_M,
    SEA_LEVEL_M,
    SECONDS_PER_YEAR,
    choose_receivers,
    compare,
    count_upstream,
    find_sea,
    neighbour_lists,
    outlet_cells,
    relax,
)
from lmio import Snapshot, read_snapshot

NEWTON_TOLERANCE = 1e-12  # newton_tolerance in erosion.hpp
NEWTON_MAX_ITERATIONS = 200  # newton_max_iterations in erosion.hpp
DEPOSITION_TOLERANCE = 1e-4  # deposition_tolerance in erosion.hpp
DEPOSITION_FLOOR_SPACINGS = 16.0  # deposition_floor_spacings in erosion.hpp
MAX_DEPOSITION_PASSES = 100  # max_deposition_passes in erosion.hpp
FULL_COVER_M = 1.0  # full_cover_m in erosion.hpp
MAX_LAYER_BINS = 1000  # max_layer_bins in erosion.hpp


EXIT_NUDGE_ULPS = 8.0  # exit_nudge_ulps of src/sim/lakes.cpp
MAX_LANDSLIDE_SWEEPS = 10_000  # max_landslide_sweeps in landslides.hpp
LANDSLIDE_TOLERANCE_M = 1e-3  # landslide_tolerance_m in landslides.hpp
LANDSLIDE_TRACE_M = 1e-6  # landslide_trace_m in landslides.hpp
# The neighbours in the order of GATHERING: w, e, s, n, sw, ne, se, nw.
SIDES = ((-1, 0), (1, 0), (0, -1), (0, 1), (-1, -1), (1, 1), (1, -1), (-1, 1))


MASK_64 = (1 << 64) - 1


def splitmix64_mix(z: int) -> int:
    z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9) & MASK_64
    z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & MASK_64
    return z ^ (z >> 31)


@dataclass
class Layers:
    """The rock layers of BEFORE (geology.hpp)."""

    offset: list[float]
    salt: int
    thickness: float
    fraction: float
    hard: float

    def layer(self, zr: float) -> int:
        q = zr / self.thickness
        # Held within +/- 9e18, and NaN at the bottom, as the header says.
        return -int(9e18) if not q > -9e18 else int(9e18) if q > 9e18 else math.floor(q)

    def factor(self, layer: int) -> float:
        h = splitmix64_mix((layer & MASK_64) ^ self.salt)
        return self.hard if float(h >> 11) * 2.0**-53 < self.fraction else 1.0


def read_layers(before: Snapshot) -> Layers | None:
    """None for uniform rock."""
    offset = before.fields.get("geology_offset_m")
    if offset is None:
        return None
    return Layers(
        offset=offset.reshape(-1).tolist(),
        salt=int(before.scalars["geology_salt"]),
        thickness=before.scalars["geology_layer_thickness_m"],
        fraction=before.scalars["geology_hard_fraction"],
        hard=before.scalars["geology_hard_k_factor"],
    )


def rock_factors(layers: Layers | None, bedrock: list[float]) -> list[float]:
    """THE ROCK AT THE SURFACE of geology.hpp: each cell's factor on bedrock's k."""
    if layers is None:
        return [1.0] * len(bedrock)
    return [layers.factor(layers.layer(z + o)) for z, o in zip(bedrock, layers.offset)]


class CompensatedSum:
    """Neumaier's sum, as core/ledger.hpp writes it."""

    def __init__(self) -> None:
        self.total = 0.0
        self.correction = 0.0

    def add(self, x: float) -> None:
        nxt = self.total + x
        if abs(self.total) >= abs(x):
            self.correction += (self.total - nxt) + x
        else:
            self.correction += (x - nxt) + self.total
        self.total = nxt

    def value(self) -> float:
        return self.total + self.correction


def cpow(x: float, y: float) -> float:
    """math.pow, with C's results for what Python raises on."""
    try:
        return math.pow(x, y)
    except OverflowError:
        return math.inf
    except ValueError:
        if x == 0.0 and y < 0.0:
            return math.inf
        raise


def solve_slope_exponent(g: float, n: float, x_up: float) -> tuple[float, int, bool, bool]:
    """SLOPE EXPONENT: the root of x + g * x^n = x_up in (0, x_up].

    Returns x, the number of iterations, whether it bisected, whether it converged.
    """
    lo = 0.0
    hi = x_up
    x = x_up
    bisected = False
    iterations = 0
    for _ in range(NEWTON_MAX_ITERATIONS):
        iterations += 1
        f = (x + g * cpow(x, n)) - x_up
        if f == 0.0:
            return x, iterations, bisected, True
        if f > 0.0:
            hi = x
        else:
            lo = x
        slope = 1.0 + (g * n) * cpow(x, n - 1.0)
        nxt = x - f / slope
        done = math.isfinite(slope) and abs(nxt - x) <= NEWTON_TOLERANCE * nxt
        if not done and (not math.isfinite(slope) or not (lo < nxt < hi)):
            nxt = 0.5 * (lo + hi)
            bisected = True
        x = nxt
        if done:
            return x, iterations, bisected, True
    return x, iterations, bisected, False


def diffuse(
    heights: list[float],
    wet: list[bool],
    filled: list[float],
    nx: int,
    ny: int,
    r_total: float,
    lake_exit: dict[int, int],
    arrival: dict[int, float],
) -> tuple[int, dict[int, CompensatedSum]]:
    """ONE DIFFUSION, in place. Returns the substeps and the creep into each lake
    (by exit cell), which CREEP of lakes.hpp adds up in the order of the contacts.
    What moves into a mouth cell is also added to its arrival (SOURCES of deltas.hpp)."""
    substeps = max(1, math.ceil(4.0 * r_total))
    r = r_total / substeps
    creep: dict[int, CompensatedSum] = {}
    for _ in range(substeps):
        old = list(heights)
        value = [filled[c] if wet[c] else old[c] for c in range(nx * ny)]
        for j in range(ny):
            for i in range(nx):
                c = j * nx + i
                if wet[c]:
                    continue

                def contact(nb: int) -> float:
                    f = r * (value[nb] - value[c])
                    if nb in lake_exit and f < 0.0:
                        creep.setdefault(lake_exit[nb], CompensatedSum()).add(-f)
                    if nb in arrival and f < 0.0:
                        arrival[nb] += -f
                    return f

                west = contact(c - 1) if i > 0 else 0.0
                east = contact(c + 1) if i + 1 < nx else 0.0
                south = contact(c - nx) if j > 0 else 0.0
                north = contact(c + nx) if j + 1 < ny else 0.0
                heights[c] = value[c] + ((west + east) + (south + north))
    return substeps, creep


class Refusal(Exception):
    """The two snapshots cannot be compared; the text says why."""


@dataclass
class Case:
    """The ground and settings of the one step, and the C++ result."""

    nx: int
    ny: int
    dx: float
    dt_s: float
    bedrock: list[float]
    sediment: list[float]
    boundary: dict
    k: float
    m: float
    n: float
    g: float
    k_sediment: float
    g_sediment: float
    diffusivity: float
    topset: float
    foreset: float
    slide_slopes: tuple[float, float, float]  # sediment, soft rock, hard rock
    uplift: float
    factor: list[float] | None  # the uplift map of BEFORE; None in a file without one
    rock: list[float]  # each cell's factor on bedrock's k, from BEFORE's rock layers
    layers: Layers | None  # those layers of BEFORE; None for uniform rock
    start_s: float
    after: Snapshot


@dataclass
class Water:
    """Step 1: base level, fill, routing and drainage of the ground at the start."""

    base: list[bool]
    sea: list[bool]
    filled: list[float]
    surface: list[float]
    receiver: list[int]
    area: list[float]
    upstream: list[int]  # N: the cells of the catchment, the cell included
    lake_depth: list[float]
    wet: list[bool]  # base level or lake
    order: list[int]  # ascending on the routing surface: receivers first
    donors: list[list[int]]  # of each cell, in decreasing index order


def read_case(before_path: Path, after_path: Path) -> Case:
    try:
        before = read_snapshot(before_path)
        after = read_snapshot(after_path)
        config = tomllib.loads(after.config_text)
        boundary = config["boundary"]
        erosion = config["erosion"]
        k = float(erosion["k"])
        m = float(erosion["m"])
        n = float(erosion["n"])
        g = float(erosion["g"])
        k_sediment = float(erosion["k_sediment"])
        g_sediment = float(erosion["g_sediment"])
        dt_s = float(config["time"]["dt_yr"]) * SECONDS_PER_YEAR
        diffusivity = float(config["hillslope"]["diffusivity_m2_per_yr"])
        topset = float(config["delta"]["topset_slope"])
        foreset = float(config["delta"]["foreset_slope"])
        slides = config["landslides"]
        slide_slopes = (
            float(slides["sediment_slope"]),
            float(slides["soft_rock_slope"]),
            float(slides["hard_rock_slope"]),
        )
        uplift = after.scalars["uplift_m_per_yr"]
    except (OSError, ValueError, KeyError) as e:
        raise Refusal(f"cannot read the snapshots or their settings: {e!r}") from e
    if after.time_s != before.time_s + dt_s:
        raise Refusal(f"{after_path} is not one step of {dt_s!r} s after {before_path}")
    if (before.nx, before.ny, before.dx_m) != (after.nx, after.ny, after.dx_m):
        raise Refusal("the two snapshots are on different grids")
    for name, snapshot in (("BEFORE", before), ("AFTER", after)):
        if "bedrock" not in snapshot.fields or "sediment" not in snapshot.fields:
            raise Refusal(f"{name} has no bedrock or sediment")
    bedrock = before.fields["bedrock"].reshape(-1).tolist()
    sediment = before.fields["sediment"].reshape(-1).tolist()
    factor = before.fields.get("uplift_factor")
    factor = None if factor is None else factor.reshape(-1).tolist()
    if factor is not None and not all(0.0 <= f <= 1.0 for f in factor):
        raise Refusal("the uplift map has a value outside 0 to 1")
    if any(s < 0.0 for s in sediment):
        raise Refusal("sediment is negative")
    try:
        layers = read_layers(before)
    except KeyError as e:
        raise Refusal(f"BEFORE has only part of the rock layers: {e!r}") from e
    return Case(
        nx=before.nx,
        ny=before.ny,
        dx=before.dx_m,
        dt_s=dt_s,
        bedrock=bedrock,
        sediment=sediment,
        boundary=boundary,
        k=k,
        m=m,
        n=n,
        g=g,
        k_sediment=k_sediment,
        g_sediment=g_sediment,
        diffusivity=diffusivity,
        topset=topset,
        foreset=foreset,
        slide_slopes=slide_slopes,
        uplift=uplift,
        factor=factor,
        rock=rock_factors(layers, bedrock),
        layers=layers,
        start_s=before.time_s,
        after=after,
    )


def ground(bedrock: list[float], sediment: list[float]) -> list[float]:
    return [b + s for b, s in zip(bedrock, sediment)]


def water_at_start(case: Case) -> Water:
    nx, ny, dx = case.nx, case.ny, case.dx
    count = nx * ny
    z = ground(case.bedrock, case.sediment)
    neighbours = neighbour_lists(nx, ny)
    outlet = outlet_cells(nx, ny, case.boundary)
    sea = find_sea(z, outlet, neighbours)
    base = [sea[i] or outlet[i] for i in range(count)]
    fixed = {i: SEA_LEVEL_M if sea[i] else z[i] for i in range(count) if base[i]}
    filled = relax(fixed, count, neighbours, lambda i, lowest: max(z[i], lowest))
    surface = relax(
        fixed, count, neighbours, lambda i, lowest: z[i] if z[i] > lowest else lowest + EPSILON_M
    )
    receiver, _ = choose_receivers(surface, base, dx, neighbours)
    upstream = count_upstream(receiver)
    area = [float(c) * (dx * dx) for c in upstream]
    lake_depth = [0.0 if sea[i] else filled[i] - z[i] for i in range(count)]
    wet = [base[i] or lake_depth[i] > 0.0 for i in range(count)]
    order = sorted(range(count), key=lambda i: surface[i])
    donors: list[list[int]] = [[] for _ in range(count)]
    for c in reversed(range(count)):
        if receiver[c] != c:
            donors[receiver[c]].append(c)
    return Water(base, sea, filled, surface, receiver, area, upstream, lake_depth, wet, order, donors)


@dataclass
class Lakes:
    """GROUPS, ROOM and CAPACITY of lakes.hpp, for the ground at the start."""

    exit: dict[int, int]  # lake cell -> the first cell on its way that is not a lake cell
    room: dict[int, float]  # lake cell -> its room
    capacity: dict[int, float]  # exit cell -> the compensated sum of the room of its cells


def cell_rises(case: Case, water: Water, rise: float) -> list[float]:
    """RISE of uplift.hpp: what each cell rises in the step."""
    rises = []
    for c in range(len(water.base)):
        if water.base[c] and (case.factor is None or not water.sea[c]):
            rises.append(0.0)
        elif case.factor is None:
            rises.append(rise)
        else:
            rises.append(rise * case.factor[c])
    return rises


def find_lakes(water: Water, start: list[float], rises: list[float]) -> Lakes:
    exit_of: dict[int, int] = {}
    for c in range(len(start)):
        if water.lake_depth[c] > 0.0:
            x = c
            while water.lake_depth[x] > 0.0:
                x = water.receiver[x]
            exit_of[c] = x
    room: dict[int, float] = {}
    sums: dict[int, CompensatedSum] = {}
    for c in range(len(start)):  # increasing index
        if c not in exit_of:
            continue
        x = exit_of[c]
        top = water.filled[c] if water.base[x] else water.filled[c] + rises[x]
        room[c] = max(0.0, top - (start[c] + rises[c]))
        sums.setdefault(x, CompensatedSum()).add(room[c])
    return Lakes(exit_of, room, {x: total.value() for x, total in sums.items()})


def split_into_layers(bedrock: list, sediment: list, c: int, before: float, after: float) -> str:
    """TWO LAYERS for one cell. Returns which layer took the change."""
    d = after - before
    if -d <= sediment[c]:
        sediment[c] = sediment[c] + d
        return "sediment"
    sediment[c] = 0.0
    bedrock[c] = min(bedrock[c], after)
    return "bedrock"


def flux(water: Water, lakes: Lakes, h_up, h) -> tuple[list[float], dict[int, float]]:
    """FLUX: q_in of every cell, from the heights h, and what each lake takes (by
    exit cell). What the last lake cells of a group pass on is added up apart; at
    the exit, after its other donors, the group takes part of it and the rest is
    added to q_in."""
    q_in = [0.0] * len(h)
    taken: dict[int, float] = {}
    for c in reversed(water.order):  # donors lie higher on the routing surface: done first
        pending = None
        for d in water.donors[c]:
            out = q_in[d] + (h_up[d] - h[d])
            if d in lakes.exit and c not in lakes.exit:
                pending = (0.0 if pending is None else pending) + out
            else:
                q_in[c] = q_in[c] + out
        if pending is not None:
            took = min(max(pending, 0.0), lakes.capacity[c])
            taken[c] = took
            q_in[c] = q_in[c] + (pending - took)
    return q_in, taken


def split_step(case: Case, c: int, h_up, b: float, coefficient, k_dts, stats):
    """THE COLUMN and THE SPLIT, without deposition: top_s, the part of the step,
    the k_dt and whether it crossed."""
    rock_k_dt, sediment_k_dt = k_dts
    s = case.sediment[c]
    z_c = h_up[c] - s
    layers = case.layers

    def boundaries():
        """Each boundary from the top down: its height and the k_dt below it."""
        if layers is None:
            if s > 0.0:
                yield z_c, rock_k_dt
            return
        zr = case.bedrock[c] + layers.offset[c]
        top_layer = layers.layer(zr)
        depth = zr - float(top_layer) * layers.thickness
        if s > 0.0:
            yield z_c, rock_k_dt * layers.factor(top_layer)
        j = 0
        while True:  # the foot of layer top_layer - j, with the layer under it
            z = z_c - (depth + float(j) * layers.thickness)
            yield z, rock_k_dt * layers.factor(top_layer - j - 1)
            j += 1

    if s > 0.0:
        k_dt = sediment_k_dt
    else:
        k_dt = rock_k_dt * case.rock[c]
    top, time, splits = h_up[c], 1.0, 0
    for looked, (z_b, below) in enumerate(boundaries()):
        if looked > MAX_LAYER_BINS or not z_b > b:
            break
        if below == k_dt:
            continue
        if z_b < top:
            x = z_b - b
            rate = coefficient(k_dt) * (x if case.n == 1.0 else cpow(x, case.n))
            need = (top - z_b) / rate if rate != 0.0 else math.inf
            if not need < time:
                break
            time, top = time - need, z_b
            splits += 1
            at_cover = s > 0.0 and looked == 0
            stats["solves split at the cover"] += at_cover
            stats["solves split into harder rock"] += not at_cover and below < k_dt
            stats["solves split into softer rock"] += not at_cover and below > k_dt
        k_dt = below
    stats["solves split twice or more"] += splits >= 2
    return top, time, k_dt, splits > 0


def cell_height(case: Case, water: Water, c: int, h_up, h, q_in, k_dts, held, stats) -> float:
    """ONE PASS for one cell that is neither base level nor lake. held is None with
    both g = 0, else the HELD COEFFICIENT of every cell solved so far."""
    nx, dx, n = case.nx, case.dx, case.n
    r = water.receiver[c]
    b = water.filled[r] if water.wet[r] else h[r]
    # THE TWO MATERIALS, by the sediment at the start of the step.
    cover = min(1.0, case.sediment[c] / FULL_COVER_M)
    g = case.g + cover * (case.g_sediment - case.g)
    stats["solves under full cover"] += cover == 1.0
    stats["solves under part cover"] += 0.0 < cover < 1.0
    if case.layers is not None and cover < 1.0:
        hard = case.rock[c] < 1.0
        stats["solves on hard rock"] += hard
        stats["solves on soft rock"] += not hard
        stats["solves on hard rock under part cover"] += hard and cover > 0.0
    a = g / float(water.upstream[c])
    h_dep = h_up[c] + (a * q_in[c]) / (1.0 + a)
    if not h_dep > b:
        stats["no erosion because h_dep <= b"] += 1
        return h_dep
    diagonal = c % nx != r % nx and c // nx != r // nx
    d = math.sqrt(2.0) * dx if diagonal else dx
    area_term = math.pow(water.area[c], case.m)
    length_term = d if n == 1.0 else math.pow(d, n)

    def coefficient(k_dt: float) -> float:  # F, or G if n != 1, without deposition
        return (k_dt * area_term) / length_term

    if held is None:  # both g = 0
        top, time, k_dt, _ = split_step(case, c, h_up, b, coefficient, k_dts, stats)
        f = time * coefficient(k_dt)
    else:  # THE HELD COEFFICIENT
        top = h_dep
        if c not in held:
            top_s, time, k_dt, crossed = split_step(case, c, h_up, b, coefficient, k_dts, stats)
            f = time * coefficient(k_dt)
            if crossed:  # THE EQUIVALENT COEFFICIENT
                if n == 1.0:
                    x = (top_s - b) / (1.0 + f)
                else:
                    x, iterations, bisected, converged = solve_slope_exponent(f, n, top_s - b)
                    stats["Newton iterations"] += iterations
                    stats["solves that bisected"] += bisected
                    stats["solves that did not converge"] += not converged
                f = ((h_up[c] - b) - x) / (x if n == 1.0 else cpow(x, n))
                stats["split solves with deposition"] += 1
            held[c] = f
        f = held[c]
    f = f / (1.0 + a)
    if n == 1.0:
        z = (top + f * b) / (1.0 + f)
    else:
        x, iterations, bisected, converged = solve_slope_exponent(f, n, top - b)
        z = b + x
        stats["Newton iterations"] += iterations
        stats["solves that bisected"] += bisected
        stats["solves that did not converge"] += not converged
    clamped = z < b or z > h_dep
    z = min(max(z, b), h_dep)
    stats["clamped solves"] += clamped
    stats["solves with a lake receiver"] += water.lake_depth[r] > 0.0
    stats["solves with a base-level receiver"] += water.base[r]
    stats["solves with a dry receiver"] += not water.wet[r]
    stats["solves with a diagonal receiver"] += diagonal
    stats["largest F (G if n != 1)"] = max(stats["largest F (G if n != 1)"], f)
    return z


def erode(
    case: Case, water: Water, lakes: Lakes, start: list[float], h_up: list[float], stats
) -> list[float]:
    """ONE EROSION with its PASSES: the new ground."""
    count = len(start)
    rise = case.uplift * (case.dt_s / SECONDS_PER_YEAR)
    h = [h_up[c] if water.wet[c] else start[c] for c in range(count)]
    deposits = case.g > 0.0 or case.g_sediment > 0.0
    years = case.dt_s / SECONDS_PER_YEAR
    k_dts = case.k * years, case.k_sediment * years  # bedrock's, sediment's
    order = water.order
    held = {} if deposits else None
    tolerance = 0.0
    for number in range(1, MAX_DEPOSITION_PASSES + 1):
        q_in = flux(water, lakes, h_up, h)[0] if deposits else [0.0] * count
        change = 0.0
        for c in order:
            if water.wet[c]:
                continue
            z = cell_height(case, water, c, h_up, h, q_in, k_dts, held, stats)
            change = max(change, abs(z - h[c]))
            h[c] = z
        stats["passes"] = number
        if not deposits:
            return h
        if number == 1:
            largest = max(abs(z) for z in h_up)
            spacing = math.nextafter(largest, math.inf) - largest
            reference = max(rise, change)
            tolerance = max(DEPOSITION_TOLERANCE * reference, DEPOSITION_FLOOR_SPACINGS * spacing)
        if change <= tolerance:
            return h
    raise Refusal(f"the passes did not converge in {MAX_DEPOSITION_PASSES}")


STATS = (
    "no erosion because h_dep <= b",
    "clamped solves",
    "solves with a lake receiver",
    "solves with a base-level receiver",
    "solves with a dry receiver",
    "solves with a diagonal receiver",
    "largest F (G if n != 1)",
    "Newton iterations",
    "solves that bisected",
    "solves that did not converge",
    "passes",
    "solves under full cover",
    "solves under part cover",
    "solves on hard rock",
    "solves on soft rock",
    "solves on hard rock under part cover",
    "solves split at the cover",
    "solves split into harder rock",
    "solves split into softer rock",
    "solves split twice or more",
    "split solves with deposition",
    "cells raised by rivers",
    "river changes taken by sediment",
    "river changes that cut through sediment",
    "diffusion substeps",
    "landslide sweeps",
    "cells lowered by slides",
    "hard rock cells lowered by slides",
    "cells that kept debris",
    "lake cells that debris reached",
    "sea cells that debris reached",
    "lakes that took river flux",
    "lakes the river flux over-filled",
    "lakes that took creep",
    "lakes that ended full",
    "lakes with a base-level exit",
    "sea cells raised by the map",
    "lake cells that rise unlike their exit",
    "delta sources",
    "delta fans with an outlet cell",
    "delta fans held back at an outlet cell",
    "delta fans with an edge floor raised",
    "delta fans with a partly covered last cell",
    "delta fans with a switch of slope",
    "sea cells raised above sea level",
)


def raise_to_top(bedrock: float, start: float, top: float) -> float:
    """FILLING of lakes.hpp: the sediment of a full lake cell, at or above top in sum."""
    s = start
    while bedrock + s < top:
        deficit = top - (bedrock + s)
        s = max(math.nextafter(s, math.inf), s + deficit)
    return s


def fill_lakes(
    water: Water,
    lakes: Lakes,
    rises: list[float],
    bedrock: list[float],
    sediment: list[float],
    river: dict[int, float],
    creep: dict[int, CompensatedSum],
    stats,
) -> None:
    """FILLING of lakes.hpp."""
    fraction: dict[int, float] = {}
    for x, capacity in lakes.capacity.items():
        if not capacity > 0.0:
            continue
        took = river.get(x, 0.0)
        remaining = capacity - took
        given = creep[x].value() if x in creep else 0.0
        if given >= remaining:
            fraction[x] = 1.0
        else:
            fraction[x] = min(1.0, (took + given) / capacity)
        stats["lakes that took river flux"] += took > 0.0
        stats["lakes the river flux over-filled"] += x in river and took == capacity
        stats["lakes that took creep"] += given > 0.0
        stats["lakes that ended full"] += fraction[x] >= 1.0
        stats["lakes with a base-level exit"] += water.base[x]
    for c in sorted(lakes.exit):  # increasing index
        x = lakes.exit[c]
        f = fraction.get(x, 0.0)
        if f == 0.0:
            continue
        before = sediment[c]
        if f < 1.0:
            sediment[c] = before + f * lakes.room[c]
        else:
            top = water.filled[c] if water.base[x] else water.filled[c] + rises[x]
            exit_ground = bedrock[x] + sediment[x]
            if (
                not water.base[x]
                and exit_ground > top
                and exit_ground - top <= EXIT_NUDGE_ULPS * (math.nextafter(top, math.inf) - top)
            ):
                top = exit_ground  # a lake is not left a rounding below its exit
            sediment[c] = raise_to_top(bedrock[c], before + lakes.room[c], top)


def find_mouths(water: Water, outlet: list[bool], neighbours) -> list[int]:
    """The mouth cells of SOURCES, deltas.hpp."""
    return [
        c
        for c in range(len(outlet))
        if water.sea[c] and not outlet[c] and not all(water.sea[nb] for nb, _ in neighbours[c])
    ]


def fill_fan(
    case: Case,
    water: Water,
    outlet: list[bool],
    neighbours,
    mouth: int,
    volume: float,
    bedrock: list[float],
    sediment: list[float],
    stats,
) -> None:
    """SHAPE, FILL and DEPOSITS of deltas.hpp for one source."""
    nx, dx = case.nx, case.dx
    topset, foreset = case.topset, case.foreset

    def dist2(c: int) -> int:
        return (c % nx - mouth % nx) ** 2 + (c // nx - mouth // nx) ** 2

    def distance(c: int) -> float:
        return dx * math.sqrt(float(dist2(c)))

    def ground(c: int) -> float:
        return bedrock[c] + sediment[c]

    def level(r: float, d: float) -> float:
        return SEA_LEVEL_M + (topset if r >= d else foreset) * (r - d)

    def entry(c: int, z: float) -> float:
        return distance(c) + (z - SEA_LEVEL_M) / (topset if z > SEA_LEVEL_M else foreset)

    switch, enter = 0, 1
    events = [(entry(mouth, ground(mouth)), enter, 0, mouth, ground(mouth))]
    queued = {mouth}
    covered: list[int] = []
    floor: dict[int, float] = {}
    r_now = events[0][0]
    v_now = 0.0
    fore = top = 0
    last = None
    switched = False
    held_back = False
    r_end = None
    while events:
        rate = foreset * fore + topset * top
        r_next, kind, d2, c, z = events[0]
        at = v_now + rate * (r_next - r_now)
        if not at < volume:
            break
        heapq.heappop(events)
        r_now, v_now = r_next, at
        if kind == switch:
            fore -= 1
            top += 1
            switched = True
            continue
        covered.append(c)
        floor[c] = z
        d = distance(c)
        jump = 0.0
        if r_next > entry(c, z):
            jump = max(0.0, level(r_now, d) - z)
        if v_now + jump >= volume:
            last, r_end = c, r_now
            break
        v_now += jump
        if d > r_now:
            fore += 1
            heapq.heappush(events, (d, switch, d2, c, 0.0))
        else:
            top += 1
        if outlet[c]:
            held_back = held_back or any(
                nb not in queued and water.sea[nb] for nb, _ in neighbours[c]
            )
            continue
        for nb, _ in neighbours[c]:
            if nb not in queued and water.sea[nb]:
                queued.add(nb)
                under = max(ground(nb), ground(c)) if outlet[nb] else ground(nb)
                heapq.heappush(
                    events, (max(entry(nb, under), r_now), enter, dist2(nb), nb, under)
                )
    if r_end is None:
        r_end = r_now + (volume - v_now) / (foreset * fore + topset * top)

    before = {c: ground(c) for c in covered}
    deposit: dict[int, float] = {}
    total = CompensatedSum()
    for c in covered:
        dep = 0.0 if c == last else max(0.0, level(r_end, distance(c)) - floor[c])
        deposit[c] = dep
        total.add(dep)
    rest = volume - total.value()
    if last is not None and rest >= 0.0:
        target = last
    else:
        target = min((c for c in covered if not outlet[c]), key=lambda c: (-deposit[c], c))
    deposit[target] = max(0.0, deposit[target] + rest)
    for c in covered:
        if deposit[c] != 0.0 and not outlet[c]:
            sediment[c] = sediment[c] + deposit[c]
    stats["delta fans with a switch of slope"] += switched
    stats["delta fans with an outlet cell"] += any(outlet[c] for c in covered)
    stats["delta fans held back at an outlet cell"] += held_back
    stats["delta fans with an edge floor raised"] += any(
        outlet[c] and floor[c] > before[c] for c in covered
    )
    stats["delta fans with a partly covered last cell"] += last is not None


def fill_deltas(
    case: Case,
    water: Water,
    arrival: dict[int, float],
    bedrock: list[float],
    sediment: list[float],
    stats,
    outlet: list[bool],
    neighbours,
) -> None:
    """ORDER of deltas.hpp, then each source's fan."""
    sources = sorted((c for c in arrival if arrival[c] > 0.0), key=lambda c: (-arrival[c], c))
    stats["delta sources"] = len(sources)
    was_below = [c for c in range(len(bedrock)) if water.sea[c] and bedrock[c] + sediment[c] <= SEA_LEVEL_M]
    for mouth in sources:
        fill_fan(case, water, outlet, neighbours, mouth, arrival[mouth], bedrock, sediment, stats)
    stats["sea cells raised above sea level"] = sum(
        1 for c in was_below if bedrock[c] + sediment[c] > SEA_LEVEL_M
    )


def gathered(v: list[float]) -> float:
    return ((v[0] + v[1]) + (v[2] + v[3])) + ((v[4] + v[5]) + (v[6] + v[7]))


class Slopes:
    """LANDSLIDES of landslides.hpp, on bedrock and sediment in place."""

    def __init__(
        self,
        case: Case,
        water: Water,
        bedrock: list[float],
        sediment: list[float],
        lake_exit: dict[int, int],
        creep: dict[int, CompensatedSum],
        arrival: dict[int, float],
        stats,
    ) -> None:
        nx, ny, dx = case.nx, case.ny, case.dx
        self.case, self.water, self.stats = case, water, stats
        self.bedrock, self.sediment = bedrock, sediment
        self.lake_exit, self.creep, self.arrival = lake_exit, creep, arrival
        self.ls, self.soft, self.hard = case.slide_slopes
        self.count = nx * ny
        self.sides: list[list[tuple[int, int, float]]] = []  # per cell: side, neighbour, distance
        for c in range(self.count):
            i, j = c % nx, c // nx
            self.sides.append(
                [
                    (s, (j + dj) * nx + i + di, dx if s < 4 else dx * math.sqrt(2.0))
                    for s, (di, dj) in enumerate(SIDES)
                    if 0 <= i + di < nx and 0 <= j + dj < ny
                ]
            )
        self.fixed = water.wet
        self.free = [c for c in range(self.count) if not self.fixed[c]]
        self.value = [
            water.filled[c] if self.fixed[c] else bedrock[c] + sediment[c]
            for c in range(self.count)
        ]
        self.out: dict[int, float] = {}  # what a cell passes on
        self.total: dict[int, float] = {}  # and the sum of its weights

    def stable(self, c: int, v: list[float]) -> float:
        """F of THE STAGE."""
        rock = self.hard if self.case.rock[c] < 1.0 else self.soft
        ts = tr = math.inf
        for _, nb, d in self.sides[c]:
            ts = min(ts, v[nb] + self.ls * d)
            tr = min(tr, v[nb] + rock * d)
        return max(ts, min(self.bedrock[c], tr))

    def failing(self) -> list[tuple[int, float]]:
        found = [(c, self.stable(c, self.value)) for c in self.free]
        return [(c, s) for c, s in found if self.value[c] - s > LANDSLIDE_TOLERANCE_M]

    def slope(self, c: int, nb: int, d: float) -> float:
        drop = self.value[c] - self.value[nb]
        return drop / d if drop > 0.0 else 0.0

    def surplus(self, c: int, nb: int, d: float) -> float:
        over = (self.value[c] - self.value[nb]) - self.ls * d
        return over if over > 0.0 else 0.0

    def weights(self, c: int, weight) -> list[float]:
        w = [0.0] * 8
        for s, nb, d in self.sides[c]:
            w[s] = weight(c, nb, d)
        return w

    def inflow(self, c: int, weight) -> float:
        parts = [0.0] * 8
        for s, nb, d in self.sides[c]:
            if nb in self.out and (towards := weight(nb, c, d)) > 0.0:
                parts[s] = self.out[nb] * (towards / self.total[nb])
        return gathered(parts)

    def leave(self, received: list[tuple[int, float]]) -> None:
        """WHAT REACHES A FIXED CELL, given in increasing index."""
        for c, got in received:
            if c in self.lake_exit:
                self.creep.setdefault(self.lake_exit[c], CompensatedSum()).add(got)
                self.stats["lake cells that debris reached"] += 1
            elif self.water.sea[c]:
                self.stats["sea cells that debris reached"] += 1
                if c in self.arrival:
                    self.arrival[c] += got

    def change(self, c: int, after: float) -> None:
        """Lowers c to `after`, by TWO LAYERS."""
        split_into_layers(self.bedrock, self.sediment, c, self.value[c], after)
        self.value[c] = self.bedrock[c] + self.sediment[c]

    def add(self, c: int, amount: float) -> None:
        self.sediment[c] = self.sediment[c] + amount
        self.value[c] = self.bedrock[c] + self.sediment[c]

    def cut(self) -> dict[int, float]:
        """CUT. Returns what each lowered cell lost."""
        t = list(self.value)
        while True:
            lower = {c: s for c in self.free if (s := self.stable(c, t)) < t[c]}
            if not lower:
                break
            for c, s in lower.items():
                t[c] = s
        lost: dict[int, float] = {}
        for c in self.free:
            if t[c] != self.value[c]:
                lost[c] = self.value[c] - t[c]
                self.stats["hard rock cells lowered by slides"] += self.case.rock[c] < 1.0
                self.change(c, t[c])
        self.stats["cells lowered by slides"] += len(lost)
        return lost

    def runout(self, cut: dict[int, float]) -> None:
        deposits: dict[int, float] = {}
        for c in sorted(self.free, key=lambda c: -self.value[c]):
            got = self.inflow(c, self.slope)
            own = cut.get(c, 0.0)
            if got == 0.0 and own == 0.0:
                continue
            slopes = self.weights(c, self.slope)
            steepest = max(slopes)
            passed = 0.0
            if steepest == 0.0:
                dep = got + own
            else:
                dep, rest = 0.0, got
                if steepest < self.ls:
                    ratio = steepest / self.ls
                    dep = got * (1.0 - ratio * ratio)
                    rest = got - dep
                if rest <= LANDSLIDE_TRACE_M:
                    dep, rest = got, 0.0
                passed = rest + own
            if dep > 0.0:
                deposits[c] = dep
            if passed > 0.0:
                self.out[c] = passed
                self.total[c] = gathered(slopes)
        reached = [(c, self.inflow(c, self.slope)) for c in range(self.count) if self.fixed[c]]
        self.leave([(c, got) for c, got in reached if got != 0.0])
        for c, dep in deposits.items():
            self.add(c, dep)
        self.stats["cells that kept debris"] += len(deposits)

    def sweep(self, found: list[tuple[int, float]]) -> None:
        """One sweep of SWEEPS, of the failing cells and their F."""
        self.out.clear()
        self.total.clear()
        for c, s in found:
            self.out[c] = self.value[c] - (self.value[c] - 0.5 * (self.value[c] - s))
            self.total[c] = gathered(self.weights(c, self.surplus))
        got = [(c, self.inflow(c, self.surplus)) for c in range(self.count)]
        got = [(c, v) for c, v in got if v != 0.0]
        self.leave([(c, v) for c, v in got if self.fixed[c]])
        for c, m in self.out.items():
            self.change(c, self.value[c] - m)
        for c, v in got:
            if not self.fixed[c]:
                self.add(c, v)

    def collapse(self) -> None:
        """THE STAGE."""
        if not self.failing():
            return
        self.runout(self.cut())
        for _ in range(MAX_LANDSLIDE_SWEEPS):
            found = self.failing()
            if not found:
                return
            self.stats["landslide sweeps"] += 1
            self.sweep(found)


def one_step(case: Case, water: Water) -> tuple[list[float], list[float], dict]:
    """Steps 2 to 4b: the new bedrock and sediment, and counts of what was tried."""
    bedrock = list(case.bedrock)
    sediment = list(case.sediment)
    count = len(bedrock)
    stats = dict.fromkeys(STATS, 0)  # all listed, so that a 0 shows
    rise = case.uplift * (case.dt_s / SECONDS_PER_YEAR)
    k_dt = case.k * (case.dt_s / SECONDS_PER_YEAR)
    k_dt_sediment = case.k_sediment * (case.dt_s / SECONDS_PER_YEAR)
    erodes = k_dt != 0.0 or k_dt_sediment != 0.0
    d_dt = case.diffusivity * (case.dt_s / SECONDS_PER_YEAR)
    start = ground(bedrock, sediment)
    rises = cell_rises(case, water, rise)
    h_up = [start[c] if rise == 0.0 else start[c] + rises[c] for c in range(count)]
    lakes = find_lakes(water, start, rises)
    stats["sea cells raised by the map"] = sum(
        1 for c in range(count) if water.sea[c] and rises[c] != 0.0
    )
    stats["lake cells that rise unlike their exit"] = sum(
        1 for c, x in lakes.exit.items() if not water.base[x] and rises[c] != rises[x]
    )
    river: dict[int, float] = {}
    creep: dict[int, CompensatedSum] = {}
    neighbours = neighbour_lists(case.nx, case.ny)
    outlet = outlet_cells(case.nx, case.ny, case.boundary)
    arrival = dict.fromkeys(find_mouths(water, outlet, neighbours), 0.0)
    for c in range(count):
        if rises[c] != 0.0:
            bedrock[c] += rises[c]
    if erodes:
        h = erode(case, water, lakes, start, h_up, stats)
        q_in, river = flux(water, lakes, h_up, h)  # of the final heights
        for c in arrival:
            arrival[c] = q_in[c]
        for c in range(count):
            if h[c] == h_up[c]:
                continue
            stats["cells raised by rivers"] += h[c] > h_up[c]
            had = sediment[c] > 0.0
            layer = split_into_layers(bedrock, sediment, c, h_up[c], h[c])
            stats["river changes taken by sediment"] += had and layer == "sediment"
            stats["river changes that cut through sediment"] += had and layer == "bedrock"
    if d_dt != 0.0:
        old = ground(bedrock, sediment)
        new = list(old)
        r_total = d_dt / (case.dx * case.dx)
        substeps, creep = diffuse(
            new, water.wet, water.filled, case.nx, case.ny, r_total, lakes.exit, arrival
        )
        stats["diffusion substeps"] = substeps
        for c in range(count):
            if new[c] != old[c]:
                split_into_layers(bedrock, sediment, c, old[c], new[c])
    slides = case.slide_slopes[0] != 0.0
    if slides:
        Slopes(case, water, bedrock, sediment, lakes.exit, creep, arrival, stats).collapse()
    if erodes or d_dt != 0.0 or slides:
        fill_lakes(water, lakes, rises, bedrock, sediment, river, creep, stats)
        fill_deltas(case, water, arrival, bedrock, sediment, stats, outlet, neighbours)
    return bedrock, sediment, stats


def differences(case: Case, water: Water, bedrock: list[float], sediment: list[float]) -> int:
    """Prints where the C++ result differs from this one; returns how many checks failed."""
    wrong = compare("bedrock", bedrock, case.after.fields["bedrock"], case.nx)
    wrong += compare("sediment", sediment, case.after.fields["sediment"], case.nx)
    got = case.after.fields.get("geology_offset_m")  # UPLIFT of geology.hpp
    if (got is None) != (case.layers is None):
        print("only one of BEFORE and AFTER has geology_offset_m")
        wrong += 1
    elif got is not None:
            rises = cell_rises(case, water, case.uplift * (case.dt_s / SECONDS_PER_YEAR))
            offsets = [o if r == 0.0 else o - r for o, r in zip(case.layers.offset, rises)]
            wrong += compare("geology_offset_m", offsets, got, case.nx)
    return wrong


# What a flag asks for: the count that must not be 0 (or, for substeps, 1).
EXPECTATIONS = {
    "split_twice": ("solves split twice or more", 1, "no step crossed two boundaries"),
    "split_deposit": ("split solves with deposition", 1, "no split solve with deposition"),
    "cover_split": ("solves split at the cover", 1, "no step cut through a cover"),
    "split_into_harder": ("solves split into harder rock", 1, "no step cut into harder rock"),
    "split_into_softer": ("solves split into softer rock", 1, "no step cut into softer rock"),
    "bisection": ("solves that bisected", 1, "no cell bisected"),
    "full_cover": ("solves under full cover", 1, "no cell under full cover"),
    "part_cover": ("solves under part cover", 1, "no cell under part cover"),
    "hard_rock": ("solves on hard rock", 1, "no cell on hard rock"),
    "soft_rock": ("solves on soft rock", 1, "no cell on soft rock"),
    "hard_rock_part_cover": (
        "solves on hard rock under part cover",
        1,
        "no cell on hard rock under part cover",
    ),
    "substeps": ("diffusion substeps", 2, "under 2 substeps"),
    "slides": ("cells lowered by slides", 1, "no cell lowered by a slide"),
    "slide_hard_rock": (
        "hard rock cells lowered by slides",
        1,
        "no hard rock cell lowered by a slide",
    ),
    "slide_sweeps": ("landslide sweeps", 2, "under 2 landslide sweeps"),
    "slide_lake": ("lake cells that debris reached", 1, "no debris in a lake"),
    "slide_sea": ("sea cells that debris reached", 1, "no debris in the sea"),
    "deposits": ("cells raised by rivers", 1, "no cell raised by a river"),
    "sediment_cut": (
        "river changes that cut through sediment",
        1,
        "no river cut through sediment into rock",
    ),
    "lake_river": ("lakes that took river flux", 1, "no lake took river flux"),
    "lake_creep": ("lakes that took creep", 1, "no lake took creep"),
    "full_lake": ("lakes that ended full", 1, "no lake ended full"),
    "base_exit_lake": ("lakes with a base-level exit", 1, "no lake spilled to a base-level cell"),
    "delta": ("delta sources", 1, "no delta source"),
    "delta_land": ("sea cells raised above sea level", 1, "no sea cell raised above sea level"),
    "delta_floor": ("delta fans with an edge floor raised", 1, "no edge floor was raised"),
    "delta_edge": (
        "delta fans held back at an outlet cell",
        1,
        "no outlet cell kept a fan from a sea cell",
    ),
    "sea_uplift": ("sea cells raised by the map", 1, "no sea cell raised by the map"),
    "lake_rise": (
        "lake cells that rise unlike their exit",
        1,
        "no lake cell that rises differently from its exit",
    ),
}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    for name, (_, _, missing) in EXPECTATIONS.items():
        parser.add_argument(
            f"--expect-{name.replace('_', '-')}",
            action="store_true",
            help=f"also fail with {missing}, for a case meant to check it",
        )
    args = parser.parse_args()

    try:
        case = read_case(args.before, args.after)
        water = water_at_start(case)
        bedrock, sediment, stats = one_step(case, water)
    except Refusal as e:
        print(f"FAIL: {e}", file=sys.stderr)
        return 1

    print(
        f"grid {case.nx} x {case.ny}, dx {case.dx!r} m, one step of {case.dt_s!r} s from "
        f"{case.start_s!r} s, uplift {case.uplift!r} m/yr, k {case.k!r}, m {case.m!r}, "
        f"n {case.n!r}, g {case.g!r}, k_sediment {case.k_sediment!r}, "
        f"g_sediment {case.g_sediment!r}, D {case.diffusivity!r} m2/yr, delta slopes "
        f"{case.topset!r} and {case.foreset!r}"
    )
    # What this step puts to the test. A check of something at 0 proves nothing.
    for label, number in stats.items():
        print(f"  {label:<42} {number}")

    if differences(case, water, bedrock, sediment):
        print("FAIL: the step differs")
        return 1
    for name, (label, least, missing) in EXPECTATIONS.items():
        if getattr(args, f"expect_{name}") and stats[label] < least:
            print(f"FAIL: the step matches, but with {missing}, so that was not checked")
            return 1
    print("OK: bedrock and sediment match bit for bit")
    return 0


if __name__ == "__main__":
    sys.exit(main())
