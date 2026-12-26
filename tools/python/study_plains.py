"""S39: rivers on low ground, by what the ground has been, beside real plains.

Usage: tools/.venv/bin/python -I tools/python/study_plains.py
           [--lmcli build/release/bin/lmcli] [--config configs/default.toml]
           [--out out/s39] [--jobs 3]

Our side is the config with only nx and ny changed, run for 1 Myr in segments
(study_runs.py, run_segments: a segment already there is not run again; after a
change to lmcli or the simulation, delete OUT/runs). The snapshots tell what each
cell has been. A cell of low ground takes the first class that fits:

  lake >= 0.5 m      under water now, at least as deep as the views draw
  lake < 0.5 m       under shallower water now
  dried lake bed     under 0.5 m of water or more in an earlier snapshot, which
                     includes sea cut off from the edge
  delta              sea in an earlier snapshot, with COVER_M of sediment now
  former sea, bare   sea in an earlier snapshot, with less (delta sediment that
                     was eroded away reads like this)
  rest               none of these

Snapshots are 10 000 years apart, so a lake or a sea that lasted less can be
missed; CHECK runs 256 cells with one every step to show by how much.

The real side is three US plains in the bare-earth USGS 3DEP elevation model,
1 arc-second (public domain; courtesy of the U.S. Geological Survey), whose
1 x 1 degree tiles are downloaded to OUT/dem (never committed). They are binned
and routed as compare_real_land.py does its squares.

SEEDS repeats the larger cell count with other terrain seeds, at the last time.

Writes OUT/tables.md, classes-<cells>.png and real.png. The measures are defined
in landform.py (`plain_measures`).
"""

from __future__ import annotations

import argparse
import math
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

# -I leaves the script's own folder off the path.
sys.path.insert(0, str(Path(__file__).resolve().parent))

import matplotlib  # noqa: E402

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402
from matplotlib.colors import LightSource, ListedColormap  # noqa: E402
from matplotlib.patches import Patch  # noqa: E402

from compare_real_land import download, read_geotiff, route_region  # noqa: E402
from landform import (  # noqa: E402
    COVER_M,
    DRAWN_DEPTH_M,
    RIVER_AREA_M2,
    cells_of,
    low_ground,
    plain_measures,
    rivers_of,
    sea_of,
)
from study_runs import cell, replace_key, run_segments, table  # noqa: E402

TILES = "https://prd-tnm.s3.amazonaws.com/StagedProducts/Elevation/1/TIFF/current"
# name: (heading, latitude, longitude of the centre)
REGIONS = {
    "texas": ("Texas coastal plain", 29.40, -96.45),
    "yazoo": ("Yazoo basin", 33.55, -90.45),
    "kansas": ("Kansas High Plains", 39.40, -100.90),
}
CELLS = (512, 256)
SEGMENT_YR = 10_000
END_YR = 1_000_000
CHECK = (256, 1000)  # cells, segment years: one snapshot every step
SEEDS = (2, 3)  # more maps than the config's own, at CELLS[0]
TIMES_KYR = (200, 400, 600, 800, 1000)
CLASSES = ["lake >= 0.5 m", "lake < 0.5 m", "dried lake bed", "delta", "former sea, bare", "rest"]
COLOURS = ["#08519c", "#6baed6", "#e6550d", "#fdd049", "#a1d99b", "#bdbdbd"]
SEA_COLOUR = "#000033"
OTHER_AREAS_M2 = (1e6, 1e8)  # river thresholds reported beside RIVER_AREA_M2
# Key of plain_measures(), heading, number format.
MEASURES = (
    ("low_km2", "low ground km2", ".0f"),
    ("river_cells", "river cells on it", ".0f"),
    ("transect_km", "transect km", ".0f"),
    ("crossings", "crossings per 10 km", ".2f"),
    ("largest_share", "largest river's share %", ".0f"),
    ("open_share", "crossing area not closed %", ".0f"),
    ("junctions", "junction share %", ".2f"),
    ("junction_count", "junctions", ".0f"),
    ("spacing_km", "junction spacing km", ".2f"),
    ("angle", "junction angle, each", ".0f"),
    ("angle_big", "angle, larger branch", ".0f"),
    ("angle_small", "angle, smaller branch", ".0f"),
    ("sinuosity", "sinuosity over 5 km", ".3f"),
    ("axial", "links along rows or columns %", ".0f"),
    ("top_direction", "most used of 8 directions %", ".0f"),
    ("straight_1km", "on straight reaches of 1 km %", ".0f"),
    ("straight_2km", "on straight reaches of 2 km %", ".0f"),
    ("straight_1km_off", "the same, 1 km, off low ground %", ".0f"),
    ("straight_2km_off", "the same, 2 km, off low ground %", ".0f"),
    ("filled", "river cells on filled ground %", ".0f"),
)


def usgs_tile(folder: Path, south: int, west: int):
    """As copernicus_tile, for the 3DEP tile of a degree north of 0 and west of 0,
    without its margin of overlap with the tiles beside it."""
    name = f"n{south + 1:02d}w{-west:03d}"
    path = folder / f"USGS_1_{name}.tif"
    if not path.exists():
        download(f"{TILES}/{name}/{path.name}", path)
    samples, scale, tie = read_geotiff(path)
    lats = tie[4] - (np.arange(samples.shape[0]) + 0.5) * scale[1]
    lons = tie[3] + (np.arange(samples.shape[1]) + 0.5) * scale[0]
    rows = (lats > south) & (lats <= south + 1)
    cols = (lons >= west) & (lons < west + 1)
    samples = samples[np.ix_(rows, cols)].astype(np.float64)
    if not (samples.shape == (3600, 3600) and samples.min() > -1000.0):
        raise SystemExit(f"{path}: not the grid expected, or cells without data")
    return lats[rows], lons[cols], samples, name


def case_folder(out: Path, cells: int, segment_yr: int, seed: int | None = None) -> Path:
    suffix = "" if seed is None else f"-seed{seed}"
    return out / "runs" / f"n{cells}-every{segment_yr}{suffix}"


def run_case(args, cells: int, segment_yr: int, seed: int | None = None) -> None:
    text = args.config.read_text()
    for key in ("nx", "ny"):
        text = replace_key(text, key, f"{cells}")
    if seed is not None:
        text = replace_key(text, "seed", f"{seed}")
    folder = case_folder(args.out, cells, segment_yr, seed)
    run_segments(args.lmcli, folder, text, segment_yr, END_YR // segment_yr)


def classify(cells, ever_lake: np.ndarray | bool = False,
             ever_sea: np.ndarray | bool = False) -> np.ndarray:  # fmt: skip
    """Each cell of low ground's index into CLASSES, and -1 elsewhere. Without ever_lake and
    ever_sea nothing counts as ever a lake or sea."""
    _, f, _, _, _, lake = cells
    low = low_ground(cells)
    classes = np.where(low, CLASSES.index("rest"), -1)
    # From the last that applies to the first.
    classes[low & ever_sea] = CLASSES.index("former sea, bare")
    classes[low & ever_sea & (f["sediment"] >= COVER_M)] = CLASSES.index("delta")
    classes[low & ever_lake] = CLASSES.index("dried lake bed")
    classes[low & lake] = CLASSES.index("lake < 0.5 m")
    classes[low & (f["lake_depth_m"] >= DRAWN_DEPTH_M)] = CLASSES.index("lake >= 0.5 m")
    return classes


def history(folder: Path, segment_yr: int, times_kyr=TIMES_KYR):
    """For each time of `times_kyr`: the snapshot's cells and their classes."""
    ever_lake = ever_sea = None
    for i in range(max(times_kyr) * 1000 // segment_yr + 1):
        cells = cells_of(folder / f"t{i}.lmsnap")
        snapshot, f, z, _, base, _ = cells
        if ever_lake is None:
            ever_lake, ever_sea = np.zeros(z.size, bool), np.zeros(z.size, bool)
        kyr, rest = divmod(i * segment_yr, 1000)
        if rest == 0 and kyr in times_kyr:
            yield kyr, cells, classify(cells, ever_lake, ever_sea)
        ever_lake |= f["lake_depth_m"] >= DRAWN_DEPTH_M
        ever_sea |= sea_of(z, base, snapshot.sea_level_m)


def measure_rows(columns, measures=MEASURES) -> list[list[str]]:
    """A row per measure (key, heading, format), with a cell for each of `columns`."""
    return [[heading] + [cell(values[key], form) for values in columns]
            for key, heading, form in measures]  # fmt: skip


def measure_table(columns: dict[str, dict[str, float]], measures=MEASURES) -> str:
    return table(["measure", *columns], measure_rows(columns.values(), measures))


def percent(part: float, whole: float) -> str:
    return cell(100.0 * part / whole if whole else math.nan, ".0f")


def share_table(results: dict[int, dict]) -> str:
    """Of low ground and of its river cells, how much each class holds."""
    rows = []
    for name in CLASSES:
        row = [name]
        for result in results.values():
            for key in ("low_km2", "river_cells"):
                row.append(percent(result[name][key], result["all"][key]))
        rows.append(row)
    head = ["class"] + [f"{kyr} kyr: {what} %" for kyr in results for what in ("area", "rivers")]
    return table(head, rows)


def shade_map(axis, data, vert_exag: float):
    """A north-up hillshade; returns what `overlay` needs to draw on it."""
    snapshot, _, z, _, _, _ = data
    shape = (snapshot.ny, snapshot.nx)
    sun = LightSource(azdeg=315, altdeg=45)
    shade = sun.hillshade(z.reshape(shape), vert_exag=vert_exag, dx=snapshot.dx_m,
                          dy=-snapshot.dx_m)  # fmt: skip
    axis.imshow(shade, cmap="gray", vmin=0.0, vmax=1.0, origin="lower")
    axis.set_axis_off()
    return shape


def overlay(axis, shape, mask, colour: str, alpha: float = 1.0) -> None:
    axis.imshow(np.where(mask.reshape(shape), 1.0, np.nan), cmap=ListedColormap([colour]),
                origin="lower", interpolation="nearest", alpha=alpha)  # fmt: skip


def plot_classes(maps: dict[int, tuple], cells: int, path: Path) -> None:
    figure, axes = plt.subplots(2, 3, figsize=(18, 12.5), layout="constrained")
    for axis, (kyr, (data, classes)) in zip(axes.flat, maps.items()):
        shape = shade_map(axis, data, 1.0)
        for index, colour in enumerate(COLOURS):
            overlay(axis, shape, classes == index, colour, 0.75)
        overlay(axis, shape, sea_of(data[2], data[4], data[0].sea_level_m), SEA_COLOUR)
        overlay(axis, shape, rivers_of(data, RIVER_AREA_M2), "black")
        axis.set_title(f"{kyr} kyr")
    names = [*CLASSES, "sea", "river of 10 km2 or more"]
    axes.flat[-1].set_axis_off()
    axes.flat[-1].legend(
        handles=[Patch(color=c, label=n) for c, n in zip([*COLOURS, SEA_COLOUR, "black"], names)],
        loc="center", fontsize=14, title="low ground",
    )  # fmt: skip
    figure.suptitle(f"{cells} cells")
    figure.savefig(path, dpi=130)
    plt.close(figure)


def plot_real(maps: dict[str, tuple], path: Path) -> None:
    """Heights exaggerated 15 times so the plains show."""
    figure, axes = plt.subplots(1, len(maps), figsize=(6 * len(maps), 6.5), layout="constrained")
    for axis, (name, data) in zip(axes.flat, maps.items()):
        shape = shade_map(axis, data, 15.0)
        overlay(axis, shape, low_ground(data), "#fdd049", 0.3)
        overlay(axis, shape, rivers_of(data, RIVER_AREA_M2), "blue")
        axis.set_title(f"{name}\n{data[2].min():.0f} to {data[2].max():.0f} m")
    figure.savefig(path, dpi=130)
    plt.close(figure)


def real_plains(args, cells: int, notes: list[str]) -> dict[str, tuple]:
    """Per region, the cells of its snapshot of cell means."""
    found = {}
    for name, (heading, latitude, longitude) in REGIONS.items():
        file = route_region(args, name, latitude, longitude, cells, notes, usgs_tile)[0]
        found[heading] = cells_of(file)
    return found


def measure_real(data, area_m2: float = RIVER_AREA_M2) -> dict[str, float]:
    """The measures over all low ground of a map with no history."""
    return plain_measures(data, np.where(low_ground(data), 0, -1), [], area_m2)["all"]


def report_size(args, cells: int, notes: list[str]) -> list[str]:
    """The tables of one cell size, with its pictures made on the way."""
    maps, ours = {}, {}
    for kyr, data, classes in history(case_folder(args.out, cells, SEGMENT_YR), SEGMENT_YR):
        print(f"measuring ours, {cells} cells, {kyr} kyr", flush=True)
        maps[kyr] = (data, classes)
        ours[kyr] = plain_measures(data, classes, CLASSES)
    plot_classes(maps, cells, args.out / f"classes-{cells}.png")
    real = real_plains(args, cells, notes)
    if cells == CELLS[0]:
        plot_real(real, args.out / "real.png")

    columns = {f"ours {kyr} kyr": ours[kyr]["all"] for kyr in TIMES_KYR}
    columns |= {name: measure_real(data) for name, data in real.items()}
    text = [
        f"## {cells} cells\n",
        f"### {cells} cells: all low ground\n\n{measure_table(columns)}",
        f"### {cells} cells: share of low ground and of its river cells\n\n{share_table(ours)}",
    ]
    for kyr in TIMES_KYR:
        by_class = {name: ours[kyr][name] for name in ["all", *CLASSES]}
        text.append(f"### {cells} cells: ours by class, {kyr} kyr\n\n{measure_table(by_class)}")
    last = maps[TIMES_KYR[-1]]
    for area in OTHER_AREAS_M2:
        columns = {f"ours {TIMES_KYR[-1]} kyr": plain_measures(*last, CLASSES, area)["all"]}
        columns |= {name: measure_real(data, area) for name, data in real.items()}
        text.append(
            f"### {cells} cells: rivers of {area / 1e6:g} km2 or more\n\n{measure_table(columns)}"
        )
    return text


# What the other seeds are compared in.
SEED_KEYS = ("low_km2", "crossings", "largest_share", "sinuosity", "straight_1km", "filled")


def report_seeds(args) -> str:
    """The other maps at the last time, with their river cells by class."""
    headings = {key: (heading, form) for key, heading, form in MEASURES}
    rows = []
    for seed in (None, *SEEDS):
        folder = case_folder(args.out, CELLS[0], SEGMENT_YR, seed)
        for kyr, data, classes in history(folder, SEGMENT_YR):
            if kyr != TIMES_KYR[-1]:
                continue
            result = plain_measures(data, classes, CLASSES)
            row = ["config's" if seed is None else f"{seed}"]
            row += [cell(result["all"][k], headings[k][1]) for k in SEED_KEYS]
            total = result["all"]["river_cells"]
            row += [percent(result[n]["river_cells"], total) for n in CLASSES]
            rows.append(row)
    head = ["seed", *(headings[k][0] for k in SEED_KEYS), *(f"rivers: {n} %" for n in CLASSES)]
    return f"## Other seeds ({CELLS[0]} cells, {TIMES_KYR[-1]} kyr)\n\n{table(head, rows)}"


def report_check(args) -> str:
    """The shares with a snapshot every step, beside those with the segments' own."""
    cells, every = CHECK
    rows = []
    for segment_yr in (SEGMENT_YR, every):
        for kyr, data, classes in history(case_folder(args.out, cells, segment_yr), segment_yr):
            result = plain_measures(data, classes, CLASSES)
            total = result["all"]["river_cells"]
            shares = [percent(result[n]["river_cells"], total) for n in CLASSES]
            rows.append([f"{segment_yr}", f"{kyr}", *shares])
    head = ["years between snapshots", "kyr", *CLASSES]
    return (
        f"## Snapshots every step ({cells} cells): river cells on low ground by class, %\n\n"
        f"{table(head, rows)}"
    )


def main() -> None:
    root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--lmcli", type=Path, default=root / "build/release/bin/lmcli")
    parser.add_argument("--config", type=Path, default=root / "configs/default.toml")
    parser.add_argument("--out", type=Path, default=root / "out/s39")
    parser.add_argument("--jobs", type=int, default=3)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)

    cases = [(cells, SEGMENT_YR) for cells in CELLS] + [CHECK]
    cases += [(CELLS[0], SEGMENT_YR, seed) for seed in SEEDS]
    with ThreadPoolExecutor(args.jobs) as pool:
        list(pool.map(lambda case: run_case(args, *case), cases))

    notes: list[str] = []
    text = []
    for cells in CELLS:
        text += report_size(args, cells, notes)
    text.append(report_seeds(args))
    text.append(report_check(args))
    text.append("## How the real squares were made\n\n" + "".join(f"- {n}\n" for n in notes))
    report = "\n".join(text)
    (args.out / "tables.md").write_text(report)
    print(report)


if __name__ == "__main__":
    main()
