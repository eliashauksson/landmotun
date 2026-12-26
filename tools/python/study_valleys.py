"""S52: M4e's check on its worlds, with pass or fail, and what is reported beside it.

Usage: tools/.venv/bin/python -I tools/python/study_valleys.py
           [--lmcli build/release/bin/lmcli] [--config configs/default.toml]
           [--out out/s52] [--jobs 3] [--spread] [--real]

The check's worlds are the config on a map of WIDTH_M at 1024 cells and steps of
1000 yr, with the terrain seeds 1, 2 and 3, run for END_KYR in segments of SEGMENT_YR
into OUT/runs (study_runs.py, run_segments: a segment already there is not run again;
after a change to lmcli or the simulation, delete OUT/runs). All snapshots are kept,
as what a cell has been is read from them: 5 GB a world.

  1  floors        of the river cells of 100 to 300 km2 in a valley, those with a floor
                   of 100 m or more: the width that the world stores (S56), or read
                   from the ground in one that stores none, as on real land
  2  straight      of the river cells from 10 km2 on low ground, those on a straight
                   reach of 1 km or more; the mean over TIMES_KYR, for each world. Cells
                   under 0.5 m of water or more do not count, as the views draw a lake
                   there and no river; those under shallower water do (S57)
  3  dried lakes   the same share on dried lake beds (study_plains.py's class), at each
                   of TIMES_KYR; the mean over all worlds and times with DRIED_KM2 or
                   more of them
  4  braiding      of the river cells from 10 km2, those over the line, with room and
                   with gravel; room is the stored floor's, or the ground's

Parts 1 and 4 are of the last time. Parts 1, 2 and 4 must hold in every world.

Beside it, part 2 of the last time alone, and with all river cells, as it was judged
until S56. The straight share at each of TIMES_KYR on low ground that was never a lake
and on lakes and dried lakes (S53). A river cell whose link falls by LEVEL_M or less
counts with the lakes: level ground is a lake that filled between two snapshots. And of
the last time, part 2 without the river cells under water, since a lake that is still
filling can decide it, and the ground under lakes and the dams in it (S54);
and the gravel on the river cells over the braiding line, by the rock under it (S55).
And parts 1 and 4 read from the ground, the stored floors by drainage area and rock, and
those on low ground (S56).

The default config has M4e's rules on since S57. To repeat an older study, give --config
the default of its time (`git show <commit>:configs/default.toml`), edited as that
study's text says, and an OUT of its own.

--spread adds SPREAD's worlds, for how the figures change with the cell size and the
step; 20 GB more for the one of 50 m cells. --real adds real land at the map of the
config itself: the squares of compare_real_land.py at 100 and 50 m cells and the plains
of study_plains.py at 100 m, whose tiles are downloaded to OUT/dem (never committed).

study_sea.py makes the same worlds and uses this check as part of M4f's (S60).

Writes OUT/tables.md. The measures are defined in landform.py and landform_valleys.py.
"""

from __future__ import annotations

import argparse
import math
import sys
from concurrent.futures import ProcessPoolExecutor, ThreadPoolExecutor
from pathlib import Path

import numpy as np

# -I leaves the script's own folder off the path.
sys.path.insert(0, str(Path(__file__).resolve().parent))

from compare_real_land import REGIONS as SQUARES  # noqa: E402
from compare_real_land import route_region  # noqa: E402
from landform import (  # noqa: E402
    RIVER_AREA_M2,
    STRAIGHT_M,
    cells_of,
    link_moves,
    plain_measures,
    rivers_of,
    straight_reaches,
)
from landform_valleys import (  # noqa: E402
    FLOOR_BINS_KM2,
    LOW_BINS_KM2,
    braiding_shares,
    floor_table,
    floor_widths,
    gravel_depths,
    low_floors,
    stored_floors,
    unevenness,
    valley_rivers,
    water_measures,
)
from study_accuracy import case_config  # noqa: E402
from study_plains import (  # noqa: E402
    CLASSES,
    history,
    measure_real,
    measure_rows,
    measure_table,
    usgs_tile,
)
from study_plains import REGIONS as PLAINS  # noqa: E402
from study_runs import cell, run_segments, table  # noqa: E402

WIDTH_M = 102_400.0
SEGMENT_YR = 10_000
END_KYR = 500
TIMES_KYR = tuple(range(200, END_KYR + 1, 50))
DRIED_KM2 = 50.0
LEVEL_M = 1e-6
# study_plains.py's classes, for the table beside the check.
UNDER_WATER = ("lake >= 0.5 m", "lake < 0.5 m")
LAKES = (*UNDER_WATER, "dried lake bed")
NEVER_LAKE = tuple(kind for kind in CLASSES if kind not in LAKES)
NOT_UNDER_WATER = tuple(kind for kind in CLASSES if kind not in UNDER_WATER)
# What part 2 counts: all but the water that the views draw as a lake.
NOT_DRAWN = tuple(kind for kind in CLASSES if kind != "lake >= 0.5 m")
# name: cells a side, terrain seed, step in years
CHECK = {
    "n1024-s1": (1024, 1, 1000),
    "n1024-s2": (1024, 2, 1000),
    "n1024-s3": (1024, 3, 1000),
}
SPREAD = {
    "n512-s1": (512, 1, 1000),
    "n2048-s1": (2048, 1, 1000),
    "n1024-s1-dt500": (1024, 1, 500),
    "n1024-s1-dt5000": (1024, 1, 5000),
}
WORLDS = CHECK | SPREAD
SQUARE_CELLS = (512, 1024)
PLAIN_CELLS = 512
CHECKED_BIN = FLOOR_BINS_KM2.index(100)
FLOORS_ASKED = (30.0, 60.0)
STRAIGHT_AT_MOST = 5.0
BRAIDING_AT_LEAST = 15.0
READABLE_DX_M = 100.0  # floors on larger cells are noise (landform_valleys.py)
# Rows of the tables: key, heading, format.
BESIDE = (
    ("straight_1km", f"part 2 at {END_KYR} kyr with all river cells, as until S56, %", ".1f"),
    ("crossings", "crossings per 10 km on low ground", ".2f"),
    ("largest_share", "largest river's share of a crossing, %", ".0f"),
)
WATER = (
    ("dry_straight", f"part 2 at {END_KYR} kyr without the river cells under water, %", ".1f"),
    ("lake_km2", "ground under lakes, km2", ".0f"),
    ("shallow_km2", "of it under less than 0.5 m, km2", ".0f"),
    ("dams", "dams of 1 km or more in lakes", ".0f"),
    ("dams_km", "their length together, km", ".1f"),
)
UNEVEN = (
    ("p25", "floor width along 5 km, 90th / 10th percentile: lower quartile", ".1f"),
    ("p50", "the same, median", ".1f"),
    ("p75", "the same, upper quartile", ".1f"),
    ("turns", "wide to narrow or back, per 10 km", ".1f"),
    ("stretches", "stretches of 5 km", ".0f"),
)
BRAIDING = (
    ("river_cells", "river cells from 10 km2", ".0f"),
    ("line", "over the braiding line, %", ".1f"),
    ("room", "... with room, %", ".2f"),
)
GRAVEL = (("gravel", "... and 0.3 m of gravel, %", ".2f"),)
GROUND_ROOM = (
    ("ground_room", "over the braiding line, with room read from the ground, %", ".2f"),
    ("ground_gravel", "... and 0.3 m of gravel, %", ".2f"),
)
PLAIN = (
    ("straight_1km", "straight reaches on low ground, %", ".1f"),
    ("crossings", "crossings per 10 km", ".2f"),
)


def run_world(args, name: str) -> Path:
    """Makes the world unless it is there, and returns its folder."""
    cells, seed, dt_yr = WORLDS[name]
    changes = {"width_m": f"{WIDTH_M}", "seed": f"{seed}"}
    text = case_config(args.config.read_text(), changes, cells, dt_yr)
    folder = args.out / "runs" / name
    run_segments(args.lmcli, folder, text, SEGMENT_YR, END_KYR * 1000 // SEGMENT_YR)
    return folder


def river_reaches(cells) -> np.ndarray:
    """The length in m of the straight reach each river cell is on; NaN elsewhere."""
    snapshot, receiver = cells[0], cells[3]
    river = rivers_of(cells, RIVER_AREA_M2)
    reach = straight_reaches(snapshot, receiver, river, link_moves(snapshot, receiver))
    return np.where(river, reach, math.nan)


def straight_on(cells, reach, classes, kinds) -> tuple[float, int, float]:
    """The area in km2 of the ground whose class is one of `kinds`, its river cells, and
    the share in % of those on a straight reach (NaN without any). reach is that of
    river_reaches."""
    ground = np.isin(classes, [CLASSES.index(kind) for kind in kinds])
    here = reach[ground & ~np.isnan(reach)]
    share = 100.0 * float((here >= STRAIGHT_M[0]).mean()) if here.size else math.nan
    return float(ground.sum()) * cells[0].dx_m ** 2 / 1e6, here.size, share


def level_as_lake(cells, classes) -> np.ndarray:
    """The classes, with low ground whose link falls by LEVEL_M or less and that is in
    none of LAKES made a dried lake bed."""
    _, _, z, receiver, _, _ = cells
    never = np.isin(classes, [CLASSES.index(kind) for kind in NEVER_LAKE])
    level = z - z[receiver] <= LEVEL_M
    return np.where(never & level, CLASSES.index("dried lake bed"), classes)


def valley_measures(cells) -> dict:
    """What needs no history, so that real land has it too."""
    index = valley_rivers(cells, RIVER_AREA_M2)
    in_valley, floor = floor_widths(cells, index)
    ground = floor_table(cells, index, in_valley, floor)
    stored = stored_floors(cells, index)
    return {
        "dx_m": cells[0].dx_m,
        "stored_floors": (None if stored is None
                          else floor_table(cells, index, in_valley, stored)),
        "ground_floors": ground,
        "uneven": unevenness(cells, index, in_valley, floor),
        "braiding": braiding_shares(cells),
    }


def measure_world(folder: Path) -> dict:
    straight, dried, never, lakes = {}, {}, {}, {}
    for kyr, cells, classes in history(folder, SEGMENT_YR, TIMES_KYR):
        reach = river_reaches(cells)
        straight[kyr] = straight_on(cells, reach, classes, NOT_DRAWN)
        dried[kyr] = straight_on(cells, reach, classes, ("dried lake bed",))
        split = level_as_lake(cells, classes)
        never[kyr] = straight_on(cells, reach, split, NEVER_LAKE)
        lakes[kyr] = straight_on(cells, reach, split, LAKES)
    # The last of TIMES_KYR is END_KYR.
    plains = plain_measures(cells, classes, [])["all"]
    water = {**water_measures(cells),
             "dry_straight": straight_on(cells, reach, classes, NOT_UNDER_WATER)[2]}  # fmt: skip
    result = {**valley_measures(cells), "plains": plains, "water": water, "straight": straight,
              "dried": dried, "never": never, "lakes": lakes, "depths": gravel_depths(cells),
              "low_floors": low_floors(cells, classes >= 0)}  # fmt: skip
    print(f"measured {folder.name}", flush=True)
    return result


def measure_square(args, name: str) -> tuple[dict[str, dict], list[str]]:
    """A real square at each of SQUARE_CELLS, and how it was made."""
    heading, latitude, longitude, _ = SQUARES[name]
    notes: list[str] = []
    found = {}
    for cells in SQUARE_CELLS:
        file = route_region(args, name, latitude, longitude, cells, notes)[0]
        result = valley_measures(cells_of(file))
        # Its rock layers are the config's, not the land's.
        result["ground_floors"] = {"all": result["ground_floors"]["all"]}
        found[f"{heading}, {result['dx_m']:g} m cells"] = result
    print(f"measured {name}", flush=True)
    return found, notes


def measure_plain(args, name: str) -> tuple[dict[str, dict], list[str]]:
    heading, latitude, longitude = PLAINS[name]
    notes: list[str] = []
    file = route_region(args, name, latitude, longitude, PLAIN_CELLS, notes, usgs_tile)[0]
    print(f"measured {name}", flush=True)
    return {heading: measure_real(cells_of(file))}, notes


def counted_shares(result: dict) -> list[float]:
    """The straight shares of a world's times that part 3 counts."""
    return [share for km2, _, share in result["dried"].values()
            if km2 >= DRIED_KM2 and not math.isnan(share)]  # fmt: skip


def mean_straight(result: dict) -> float:
    """Part 2's figure of a world: the mean over its times with river cells; NaN if it has
    none at any."""
    return mean_or_nan([share for _, _, share in result["straight"].values()
                        if not math.isnan(share)])  # fmt: skip


def mean_or_nan(values: list[float]) -> float:
    return sum(values) / len(values) if values else math.nan


def verdict(values: list[float], low: float, high: float) -> str:
    """Whether all of `values` are in low .. high. A missing one leaves it open unless
    another already fails."""
    if any(not low <= v <= high for v in values if not math.isnan(v)):
        return "fail"
    return "no verdict" if any(math.isnan(v) for v in values) else "pass"


def floor_mark(result: dict) -> str:
    """What follows the figure of a floor read from the ground where the cells are too large."""
    return " (not readable)" if result["dx_m"] > READABLE_DX_M else ""


def checked_floors(result: dict) -> tuple[float, str]:
    """Part 1's figure of a map, read from the ground if it stores no floors, and how the
    tables show it."""
    share = (result["stored_floors"] or result["ground_floors"])["all"][CHECKED_BIN][2]
    return share, cell(share, ".1f") + ("" if result["stored_floors"] else floor_mark(result))


def check_rows(results: dict[str, dict]) -> list[tuple[str, str, list[str], str]]:
    """The four parts: name, what is asked, each world's figure, and the verdict."""
    each = list(results.values())
    floors = [checked_floors(r) for r in each]
    straight = [mean_straight(r) for r in each]
    pairs = [counted_shares(r) for r in each]
    counted = [share for shares in pairs for share in shares]
    mean = mean_or_nan(counted)
    dried = (f"{verdict([mean], 0.0, STRAIGHT_AT_MOST)}: {mean:.1f} % over {len(counted)} pairs"
             if counted else f"no verdict: no world and time with rivers on {DRIED_KM2:g} km2")  # fmt: skip
    braiding = [r["braiding"]["gravel"] for r in each]
    low, high = FLOORS_ASKED
    return [
        ("1. Floors of 100 m or more, rivers of 100 to 300 km2, %",
         f"{low:g} to {high:g}, each",
         [shown for _, shown in floors], verdict([share for share, _ in floors], low, high)),
        ("2. Straight reaches on low ground, mean over times, %",
         f"at most {STRAIGHT_AT_MOST:g}, each",
         [cell(v, ".1f") for v in straight], verdict(straight, 0.0, STRAIGHT_AT_MOST)),
        ("3. Straight reaches on dried lakes, mean over times, %",
         f"at most {STRAIGHT_AT_MOST:g}, mean of all pairs",
         [cell(mean_or_nan(shares), ".1f") for shares in pairs], dried),
        ("4. Slope, room and gravel to braid, %", f"at least {BRAIDING_AT_LEAST:g}, each",
         [cell(v, ".2f") for v in braiding], verdict(braiding, BRAIDING_AT_LEAST, 100.0)),
    ]  # fmt: skip


def judged_table(names, rows: list[tuple[str, str, list[str], str]], judged: bool) -> str:
    """Rows like those of check_rows, a column per name, and the verdicts if `judged`."""
    head = ["part", "asked", *names] + ["result"] * judged
    return table(head, [[part, asked, *values] + [result] * judged
                        for part, asked, values, result in rows])  # fmt: skip


def check_table(results: dict[str, dict], judged: bool) -> str:
    return judged_table(results, check_rows(results), judged)


def floor_bins(bins) -> list[str]:
    return [f"{low:g} to {high:g}" if high < math.inf else f"from {low:g}"
            for low, high in zip(bins[:-1], bins[1:])]  # fmt: skip


def floors_table(results: dict[str, dict], read: str) -> str:
    """The floors read from `read`, "stored" or "ground"."""
    rows = []
    for name, result in results.items():
        for rock, found in (result[f"{read}_floors"] or {}).items():
            row = [name + floor_mark(result) * (read == "ground"), rock]
            for count, median, share in found:
                row.append(f"{count}, {cell(median, '.0f')} m, {cell(share, '.1f')} %")
            rows.append(row)
    head = ["map", "rock at the bed", *(f"{b} km2" for b in floor_bins(FLOOR_BINS_KM2))]
    return (f"River cells in a valley, median floor ({read}), share of 100 m or more:\n\n"
            + table(head, rows))  # fmt: skip


def low_table(results: dict[str, dict]) -> str:
    rows = [
        [name, *(f"{count}, {cell(median, '.0f')} m" for count, median in r["low_floors"]["bins"]),
         cell(r["low_floors"]["share"], ".1f")]
        for name, r in results.items() if r["low_floors"] is not None
    ]  # fmt: skip
    head = ["map", *(f"{b} km2" for b in floor_bins(LOW_BINS_KM2)), "ground that is floor, %"]
    return "Cells on dry low ground, median stored floor:\n\n" + table(head, rows)


def depths_table(results: dict[str, dict]) -> str:
    rocks = list(next(iter(results.values()))["depths"])
    rows = [
        [name] + [f"{count}, {cell(median, '.2f')} m, {cell(share, '.0f')} %"
                  for count, median, share in r["depths"].values()]
        for name, r in results.items()
    ]  # fmt: skip
    return ("River cells from 10 km2 over the braiding line, median gravel, share of 0.3 m or "
            "more:\n\n" + table(["map", *rocks], rows))  # fmt: skip


def valley_rows(results: dict[str, dict]) -> list[list[str]]:
    """The rows on unevenness and on part 4's steps, one column per map."""
    each = list(results.values())
    uneven = [[heading] + [value + floor_mark(r) for value, r in zip(values, each)]
              for heading, *values in measure_rows([r["uneven"] for r in each], UNEVEN)]  # fmt: skip
    return uneven + measure_rows([r["braiding"] for r in each], BRAIDING)


def beside_tables(results: dict[str, dict]) -> str:
    """What is reported beside the four parts."""
    each = list(results.values())
    rows = [
        [f"part 2 at {END_KYR} kyr alone, %",
         *(cell(r["straight"][END_KYR][2], ".1f") for r in each)],
        *measure_rows([r["plains"] for r in each], BESIDE),
        *measure_rows([r["water"] for r in each], WATER),
        *valley_rows(results),
        *measure_rows([r["braiding"] for r in each], GRAVEL),
    ]  # fmt: skip
    stored = any(r["stored_floors"] for r in each)
    if stored:
        rows += [
            ["part 1 read from the ground, %",
             *(cell(r["ground_floors"]["all"][CHECKED_BIN][2], ".1f") + floor_mark(r)
               for r in each)],
            *measure_rows([r["braiding"] for r in each], GROUND_ROOM),
        ]  # fmt: skip
    lakes = [
        [name] + [f"{km2:.0f}, {cell(share, '.0f')} %" for km2, _, share in r["dried"].values()]
        for name, r in results.items()
    ]  # fmt: skip
    by_ground = [
        [name, ground]
        + [f"{cell(share, '.1f')} % of {count}" for _, count, share in r[key].values()]
        for name, r in results.items()
        for key, ground in (("never", "never a lake"), ("lakes", "lakes and dried lakes"))
    ]  # fmt: skip
    return "\n".join((
        table(["measure", *results], rows),
        depths_table(results),
        *((floors_table(results, "stored"), low_table(results)) if stored else ()),
        floors_table(results, "ground"),
        "Dried lake beds, km2, and straight reaches on them:\n\n"
        + table(["map", *(f"{kyr} kyr" for kyr in TIMES_KYR)], lakes),
        "Straight reaches, of the river cells on low ground, level ground with the lakes:\n\n"
        + table(["map", "ground", *(f"{kyr} kyr" for kyr in TIMES_KYR)], by_ground),
    ))  # fmt: skip


def real_tables(squares: dict[str, dict], plains: dict[str, dict], notes: list[str]) -> str:
    return "\n".join((
        "Elevation says nothing of gravel, nor of what the ground has been.\n",
        table(["measure", *squares], valley_rows(squares)),
        floors_table(squares, "ground"),
        measure_table(plains, PLAIN),
        "How they were made:\n\n" + "".join(f"- {n}\n" for n in notes),
    ))  # fmt: skip


def report(args) -> str:
    names = [*CHECK, *(SPREAD if args.spread else ())]
    # The longest first, so that it does not go on alone at the end.
    names.sort(key=lambda name: -WORLDS[name][0])
    with ThreadPoolExecutor(args.jobs) as pool:
        folders = list(pool.map(lambda name: run_world(args, name), names))
    squares, plains, notes = {}, {}, []
    with ProcessPoolExecutor(args.jobs) as pool:
        worlds = pool.map(measure_world, folders)
        # One process per region: its cell sizes share the tiles to download.
        real = [(squares, pool.submit(measure_square, args, name)) for name in SQUARES if args.real]
        real += [(plains, pool.submit(measure_plain, args, name)) for name in PLAINS if args.real]
        results = dict(zip(names, worlds))
        for into, job in real:
            found, made = job.result()
            into |= found
            notes += made
    check = {name: results[name] for name in CHECK}
    text = [
        f"## The check at {END_KYR} kyr\n\n{check_table(check, judged=True)}",
        f"## Beside it\n\n{beside_tables(check)}",
    ]
    if args.spread:
        spread = {name: results[name] for name in SPREAD}
        text.append("## Other cell sizes and steps\n\n"
                    f"{check_table(spread, judged=False)}\n{beside_tables(spread)}")  # fmt: skip
    if args.real:
        text.append(f"## Real land\n\n{real_tables(squares, plains, notes)}")
    return "\n".join(text)


def main() -> None:
    root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--lmcli", type=Path, default=root / "build/release/bin/lmcli")
    parser.add_argument("--config", type=Path, default=root / "configs/default.toml")
    parser.add_argument("--out", type=Path, default=root / "out/s52")
    parser.add_argument("--jobs", type=int, default=3)
    parser.add_argument("--spread", action="store_true", help="add other cell sizes and steps")
    parser.add_argument("--real", action="store_true", help="add real land")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)

    text = report(args)
    (args.out / "tables.md").write_text(text)
    print(text)


if __name__ == "__main__":
    main()
