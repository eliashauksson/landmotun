"""Measures of a routed map, the same code for our maps and for real land.

Used by study_stream_power.py, study_sediment.py and compare_real_land.py. A
map is a snapshot saved with --routing. All measures are of DRY LAND: cells that
are neither base level (sea and outlet cells) nor lake.

  channel          dry cells with drainage area >= CHANNEL_AREA_M2, a fixed area,
                   so that the cell sizes can be compared
  slope            (z - b) / d, with b the receiver's filled height (its ground if
                   it is dry, its water surface if it is lake or sea: the base the
                   erosion step uses) and d the D8 distance
  slope-area fit   least squares of log S = log ks - theta * log A over channel
                   cells with z > b (the others are not eroded)
  S*sqrt(A)        median over the same cells; a steady map without diffusion has
                   U / K, 100 m, for the default config (it assumes m = 0.5, n = 1)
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
"""

from __future__ import annotations

import math
from pathlib import Path

import numpy as np

from lmio import read_snapshot

CHANNEL_AREA_M2 = 1e6
PERCENTILES = (5, 25, 50, 75, 95)
KSN_THETA = 0.45
BINS = 8
BIN_AREAS_M2 = (1e6, 3e7)
REACH_M = 1000.0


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


def sea_of(z, base):
    return base & (z <= 0.0)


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
        "sea_km2": float(sea_of(z, base).sum()) * cell_m2 / 1e6,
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
        if inside.size >= 10:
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
    result = {
        **shared,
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
