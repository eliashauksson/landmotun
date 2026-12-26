"""Measures of the valleys of a routed map: their floors, and room and gravel for
braided rivers. M4e's check is made of them (study_valleys.py) and of the straight
reaches of landform.py, whose conventions hold here too: a map is what `cells_of`
returns, the same code measures our maps and real land, and only maps of equal cell
size are compared.

  river cell       drains at least a given area and has a channel piece: it has a
                   receiver, and neither of the two is sea or under DRAWN_DEPTH_M
                   of lake or more
  water surface    the filled height, on sea the sea's level: the bed of a river cell,
                   and what the ground is measured as where there is water
  section          the line at right angles to the direction from a river cell to
                   the cell AHEAD steps down, sampled every half cell (bilinear) out
                   to FAR_M on both sides
  in a valley      both sides of the section rise WALL_M above the bed
  floor F          max(0, 2 W(FLOOR_RISE_M) - W(2 FLOOR_RISE_M)), with W(h) the
                   width between the first points on both sides that are h above the
                   bed. Straight walls add as much from the bed to FLOOR_RISE_M as
                   from there to twice that, so a V valley has F = 0
  stored floor     the width that the simulation keeps for a river's floor (S56,
                   src/sim/floors.hpp), or the river's own where that is wider. The
                   ground shows it from about twice a cell's width on. Real land and
                   worlds without floors have none
  room             how far the ground stays within ROOM_RISE_M of the bed at right
                   angles to the link, on the side where that is less, up to
                   ROOM_LINKS lengths of the link. Where floors are stored, a river
                   has room if its floor is 2 * ROOM_WIDTHS water widths wide or more
  over the line    slope > 0.0125 (5 Q)^-0.44, Q the mean discharge in m3/s: steep
                   enough to braid (Leopold & Wolman 1957, with 5 times the mean flow
                   for the bankfull one; docs/research/s47a-braiding.md)
  gravel           GRAVEL_M or more of sediment, as the cell stores it
  gravel depth     the sediment of the river cells from RIVER_AREA_M2 that are over the
                   line, with room or not, by the rock under it (S55)
  unevenness       along UNEVEN_M downstream (counted in cells, so up to 1.4 times as
                   long on diagonals) from every second river cell of UNEVEN_AREA_M2
                   or more in a valley: the 90th over the 10th percentile of the
                   width, which is F or the river's where that is wider, as a
                   running median of 5 cells; and how often per 10 km it goes
                   from under 3/4 of the stretch's median to over 4/3 of it, or back.
                   Only stretches with at least 60 % of their cells in a valley and at
                   most 20 % without a width (ponds, the sea, open ground) count
  dam              a straight line of DAM_M or more, along a row, a column or a
                   diagonal, of dry cells that each have lake cells of any depth on
                   both sides, at right angles to the line; its length is its cells
                   times their distance (S54)
  valley width     how far apart the valley's sides are some metres above a river that
                   drains WIDTH_AREAS_M2 and is dry land above the sea: at right angles to the
                   direction to the cell WIDTH_AHEAD steps down (or to its path's end), the
                   distances to the first cell on each side that is that much above the
                   river's ground, added. Looked at is the nearest cell at each whole number
                   of cells, so the least it can read is two cells. Open where a side does
                   not get there within WIDTH_FAR_M or the map (S60)

What F reads where the floor is known (flat floor, straight walls of slope 0.15, 0.3
and 0.6, medians over several directions, metres; S52). A cell's height is a mean, so
a floor of about a cell or less cannot be seen, and one of 100 m or more on 100 m
cells means a true floor of 150 to 200 m. On 200 m cells F is noise.

  true floor       100 m cells      50 m cells
       0            58,  33,   0     35,  29,   7
     100            70,  42,  33     94,  79,  54
     150           102,  70,  30    145, 127, 105
     200           154, 107,  92    195, 174, 156
     300           253, 209, 190    295, 276, 258
"""

from __future__ import annotations

import math
import warnings

import numpy as np

from landform import (
    DRAWN_DEPTH_M,
    RIVER_AREA_M2,
    hard_rock,
    rivers_of,
    sea_of,
    slopes,
    steps_to_receiver,
)
from step_floors import FLOOR_LEAST_AREA_M2

# The WIDTH LAW of core/river_shape.hpp.
RIVER_WIDTH_COEFFICIENT_M = 7.2
RIVER_WIDTH_EXPONENT = 0.5
AHEAD = 3
FAR_M = 1500.0
WALL_M = 50.0
FLOOR_RISE_M = 5.0
ROOM_RISE_M = 1.0
ROOM_LINKS = 3
ROOM_WIDTHS = 2.0  # water widths of room on the narrower side, for a floor of four
GRAVEL_M = 0.3
UNEVEN_M = 5000.0
UNEVEN_AREA_M2 = 3e7
MIN_STRETCHES = 10
WIDE_M = 100.0
DAM_M = 1000.0
WIDTH_AREAS_M2 = (2e7, 3e8)
WIDTH_AHEAD = 5
WIDTH_FAR_M = 5000.0
WIDTH_RISES_M = (20, 40, 80)
FLOOR_BINS_KM2 = (10, 30, 100, 300, math.inf)
LOW_BINS_KM2 = (1, *FLOOR_BINS_KM2)
MIN_BIN_CELLS = 20


def river_width_m(discharge):
    """The width of the water at mean flow."""
    return RIVER_WIDTH_COEFFICIENT_M * discharge**RIVER_WIDTH_EXPONENT


def valley_rivers(cells, area_m2: float) -> np.ndarray:
    """The index of each river cell that drains at least this area."""
    snapshot, f, z, receiver, base, _ = cells
    wet = sea_of(z, base, snapshot.sea_level_m) | (f["lake_depth_m"] >= DRAWN_DEPTH_M)
    return np.flatnonzero(rivers_of(cells, area_m2) & ~wet & ~wet[receiver])


def first_reach(rise, distance, height: float) -> np.ndarray:
    """Per row of `rise`, whose first sample is the bed: the distance at which it first
    is `height`, linear between the samples; NaN if it never is."""
    over = rise >= height
    k, rows = np.argmax(over, axis=1), np.arange(rise.shape[0])
    below, above = rise[rows, k - 1], rise[rows, k]
    with np.errstate(divide="ignore", invalid="ignore"):
        part = (height - below) / (above - below)
        reach = distance[k - 1] + part * (distance[k] - distance[k - 1])
    return np.where(over.any(axis=1), reach, np.nan)


def direction_down(snapshot, receiver, index, steps: int) -> tuple[np.ndarray, np.ndarray]:
    """The direction, of length 1 along i and j, from each cell of `index` to the cell `steps`
    steps down, or to its path's end. None of them may be base level."""
    nx, down = snapshot.nx, index
    for _ in range(steps):
        down = receiver[down]
    di = (down % nx - index % nx).astype(float)
    dj = (down // nx - index // nx).astype(float)
    # Never 0: a path does not come back to its start.
    length = np.hypot(di, dj)
    return di / length, dj / length


def floor_widths(cells, index) -> tuple[np.ndarray, np.ndarray]:
    """For each river cell of `index`: whether it is in a valley, and its floor F in
    metres (NaN where a side does not rise twice FLOOR_RISE_M)."""
    snapshot, f, _, receiver, _, _ = cells
    nx, ny, dx = snapshot.nx, snapshot.ny, snapshot.dx_m
    ground = f["filled_m"].reshape(ny, nx)
    di, dj = direction_down(snapshot, receiver, index, AHEAD)
    distance = np.arange(int(2.0 * FAR_M / dx) + 1) * 0.5 * dx
    heights = (FLOOR_RISE_M, 2.0 * FLOOR_RISE_M, WALL_M)
    reach = {}
    for side in (1.0, -1.0):
        x = (index % nx)[:, None] - side * dj[:, None] * distance / dx
        y = (index // nx)[:, None] + side * di[:, None] * distance / dx
        inside = (x >= 0) & (x <= nx - 1) & (y >= 0) & (y <= ny - 1)
        i = np.clip(np.floor(x).astype(int), 0, nx - 2)
        j = np.clip(np.floor(y).astype(int), 0, ny - 2)
        u, v = x - i, y - j
        level = (ground[j, i] * (1 - u) * (1 - v) + ground[j, i + 1] * u * (1 - v)
                 + ground[j + 1, i] * (1 - u) * v + ground[j + 1, i + 1] * u * v)  # fmt: skip
        # Beyond the map nothing rises.
        rise = np.where(inside, level - ground.reshape(-1)[index][:, None], -1.0)
        for height in heights:
            reach[side, height] = first_reach(rise, distance, height)
    width, doubled, wall = (reach[1.0, h] + reach[-1.0, h] for h in heights)
    return ~np.isnan(wall), np.maximum(0.0, 2.0 * width - doubled)


def valley_widths(cells) -> dict[int, tuple[float, float]]:
    """For each of WIDTH_RISES_M: the median valley width in metres of the river cells that
    are not open (NaN under MIN_BIN_CELLS of them), and the share in % that is open (NaN
    without river cells)."""
    snapshot, f, z, receiver, base, lake = cells
    nx, ny, dx = snapshot.nx, snapshot.ny, snapshot.dx_m
    area = f["drainage_area_m2"]
    least, most = WIDTH_AREAS_M2
    above_sea = z > snapshot.sea_level_m
    index = np.flatnonzero((area >= least) & (area <= most) & ~base & above_sea & ~lake)
    di, dj = direction_down(snapshot, receiver, index, WIDTH_AHEAD)
    distance = np.arange(1, int(WIDTH_FAR_M / dx) + 1)
    rises = []
    for side in (1, -1):
        i = np.rint((index % nx)[:, None] - side * dj[:, None] * distance).astype(int)
        j = np.rint((index // nx)[:, None] + side * di[:, None] * distance).astype(int)
        inside = (i >= 0) & (i < nx) & (j >= 0) & (j < ny)
        ground = z[np.clip(j, 0, ny - 1) * nx + np.clip(i, 0, nx - 1)]
        # Beyond the map nothing rises.
        rises.append(np.where(inside, ground - z[index][:, None], -math.inf))
    result = {}
    for up in WIDTH_RISES_M:
        over = [rise >= up for rise in rises]
        closed = over[0].any(axis=1) & over[1].any(axis=1)
        width = sum(distance[np.argmax(side[closed], axis=1)] for side in over) * dx
        result[up] = (
            float(np.median(width)) if width.size >= MIN_BIN_CELLS else math.nan,
            100.0 * float((~closed).mean()) if index.size else math.nan,
        )
    return result


def stored_floors(cells, index) -> np.ndarray | None:
    """The stored floor of each river cell of `index`, metres; None on a map without."""
    f = cells[1]
    if "floor_width_m" not in f:
        return None
    return np.maximum(f["floor_width_m"][index], river_width_m(f["discharge_m3_s"][index]))


def low_floors(cells, low) -> dict[str, list | float] | None:
    """The stored floors on the dry part of the ground `low`: per bin of LOW_BINS_KM2 the
    cells and their median floor in metres (NaN under MIN_BIN_CELLS cells), and the share
    in % of that ground that is floor, which rivers of FLOOR_LEAST_AREA_M2 count as too: one
    that got there in the last step has no width yet. None on a map without."""
    _, f, _, _, base, lake = cells
    if "floor_width_m" not in f:
        return None
    dry = low & ~base & ~lake
    width, area_km2 = f["floor_width_m"], f["drainage_area_m2"] / 1e6
    bins = []
    for least, most in zip(LOW_BINS_KM2[:-1], LOW_BINS_KM2[1:]):
        mine = width[dry & (area_km2 >= least) & (area_km2 < most)]
        enough = mine.size >= MIN_BIN_CELLS
        bins.append((mine.size, float(np.median(mine)) if enough else math.nan))
    floor = (width > 0.0) | (f["drainage_area_m2"] >= FLOOR_LEAST_AREA_M2)
    share = 100.0 * float(floor[dry].mean()) if dry.any() else math.nan
    return {"bins": bins, "share": share}


def room_beside(cells, index) -> np.ndarray:
    """The room beside each river cell of `index`, metres."""
    snapshot, f, _, receiver, _, _ = cells
    nx, ny = snapshot.nx, snapshot.ny
    i, j = index % nx, index // nx
    di, dj = receiver[index] % nx - i, receiver[index] // nx - j
    link = steps_to_receiver(snapshot, receiver, index)
    surface = f["filled_m"]
    bed = surface[index]
    sides = []
    for side in (1, -1):
        reach, last = np.zeros(index.size), np.zeros(index.size)
        going = np.ones(index.size, bool)
        for n in range(1, ROOM_LINKS + 1):
            at_i = np.clip(i - side * n * dj, 0, nx - 1)
            at_j = np.clip(j + side * n * di, 0, ny - 1)
            at = at_j * nx + at_i
            rise = np.maximum(surface[at] - bed, 0.0)
            over = rise > ROOM_RISE_M
            with np.errstate(divide="ignore", invalid="ignore"):
                part = np.where(over, (ROOM_RISE_M - last) / (rise - last), 1.0)
            reach += np.where(going, link * part, 0.0)
            going &= ~over
            last = rise
        sides.append(reach)
    return np.minimum(*sides)


def over_braiding_line(slope, discharge) -> np.ndarray:
    return slope > 0.0125 * (5.0 * discharge) ** -0.44


def unevenness(cells, index, in_valley, floor) -> dict[str, float]:
    """The unevenness of the valleys whose floors `floor_widths` gave for the river cells
    of `index`: the number of stretches, the quartiles of their ratios and the turns per
    10 km. NaN with fewer than MIN_STRETCHES."""
    snapshot, f, _, receiver, _, _ = cells
    widths, valley = np.full(receiver.size, np.nan), np.zeros(receiver.size, bool)
    # NaN, a floor that cannot be read, stays.
    widths[index] = np.maximum(floor, river_width_m(f["discharge_m3_s"][index]))
    valley[index] = in_valley
    at = index[(f["drainage_area_m2"][index] >= UNEVEN_AREA_M2) & in_valley][::2]
    path = np.empty((int(UNEVEN_M / snapshot.dx_m), at.size), np.int64)
    for k in range(path.shape[0]):
        path[k], at = at, receiver[at]
    values = widths[path]
    kept = (valley[path].mean(axis=0) >= 0.6) & (np.isnan(values).mean(axis=0) <= 0.2)
    count = int(kept.sum())
    if count < MIN_STRETCHES:
        return {"stretches": count, "p25": math.nan, "p50": math.nan, "p75": math.nan,
                "turns": math.nan}  # fmt: skip
    with warnings.catch_warnings():
        warnings.simplefilter("ignore")  # five cells without a width have no median
        windows = np.lib.stride_tricks.sliding_window_view(values[:, kept], 5, axis=0)
        smooth = np.nanmedian(windows, axis=-1)
    low, middle, high = np.nanpercentile(smooth, (10, 50, 90), axis=0)
    state = np.where(smooth > 4 / 3 * middle, 1, np.where(smooth < 0.75 * middle, -1, 0))
    turns = 0
    for column in state.T:
        ends = column[column != 0]
        turns += int((ends[1:] != ends[:-1]).sum())
    p25, p50, p75 = (float(p) for p in np.percentile(high / low, (25, 50, 75)))
    return {"stretches": count, "p25": p25, "p50": p50, "p75": p75,
            "turns": turns / count * 10_000.0 / UNEVEN_M}  # fmt: skip


def by_rock(snapshot, f, index) -> dict[str, np.ndarray]:
    """Which cells of `index` belong to each row of a table: all, and by the rock at the
    bed where the map has layers."""
    groups = {"all": np.ones(index.size, bool)}
    hard = hard_rock(snapshot, f, index)
    if hard is not None:
        groups |= {"soft rock": ~hard, "hard rock": hard}
    return groups


def floor_table(cells, index, in_valley, floor) -> dict[str, list[tuple[int, float, float]]]:
    """Per bin of FLOOR_BINS_KM2 the river cells of `index` in a valley, their median
    floor in metres and the share in % of WIDE_M or more (NaN under MIN_BIN_CELLS
    cells): of all, and by the rock at the bed where the map has layers."""
    snapshot, f, _, _, _, _ = cells
    index, floor = index[in_valley], floor[in_valley]
    area_km2 = f["drainage_area_m2"][index] / 1e6
    result = {}
    for name, group in by_rock(snapshot, f, index).items():
        result[name] = []
        for low, high in zip(FLOOR_BINS_KM2[:-1], FLOOR_BINS_KM2[1:]):
            mine = floor[group & (area_km2 >= low) & (area_km2 < high)]
            enough = mine.size >= MIN_BIN_CELLS
            result[name].append((
                mine.size,
                float(np.median(mine)) if enough else math.nan,
                100.0 * float((mine >= WIDE_M).mean()) if enough else math.nan,
            ))  # fmt: skip
    return result


def braiding_shares(cells) -> dict[str, float]:
    """The river cells from RIVER_AREA_M2, and the shares of them in % that are over the
    line; that also have room for ROOM_WIDTHS water widths on both sides; and that also have
    gravel. Room is that of the stored floor, if the map has them, else the ground's; the
    shares by the ground's are also given on their own."""
    snapshot, f, _, receiver, _, _ = cells
    index = valley_rivers(cells, RIVER_AREA_M2)
    discharge = f["discharge_m3_s"][index]
    line = over_braiding_line(slopes(snapshot, f, f["filled_m"], receiver, index)[1], discharge)
    water = river_width_m(discharge)
    ground_room = line & (room_beside(cells, index) >= ROOM_WIDTHS * water)
    stored = stored_floors(cells, index)
    room = ground_room if stored is None else line & (stored >= 2.0 * ROOM_WIDTHS * water)
    gravel = f["sediment"][index] >= GRAVEL_M

    def share(which) -> float:
        return 100.0 * float(which.mean()) if index.size else math.nan

    return {"river_cells": index.size, "line": share(line), "room": share(room),
            "gravel": share(room & gravel), "ground_room": share(ground_room),
            "ground_gravel": share(ground_room & gravel)}  # fmt: skip


def gravel_depths(cells) -> dict[str, tuple[int, float, float]]:
    """The river cells from RIVER_AREA_M2 over the line, their median sediment in metres
    and the share in % of GRAVEL_M or more (NaN without any): of all, and by the rock
    under it where the map has layers."""
    snapshot, f, _, receiver, _, _ = cells
    index = valley_rivers(cells, RIVER_AREA_M2)
    slope = slopes(snapshot, f, f["filled_m"], receiver, index)[1]
    index = index[over_braiding_line(slope, f["discharge_m3_s"][index])]
    result = {}
    for name, group in by_rock(snapshot, f, index).items():
        depth = f["sediment"][index[group]]
        some = depth.size > 0
        result[name] = (
            depth.size,
            float(np.median(depth)) if some else math.nan,
            100.0 * float((depth >= GRAVEL_M).mean()) if some else math.nan,
        )
    return result


def water_measures(cells) -> dict[str, float]:
    """The ground under lakes, that part under less than DRAWN_DEPTH_M, and the dams: how
    many, and their length together."""
    snapshot, f, _, _, base, lake = cells
    shape, km2 = (snapshot.ny, snapshot.nx), snapshot.dx_m**2 / 1e6
    # With a border, so that nothing goes on at the opposite edge.
    wet = np.pad(lake.reshape(shape), 1)
    dry = np.pad((~lake & ~base).reshape(shape), 1)
    lengths = []
    for j, i in ((0, 1), (1, 0), (1, 1), (1, -1)):
        beside = np.roll(wet, (i, -j), (0, 1)) & np.roll(wet, (-i, j), (0, 1))
        between = dry & beside
        at = np.argwhere(between & ~np.roll(between, (j, i), (0, 1)))
        count, going = np.ones(len(at)), np.ones(len(at), bool)
        while going.any():
            at = at + (j, i) * going[:, None]
            going = going & between[at[:, 0], at[:, 1]]
            count += going
        lengths.append(count * snapshot.dx_m * math.hypot(j, i))
    length = np.concatenate(lengths)
    dams = length[length >= DAM_M]
    shallow = lake & (f["lake_depth_m"] < DRAWN_DEPTH_M)
    return {"lake_km2": float(lake.sum()) * km2, "shallow_km2": float(shallow.sum()) * km2,
            "dams": float(dams.size), "dams_km": float(dams.sum()) / 1000.0}  # fmt: skip
