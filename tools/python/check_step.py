"""Check one C++ erosion step against a naive Python version.

Usage: tools/.venv/bin/python tools/python/check_step.py [--expect-bisection]
           [--expect-substeps] BEFORE AFTER

BEFORE must come from `lmcli route <config> --save BEFORE --routing` (time 0).
AFTER must come from `lmcli run <config> --from BEFORE --years <one step> --save AFTER`,
so that it is exactly one step later and no command changed the forcing. Prints OK
and exits with 0 if the bedrock after the step matches bit for bit, else prints the
first differences and exits with 1. Pure Python, meant for small grids such as 64 x 64.

This is a second implementation of ONE STEP, written from the header comment of
src/sim/evolution.hpp (steps 1 to 5, STREAM POWER and SLOPE EXPONENT) and that of
src/sim/diffusion.hpp (ONE DIFFUSION), not translated from the C++.
It reuses the fill, the D8 routing and the drainage of check_routing.py, which is
itself a second implementation (see its docstring). What it does differently from
the header's wording:

  ORDER. The header walks the routing stack forwards, receivers first. Here the
  cells are taken in ascending order of the routing surface instead. A receiver is
  strictly lower on that surface than its donor, so it is done first, and a cell's
  result depends only on its receiver's new height, so any such order gives the same
  heights. It also does not use the stack, so a wrong stack walk would show.

  POWER. math.pow on Python floats, which calls the C library's pow as the C++ does.
  numpy's power may use a different vectorised pow and differ in the last bit. Python
  raises where C returns infinity, so cpow below returns it.

For n = 1 the direct formula is used; for any other n, SLOPE EXPONENT's bracketed
Newton iteration, step by step as the header writes it (same operations, same order,
so the heights can match bit for bit).

What it reads: the heights from BEFORE; the step length as the difference of the two
times (BEFORE's time must be exactly 0, so that this is exact); the uplift from
AFTER's saved forcing (no command can have changed it in a one-step run; rain does
not enter a step's heights); the edges, [erosion] and [hillslope] from AFTER's config text, which is the
run's config.
"""

from __future__ import annotations

import argparse
import math
import sys
import tomllib
from dataclasses import dataclass
from pathlib import Path

from check_routing import (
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

EPSILON_M = 1e-6
NEWTON_TOLERANCE = 1e-12  # newton_tolerance in evolution.hpp
NEWTON_MAX_ITERATIONS = 200  # newton_max_iterations in evolution.hpp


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
    diffusivity: float
    uplift: float
    after: Snapshot


@dataclass
class Water:
    """Step 1: base level, fill, routing and drainage of the ground at the start."""

    base: list[bool]
    filled: list[float]
    surface: list[float]
    receiver: list[int]
    area: list[float]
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
        diffusivity = float(config["hillslope"]["diffusivity_m2_per_yr"])
        uplift = after.scalars["uplift_m_per_yr"]
    except (OSError, ValueError, KeyError) as e:
        raise Refusal(f"cannot read the snapshots or their settings: {e!r}") from e
    if before.time_s != 0.0:
        raise Refusal(f"{before_path} is at time {before.time_s!r} s, not 0")
    if (before.nx, before.ny, before.dx_m) != (after.nx, after.ny, after.dx_m):
        raise Refusal("the two snapshots are on different grids")
    for name, snapshot in (("BEFORE", before), ("AFTER", after)):
        if "bedrock" not in snapshot.fields or "sediment" not in snapshot.fields:
            raise Refusal(f"{name} has no bedrock or sediment")
    bedrock = before.fields["bedrock"].reshape(-1).tolist()
    sediment = before.fields["sediment"].reshape(-1).tolist()
    if any(s != 0.0 for s in sediment):
        raise Refusal("erosion and diffusion need a world without sediment")
    return Case(
        nx=before.nx,
        ny=before.ny,
        dx=before.dx_m,
        dt_s=after.time_s - before.time_s,
        bedrock=bedrock,
        sediment=sediment,
        boundary=boundary,
        k=k,
        m=m,
        n=n,
        diffusivity=diffusivity,
        uplift=uplift,
        after=after,
    )


def water_at_start(case: Case) -> Water:
    nx, ny, dx = case.nx, case.ny, case.dx
    count = nx * ny
    z = [b + s for b, s in zip(case.bedrock, case.sediment)]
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
    return Water(base, filled, surface, receiver, area, lake_depth, wet)


def uplift_step(case: Case, water: Water) -> list[float]:
    """Step 2: the bedrock with uplift on every cell that is not base level."""
    rise = case.uplift * (case.dt_s / SECONDS_PER_YEAR)
    heights = list(case.bedrock)
    if rise != 0.0:
        for i, is_base in enumerate(water.base):
            if not is_base:
                heights[i] += rise
    return heights


def eroded_height(
    case: Case, k_dt: float, area: float, d: float, z_up: float, b: float, stats: dict
) -> tuple[float, float]:
    """STREAM POWER for one cell: its new height and F (G if n != 1)."""
    n = case.n
    if n == 1.0:
        f = (k_dt * math.pow(area, case.m)) / d
        new = (z_up + f * b) / (1.0 + f)
    else:
        f = (k_dt * math.pow(area, case.m)) / math.pow(d, n)  # G, in the header
        x, iterations, bisected, converged = solve_slope_exponent(f, n, z_up - b)
        new = b + x
        stats["Newton iterations"] += iterations
        stats["cells where the solver bisected"] += bisected
        stats["cells that did not converge"] += not converged
    clamped = False
    if new < b:
        new = b
        clamped = True
    if new > z_up:
        new = z_up
        clamped = True
    stats["clamped cells"] += clamped
    return new, f


def erode(case: Case, water: Water, heights: list[float]) -> tuple[dict, float]:
    """Step 3: stream power, receivers first, in place. Returns counts and the largest F."""
    nx, dx = case.nx, case.dx
    k_dt = case.k * (case.dt_s / SECONDS_PER_YEAR)
    stats = {
        "eroded cells": 0,
        "receiver is a lake cell": 0,
        "receiver is a base-level cell": 0,
        "receiver is dry": 0,
        "diagonal receiver": 0,
        "no erosion because z_up <= b": 0,
        "clamped cells": 0,
        "cells where the solver bisected": 0,
        "cells that did not converge": 0,
        "Newton iterations": 0,
    }
    largest_f = 0.0
    if k_dt == 0.0:
        return stats, largest_f
    for c in sorted(range(len(heights)), key=lambda i: water.surface[i]):
        if water.wet[c]:  # a base-level cell or a lake cell
            continue
        r = water.receiver[c]
        b = water.filled[r] if water.wet[r] else heights[r]
        z_up = heights[c]
        if not z_up > b:
            stats["no erosion because z_up <= b"] += 1
            continue
        diagonal = c % nx != r % nx and c // nx != r // nx
        d = math.sqrt(2.0) * dx if diagonal else dx
        new, f = eroded_height(case, k_dt, water.area[c], d, z_up, b, stats)
        heights[c] = new
        stats["eroded cells"] += z_up - new > 0.0
        stats["receiver is a lake cell"] += water.lake_depth[r] > 0.0
        stats["receiver is a base-level cell"] += water.base[r]
        stats["receiver is dry"] += not water.wet[r]
        stats["diagonal receiver"] += diagonal
        largest_f = max(largest_f, f)
    return stats, largest_f


def hillslope_step(case: Case, water: Water, heights: list[float]) -> int:
    """Step 4: diffusion with the water of step 1, in place. Returns the substeps."""
    d_dt = case.diffusivity * (case.dt_s / SECONDS_PER_YEAR)
    if d_dt == 0.0:
        return 0
    return diffuse(heights, water.wet, water.filled, case.nx, case.ny, d_dt / (case.dx * case.dx))


def differences(case: Case, heights: list[float]) -> int:
    """Prints where the C++ result differs from this one; returns how many checks failed."""
    wrong = compare("bedrock", heights, case.after.fields["bedrock"], case.nx)
    wrong += compare("sediment", case.sediment, case.after.fields["sediment"], case.nx)
    if case.after.time_s != case.dt_s:
        print(f"FAIL: time {case.after.time_s!r} s, expected {case.dt_s!r} s")
        wrong += 1
    return wrong


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    parser.add_argument(
        "--expect-bisection",
        action="store_true",
        help="also fail if no cell bisected, for a case meant to check the bisection",
    )
    parser.add_argument(
        "--expect-substeps",
        action="store_true",
        help="also fail with fewer than 2 diffusion substeps, for a case meant to check them",
    )
    args = parser.parse_args()

    try:
        case = read_case(args.before, args.after)
    except Refusal as e:
        print(f"FAIL: {e}", file=sys.stderr)
        return 1
    water = water_at_start(case)
    heights = uplift_step(case, water)
    stats, largest_f = erode(case, water, heights)
    substeps = hillslope_step(case, water, heights)
    stats["diffusion substeps"] = substeps

    print(
        f"grid {case.nx} x {case.ny}, dx {case.dx!r} m, one step of {case.dt_s!r} s, "
        f"uplift {case.uplift!r} m/yr, k {case.k!r}, m {case.m!r}, n {case.n!r}, "
        f"D {case.diffusivity!r} m2/yr"
    )
    # What this step puts to the test. A check of something at 0 proves nothing.
    for label, number in stats.items():
        print(f"  {label:<34} {int(number)}")
    print(f"  {'largest F (G if n != 1)':<34} {largest_f!r}")

    if differences(case, heights):
        print("FAIL: the step differs")
        return 1
    if args.expect_bisection and stats["cells where the solver bisected"] == 0:
        print("FAIL: the step matches, but no cell bisected, so the bisection was not checked")
        return 1
    if args.expect_substeps and substeps < 2:
        print("FAIL: the step matches, but with under 2 substeps, so the substeps were not checked")
        return 1
    print("OK: bedrock and sediment match bit for bit")
    return 0


if __name__ == "__main__":
    sys.exit(main())
