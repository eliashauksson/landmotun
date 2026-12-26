"""Measures of a routed map, the same code for our maps and for real land.

Used by study_stream_power.py, study_sediment.py, study_plains.py, study_values.py
and compare_real_land.py. A map is a snapshot saved with --routing. All measures are
of DRY LAND (cells that are neither base level, that is sea and outlet cells, nor
lake), except those of RIVERS ON LOW GROUND, which take lake cells too.

  channel          dry cells with drainage area >= CHANNEL_AREA_M2, a fixed area,
                   so that the cell sizes can be compared
  slope            (z - b) / d, with b the receiver's filled height (its ground if
                   it is dry, its water surface if it is lake or sea: the base the
                   erosion step uses) and d the D8 distance
  slope-area fit   least squares of log S = log ks - theta * log A over channel
                   cells with z > b (the others are not eroded)
  S*sqrt(A)        median over the same cells; a steady map without diffusion has
                   U / K, or with a gravel cover steady_cut (accuracy_cells.py) times
                   that: 93 m in soft rock for the default config (m = 0.5, n = 1)
  drainage density D8 length of the channel cells / dry area

The comparison with real land (`landform`) adds:

  closed           a cell is closed if no cell of its catchment, itself included,
                   touches an edge cell (is in the second ring or the edge): water
                   from outside the map cannot be missing from its area. Slope
                   against area and Hack's law are of closed channel cells only,
                   on our maps too
  theta, 1-30 km2  the same fit through the median slope of each of BINS bins of
                   area between 1 and 30 km2, which a few nearly level cells
                   cannot dominate
  theta, 1 km      as the last, with each cell's slope taken over the REACH_M of
  reach            flow downstream of it (or to base level): the fall of the filled
                   surface over the path's length
  ksn              median S * A^0.45 over closed channel cells with z > b, the
                   usual steepness index at a reference concavity of 0.45 (m^0.9)
  Hack's law       least squares of log L = log c + h * log A over closed channel
                   cells; L is the longest D8 path from a cell upstream of it to
                   it, lake cells on the way included
  hypsometric      (mean - lowest) / (highest - lowest) of dry land's heights
  integral
  slope p50, p95   percentiles over all dry cells of max(slope, 0)
  level            share of dry cells with slope <= 0; real data holds lakes and
                   rivers as flat ground
  hillslope p50,   the same two percentiles over dry cells that are not on low
  p95              ground and drain less than HILL_AREA_M2. Our maps are also
                   split by surface: COVER_M of sediment or more, else the hard
                   or soft rock of the layers; and, where rivers and hillsides
                   are on separate cells (sim/channels.hpp), by kind: below the
                   channel area, or from it up

RIVERS ON LOW GROUND (`plain_measures`, S39). Low ground is lake, and dry land
where the filled surface falls less than LOW_SLOPE over the REACH_M of flow
downstream. A river is a cell, not base level, that drains at least a given area.
Each measure is given for all low ground and for each class of a map of classes
the caller makes; a cell belongs to the class it is in.

  low km2          area of low ground
  river cells      river cells on low ground
  crossings        river links per 10 km of transect. Transects run between two
                   rows or two columns every TRANSECT_M, and are counted where
                   both sides are low ground for at least SEGMENT_MIN_M. A link
                   crosses if a cell and its receiver are on different sides, so
                   a river running along a transect is not counted over and over
  largest share    over those stretches that anything crosses: the mean of the
                   largest crossing's drainage area over the sum of all of them.
                   A stretch has the class of most of its cells
  open share       share of the crossing area in catchments that are not closed,
                   which may be missing water from outside the map
  junctions        share of river cells with two or more river donors
  spacing          median flow distance from a junction to the next one down
  angle            junction angles between a tributary's direction over its last
                   ARM_M and the trunk's over the ARM_M below: the median of all,
                   and of the larger and smaller of the two largest tributaries,
                   each against the trunk (Pelletier et al. 2025 take each angle
                   on its own)
  sinuosity        median length / straight distance of the SINUOUS_M of flow
                   downstream of each river cell
  axial, top dir.  share of river links along a row or column, and the share of
                   the most used of the 8 directions
  straight         share of river cells on a reach of at least STRAIGHT_M that
                   keeps one of the 8 directions. Added after the maps showed
                   straight lines that the sinuosity's median does not
  filled           share of river cells under water, which a fill routes
A median of fewer than MIN_SAMPLES is not given.
"""

from __future__ import annotations

import dataclasses
import math
from pathlib import Path

import numpy as np

from lmio import read_snapshot
from step_case import read_layers, rock_factors

CHANNEL_AREA_M2 = 1e6
PERCENTILES = (5, 25, 50, 75, 95)
KSN_THETA = 0.45
BINS = 8
BIN_AREAS_M2 = (1e6, 3e7)
REACH_M = 1000.0
LOW_SLOPE = 0.01
HILL_AREA_M2 = 1e6
COVER_M = 1.0  # the measures' own threshold, not a copy of full_cover_m
# The depth from which the views draw a lake: min_drawn_depth_m, core/view3d.hpp.
DRAWN_DEPTH_M = 0.5
RIVER_AREA_M2 = 1e7
TRANSECT_M = 2000.0
SEGMENT_MIN_M = 5000.0
ARM_M = 500.0
SINUOUS_M = 5000.0
STRAIGHT_M = (1000.0, 2000.0)
MIN_SAMPLES = 10


def cells_of(path: Path):
    """A snapshot's fields as flat arrays (index j * nx + i), with the masks."""
    snapshot = read_snapshot(path)
    f = {name: field.reshape(-1) for name, field in snapshot.fields.items()}
    z = f["bedrock"] + f["sediment"]
    receiver = f["receiver_index"].astype(np.int64)
    base = receiver == np.arange(z.size)
    lake = f["lake_depth_m"] > 0.0
    return snapshot, f, z, receiver, base, lake


def steps_to_receiver(snapshot, receiver, index):
    """D8 distance from each cell of `index` to its receiver, metres."""
    nx, dx = snapshot.nx, snapshot.dx_m
    to = receiver[index]
    diagonal = (to % nx != index % nx) & (to // nx != index // nx)
    return np.where(diagonal, math.sqrt(2.0) * dx, dx)


def link_moves(snapshot, receiver):
    """Each cell's D8 move to its receiver as di + 3 * dj: 0 for a cell that is its own."""
    nx, every = snapshot.nx, np.arange(receiver.size)
    return (receiver % nx - every % nx) + 3 * (receiver // nx - every // nx)


def sea_of(z, base, level):
    """The sea cells of a map whose sea stands at `level`, its snapshot's sea_level_m."""
    return base & (z <= level)


def rivers_of(cells, area_m2: float):
    """The cells, not base level, that drain at least this area."""
    _, f, _, _, base, _ = cells
    return ~base & (f["drainage_area_m2"] >= area_m2)


def slopes(snapshot, f, z, receiver, index):
    """Each cell's D8 distance to its receiver, and its slope."""
    d = steps_to_receiver(snapshot, receiver, index)
    return d, (z[index] - f["filled_m"][receiver[index]]) / d


def channels(snapshot, f, z, receiver, dry):
    """Channel cells with their D8 distance, and their slope (<= 0: not eroded)."""
    index = np.flatnonzero(dry & (f["drainage_area_m2"] >= CHANNEL_AREA_M2))
    return index, *slopes(snapshot, f, z, receiver, index)


def basic_measures(cells):
    """The measures `statistics` and `landform` share, with the dry heights and
    the channels they are made from."""
    snapshot, f, z, receiver, base, lake = cells
    cell_m2 = snapshot.dx_m**2
    dry = ~base & ~lake
    heights = z[dry]
    index, d, slope = channels(snapshot, f, z, receiver, dry)
    shared = {
        "relief": float(heights.max() - heights.min()),
        "mean": float(heights.mean()),
        "lake_km2": float(lake.sum()) * cell_m2 / 1e6,
        "sea_km2": float(sea_of(z, base, snapshot.sea_level_m).sum()) * cell_m2 / 1e6,
        "density": float(d.sum() / (dry.sum() * cell_m2)) * 1000.0,
    }
    return shared, dry, heights, index, slope


def statistics(cells) -> dict[str, float]:
    """The statistics of a map, given as `cells_of` returns it."""
    _, f, _, _, _, _ = cells
    shared, _, heights, index, slope = basic_measures(cells)
    eroding = slope > 0.0
    area = f["drainage_area_m2"][index][eroding]
    fall, log_ks = np.polyfit(np.log(area), np.log(slope[eroding]), 1)
    result = {
        **shared,
        "std": float(heights.std()),
        "theta": float(-fall),
        "ks": math.exp(log_ks),
        "s_root_a": float(np.median(slope[eroding] * np.sqrt(area))),
    }
    for p, value in zip(PERCENTILES, np.percentile(heights, PERCENTILES)):
        result[f"p{p}"] = float(value)
    return result


def catchments(snapshot, f, receiver) -> tuple[np.ndarray, np.ndarray]:
    """For each cell, whether it is closed, and its longest upstream path in metres."""
    nx, ny = snapshot.nx, snapshot.ny
    every = np.arange(nx * ny)
    i, j = every % nx, every // nx
    closed = ((i > 1) & (i < nx - 2) & (j > 1) & (j < ny - 2)).tolist()
    step = steps_to_receiver(snapshot, receiver, every).tolist()
    length = [0.0] * (nx * ny)
    to = receiver.tolist()
    # A receiver's area is larger than each donor's, so this order goes downstream.
    for k in np.argsort(f["drainage_area_m2"], kind="stable").tolist():
        r = to[k]
        if r == k:
            continue
        closed[r] = closed[r] and closed[k]
        length[r] = max(length[r], length[k] + step[k])
    return np.array(closed), np.array(length)


def binned_median(area, value, low: float, high: float, bins: int):
    """Bin middles and median values, in log bins of area with at least 10 cells."""
    edges = np.logspace(math.log10(low), math.log10(high), bins + 1)
    which = np.digitize(area, edges)
    middle, median = [], []
    for b in range(1, edges.size):
        inside = value[which == b]
        if inside.size >= MIN_SAMPLES:
            middle.append(math.sqrt(edges[b - 1] * edges[b]))
            median.append(float(np.median(inside)))
    return np.array(middle), np.array(median)


def binned_theta(area, slope) -> float:
    middle, median = binned_median(area, slope, *BIN_AREAS_M2, BINS)
    usable = median > 0.0
    if usable.sum() < 2:
        return math.nan
    return float(-np.polyfit(np.log(middle[usable]), np.log(median[usable]), 1)[0])


def reach_slopes(snapshot, f, receiver, base, start):
    """The fall of the filled surface over REACH_M of flow from each cell of `start`."""
    at = start.copy()
    length = np.zeros(start.size)
    step = steps_to_receiver(snapshot, receiver, np.arange(receiver.size))
    going = ~base[at]
    while going.any():
        length[going] += step[at[going]]
        at[going] = receiver[at[going]]
        going = (length < REACH_M) & ~base[at]
    # A start is dry land, so every path has a step.
    return (f["filled_m"][start] - f["filled_m"][at]) / length


def low_ground(cells) -> np.ndarray:
    snapshot, f, _, receiver, base, lake = cells
    dry = np.flatnonzero(~base & ~lake)
    low = lake & ~base
    low[dry] = reach_slopes(snapshot, f, receiver, base, dry) < LOW_SLOPE
    return low


def hillslopes(cells, low):
    """The hillslope cells, and the slope of each, not below 0."""
    snapshot, f, z, receiver, base, lake = cells
    index = np.flatnonzero(~base & ~lake & ~low & (f["drainage_area_m2"] < HILL_AREA_M2))
    return index, np.maximum(slopes(snapshot, f, z, receiver, index)[1], 0.0)


def percentile_or_nan(values, p: float) -> float:
    return float(np.percentile(values, p)) if len(values) >= MIN_SAMPLES else math.nan


def by_group(slope, groups: dict[str, np.ndarray]) -> dict[str, tuple[float, float, float]]:
    """Per group of the hillslope cells: its share of them in %, and their median and
    95th percentile slope."""
    return {
        name: (100.0 * float(mine.mean()), percentile_or_nan(slope[mine], 50),
               percentile_or_nan(slope[mine], 95))
        for name, mine in groups.items()
    }  # fmt: skip


def hard_rock(snapshot, f, index):
    """Whether the bedrock's top is hard rock at each cell of `index`; None where all
    rock is of one kind."""
    layers = read_layers(snapshot)
    if layers is None:
        return None
    # rock_factors pairs bedrock with the offsets by cell.
    layers = dataclasses.replace(layers, offset=[layers.offset[c] for c in index.tolist()])
    return np.array(rock_factors(layers, f["bedrock"][index].tolist())) != 1.0


def hillslopes_by_surface(path: Path) -> dict[str, tuple[float, float, float]]:
    """The hillslope cells by the surface they have (by_group)."""
    cells = cells_of(path)
    snapshot, f = cells[0], cells[1]
    index, slope = hillslopes(cells, low_ground(cells))
    hard = hard_rock(snapshot, f, index)
    covered = f["sediment"][index] >= COVER_M
    if hard is None:
        surfaces = {"sediment": covered, "rock": ~covered}
    else:
        surfaces = {"sediment": covered, "soft rock": ~covered & ~hard, "hard rock": ~covered & hard}
    return by_group(slope, surfaces)


def hillslopes_by_kind(path: Path, channel_area_m2: float) -> dict[str, tuple[float, float, float]]:
    """The hillslope cells by kind: hillside or river cell (by_group)."""
    cells = cells_of(path)
    index, slope = hillslopes(cells, low_ground(cells))
    river = cells[1]["drainage_area_m2"][index] >= channel_area_m2
    return by_group(slope, {"hillside": ~river, "river": river})


def landform(path: Path) -> tuple[dict[str, float], dict[str, np.ndarray]]:
    """The measures of the comparison, and the arrays its plots need."""
    cells = cells_of(path)
    snapshot, f, z, receiver, base, _ = cells
    shared, dry, heights, index, slope = basic_measures(cells)
    closed, length = catchments(snapshot, f, receiver)
    inside = closed[index]
    fitted = inside & (slope > 0.0)
    area = f["drainage_area_m2"][index]
    theta = -np.polyfit(np.log(area[fitted]), np.log(slope[fitted]), 1)[0]
    # A channel has many cells upstream, so its path is never 0.
    h, log_c = np.polyfit(np.log(area[inside]), np.log(length[index][inside]), 1)
    dry_slope = np.maximum(slopes(snapshot, f, z, receiver, np.flatnonzero(dry))[1], 0.0)
    hill = hillslopes(cells, low_ground(cells))[1]
    result = {
        **shared,
        "hill_p50": percentile_or_nan(hill, 50),
        "hill_p95": percentile_or_nan(hill, 95),
        "hypsometric": (shared["mean"] - float(heights.min())) / shared["relief"],
        "slope_p50": float(np.percentile(dry_slope, 50)),
        "slope_p95": float(np.percentile(dry_slope, 95)),
        "level_share": float((dry_slope == 0.0).mean()) * 100.0,
        "closed_share": float(inside.mean()) * 100.0,
        "flat_share": float((slope[inside] <= 0.0).mean()) * 100.0,
        "theta": float(theta),
        "theta_mid": binned_theta(area[inside], slope[inside]),
        "theta_reach": binned_theta(
            area[inside], reach_slopes(snapshot, f, receiver, base, index[inside])
        ),
        "ksn": float(np.median(slope[fitted] * area[fitted] ** KSN_THETA)),
        "hack_h": float(h),
        "hack_length_10km2": float(math.exp(log_c) * 1e7**h / 1000.0),
    }
    arrays = {
        "area": area[fitted],
        "slope": slope[fitted],
        "hack_area": area[inside],
        "hack_length": length[index][inside],
        "heights": heights,
    }
    return result, arrays


def transect_lines(snapshot, receiver, river, low):
    """For every transect stretch of low ground: its cells on both sides, and the
    river cells among them whose link crosses it."""
    nx, ny, dx = snapshot.nx, snapshot.ny, snapshot.dx_m
    grid = np.arange(nx * ny).reshape(ny, nx)
    shortest = math.ceil(SEGMENT_MIN_M / dx)
    # Transects between two rows, then between two columns.
    for lines, across in ((grid, receiver // nx), (grid.T, receiver % nx)):
        count = lines.shape[0]
        for m in range(1, int(count * dx / TRANSECT_M) + 1):
            k = round(m * TRANSECT_M / dx)
            if k >= count:
                break
            below, above = lines[k - 1], lines[k]
            both = np.concatenate(([False], low[below] & low[above], [False]))
            edges = np.flatnonzero(both[1:] != both[:-1])
            for first, end in zip(edges[::2], edges[1::2]):
                if end - first < shortest:
                    continue
                a, b = below[first:end], above[first:end]
                crossing = np.concatenate(
                    (a[river[a] & (across[a] >= k)], b[river[b] & (across[b] < k)])
                )
                yield np.concatenate((a, b)), crossing


def transect_measures(snapshot, area, lines, member, closed) -> dict:
    """`crossings`, `largest share` and `open share` of the cells of `member`, on
    the stretches `lines` (transect_lines)."""
    length = 0.0
    count = 0
    crossed = open_area = 0.0
    shares = []
    for sides, crossing in lines:
        mine = member[sides]
        # Half a cell of transect for each of a position's two sides.
        length += mine.sum() * snapshot.dx_m / 2.0
        here = crossing[member[crossing]]
        count += here.size
        crossed += float(area[here].sum())
        open_area += float(area[here][~closed[here]].sum())
        if crossing.size and 2 * mine.sum() > sides.size:
            shares.append(float(area[crossing].max() / area[crossing].sum()))
    return {
        "transect_km": length / 1000.0,
        "crossings": count / length * 10_000.0 if length > 0.0 else math.nan,
        "largest_share": 100.0 * float(np.mean(shares)) if shares else math.nan,
        "open_share": 100.0 * open_area / crossed if crossed > 0.0 else math.nan,
    }


def walk(start: int, onward: list, step: list, far_m: float, upstream: bool = False):
    """The cell reached and the distance covered, following `onward` (-1 or the cell
    itself ends it) from `start` until `far_m`. `step` is each cell's distance to its
    receiver; going upstream, a link's is that of the cell arrived at."""
    at, length = start, 0.0
    while length < far_m:
        nxt = onward[at]
        if nxt < 0 or nxt == at:
            break
        length += step[nxt] if upstream else step[at]
        at = nxt
    return at, length


def river_paths(snapshot, f, receiver, river) -> dict[str, np.ndarray]:
    """Per river cell: whether it is a junction, the distance to the next junction
    down, its two junction angles and its sinuosity (NaN where there is none)."""
    nx, size = snapshot.nx, receiver.size
    area = f["drainage_area_m2"]
    every = np.arange(size)
    to = receiver.tolist()
    step = steps_to_receiver(snapshot, receiver, every).tolist()
    # Donors in the order of their area, the largest first.
    order = np.argsort(area, kind="stable")[::-1]
    order = order[receiver[order] != order]
    main_donor = np.full(size, -1)
    fed, first = np.unique(receiver[order], return_index=True)
    main_donor[fed] = order[first]
    up = main_donor.tolist()
    donors: dict[int, list[int]] = {}
    for c in order[river[order]].tolist():
        donors.setdefault(to[c], []).append(c)  # largest first
    junction = np.array([river[c] and len(donors.get(c, ())) >= 2 for c in range(size)])
    is_junction = junction.tolist()
    out = {name: np.full(size, np.nan) for name in ("spacing", "big", "small", "sinuosity")}

    def point(c: int) -> complex:
        return complex(c % nx, c // nx)

    for c in np.flatnonzero(river).tolist():
        end, length = walk(c, to, step, SINUOUS_M)
        if length >= SINUOUS_M:
            out["sinuosity"][c] = length / (abs(point(end) - point(c)) * snapshot.dx_m)
    for j in np.flatnonzero(junction).tolist():
        at, length = j, 0.0
        while to[at] != at:
            length += step[at]
            at = to[at]
            if is_junction[at]:
                out["spacing"][j] = length
                break
        below, length = walk(j, to, step, ARM_M)
        if length < ARM_M:
            continue
        trunk = point(below) - point(j)
        for name, donor in zip(("big", "small"), donors[j]):
            # The link into the junction counts toward the tributary's arm.
            head, length = walk(donor, up, step, ARM_M - step[donor], upstream=True)
            if length + step[donor] < ARM_M:
                continue
            branch = point(j) - point(head)
            turn = trunk * branch.conjugate()
            out[name][j] = abs(math.degrees(math.atan2(turn.imag, turn.real)))
    return {"junction": junction, **out}


def straight_reaches(snapshot, receiver, river, move) -> np.ndarray:
    """For each river cell, the length of the longest run of river links in one
    direction that its own link is part of, metres; 0 elsewhere."""
    to, mv, wet = receiver.tolist(), move.tolist(), river.tolist()
    step = steps_to_receiver(snapshot, receiver, np.arange(receiver.size)).tolist()

    def goes_on(c: int) -> bool:
        r = to[c]
        return wet[r] and to[r] != r and mv[r] == mv[c]

    continued = {to[c] for c in np.flatnonzero(river).tolist() if goes_on(c)}
    longest = np.zeros(receiver.size)
    for start in np.flatnonzero(river).tolist():
        if start in continued:
            continue
        run, length = [start], step[start]
        while goes_on(run[-1]):
            run.append(to[run[-1]])
            length += step[run[-1]]
        # No two runs share a cell: only one neighbour can lead in a direction.
        longest[run] = length
    return longest


def median_or_nan(values) -> float:
    values = values[~np.isnan(values)]
    return percentile_or_nan(values, 50)


def plain_measures(
    cells, classes: np.ndarray, names: list[str], river_area_m2: float = RIVER_AREA_M2
) -> dict[str, dict[str, float]]:
    """RIVERS ON LOW GROUND, by name and for "all". `classes` gives each cell of
    low ground an index into `names`, and every other cell -1."""
    snapshot, f, _, receiver, base, lake = cells
    low = classes >= 0
    river = rivers_of(cells, river_area_m2)
    closed, _ = catchments(snapshot, f, receiver)
    lines = list(transect_lines(snapshot, receiver, river, low))
    paths = river_paths(snapshot, f, receiver, river)
    move = link_moves(snapshot, receiver)
    reach = straight_reaches(snapshot, receiver, river, move)
    off = river & ~low
    results = {}
    for wanted, name in [(None, "all"), *enumerate(names)]:
        mine = low if wanted is None else classes == wanted
        here = mine & river
        count = int(here.sum())
        directions = np.bincount(move[here] + 4, minlength=9)
        angles = np.concatenate((paths["big"][here], paths["small"][here]))
        results[name] = {
            "low_km2": float(mine.sum()) * snapshot.dx_m**2 / 1e6,
            "river_cells": float(count),
            **transect_measures(snapshot, f["drainage_area_m2"], lines, mine, closed),
            "junctions": 100.0 * float(paths["junction"][here].mean()) if count else math.nan,
            "junction_count": float(paths["junction"][here].sum()),
            "spacing_km": median_or_nan(paths["spacing"][here]) / 1000.0,
            "angle": median_or_nan(angles),
            "angle_big": median_or_nan(paths["big"][here]),
            "angle_small": median_or_nan(paths["small"][here]),
            "sinuosity": median_or_nan(paths["sinuosity"][here]),
            # Moves -3, -1, 1 and 3 are along a row or column.
            "axial": 100.0 * float(directions[[1, 3, 5, 7]].sum()) / count if count else math.nan,
            "top_direction": 100.0 * float(directions.max()) / count if count else math.nan,
            "filled": 100.0 * float(lake[here].mean()) if count else math.nan,
        }
        for far in STRAIGHT_M:
            for suffix, which in (("", here), ("_off", off)):
                # "off" is the same whatever the class, so it is given once.
                given = which.any() and (suffix == "" or wanted is None)
                share = 100.0 * float((reach[which] >= far).mean()) if given else math.nan
                results[name][f"straight_{far / 1000:g}km{suffix}"] = share
    return results
