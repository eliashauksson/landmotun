"""The river erosion of check_step.py: the flux, the split at material boundaries,
one cell's solve, with a gravel cover too, and the passes. Written from the headers of
src/sim/erosion.hpp (ONE EROSION and what it names) and src/sim/gravel.hpp (THE GRAVEL
COVER)."""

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
DEPOSITION_TOLERANCE = 1e-5  # deposition_tolerance in erosion.hpp
DEPOSITION_FLOOR_SPACINGS = 16.0  # deposition_floor_spacings in erosion.hpp
MAX_DEPOSITION_PASSES = 100  # max_deposition_passes in erosion.hpp
SWING_LIMIT = 0.9  # swing_limit in erosion.hpp
FULL_COVER_M = 1.0  # full_cover_m in erosion.hpp
MAX_LAYER_BINS = 1000  # max_layer_bins in erosion.hpp
MIN_GRAVEL_SCALE_M = 0.01  # min_gravel_scale_m in core/config.hpp
GRAVEL_TOLERANCE = 1e-3  # gravel_tolerance in gravel.hpp
GRAVEL_NEWTON_ITERATIONS = 20  # gravel_newton_iterations in gravel.hpp
FULL_EXPONENT = 40.0  # full_exponent in gravel.hpp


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


def leak_through(scale, s, big_f, n, a, load, u0, x, stats) -> tuple[float, ...]:
    """THE GRAVEL COVER at a height x over b: D, e, leak, dleak and de."""
    e = big_f * (x if n == 1.0 else cpow(x, n))
    de = big_f if n == 1.0 else big_f * n * cpow(x, n - 1.0)
    deposit = a * (load + (u0 - x))
    if not e > 0.0:
        return deposit, e, 0.0, 0.0, de
    y = (e - deposit) / scale
    if y <= FULL_EXPONENT:
        m1 = math.expm1(y)
        p = 1.0 if y == 0.0 else m1 / y
        dp = 0.5 + y / 12.0 if abs(y) < 1e-4 else (m1 + 1.0) / m1 - 1.0 / y
        t = ((e / scale) * p) * math.exp(-s / scale)
        leak = scale * math.log1p(t)
        part = t / (1.0 + t)
    else:
        dp = 1.0 - 1.0 / y
        t = (math.log(e / scale) + (y - math.log(y))) - s / scale
        stats["leaks by logarithm, no cover left"] += t > FULL_EXPONENT
        stats["leaks by logarithm, cover left"] += t <= FULL_EXPONENT
        if t > FULL_EXPONENT:
            leak, part = scale * t, 1.0
        else:
            leak = scale * math.log1p(math.exp(t))
            part = math.exp(t) / (1.0 + math.exp(t))
    return deposit, e, leak, scale * part * (de / e + dp * (de + a) / scale), de


def cut_rock(case: Case, c: int, soft: float, leak: float) -> tuple[float, float, int]:
    """THE GRAVEL COVER's cut through THE COLUMN's layers: cut, the r of the last layer
    reached, and how many layers the leak went through."""
    layers = case.layers
    if layers is None:
        return 0.0 + soft * leak, soft, 0
    zr = case.bedrock[c] + layers.offset[c]
    layer = layers.layer(zr)
    w = zr - float(layer) * layers.thickness
    cut, left, r, crossed = 0.0, leak, soft * layers.factor(layer), 0
    while crossed < MAX_LAYER_BINS and r * left > w:
        cut, left = cut + w, left - w / r
        layer, w, crossed = layer - 1, layers.thickness, crossed + 1
        r = soft * layers.factor(layer)
    return cut + r * left, r, crossed


def covered_height(
    case: Case, c: int, big_f: float, a: float, load: float, b: float, up: float,
    h_dep: float, start: float, k_dts, stats,
) -> tuple[float, float]:  # fmt: skip
    """THE GRAVEL COVER of gravel.hpp for a river cell with h_dep > b: x and cut. up is the
    cell's h_up, and start the height that the last pass left."""
    scale, s = case.gravel_scale, case.sediment[c]
    u0, top = up - b, h_dep - b
    lo, hi = 0.0, top
    x = start - b
    if not 0.0 < x < top:
        x = top
    cut, crossed, converged = 0.0, 0, False
    for iteration in range(1, NEWTON_MAX_ITERATIONS + 1):
        stats["iterations under gravel"] += 1
        deposit, e, leak, dleak, de = leak_through(scale, s, big_f, case.n, a, load, u0, x, stats)
        cut, r, crossed = cut_rock(case, c, k_dts[0] / k_dts[1], leak)
        f = ((x - u0) - deposit) + ((e - leak) + cut)
        if f == 0.0:
            converged = True
            break
        if f > 0.0:
            hi = x
        else:
            lo = x
        slope = 1.0 + a + de - (1.0 - r) * dleak
        nxt = x - f / slope
        converged = (math.isfinite(slope) and math.isfinite(nxt)
                     and abs(nxt - x) <= GRAVEL_TOLERANCE * nxt)  # fmt: skip
        if not converged and (
            iteration > GRAVEL_NEWTON_ITERATIONS or not math.isfinite(slope)
            or not lo < nxt < hi
        ):  # fmt: skip
            nxt = 0.5 * (lo + hi)
        if converged:
            cut = max(cut + (r * dleak) * (nxt - x), 0.0)
        x = nxt
        if converged:
            break
    stats["solves with a gravel cover"] += 1
    stats["solves that cut through a layer under gravel"] += crossed > 0
    stats["solves that did not converge"] += not converged
    return x, cut


def cell_height(
    case: Case, water: Water, c: int, h_up, h, q_in, handed, k_dts, held, rock_cut, stats
) -> float:
    """ONE PASS for one cell that is not base level, lake or hillside. held is None with
    both g = 0, else the HELD COEFFICIENT of every cell solved so far. rock_cut is None but
    in A STEP WITH COVER, where the cell's is written into it."""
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
        if rock_cut is not None:
            rock_cut[c] = 0.0
        return h_dep
    diagonal = c % nx != r % nx and c // nx != r // nx
    d = math.sqrt(2.0) * dx if diagonal else dx
    area_term = math.pow(water.area[c], case.m)
    length_term = d if n == 1.0 else math.pow(d, n)

    def coefficient(k_dt: float) -> float:  # F, or G if n != 1, without deposition
        return (k_dt * area_term) / length_term

    if rock_cut is not None:  # A STEP WITH COVER
        f = coefficient(k_dts[1])
        x, rock_cut[c] = covered_height(
            case, c, f, a, q_in[c] + handed[c], b, h_up[c], h_dep, h[c], k_dts, stats
        )
        return finish_cell(water, r, b, h_dep, b + x, diagonal, f, stats)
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
    return finish_cell(water, r, b, h_dep, z, diagonal, f, stats)


def finish_cell(
    water: Water, r: int, b: float, h_dep: float, z: float, diagonal, f, stats
) -> float:  # fmt: skip
    """The clamps of ONE PASS, and what the solve is counted under."""
    clamped = z < b or z > h_dep
    z = min(max(z, b), h_dep)
    stats["clamped solves"] += clamped
    stats["solves with a lake receiver"] += water.lake_depth[r] > 0.0
    stats["solves with a base-level receiver"] += water.base[r]
    stats["solves with a dry receiver"] += not water.wet[r]
    stats["solves with a diagonal receiver"] += diagonal
    stats["largest F (G if n != 1)"] = max(stats["largest F (G if n != 1)"], f)
    return z


def swing(q: float, p: float, last: float | None, stats) -> float:
    """THE SWING for one cell: the q_in of the next pass, from the FLUX q after this one,
    what this one used and the last change (None after the first pass)."""
    change = q - p
    if last is None or not (min(change, last) < 0.0 < max(change, last)):
        return q
    ratio = -(change / last)
    s = min(ratio, SWING_LIMIT)
    stats["loads that swing"] += 1
    stats["loads that swing over the limit"] += ratio > SWING_LIMIT
    return q - change * (s / (1.0 + s))


def erode(
    case: Case,
    water: Water,
    lakes: Lakes,
    rivers: list[bool] | None,
    start: list[float],
    h_up: list[float],
    handed: list[float],
    stats,
) -> tuple[list[float], list[float] | None]:
    """ONE EROSION with its PASSES: the new ground, and in A STEP WITH COVER the rock that
    each river cell lost (0 elsewhere), else None. rivers is that of find_rivers, and handed
    is 0 in every cell of a step that does not carry THE LOAD."""
    count = len(start)
    stays = water.wet if rivers is None else [not river for river in rivers]
    rise = case.uplift * (case.dt_s / SECONDS_PER_YEAR)
    h = [h_up[c] if stays[c] else start[c] for c in range(count)]
    deposits = case.g > 0.0 or case.g_sediment > 0.0
    years = case.dt_s / SECONDS_PER_YEAR
    k_dts = case.k * years, case.k_sediment * years  # bedrock's, sediment's
    order = water.order
    held = {} if deposits else None
    covered = rivers is not None and deposits and case.gravel_scale >= MIN_GRAVEL_SCALE_M
    rock_cut = [0.0] * count if covered else None
    tolerance = 0.0
    used: list[float] = []  # p(i) of THE SWING
    last: list[float] | None = None  # its d(i - 1)
    for number in range(1, MAX_DEPOSITION_PASSES + 1):
        q_in = river_flux(water, lakes, h_up, h, handed)[0] if deposits else [0.0] * count
        if number > 1:
            found = q_in
            q_in = [
                found[c] if stays[c]
                else swing(found[c], used[c], last[c] if last else None, stats)
                for c in range(count)
            ]
            last = [found[c] - used[c] for c in range(count)]
        used = q_in
        change = 0.0
        for c in order:
            if stays[c]:
                continue
            z = cell_height(case, water, c, h_up, h, q_in, handed, k_dts, held, rock_cut, stats)
            change = max(change, abs(z - h[c]))
            h[c] = z
        stats["passes"] = number
        if not deposits:
            return h, None
        if number == 1:
            largest = max(abs(z) for z in h_up)
            spacing = math.nextafter(largest, math.inf) - largest
            reference = max(rise, change)
            tolerance = max(DEPOSITION_TOLERANCE * reference, DEPOSITION_FLOOR_SPACINGS * spacing)
        if change <= tolerance:
            return h, rock_cut
    raise Refusal(f"the passes did not converge in {MAX_DEPOSITION_PASSES}")
