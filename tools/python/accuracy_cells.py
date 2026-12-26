"""Accuracy review, session 2: what the cells of each finished run say about the
shortcuts that have no config key (E1, H2, F3, U2 in docs/studies/accuracy-review.md).

Usage: tools/.venv/bin/python tools/python/accuracy_cells.py [--out out/accuracy]
           [--only NAME...]

Reads the last snapshot and the config of every case that study_accuracy.py has
run, prints tables and writes them to OUT/cells.md.

  foot             the first cell on a cell's way down that is a channel
                   (CHANNEL_AREA_M2, landform.py), base level or lake; its height is
                   that of the water or ground there (`filled_m`)
  channel part,    mean over dry cells of the foot's height, and of the cell's
  hillside part    height above its foot. They add up to the mean height
  hillside length  mean D8 distance to the foot, over the dry cells that are not
                   one
  full uplift      cells whose uplift factor is at least FULL_UPLIFT
  cut / uplift     k A^m S^n over the cell's uplift and over what a steady river cuts
                   (steady_cut: 1 without a gravel cover), with the k of the cell's rock
                   (THE ROCK AT THE SURFACE, sim/geology.hpp): 1 where the river law
                   alone holds the ground steady. Over river cells only in a run that
                   has them, as are `expected`, `creep in` and the cells counted
  creep in         D lap(z) as sim/diffusion.hpp takes it, on the snapshot's ground,
                   mm a year; over a group of cells, the median
  expected         (uplift + creep in * k / k_sediment) / uplift, if creep in > 0:
                   what the river must cut to stay where it is, sediment counted
                   at the rate it is cut at. Median of cut / uplift over this
                   River cells (channel_area_m2, sim/channels.hpp) take none: 0
  river cells      the share of the dry cells, by the area at the end; 0 in a run
                   without them
  own cells        dry cells that drain only themselves
  dry edge         cells of the map's edge that were above 0 m at the start: they
                   never move. The others were sea, and rise by their uplift factor
                   until they are above 0 m (RISE, sim/uplift.hpp); `risen` counts
                   those that are. Shares are of the drainage area that reaches
                   base level. Every edge is taken to be an outlet
  tower            a cell TOWER_M or more above all eight neighbours, with at least
                   that much sediment on it: a deposit, not a summit of rock
A median of fewer than MIN_CELLS cells is not given.
"""

from __future__ import annotations

import argparse
import math
import tomllib
from pathlib import Path

import numpy as np

from landform import CHANNEL_AREA_M2, cells_of, slopes, steps_to_receiver
from step_case import read_layers, rock_factors
from step_erosion import MIN_GRAVEL_SCALE_M
from study_accuracy import case_name, cases
from study_runs import SEGMENTS, cell, table

FULL_UPLIFT = 0.99
TOWER_M = 100.0
# Drainage area classes, km2. The first holds the cells below every channel.
AREA_KM2 = (0.0, 0.1, 0.3, 1.0, 3.0, 10.0, 30.0, 100.0, math.inf)
MIN_CELLS = 20


def creep_m_per_yr(cells, diffusivity: float) -> np.ndarray:
    """D lap(z) with ONE DIFFUSION's values: water or outlet ground on fixed cells,
    and nothing across the map's edge."""
    snapshot, f, z, _, base, lake = cells
    value = np.where(base | lake, f["filled_m"], z).reshape(snapshot.ny, snapshot.nx)
    p = np.pad(value, 1, mode="edge")
    lap = (p[1:-1, :-2] + p[1:-1, 2:]) + (p[:-2, 1:-1] + p[2:, 1:-1]) - 4.0 * value
    return (diffusivity * lap / snapshot.dx_m**2).reshape(-1)


def feet(cells) -> tuple[np.ndarray, np.ndarray]:
    """Each cell's foot, and the D8 distance to it."""
    snapshot, f, _, receiver, base, lake = cells
    every = np.arange(receiver.size)
    stop = base | lake | (f["drainage_area_m2"] >= CHANNEL_AREA_M2)
    to = np.where(stop, every, receiver)
    far = np.where(stop, 0.0, steps_to_receiver(snapshot, to, every))
    while True:  # pointer jumping: each round doubles the steps taken
        onward = to[to]
        if np.array_equal(onward, to):
            return to, far
        far = far + far[to]
        to = onward


def steady_cut(erosion: dict, k_rock: np.ndarray) -> np.ndarray:
    """What a river cuts in a steady state, K A^m S^n over the uplift, by the `k` of each
    cell's rock. With a gravel cover it also cuts again what it lays down: THE STEADY STATE
    of sim/gravel.hpp, times k_r / k_s, is 1 + g k_r / k_s. That holds for one g. Only river
    cells have a cover (core/config.hpp, gravel_scale_m)."""
    # Older configs lack the keys: gravel is off there.
    gravel = erosion.get("gravel_scale_m", 0.0) >= MIN_GRAVEL_SCALE_M
    if not gravel or erosion.get("channel_area_m2", 0.0) <= 0.0:
        return np.ones_like(k_rock)
    g = erosion["g"]
    if g != erosion["g_sediment"]:
        raise SystemExit("cut / uplift with gravel needs a config with g = g_sediment")
    return 1.0 + g * k_rock / erosion["k_sediment"] if g > 0.0 else np.ones_like(k_rock)


def median(values) -> float:
    return float(np.median(values)) if len(values) >= MIN_CELLS else math.nan


def edge_measures(cells, start, rings) -> dict:
    """The dry edge and the risen cells. start is the ground of the run's start."""
    _, f, z, _, base, _ = cells
    area = f["drainage_area_m2"]
    # Of two times, so for a sea that stays at 0.
    dry_edge = (rings == 0) & (start > 0.0)
    risen = (rings == 0) & (start <= 0.0) & (z > 0.0)
    to_base = area[base].sum()
    result = {
        "dry_edge_cells": int(dry_edge.sum()),
        "dry_edge_share": float(area[dry_edge].sum() / to_base),
        "risen_cells": int(risen.sum()),
        "risen_share": float(area[risen].sum() / to_base),
        "dry_edge_height": math.nan,
        "dry_edge_highest": math.nan,
    }
    if dry_edge.any():
        heights = z[dry_edge]
        order = np.argsort(heights)
        reached = np.cumsum(area[dry_edge][order])
        # The height below which half of the land that drains to dry edges does so.
        half = np.searchsorted(reached, 0.5 * reached[-1])
        result["dry_edge_height"] = float(heights[order][half])
        result["dry_edge_highest"] = float(heights.max())
    return result


def tower_measures(cells, rings) -> dict:
    snapshot, f, z, _, _, _ = cells
    nx, ny = snapshot.nx, snapshot.ny
    ground = z.reshape(ny, nx)
    p = np.pad(ground, 1, mode="constant", constant_values=-math.inf)
    around = np.full((ny, nx), -math.inf)
    for dj, di in ((-1, -1), (-1, 0), (-1, 1), (0, -1), (0, 1), (1, -1), (1, 0), (1, 1)):
        np.maximum(around, p[1 + dj : 1 + dj + ny, 1 + di : 1 + di + nx], out=around)
    at = np.flatnonzero((ground - around >= TOWER_M).reshape(-1) & (f["sediment"] >= TOWER_M))
    return {
        "towers": int(at.size),
        "tower_highest": float(z[at].max()) if at.size else math.nan,
        "tower_rings": float(rings[at].max()) if at.size else math.nan,
        "tower_sediment_e9": float(f["sediment"][at].sum() * snapshot.dx_m**2 / 1e9),
    }


def measure(folder: Path, segment: int = SEGMENTS) -> dict:
    """The measures of the snapshot at the end of a segment."""
    cells = cells_of(folder / f"t{segment}.lmsnap")
    snapshot, f, z, receiver, base, lake = cells
    config = tomllib.loads((folder / "config.toml").read_text())
    erosion = config["erosion"]
    uplift = config["uplift"]["rate_m_per_yr"] * f["uplift_factor"]
    area = f["drainage_area_m2"]
    dry = ~base & ~lake

    foot, far = feet(cells)
    above = z - f["filled_m"][foot]
    result = {
        "mean": float(z[dry].mean()),
        "channel_part": float(f["filled_m"][foot][dry].mean()),
        "hillside_part": float(above[dry].mean()),
        "hillside_length": float(far[dry & (area < CHANNEL_AREA_M2)].mean()),
        "below_foot_share": float((area[dry] < CHANNEL_AREA_M2).mean()),
    }

    slope = np.zeros(z.size)
    slope[dry] = slopes(snapshot, f, z, receiver, np.flatnonzero(dry))[1]
    creep = creep_m_per_yr(cells, config["hillslope"]["diffusivity_m2_per_yr"])
    channel_area = erosion.get("channel_area_m2", 0.0)  # no key before AF1
    cuts = dry & (area >= channel_area)  # where the river law acts
    result["river_share"] = 0.0
    if channel_area > 0.0:
        creep[cuts] = 0.0
        result["river_share"] = float(cuts[dry].mean())
    full = cuts & (f["uplift_factor"] >= FULL_UPLIFT) & (slope > 0.0)
    rock = np.array(rock_factors(read_layers(snapshot), f["bedrock"].tolist()))
    k_rock = erosion["k"] * rock
    cut = np.zeros(z.size)
    cut[full] = (k_rock[full] * area[full] ** erosion["m"] * slope[full] ** erosion["n"]
                 / uplift[full] / steady_cut(erosion, k_rock[full]))  # fmt: skip
    softer = k_rock / erosion["k_sediment"]
    expected = 1.0 + np.maximum(creep, 0.0) * softer / np.maximum(uplift, 1e-30)
    result["classes"] = []
    for low, high in zip(AREA_KM2, AREA_KM2[1:]):
        mine = full & (area >= low * 1e6) & (area < high * 1e6)
        result["classes"].append({
            "cells": int(mine.sum()),
            "cut": median(cut[mine]),
            "cut_mean": float(cut[mine].mean()) if mine.sum() >= MIN_CELLS else math.nan,
            "creep": 1000.0 * median(creep[mine]),
            "sediment": median(f["sediment"][mine]),
            "cut_over_expected": median(cut[mine] / expected[mine]),
        })  # fmt: skip

    cell_m2 = snapshot.dx_m**2
    own = full & (area <= cell_m2)
    result["own_share"] = float((area[dry] <= cell_m2).mean())
    result["own_slope"] = median(slope[own])
    result["own_cut"] = median(cut[own])

    i, j = np.arange(z.size) % snapshot.nx, np.arange(z.size) // snapshot.nx
    # Cells between a cell and the map's edge: 0 on the edge.
    rings = np.minimum(np.minimum(i, snapshot.nx - 1 - i), np.minimum(j, snapshot.ny - 1 - j))
    result.update(edge_measures(cells, cells_of(folder / "t0.lmsnap")[2], rings))
    result.update(tower_measures(cells, rings))
    return result


def report(results: dict[str, dict]) -> str:
    head = ["case", "mean m", "channel part m", "hillside part m", "hillside length m",
            "below 1 km2", "river cells", "own cells", "own slope", "own cut / uplift"]  # fmt: skip
    rows = [[name, cell(r["mean"], ".1f"), cell(r["channel_part"], ".1f"),
             cell(r["hillside_part"], ".1f"), cell(r["hillside_length"], ".0f"),
             cell(r["below_foot_share"], ".3f"), cell(r["river_share"], ".3f"),
             cell(r["own_share"], ".3f"),
             cell(r["own_slope"], ".3f"), cell(r["own_cut"], ".2f")]
            for name, r in results.items()]  # fmt: skip
    title = "Mean height in two parts, and the cells that drain only themselves"
    text = f"{title}\n\n" + table(head, rows)

    classes = [f"{low:g} to {high:g}" for low, high in zip(AREA_KM2, AREA_KM2[1:])]
    for key, title, form in (
        ("cut", "Cut / uplift (median), by drainage area in km2, cells at full uplift", ".2f"),
        ("creep", "Creep in, mm a year (median), the same cells", ".2f"),
        ("sediment", "Sediment on the cell, m (median), the same cells", ".2f"),
        ("cut_over_expected", "Cut / expected (median), the same cells", ".2f"),
        ("cells", "Cells in each class", "d"),
    ):
        rows = [[name] + [cell(c[key], form) for c in r["classes"]] for name, r in results.items()]
        text += f"\n\n{title}\n\n" + table(["case"] + classes, rows)

    head = ["case", "dry edge cells", "share", "half of it below m", "highest m",
            "risen cells", "share", "towers", "highest m", "furthest from the edge, cells",
            "their sediment 1e9 m3"]  # fmt: skip
    rows = [[name, cell(r["dry_edge_cells"], "d"), cell(r["dry_edge_share"], ".3f"),
             cell(r["dry_edge_height"], ".0f"), cell(r["dry_edge_highest"], ".0f"),
             cell(r["risen_cells"], "d"), cell(r["risen_share"], ".3f"),
             cell(r["towers"], "d"), cell(r["tower_highest"], ".0f"),
             cell(r["tower_rings"], ".0f"), cell(r["tower_sediment_e9"], ".2f")]
            for name, r in results.items()]  # fmt: skip
    return text + "\n\nDry edge cells and towers\n\n" + table(head, rows) + "\n"


def main() -> None:
    root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", type=Path, default=root / "out/accuracy")
    parser.add_argument("--only", nargs="+", help="only these variants")
    args = parser.parse_args()
    results = {}
    for case in sorted(cases(), key=lambda c: (c[0], c[3], c[1], c[2])):
        folder = args.out / case_name(*case)
        chosen = args.only is None or case[0] in args.only
        if chosen and (folder / f"t{SEGMENTS}.lmsnap").exists():
            print(f"reading {folder.name}", flush=True)
            results[folder.name] = measure(folder)
    text = report(results)
    (args.out / "cells.md").write_text(text)
    print(text)


if __name__ == "__main__":
    main()
