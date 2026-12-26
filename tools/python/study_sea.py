"""S60: M4f's check on its worlds, with pass or fail, and their coasts beside a real one.

Usage: tools/.venv/bin/python -I tools/python/study_sea.py
           [--lmcli build/release/bin/lmcli] [--config configs/default.toml]
           [--out out/s60] [--jobs 2] [--spread]
       tools/.venv/bin/python -I tools/python/study_sea.py --snapshots FILE...

The worlds are those of study_valleys.py, made by it in OUT/runs (its header says how, and
when to delete them): 5 GB each. High sea is read at HIGH_KYR, 7 kyr after the sea has
stopped rising, as M4f's sea level will have it. The worlds have a snapshot every 10 kyr,
so each of those moments is a side run from the snapshot 7 kyr before it, saved as
h<kyr>.lmsnap; the world itself goes on from its own snapshot.

  1  the sea lasts  at each later high sea the sea has 80 to 120 % of the share of the map
                    that it has at the first
  2  M4e's check    the four parts of study_valleys.py
  3  the ledger     every run's residual is within its rounding limit. A run over it fails
                    in lmcli and stops this command, without tables: that is the part's
                    "fail", and the row says how close the others came. That check_step.py
                    matches is the other half of this part; ctest runs it

Beside it, neither pass nor fail: the coast, the rivers and the valleys at the last high sea
beside the MARLBOROUGH Sounds in New Zealand at the same cell size (its tiles are downloaded
to OUT/dem, never committed); and the sea at every high and low sea, with the lowest ground,
the land under deep sediment and M4e's parts at the last low sea.

--spread adds study_valleys.py's worlds with other cell sizes and steps.

--snapshots measures only the files given, which `lmcli` saved with --routing. It runs and
writes nothing.

Writes OUT/tables.md. The measures are defined in landform.py, landform_valleys.py and
landform_coast.py, but for those of the ground, which stand here (ground_measures).
"""

from __future__ import annotations

import argparse
import math
import os
import sys
from concurrent.futures import ProcessPoolExecutor, ThreadPoolExecutor
from pathlib import Path

# -I leaves the script's own folder off the path.
sys.path.insert(0, str(Path(__file__).resolve().parent))

from compare_real_land import route_region  # noqa: E402
from landform import cells_of, sea_of  # noqa: E402
from landform_coast import coast_measures, pond_measures, sea_share  # noqa: E402
from landform_valleys import WIDTH_RISES_M, braiding_shares, valley_widths  # noqa: E402
from study_plains import classify, measure_real, measure_rows  # noqa: E402
from study_runs import cell, printed_number, replace_key, run_on, table  # noqa: E402
from study_valleys import (  # noqa: E402
    CHECK,
    NOT_DRAWN,
    SEGMENT_YR,
    SPREAD,
    WIDTH_M,
    WORLDS,
    check_rows,
    checked_floors,
    judged_table,
    measure_world,
    river_reaches,
    run_world,
    straight_on,
    valley_measures,
    verdict,
)

SINCE_RISE_KYR = 7
HIGH_KYR = (97, 197, 297, 397, 497)
LOW_KYR = (80, 180, 280, 380, 480)
SEA_ASKED = (80.0, 120.0)
DEEP_SEDIMENT_M = 10.0
# heading, latitude and longitude of the centre
MARLBOROUGH = ("Marlborough Sounds", -41.30, 174.00)
# Rows of the tables: key, heading, format.
BESIDE = (
    ("sea_pct", "sea, %", ".1f"),
    ("crook", "crook", ".2f"),
    ("arms", "arms of the sea of 5 km or longer", ".0f"),
    ("longest_arm_km", "longest arm, km", ".1f"),
    ("ponds", "ponds of at most 1 km2 near the sea for every 100 km of coast", ".1f"),
    ("drawn_ponds", "those with 0.5 m of water or more", ".1f"),
    ("islands", "islands of at most 1 km2 for every 100 km of coast", ".1f"),
    ("ground_room", "river cells from 10 km2 with slope and room to braid on the ground, %", ".1f"),
    ("crossings", "crossings per 10 km of low ground", ".2f"),
)
GROUND = (
    ("lowest_m", "lowest ground, m", ".0f"),
    ("deep_pct", "land with more than 10 m of sediment, % of the map", ".1f"),
)


def high_sea_run(program: Path, folder: Path, kyr: int, dt_yr: int) -> None:
    """Leaves FOLDER with h<kyr>.lmsnap, SINCE_RISE_KYR after a snapshot of the world there
    or as many whole steps as fit into that, and with what the run printed."""
    start = f"t{(kyr - SINCE_RISE_KYR) * 1000 // SEGMENT_YR}"
    years = SINCE_RISE_KYR * 1000 // dt_yr * dt_yr
    run_on(program, folder, start, years, f"h{kyr}", f"high sea at {kyr} kyr")


def make_world(args, name: str) -> Path:
    folder = run_world(args, name)
    for kyr in HIGH_KYR:
        high_sea_run(args.lmcli, folder, kyr, WORLDS[name][2])
    return folder


def later_shares(shares: list[float]) -> list[float]:
    """Each later sea share in % of the first; NaN if there is no sea at the first."""
    first, *later = shares
    return [100.0 * share / first if first > 0.0 else math.nan for share in later]


def sea_verdict(shares: list[list[float]]) -> str:
    """Part 1, from the sea shares of each world at HIGH_KYR."""
    return verdict([share for world in shares for share in later_shares(world)], *SEA_ASKED)


def ledger_ratio(folder: Path) -> float:
    """The largest |residual| / limit of the world's runs."""
    logs = [*folder.glob("t*.txt"), *folder.glob("h*.txt")]
    return max(printed_number(log.read_text(), r"^\s+\|residual\| / limit\s+(\S+)$", log)
               for log in logs)  # fmt: skip


def ledger_verdict(ratios: list[float]) -> str:
    return verdict(ratios, 0.0, 1.0)


def beside_measures(cells) -> dict:
    """What is set beside Marlborough."""
    return {
        **coast_measures(cells),
        **pond_measures(cells),
        "ground_room": braiding_shares(cells)["ground_room"],
        "crossings": measure_real(cells)["crossings"],
        "widths": valley_widths(cells),
    }


def ground_measures(cells) -> dict[str, float]:
    snapshot, f, z, _, base, lake = cells
    deep = ~sea_of(z, base, snapshot.sea_level_m) & ~lake & (f["sediment"] > DEEP_SEDIMENT_M)
    return {"lowest_m": float(z.min()), "deep_pct": 100.0 * float(deep.mean())}


def one_time_parts(cells) -> list[str]:
    """The figures of M4e's parts 1, 2 and 4 on one snapshot, part 2 at that time alone."""
    valleys = valley_measures(cells)
    # Part 2 does not ask what the ground has been.
    straight = straight_on(cells, river_reaches(cells), classify(cells), NOT_DRAWN)[2]
    return [checked_floors(valleys)[1], cell(straight, ".1f"),
            cell(valleys["braiding"]["gravel"], ".2f")]  # fmt: skip


def measure_sea(folder: Path) -> dict:
    """A world's measures: study_valleys.py's, and those of high and low sea."""
    result = {"valleys": measure_world(folder), "ledger": ledger_ratio(folder), "sea": {}}
    for kyr in LOW_KYR:
        cells = cells_of(folder / f"t{kyr * 1000 // SEGMENT_YR}.lmsnap")
        result["sea"][kyr] = sea_share(cells)
    # Of the last low sea, and then of the last high one.
    result["low"] = ground_measures(cells)
    result["low_parts"] = one_time_parts(cells)
    for kyr in HIGH_KYR:
        cells = cells_of(folder / f"h{kyr}.lmsnap")
        result["sea"][kyr] = sea_share(cells)
    result["high"] = ground_measures(cells)
    result["beside"] = beside_measures(cells)
    print(f"measured the sea of {folder.name}", flush=True)
    return result


def measure_marlborough(args, sizes: list[int]) -> tuple[dict[int, dict], list[str]]:
    """Marlborough's measures at each number of cells a side, and how it was made."""
    _, latitude, longitude = MARLBOROUGH
    config = args.out / "marlborough.toml"
    config.write_text(replace_key(args.config.read_text(), "width_m", f"{WIDTH_M}"))
    args = argparse.Namespace(**vars(args) | {"config": config})
    notes: list[str] = []
    found = {
        cells: beside_measures(cells_of(
            route_region(args, "marlborough", latitude, longitude, cells, notes)[0]))
        for cells in sizes
    }  # fmt: skip
    print(f"measured {MARLBOROUGH[0]}", flush=True)
    return found, notes


def measure_file(path: Path) -> dict:
    cells = cells_of(path)
    return {"beside": beside_measures(cells), "ground": ground_measures(cells),
            "parts": one_time_parts(cells)}  # fmt: skip


def check_table(results: dict[str, dict], judged: bool) -> str:
    each = list(results.values())
    shares = [[r["sea"][kyr] for kyr in HIGH_KYR] for r in each]
    later = [later_shares(world) for world in shares]
    ratios = [r["ledger"] for r in each]
    low, high = SEA_ASKED
    rows = [
        (f"1. The sea at {HIGH_KYR[1]} to {HIGH_KYR[-1]} kyr, % of that at {HIGH_KYR[0]} kyr",
         f"{low:g} to {high:g}, each",
         [f"{cell(min(world), '.1f')} to {cell(max(world), '.1f')}" for world in later],
         sea_verdict(shares)),
        *((f"2. M4e's part {part}", *rest)
          for part, *rest in check_rows({name: r["valleys"] for name, r in results.items()})),
        ("3. The ledger's largest residual, share of its limit", "at most 1, each",
         [cell(ratio, ".3f") for ratio in ratios], ledger_verdict(ratios)),
    ]  # fmt: skip
    return judged_table(results, rows, judged)


def beside_table(columns: dict[str, dict]) -> str:
    each = list(columns.values())
    rows = measure_rows(each, BESIDE)
    for up in WIDTH_RISES_M:
        rows.append([f"valley width {up} m above the river, m (open, %)"]
                    + [f"{cell(median, '.0f')} ({cell(share, '.0f')})"
                       for median, share in (r["widths"][up] for r in each)])  # fmt: skip
    return table(["measure", *columns], rows)


def beside_marlborough(results: dict[str, dict], marlborough: dict[int, dict], size: int) -> str:
    """The worlds with `size` cells a side beside Marlborough at the same size."""
    columns = {name: r["beside"] for name, r in results.items() if WORLDS[name][0] == size}
    return beside_table(columns | {MARLBOROUGH[0]: marlborough[size]})


def parts_rows(parts: list[list[str]], when: str) -> list[list[str]]:
    """The rows of one_time_parts, a column per map."""
    names = ("floors of 100 m or more", "straight reaches at that time alone",
             "slope, room and gravel to braid")  # fmt: skip
    return [[f"M4e's part {part}{when}, {name}, %", *values]
            for part, name, values in zip((1, 2, 4), names, zip(*parts))]  # fmt: skip


def also_table(results: dict[str, dict]) -> str:
    each = list(results.values())
    low, high = LOW_KYR[-1], HIGH_KYR[-1]
    rows = [[f"sea at {kyr} kyr ({name} sea), %", *(cell(r["sea"][kyr], ".1f") for r in each)]
            for name, times in (("high", HIGH_KYR), ("low", LOW_KYR)) for kyr in times]  # fmt: skip
    for kyr, key in ((low, "low"), (high, "high")):
        rows += [[f"{heading}, at {kyr} kyr", *values]
                 for heading, *values in measure_rows([r[key] for r in each], GROUND)]  # fmt: skip
    rows += parts_rows([r["low_parts"] for r in each], f" at {low} kyr")
    return table(["measure", *results], rows)


def spread_text(every: dict[str, dict], marlborough: dict[int, dict]) -> str:
    """SPREAD's worlds, and all worlds beside Marlborough at each cell size."""
    results = {name: every[name] for name in SPREAD}
    text = [
        "## Other cell sizes and steps\n",
        "With steps of 5000 yr high sea is read 2 kyr earlier.\n",
        check_table(results, judged=False),
        also_table(results),
    ]
    for size in sorted({WORLDS[name][0] for name in results}):
        text.append(f"### Beside {MARLBOROUGH[0]}, {WIDTH_M / size:g} m cells\n\n"
                    + beside_marlborough(every, marlborough, size))  # fmt: skip
    return "\n".join(text)


def report(args) -> str:
    names = [*CHECK, *(SPREAD if args.spread else ())]
    # The longest first, so that it does not go on alone at the end.
    names.sort(key=lambda name: -WORLDS[name][0])
    sizes = sorted({WORLDS[name][0] for name in names})
    with ThreadPoolExecutor(args.jobs) as pool:
        folders = list(pool.map(lambda name: make_world(args, name), names))
    with ProcessPoolExecutor(args.jobs) as pool:
        job = pool.submit(measure_marlborough, args, sizes)
        results = dict(zip(names, pool.map(measure_sea, folders)))
        marlborough, notes = job.result()
    check = {name: results[name] for name in CHECK}
    size = next(iter(CHECK.values()))[0]
    beside = beside_marlborough(check, marlborough, size)
    text = [
        f"## The check\n\n{check_table(check, judged=True)}",
        "That check_step.py matches, the rest of part 3, is run by ctest.\n",
        f"## Beside {MARLBOROUGH[0]}, at {HIGH_KYR[-1]} kyr\n\n{beside}",
        "How it was made:\n\n" + "".join(f"- {note}\n" for note in notes),
        f"## Also reported\n\n{also_table(check)}",
    ]
    if args.spread:
        text.append(spread_text(results, marlborough))
    return "\n".join(text)


def column_names(files: list[Path]) -> list[str]:
    """Each file's path without the folders that all of them share and without .lmsnap."""
    paths = [file.absolute() for file in files]
    shared = os.path.commonpath([path.parent for path in paths])
    return [str(path.relative_to(shared)).removesuffix(".lmsnap") for path in paths]


def snapshots_report(files: list[Path], jobs: int) -> str:
    with ProcessPoolExecutor(jobs) as pool:
        results = dict(zip(column_names(files), pool.map(measure_file, files)))
    each = list(results.values())
    rows = measure_rows([r["ground"] for r in each], GROUND)
    rows += parts_rows([r["parts"] for r in each], "")
    return (beside_table({name: r["beside"] for name, r in results.items()}) + "\n"
            + table(["measure", *results], rows))  # fmt: skip


def main() -> None:
    root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--lmcli", type=Path, default=root / "build/release/bin/lmcli")
    parser.add_argument("--config", type=Path, default=root / "configs/default.toml")
    parser.add_argument("--out", type=Path, default=root / "out/s60")
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--spread", action="store_true", help="add other cell sizes and steps")
    parser.add_argument("--snapshots", type=Path, nargs="+", metavar="FILE",
                        help="measure only these files")  # fmt: skip
    args = parser.parse_args()
    if args.snapshots:
        print(snapshots_report(args.snapshots, args.jobs))
        return
    args.out.mkdir(parents=True, exist_ok=True)

    text = report(args)
    (args.out / "tables.md").write_text(text)
    print(text)


if __name__ == "__main__":
    main()
