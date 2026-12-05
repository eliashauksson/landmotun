"""Check one C++ step against a naive Python version.

Usage: tools/.venv/bin/python tools/python/check_step.py [--expect-bisection]
           [--expect-substeps] [--expect-deposits] [--expect-sediment-cut] BEFORE AFTER

BEFORE is any snapshot that holds the ground at the start of the step: from
`lmcli route <config> --save BEFORE` or from a run. AFTER must come from
`lmcli run <config> --from BEFORE --years <one step> --save AFTER`, so that it is
exactly one step later and no command changed the forcing. Prints OK and exits with
0 if bedrock and sediment after the step match bit for bit, else prints the first
differences and exits with 1. Pure Python, meant for small grids such as 64 x 64.

This is a second implementation of ONE STEP, written from the header comments of
src/sim/evolution.hpp (steps 1 to 5 and TWO LAYERS), src/sim/erosion.hpp (ONE
EROSION: FLUX, ONE PASS, PASSES, SLOPE EXPONENT) and src/sim/diffusion.hpp (ONE
DIFFUSION), not translated from the C++. It reuses the fill, the D8 routing and
the drainage of check_routing.py, which is itself a second implementation (see its
docstring). What it does differently from the headers' wording:

  ORDER. The header walks the routing stack. Here a pass takes the cells in
  ascending order of the routing surface instead. A receiver is strictly lower on
  that surface than its donor, so it is done first, and a cell's result in a pass
  depends only on its receiver's new height and on the flux, so any such order
  gives the same heights. The flux adds up each cell's donors in decreasing index
  order, which is the order the header's backward walk of the stack adds them in.
  Neither uses the stack, so a wrong stack walk would show.

  POWER. math.pow on Python floats, which calls the C library's pow as the C++ does.
  numpy's power may use a different vectorised pow and differ in the last bit. Python
  raises where C returns infinity, so cpow below returns it.

For n = 1 the direct formula is used; for any other n, SLOPE EXPONENT's bracketed
Newton iteration, step by step as the header writes it (same operations, same order,
so the heights can match bit for bit).

What it reads: the layers from BEFORE; the step length from [time] dt_yr in AFTER's
config text, which is the run's config, checked against the two times; the uplift
and the rain from AFTER's saved forcing (no command can have changed them in a
one-step run); the edges, [erosion] and [hillslope] from AFTER's config text.
"""

from __future__ import annotations

import argparse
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
    heights: list[float], wet: list[bool], filled: list[float], nx: int, ny: int, r_total: float
) -> int:
    """ONE DIFFUSION, in place. Returns the number of substeps."""
    substeps = max(1, math.ceil(4.0 * r_total))
    r = r_total / substeps
    for _ in range(substeps):
        old = list(heights)
        value = [filled[c] if wet[c] else old[c] for c in range(nx * ny)]
        for j in range(ny):
            for i in range(nx):
                c = j * nx + i
                if wet[c]:
                    continue
                west = r * (value[c - 1] - value[c]) if i > 0 else 0.0
                east = r * (value[c + 1] - value[c]) if i + 1 < nx else 0.0
                south = r * (value[c - nx] - value[c]) if j > 0 else 0.0
                north = r * (value[c + nx] - value[c]) if j + 1 < ny else 0.0
                heights[c] = value[c] + ((west + east) + (south + north))
    return substeps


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
    diffusivity: float
    uplift: float
    start_s: float
    after: Snapshot


@dataclass
class Water:
    """Step 1: base level, fill, routing and drainage of the ground at the start."""

    base: list[bool]
    filled: list[float]
    surface: list[float]
    receiver: list[int]
    area: list[float]
    upstream: list[int]  # N: the cells of the catchment, the cell included
    lake_depth: list[float]
    wet: list[bool]  # base level or lake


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
        dt_s = float(config["time"]["dt_yr"]) * SECONDS_PER_YEAR
        diffusivity = float(config["hillslope"]["diffusivity_m2_per_yr"])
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
    if any(s < 0.0 for s in sediment):
        raise Refusal("sediment is negative")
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
        diffusivity=diffusivity,
        uplift=uplift,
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
    return Water(base, filled, surface, receiver, area, upstream, lake_depth, wet)


def split_into_layers(bedrock: list, sediment: list, c: int, before: float, after: float) -> str:
    """TWO LAYERS for one cell. Returns which layer took the change."""
    d = after - before
    if -d <= sediment[c]:
        sediment[c] = sediment[c] + d
        return "sediment"
    sediment[c] = 0.0
    bedrock[c] = min(bedrock[c], after)
    return "bedrock"


def flux(donors: list[list[int]], order: list[int], h_up, h) -> list[float]:
    """FLUX: q_in of every cell, from the heights h."""
    q_in = [0.0] * len(h)
    for c in reversed(order):  # donors lie higher on the routing surface: done first
        for d in donors[c]:
            q_in[c] = q_in[c] + (q_in[d] + (h_up[d] - h[d]))
    return q_in


def cell_height(case: Case, k_dt: float, water: Water, c: int, h_up, h, q_in, stats) -> float:
    """ONE PASS for one cell that is neither base level nor lake."""
    nx, dx, n = case.nx, case.dx, case.n
    r = water.receiver[c]
    b = water.filled[r] if water.wet[r] else h[r]
    a = case.g / float(water.upstream[c])
    h_dep = h_up[c] + (a * q_in[c]) / (1.0 + a)
    if not h_dep > b:
        stats["no erosion because h_dep <= b"] += 1
        return h_dep
    diagonal = c % nx != r % nx and c // nx != r // nx
    d = math.sqrt(2.0) * dx if diagonal else dx
    if n == 1.0:
        f = ((k_dt * math.pow(water.area[c], case.m)) / d) / (1.0 + a)
        z = (h_dep + f * b) / (1.0 + f)
    else:
        f = ((k_dt * math.pow(water.area[c], case.m)) / math.pow(d, n)) / (1.0 + a)  # G
        x, iterations, bisected, converged = solve_slope_exponent(f, n, h_dep - b)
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


def erode(case: Case, water: Water, start: list[float], h_up: list[float], stats) -> list[float]:
    """ONE EROSION with its PASSES: the new ground."""
    count = len(start)
    k_dt = case.k * (case.dt_s / SECONDS_PER_YEAR)
    rise = case.uplift * (case.dt_s / SECONDS_PER_YEAR)
    h = [h_up[c] if water.wet[c] else start[c] for c in range(count)]
    order = sorted(range(count), key=lambda i: water.surface[i])
    donors: list[list[int]] = [[] for _ in range(count)]
    for c in reversed(range(count)):
        if water.receiver[c] != c:
            donors[water.receiver[c]].append(c)
    tolerance = 0.0
    for number in range(1, MAX_DEPOSITION_PASSES + 1):
        q_in = flux(donors, order, h_up, h) if case.g > 0.0 else [0.0] * count
        change = 0.0
        for c in order:
            if water.wet[c]:
                continue
            z = cell_height(case, k_dt, water, c, h_up, h, q_in, stats)
            change = max(change, abs(z - h[c]))
            h[c] = z
        stats["passes"] = number
        if case.g == 0.0:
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
    "cells raised by rivers",
    "river changes taken by sediment",
    "river changes that cut through sediment",
    "diffusion substeps",
)


def one_step(case: Case, water: Water) -> tuple[list[float], list[float], dict]:
    """Steps 2 to 4: the new bedrock and sediment, and counts of what was tried."""
    bedrock = list(case.bedrock)
    sediment = list(case.sediment)
    count = len(bedrock)
    stats = dict.fromkeys(STATS, 0)  # all listed, so that a 0 shows
    rise = case.uplift * (case.dt_s / SECONDS_PER_YEAR)
    start = ground(bedrock, sediment)
    h_up = [start[c] if water.base[c] or rise == 0.0 else start[c] + rise for c in range(count)]
    if rise != 0.0:
        for c in range(count):
            if not water.base[c]:
                bedrock[c] += rise
    if case.k * (case.dt_s / SECONDS_PER_YEAR) != 0.0:
        h = erode(case, water, start, h_up, stats)
        for c in range(count):
            if h[c] == h_up[c]:
                continue
            stats["cells raised by rivers"] += h[c] > h_up[c]
            had = sediment[c] > 0.0
            layer = split_into_layers(bedrock, sediment, c, h_up[c], h[c])
            stats["river changes taken by sediment"] += had and layer == "sediment"
            stats["river changes that cut through sediment"] += had and layer == "bedrock"
    d_dt = case.diffusivity * (case.dt_s / SECONDS_PER_YEAR)
    if d_dt != 0.0:
        old = ground(bedrock, sediment)
        new = list(old)
        r_total = d_dt / (case.dx * case.dx)
        stats["diffusion substeps"] = diffuse(new, water.wet, water.filled, case.nx, case.ny, r_total)
        for c in range(count):
            if new[c] != old[c]:
                split_into_layers(bedrock, sediment, c, old[c], new[c])
    return bedrock, sediment, stats


def differences(case: Case, bedrock: list[float], sediment: list[float]) -> int:
    """Prints where the C++ result differs from this one; returns how many checks failed."""
    wrong = compare("bedrock", bedrock, case.after.fields["bedrock"], case.nx)
    wrong += compare("sediment", sediment, case.after.fields["sediment"], case.nx)
    return wrong


# What a flag asks for: the count that must not be 0 (or, for substeps, 1).
EXPECTATIONS = {
    "bisection": ("solves that bisected", 1, "no cell bisected"),
    "substeps": ("diffusion substeps", 2, "under 2 substeps"),
    "deposits": ("cells raised by rivers", 1, "no cell raised by a river"),
    "sediment_cut": (
        "river changes that cut through sediment",
        1,
        "no river cut through sediment into rock",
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
        f"n {case.n!r}, g {case.g!r}, D {case.diffusivity!r} m2/yr"
    )
    # What this step puts to the test. A check of something at 0 proves nothing.
    for label, number in stats.items():
        print(f"  {label:<42} {number}")

    if differences(case, bedrock, sediment):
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
