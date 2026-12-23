"""The river erosion of check_step.py: the flux, the split at material boundaries,
one cell's solve, and the passes. Written from the headers of src/sim/erosion.hpp
(ONE EROSION and what it names)."""

from __future__ import annotations

import math

from check_routing import (
    SECONDS_PER_YEAR,
)
from step_case import (
    Case,
    Lakes,
    Refusal,
    Water,
    cpow,
)


NEWTON_TOLERANCE = 1e-12  # newton_tolerance in erosion.hpp
NEWTON_MAX_ITERATIONS = 200  # newton_max_iterations in erosion.hpp
DEPOSITION_TOLERANCE = 1e-4  # deposition_tolerance in erosion.hpp
DEPOSITION_FLOOR_SPACINGS = 16.0  # deposition_floor_spacings in erosion.hpp
MAX_DEPOSITION_PASSES = 100  # max_deposition_passes in erosion.hpp
FULL_COVER_M = 1.0  # full_cover_m in erosion.hpp
MAX_LAYER_BINS = 1000  # max_layer_bins in erosion.hpp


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


def flux(
    water: Water, lakes: Lakes, source: list[float], room: dict[int, float]
) -> tuple[list[float], dict[int, float]]:
    """FLUX: q_in of every cell, where each cell adds its source to what arrives
    there, and what each lake takes (by exit cell), at most its room. What the last
    lake cells of a group pass on is added up apart; at the exit, after its other
    donors, the group takes part of it and the rest is added to q_in."""
    q_in = [0.0] * len(source)
    taken: dict[int, float] = {}
    for c in reversed(water.order):  # donors lie higher on the routing surface: done first
        pending = None
        for d in water.donors[c]:
            out = q_in[d] + source[d]
            if d in lakes.exit and c not in lakes.exit:
                pending = (0.0 if pending is None else pending) + out
            else:
                q_in[c] = q_in[c] + out
        if pending is not None:
            took = min(max(pending, 0.0), room[c])
            taken[c] = took
            q_in[c] = q_in[c] + (pending - took)
    return q_in, taken


def river_flux(
    water: Water, lakes: Lakes, h_up: list[float], h: list[float], handed: list[float]
) -> tuple[list[float], dict[int, float]]:
    """FLUX of the heights h."""
    source = [(up - z) + given for up, z, given in zip(h_up, h, handed)]
    return flux(water, lakes, source, lakes.capacity)


def lake_inflow(
    water: Water, lakes: Lakes, h_up: list[float], h: list[float], handed: list[float],
    q_in: list[float],
) -> dict[int, float]:  # fmt: skip
    """INFLOW of lakes.hpp: what each lake cell gets from cells that are no lake. q_in is
    the FLUX of h."""
    inflow = {}
    for c in lakes.exit:
        v = 0.0
        for d in sorted(water.donors[c]):
            if d not in lakes.exit:
                v = v + (q_in[d] + ((h_up[d] - h[d]) + handed[d]))
        inflow[c] = v
    return inflow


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


def cell_height(
    case: Case, water: Water, c: int, h_up, h, q_in, handed, k_dts, held, stats
) -> float:
    """ONE PASS for one cell that is not base level, lake or hillside. held is None with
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
    h_dep = h_up[c] + (a * (q_in[c] + handed[c])) / (1.0 + a)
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
    case: Case,
    water: Water,
    lakes: Lakes,
    rivers: list[bool] | None,
    start: list[float],
    h_up: list[float],
    handed: list[float],
    stats,
) -> list[float]:
    """ONE EROSION with its PASSES: the new ground. rivers is that of find_rivers, and
    handed is 0 in every cell of a step that does not carry THE LOAD."""
    count = len(start)
    stays = water.wet if rivers is None else [not river for river in rivers]
    rise = case.uplift * (case.dt_s / SECONDS_PER_YEAR)
    h = [h_up[c] if stays[c] else start[c] for c in range(count)]
    deposits = case.g > 0.0 or case.g_sediment > 0.0
    years = case.dt_s / SECONDS_PER_YEAR
    k_dts = case.k * years, case.k_sediment * years  # bedrock's, sediment's
    order = water.order
    held = {} if deposits else None
    tolerance = 0.0
    for number in range(1, MAX_DEPOSITION_PASSES + 1):
        q_in = river_flux(water, lakes, h_up, h, handed)[0] if deposits else [0.0] * count
        change = 0.0
        for c in order:
            if stays[c]:
                continue
            z = cell_height(case, water, c, h_up, h, q_in, handed, k_dts, held, stats)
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
