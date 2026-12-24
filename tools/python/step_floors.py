"""The valley floors of check_step.py: VALLEY FLOORS of src/sim/floors.hpp (FLOOR CELLS,
THE CLOSURE, THE NEW WIDTHS), and the width and depth of rivers they use
(src/core/river_shape.hpp).

Second definition, not translated from the C++; see check_step.py. The header goes from
river to river and marks the cells under each floor; here each cell looks for the
rivers whose floors it is under. THE CLOSURE goes through the cells in ascending order
of the routing surface, not down the stack."""

from __future__ import annotations

import math
from dataclasses import dataclass, replace

from check_routing import SECONDS_PER_YEAR
from step_case import Case, Water, moved_layers, rock_factors

RIVER_WIDTH_COEFFICIENT_M = 7.2
RIVER_WIDTH_EXPONENT = 0.5
CHANNEL_DEPTH_COEFFICIENT_M = 0.27
CHANNEL_DEPTH_EXPONENT = 0.39
CHANNEL_MOST_DEPTH_M = 10.0
FLOOR_LEAST_AREA_M2 = 1e6
FLOOR_BANKFULL_FACTOR = 5.0
FLOOR_WALL_DISTANCE_M = 200.0
FLOOR_MEAN_YR = 10_000.0
FLOOR_LEAST_CUT_M_PER_YR = 1e-12


@dataclass
class Floors:
    """FLOOR CELLS of one step."""

    owner: dict[int, int]  # cell under a floor -> the river it belongs to, given back or not
    covered: set[int]


def way(case: Case, water: Water, c: int) -> tuple[int, int, int, int]:
    """The cell's column and row, and the way to its receiver, in cells."""
    i, j = c % case.nx, c // case.nx
    r = water.receiver[c]
    return i, j, r % case.nx - i, r // case.nx - j


def find_floors(case: Case, water: Water, rivers: list[bool], stats: dict) -> Floors:
    """FLOOR CELLS. Also makes the covered cells river cells in `rivers`."""
    if case.floor_width is None:
        return Floors({}, set())
    wide = [
        (*way(case, water, c), case.floor_width[c] / 2.0 / case.dx, c)
        for c in range(len(rivers))
        if rivers[c] and water.area[c] >= FLOOR_LEAST_AREA_M2 and case.floor_width[c] > case.dx
    ]
    owner: dict[int, int] = {}
    for f in range(len(rivers)):
        if water.wet[f] or water.area[f] >= FLOOR_LEAST_AREA_M2:
            continue
        x, y = f % case.nx, f // case.nx
        over = []
        for i, j, ux, uy, half, c in wide:
            px, py = x - i, y - j
            t = min(max((px * ux + py * uy) / (ux * ux + uy * uy), 0.0), 1.0)
            ex, ey = px - t * ux, py - t * uy
            if ex * ex + ey * ey <= half * half:
                over.append(c)
        if over:
            owner[f] = max(over, key=lambda c: (water.area[c], -c))
            stats["cells under two floors"] += len(over) > 1
    covered: set[int] = set()
    for f in water.order:  # receivers first
        if f not in owner:
            continue
        r = water.receiver[f]
        if water.wet[r] or rivers[r]:  # which has the covered cells below already
            rivers[f] = True
            covered.add(f)
        else:
            stats["cells that the closure gave back"] += 1
    stats["cells that a floor covers"] = len(covered)
    return Floors(owner, covered)


def owners_water(water: Water, floors: Floors) -> Water:
    """The water with the area and the count of ONE EROSION."""
    area, upstream = list(water.area), list(water.upstream)
    for f in floors.covered:
        area[f] = water.area[floors.owner[f]]
        upstream[f] = water.upstream[floors.owner[f]]
    return replace(water, area=area, upstream=upstream)


def ground_at(case: Case, h: list[float], x: float, y: float) -> float:
    x = min(max(x, 0.0), case.nx - 1.0)
    y = min(max(y, 0.0), case.ny - 1.0)
    i, j = min(int(x), case.nx - 2), min(int(y), case.ny - 2)
    a, b = x - i, y - j
    k = j * case.nx + i
    south = h[k] * (1.0 - a) + h[k + 1] * a
    north = h[k + case.nx] * (1.0 - a) + h[k + case.nx + 1] * a
    return south * (1.0 - b) + north * b


def settled(q_l: float, belt: float, cut: float) -> float:
    u = max(cut, FLOOR_LEAST_CUT_M_PER_YR)
    return q_l / u * math.log1p(u * belt / q_l)


def approach(x: float, x_s: float, dt: float, q_l: float, belt: float, wall: float) -> float:
    if x >= x_s:
        return x_s
    return x_s + (x - x_s) * math.exp(-dt * q_l / (belt * wall))


def new_widths(
    case: Case,
    water: Water,
    rivers: list[bool],
    floors: Floors,
    rises: list[float],
    h_up: list[float],
    h: list[float],
    bedrock: list[float],
    sediment: list[float],
    stats: dict,
) -> tuple[list[float], list[float]]:
    """THE NEW WIDTHS: the width and the cut that every cell stores."""
    count = len(h)
    old_width = case.floor_width or [0.0] * count
    old_cut = case.river_cut or [0.0] * count
    width, cut = [0.0] * count, [0.0] * count
    dt = case.dt_s / SECONDS_PER_YEAR
    keep = math.exp(-dt / FLOOR_MEAN_YR)
    layers = None if case.layers is None else moved_layers(case.layers, rises)
    rock = rock_factors(layers, bedrock)
    for c in range(count):
        if not rivers[c] or water.area[c] < FLOOR_LEAST_AREA_M2:
            continue
        q = water.area[c] * (case.rain / SECONDS_PER_YEAR)
        own = RIVER_WIDTH_COEFFICIENT_M * math.pow(q, RIVER_WIDTH_EXPONENT)
        depth = min(
            CHANNEL_DEPTH_COEFFICIENT_M
            * math.pow(FLOOR_BANKFULL_FACTOR * q, CHANNEL_DEPTH_EXPONENT),
            CHANNEL_MOST_DEPTH_M,
        )
        now = (h_up[c] - h[c]) / dt
        cut[c] = keep * old_cut[c] + (1.0 - keep) * now if old_width[c] > 0.0 else now
        w = max(old_width[c], own)
        d = w / 2.0 + FLOOR_WALL_DISTANCE_M
        i, j, ux, uy = way(case, water, c)
        length = math.sqrt(ux * ux + uy * uy)
        rise = 0.0
        for side in (1, -1):
            x = i + side * (-uy / length * d / case.dx)
            y = j + side * (ux / length * d / case.dx)
            rise += max(ground_at(case, h, x, y) - h[c], 0.0)
        wall = max(depth, rise / 2.0 * (w / 2.0) / d)
        hard = rock[c] < 1.0 and sediment[c] < wall
        stats["rivers that widen in hard rock"] += hard
        q_l = case.floor_rates[1 if hard else 0] * water.area[c]
        belt = case.belt_depths * depth
        x_s = settled(q_l, belt, cut[c])
        stats["floors that narrow"] += old_width[c] > own and w - own > x_s
        width[c] = own + approach(w - own, x_s, dt, q_l, belt, wall)
    for f, c in floors.owner.items():
        width[f], cut[f] = width[c], cut[c]
    for c in range(count):
        if water.lake_depth[c] > 0.0:
            width[c], cut[c] = old_width[c], old_cut[c]
    return width, cut
