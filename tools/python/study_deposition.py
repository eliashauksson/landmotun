"""S41's two experiments, measured with S39's numbers (study_plains.py, landform.py).

Usage: tools/.venv/bin/python -I tools/python/study_deposition.py
           [--lmcli build/release/bin/lmcli] [--rough-lmcli out/s41/lmcli-rough]
           [--config configs/default.toml] [--out out/s41] [--jobs 3]

Each case is the config run for 1 Myr in segments, as S39 runs it, with:

  (a)  g and g_sediment both 0 or both 1, at each of DTS_YR and CELLS, and at
       CELLS[0] and 1000 yr also with the terrain seeds SEEDS
  (b)  g = 0, 1000 yr, CELLS[0], and roughness on the delta surface at ROUGHNESS
       times the topset slope; the SEEDS too at CHECKED ratios, and the other
       DTS_YR at CHECKED[-1], and CELLS[1] there at 100 and 1000 yr. It needs a binary with the throwaway patch
       (docs/studies/s41-experiments.md), which reads the ratio from LM_ROUGH;
       without --rough-lmcli, (b) is left out.

A run whose erosion passes do not settle is kept as far as its last segment and
listed as refused; a rerun does not try it again. A case whose config differs
from the folder's is run anew (study_runs.py); after a change to lmcli or the
simulation, delete OUT/runs. lmcli fails a run whose rock or
water ledger does not balance, which stops the script.

Writes OUT/tables.md and a picture of the classes at the last time per group.

S41's record: it runs only on a config from before S41b, whose deltas had no
roughness (check out commit 501c2e7, or give that commit's config as --config).
With a later one its baselines would be rough, the saved runs would be replaced
and the patched binary would refuse the key, so it stops at once.
"""

from __future__ import annotations

import argparse
import re
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from typing import NamedTuple

# -I leaves the script's own folder off the path.
sys.path.insert(0, str(Path(__file__).resolve().parent))

import matplotlib  # noqa: E402

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402

from landform import RIVER_AREA_M2, basic_measures, plain_measures, rivers_of, sea_of  # noqa: E402
from study_plains import (  # noqa: E402
    CELLS,
    CLASSES,
    COLOURS,
    END_YR,
    SEA_COLOUR,
    SEEDS,
    SEGMENT_YR,
    history,
    overlay,
    percent,
    shade_map,
)
from study_runs import (  # noqa: E402
    cell,
    exported,
    replace_key,
    run_segments,
    segment_ledger,
    table,
)

DTS_YR = (100, 500, 1000, 5000)
GS = (0, 1)
ROUGHNESS = (1, 3, 10)
CHECKED = (1, 3)  # the ratios also run with other seeds
REPORT_KYR = (600, 1000)


class Case(NamedTuple):
    g: int
    dt_yr: int
    cells: int
    seed: int | None = None
    rough: int = 0

    @property
    def name(self) -> str:
        seed = "" if self.seed is None else f"-seed{self.seed}"
        rough = f"-rough{self.rough}" if self.rough else ""
        return f"g{self.g}-dt{self.dt_yr}-n{self.cells}{seed}{rough}"


def all_cases(rough: bool) -> list[Case]:
    cases = [Case(g, dt, cells) for cells in CELLS for dt in DTS_YR for g in GS]
    cases += [Case(g, 1000, CELLS[0], seed) for seed in SEEDS for g in GS]
    if rough:
        cases += [Case(0, 1000, CELLS[0], rough=ratio) for ratio in ROUGHNESS]
        cases += [Case(0, 1000, CELLS[0], seed, ratio) for ratio in CHECKED for seed in SEEDS]
        cases += [Case(0, dt, CELLS[0], rough=CHECKED[-1]) for dt in DTS_YR if dt != 1000]
        cases += [Case(0, dt, CELLS[1], rough=CHECKED[-1]) for dt in (100, 1000)]
    return cases


def wrapper_for(args, ratio: int) -> Path:
    return (args.out / f"lmcli-rough{ratio}.sh").resolve()


def write_wrappers(args) -> None:
    """Per ratio, a script that gives the patched lmcli its LM_ROUGH. Written
    before the runs start, as several of them execute one."""
    for ratio in ROUGHNESS:
        wrapper = wrapper_for(args, ratio)
        wrapper.write_text(
            f'#!/bin/sh\nLM_ROUGH={ratio} exec "{args.rough_lmcli.resolve()}" "$@"\n'
        )
        wrapper.chmod(0o755)


def run_case(args, case: Case) -> None:
    text = args.config.read_text()
    keys = {"nx": case.cells, "ny": case.cells, "dt_yr": f"{case.dt_yr}.0"}
    keys |= {"g": f"{case.g}.0", "g_sediment": f"{case.g}.0"}
    if case.seed is not None:
        keys["seed"] = case.seed
    for key, value in keys.items():
        text = replace_key(text, key, f"{value}")
    folder = args.out / "runs" / case.name
    done = [folder / "seconds.txt", folder / "refused.txt"]
    config = folder / "config.toml"
    if any(path.exists() for path in done) and config.read_text().endswith(text):
        return
    program = wrapper_for(args, case.rough) if case.rough else args.lmcli.resolve()
    started = time.monotonic()
    try:
        run_segments(program, folder, text, SEGMENT_YR, END_YR // SEGMENT_YR)
    except SystemExit as error:
        if "did not converge" not in str(error):
            raise
        (folder / "refused.txt").write_text(str(error))
        print(f"{case.name}: refused", flush=True)
        return
    # An interrupted run that was taken up again shows only the last part's time.
    done[0].write_text(f"{time.monotonic() - started:.0f}\n")


def run_totals(folder: Path, kyr: int) -> dict[str, float]:
    """From the printed ledgers up to `kyr`: rock exported, and with deposition
    the most passes any step took."""
    logs = [folder / f"t{i}.txt" for i in range(1, kyr * 1000 // SEGMENT_YR + 1)]
    pattern = r"passes per step \S+ on average, (\d+) at most"
    passes = [re.search(pattern, log.read_text()) for log in logs]
    return {
        "exported_km3": sum(exported(segment_ledger(log)) for log in logs) / 1e9,
        "most_passes": max((int(found[1]) for found in passes if found), default=np.nan),
    }


def measure(args, case: Case) -> tuple[dict[int, dict], tuple | None]:
    """Per time of REPORT_KYR that the run reached, its numbers; and the last
    time's cells and classes."""
    folder = args.out / "runs" / case.name
    found, last = {}, None
    try:
        for kyr, data, classes in history(folder, SEGMENT_YR):
            if kyr not in REPORT_KYR:
                continue
            print(f"measuring {case.name}, {kyr} kyr", flush=True)
            result = plain_measures(data, classes, CLASSES)
            total = result["all"]["river_cells"]
            shared = basic_measures(data)[0]
            found[kyr] = {
                **result["all"],
                **{name: percent(result[name]["river_cells"], total) for name in CLASSES},
                "mean": shared["mean"],
                "lake_km2": shared["lake_km2"],
                **run_totals(folder, kyr),
            }
            last = (data, classes)
    except FileNotFoundError:
        if not (folder / "refused.txt").exists():
            raise
    return found, last


# Key, heading, number format; None: already text.
COLUMNS = (
    ("straight_1km", "straight 1 km %", ".0f"),
    ("straight_1km_off", "the same off low ground %", ".0f"),
    ("crossings", "crossings per 10 km", ".2f"),
    ("largest_share", "largest river's share %", ".0f"),
    ("sinuosity", "sinuosity", ".3f"),
    ("low_km2", "low ground km2", ".0f"),
    ("river_cells", "river cells on it", ".0f"),
    ("filled", "on filled ground %", ".0f"),
    ("lake_km2", "lakes km2", ".1f"),
    ("mean", "mean height m", ".1f"),
    ("exported_km3", "exported km3", ".0f"),
    ("most_passes", "most passes", ".0f"),
    *((name, f"rivers: {name} %", None) for name in CLASSES),
)


def results_table(args, results: dict[Case, dict], kyr: int) -> str:
    head = ["case", *(heading for _, heading, _ in COLUMNS), "run s"]
    rows = []
    for case, found in results.items():
        folder = args.out / "runs" / case.name
        seconds = folder / "seconds.txt"
        run_s = seconds.read_text().strip() if seconds.exists() else "refused"
        if kyr not in found:
            rows.append([case.name, *["-"] * len(COLUMNS), run_s])
            continue
        values = [
            found[kyr][key] if form is None else cell(found[kyr][key], form)
            for key, _, form in COLUMNS
        ]
        rows.append([case.name, *values, run_s])
    return f"## {kyr} kyr\n\n{table(head, rows)}"


def plot_group(
    cases: list[Case], maps: dict[Case, tuple], title: str, columns: int, path: Path
) -> None:
    """One panel per case, in order; blank for one that did not reach the end."""
    rows = -(-len(cases) // columns)
    figure, axes = plt.subplots(
        rows, columns, figsize=(6 * columns, 6.3 * rows), layout="constrained", squeeze=False
    )
    for axis in axes.flat:
        axis.set_axis_off()
    for axis, case in zip(axes.flat, cases):
        axis.set_title(case.name)
        if case not in maps:
            continue
        data, classes = maps[case]
        shape = shade_map(axis, data, 1.0)
        for index, colour in enumerate(COLOURS):
            overlay(axis, shape, classes == index, colour, 0.75)
        overlay(axis, shape, sea_of(data[2], data[4], data[0].sea_level_m), SEA_COLOUR)
        overlay(axis, shape, rivers_of(data, RIVER_AREA_M2), "black")
    figure.suptitle(title)
    figure.savefig(path, dpi=110)
    plt.close(figure)


def main() -> None:
    root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--lmcli", type=Path, default=root / "build/release/bin/lmcli")
    parser.add_argument("--rough-lmcli", type=Path)
    parser.add_argument("--config", type=Path, default=root / "configs/default.toml")
    parser.add_argument("--out", type=Path, default=root / "out/s41")
    parser.add_argument("--jobs", type=int, default=3)
    args = parser.parse_args()
    if "\nroughness = " in args.config.read_text():
        raise SystemExit(f"{args.config} has [delta] roughness: see this script's docstring")
    (args.out / "runs").mkdir(parents=True, exist_ok=True)

    cases = all_cases(args.rough_lmcli is not None)
    if args.rough_lmcli is not None:
        write_wrappers(args)
    with ThreadPoolExecutor(args.jobs) as pool:
        list(pool.map(lambda case: run_case(args, case), cases))

    results, maps = {}, {}
    for case in cases:
        results[case], last = measure(args, case)
        if last is not None and max(results[case]) == REPORT_KYR[-1]:
            maps[case] = last
    for cells in CELLS:
        group = [Case(g, dt, cells) for dt in DTS_YR for g in GS]
        plot_group(group, maps, f"{cells} cells", len(GS), args.out / f"deposition-{cells}.png")
    group = [Case(0, 1000, CELLS[0], rough=ratio) for ratio in (0, *ROUGHNESS)]
    plot_group(group, maps, "roughness", 2, args.out / "roughness.png")

    report = "\n".join(results_table(args, results, kyr) for kyr in REPORT_KYR)
    (args.out / "tables.md").write_text(report)
    print(report)


if __name__ == "__main__":
    main()
