"""S36: the model with sediment at several time steps and cell sizes.

Usage: tools/.venv/bin/python tools/python/study_sediment.py
           [--lmcli build/release/bin/lmcli] [--config configs/default.toml]
           [--out out/s36/sediment] [--jobs 3]

Each case is the config with only nx, ny, dt_yr, g and g_sediment (both the same)
changed, so landslides and rock layers are the config's. It is run as the S27
study's cases are (study_runs.py, run_segments): a segment already there
is not run again; after a change to lmcli or the simulation, delete OUT. A case
that lmcli refuses (the pass limit of deposition) is left where it stopped, with
the message in OUT/<case>/refused.txt.

To find what makes results depend on the time step, VARIANTS also runs 256 cells
at g = 0 with the shortest and the longest step and with landslides off, uniform
rock, sediment as hard as rock (k_sediment = k), and all three; and with two of
those three, naming what is left on (*-only). "layers-only" does not separate the
layers fully: sediment keeps bedrock's k, so a cover over hard rock still differs
from it.

Prints markdown tables and writes them to OUT/tables.md, with OUT/sediment.png.
The statistics of landform.py (`statistics`), and:

  land gained      cells that were sea at the start and stand above sea level now
  covered sea      sea cells now with at least COVER_M of sediment
  sediment         volume of the sediment layer over the map
  lake volume      water in the lakes, filled - ground
  Volumes since the start, from the segments' printed ledgers:
  river deposits   what rivers put down on dry land and flats (g > 0 only; lakes
                   and deltas are counted apart)
  lakes kept       river sediment, creep and slides that lakes kept
  deltas kept      what the fans kept in the sea
  slides cut       what landslides cut
  exported         rivers + diffusion + landslides + handed to rivers out - kept by deltas
                   and marshes: what left the map
  balance          (exported + sinking) in the last segment / (uplift + diffusion in) in it
"""

from __future__ import annotations

import argparse
import math
import re
import tomllib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402

from landform import COVER_M, cells_of, sea_of, statistics  # noqa: E402
from study_runs import (  # noqa: E402
    SEGMENT_YR,
    SEGMENTS,
    balance,
    cell,
    exported,
    printed_number,
    replace_key,
    run_segments,
    segment_ledger,
    table,
)

DEPOSITION = (0.0, 1.0)  # g and g_sediment
CASES = [
    (g, cells, dt)
    for g in DEPOSITION
    for cells, steps in ((256, (500, 1000, 2000, 5000)), (512, (500, 1000, 2000, 5000)),
                         (1024, (1000,)))
    for dt in steps
]  # fmt: skip


# Key, heading, number format.
MEASURES = (
    ("mean", "mean m", ".1f"),
    ("relief", "relief m", ".0f"),
    ("theta", "theta", ".3f"),
    ("s_root_a", "S*sqrt(A) m", ".1f"),
    ("density", "density 1/km", ".3f"),
    ("sea_km2", "sea km2", ".1f"),
    ("gained_km2", "land gained km2", ".1f"),
    ("covered_km2", "covered sea km2", ".1f"),
    ("lake_km2", "lake km2", ".2f"),
    ("lake_e9", "lake volume 1e9 m3", ".3f"),
    ("sediment_e9", "sediment 1e9 m3", ".2f"),
    ("river_deposits", "river deposits 1e9 m3", ".2f"),
    ("lake_kept", "lakes kept 1e9 m3", ".2f"),
    ("deltas_kept", "deltas kept 1e9 m3", ".1f"),
    ("slides_cut", "slides cut 1e9 m3", ".2f"),
    ("exported", "exported 1e9 m3", ".1f"),
    ("balance", "balance", ".3f"),
)
OVER_TIME = ("mean", "sea_km2", "gained_km2", "covered_km2", "lake_km2", "lake_e9",
             "sediment_e9", "river_deposits", "exported", "balance")  # fmt: skip


def printed_volumes(folder: Path, i: int) -> dict[str, float]:
    """A segment's ledger, and the volumes it prints beside it. The config says
    which lines must be there; only the lakes' line depends on the run."""
    config = tomllib.loads((folder / "config.toml").read_text())
    path = folder / f"t{i}.txt"
    text = path.read_text()
    values = segment_ledger(path)
    deposits = config["erosion"]["g"] > 0.0 or config["erosion"]["g_sediment"] > 0.0
    values["river_deposits"] = printed_number(
        text, r"^\s+deposition: eroded \S+ m3, deposited (\S+) m3", path) if deposits else 0.0  # fmt: skip
    slides = config["landslides"]["sediment_slope"] > 0.0
    values["slides_cut"] = printed_number(text, r"^\s+cut (\S+) m3,", path) if slides else 0.0
    lakes = re.search(r"^lakes: kept (\S+) m3 of river sediment and (\S+) m3", text, re.MULTILINE)
    values["lake_kept"] = float(lakes[1]) + float(lakes[2]) if lakes else 0.0
    return values


def analyse(folder: Path) -> list[dict[str, float]]:
    """One dict per checkpoint that is there, the start first."""
    rows = []
    total = dict.fromkeys(
        ("river_deposits", "lake_kept", "deltas_kept", "slides_cut", "exported"), 0.0
    )
    sea_at_start = None
    for i in range(SEGMENTS + 1):
        path = folder / f"t{i}.lmsnap"
        if not path.exists():
            break
        cells = cells_of(path)
        row = statistics(cells)
        snapshot, f, z, _, base, _ = cells
        cell_m2 = snapshot.dx_m**2
        sea = sea_of(z, base, snapshot.sea_level_m)
        if sea_at_start is None:
            sea_at_start = sea
        # Of two times, so for a sea that stays at 0.
        row["gained_km2"] = float((sea_at_start & (z > 0.0)).sum()) * cell_m2 / 1e6
        covered = sea & (f["sediment"] >= COVER_M)
        row["covered_km2"] = float(covered.sum()) * cell_m2 / 1e6
        row["sediment_e9"] = float(f["sediment"].sum()) * cell_m2 / 1e9
        row["lake_e9"] = float(f["lake_depth_m"].sum()) * cell_m2 / 1e9
        row["balance"] = math.nan
        if i > 0:
            v = printed_volumes(folder, i)
            v["exported"] = exported(v)
            row["balance"] = balance(v)
            for key in total:
                total[key] += v[key]
        row.update({key: value / 1e9 for key, value in total.items()})
        rows.append(row)
    return rows


def report(results: dict[tuple[float, int, int], list[dict[str, float]]]) -> str:
    names = {c: [f"{c[0]:g}", f"{c[1]}", f"{c[2]}"] for c in results}
    head = ["g", "cells", "dt yr"]
    end_kyr = SEGMENTS * SEGMENT_YR // 1000
    finished = {c: r for c, r in results.items() if len(r) == SEGMENTS + 1}
    text = [f"## At {end_kyr} kyr\n"]
    # Transposed, so that the many measures make rows.
    for g in DEPOSITION:
        cases = [c for c in finished if c[0] == g]
        rows = [[heading] + [cell(finished[c][-1][key], form) for c in cases]
                for key, heading, form in MEASURES]  # fmt: skip
        text.append(f"### g = {g:g}\n")
        text.append(table(["measure"] + [f"{c[1]}, {c[2]} yr" for c in cases], rows))
    times = [f"{i * SEGMENT_YR // 1000} kyr" for i in range(SEGMENTS + 1)]
    for key, heading, form in MEASURES:
        if key not in OVER_TIME:
            continue
        rows = [names[c] + [cell(row[key], form) for row in r] + ["-"] * (SEGMENTS + 1 - len(r))
                for c, r in results.items()]  # fmt: skip
        text.append(f"## {heading}\n")
        text.append(table(head + times, rows))
    return "\n".join(text)


def end_values(folder: Path) -> dict[str, float]:
    """The statistics at the end, or NaN for a run that stopped before it."""
    path = folder / f"t{SEGMENTS}.lmsnap"
    if not path.exists():
        return {"mean": math.nan, "s_root_a": math.nan}
    return statistics(cells_of(path))


def variant_report(out: Path) -> str:
    """Mean height and channel steepness at the end, at the two steps."""
    short, long = VARIANT_STEPS
    rows = []
    folders = {"the config": [out / case_name(0.0, VARIANT_CELLS, dt) for dt in VARIANT_STEPS]}
    folders |= {name: [out / f"{name}-dt{dt}" for dt in VARIANT_STEPS] for name in VARIANTS}
    for name, pair in folders.items():
        ends = [end_values(folder) for folder in pair]
        row = [name]
        for key in ("mean", "s_root_a"):
            a, b = (values[key] for values in ends)
            row += [cell(a, ".1f"), cell(b, ".1f"), cell(100.0 * (b - a) / a, "+.1f")]
        rows.append(row)
    head = ["variant", f"mean m, {short} yr", f"mean m, {long} yr", "change %",
            f"S*sqrt(A), {short} yr", f"S*sqrt(A), {long} yr", "change %"]  # fmt: skip
    title = f"## What the time step's effect comes from ({VARIANT_CELLS} cells, g = 0)\n"
    return title + "\n" + table(head, rows)


def plot(results: dict[tuple[float, int, int], list[dict[str, float]]], path: Path) -> None:
    """Some measures over time at dt = 1000 yr."""
    shown = ("sea_km2", "lake_km2", "sediment_e9", "exported", "mean", "balance")
    headings = {key: heading for key, heading, _ in MEASURES}
    figure, axes = plt.subplots(2, 3, figsize=(15, 8), layout="constrained")
    kyr = np.arange(SEGMENTS + 1) * SEGMENT_YR / 1000
    colours = {256: "C0", 512: "C1", 1024: "C2"}
    for (g, cells, dt), rows in results.items():
        if dt != 1000:
            continue
        for axis, key in zip(axes.flat, shown):
            axis.plot(kyr[: len(rows)], [row[key] for row in rows], color=colours[cells],
                      linestyle="-" if g == 0.0 else "--", label=f"{cells} cells, g = {g:g}")  # fmt: skip
    for axis, key in zip(axes.flat, shown):
        axis.set(title=headings[key], xlabel="kyr")
    axes.flat[0].legend()
    figure.savefig(path, dpi=110)
    plt.close(figure)


# name: the keys it changes; "k" stands for the config's [erosion] k.
VARIANTS = {
    "slides-off": {"sediment_slope": "0.0"},
    "one-rock": {"hard_fraction": "0.0"},
    "one-material": {"k_sediment": "k"},
    "all-three": {"sediment_slope": "0.0", "hard_fraction": "0.0", "k_sediment": "k"},
    "layers-only": {"sediment_slope": "0.0", "k_sediment": "k"},
    "cover-only": {"sediment_slope": "0.0", "hard_fraction": "0.0"},
    "slides-only": {"hard_fraction": "0.0", "k_sediment": "k"},
}
VARIANT_STEPS = (500, 5000)
VARIANT_CELLS = 256


def variant_config(base_text: str, changes: dict[str, str], dt_yr: int) -> str:
    text = case_config(base_text, 0.0, VARIANT_CELLS, dt_yr)
    k = tomllib.loads(text)["erosion"]["k"]
    for key, value in changes.items():
        text = replace_key(text, key, f"{k!r}" if value == "k" else value)
    return text


def case_name(g: float, cells: int, dt_yr: int) -> str:
    return f"g{g:g}-n{cells}-dt{dt_yr}"


def case_config(text: str, g: float, cells: int, dt_yr: int) -> str:
    """The config with the keys of the docstring replaced, checked by reading it back."""
    values = (("nx", f"{cells}"), ("ny", f"{cells}"), ("dt_yr", f"{dt_yr}.0"),
              ("g", f"{g!r}"), ("g_sediment", f"{g!r}"))  # fmt: skip
    for key, value in values:
        text = replace_key(text, key, value)
    read = tomllib.loads(text)
    assert (read["map"]["nx"], read["map"]["ny"], read["time"]["dt_yr"]) == (cells, cells, dt_yr)
    assert (read["erosion"]["g"], read["erosion"]["g_sediment"]) == (g, g)
    return text


def simulate(program: Path, folder: Path, text: str) -> None:
    refused = folder / "refused.txt"
    refused.unlink(missing_ok=True)
    try:
        run_segments(program, folder, text)
    except SystemExit as error:
        refused.write_text(f"{error}\n")
        print(f"{folder.name}: stopped\n{error}", flush=True)


def main() -> None:
    root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--lmcli", type=Path, default=root / "build/release/bin/lmcli")
    parser.add_argument("--config", type=Path, default=root / "configs/default.toml")
    parser.add_argument("--out", type=Path, default=root / "out/s36/sediment")
    parser.add_argument("--jobs", type=int, default=3, help="cases run side by side")
    args = parser.parse_args()

    base_text = args.config.read_text()
    runs = [(c[1], c[2], args.out / case_name(*c), case_config(base_text, *c)) for c in CASES]
    runs += [(VARIANT_CELLS, dt, args.out / f"{name}-dt{dt}", variant_config(base_text, changes, dt))
             for name, changes in VARIANTS.items() for dt in VARIANT_STEPS]  # fmt: skip
    # Smallest first, so that a mistake shows early.
    runs.sort(key=lambda run: run[0] ** 4 / run[1])
    runs = [run[2:] for run in runs]
    with ThreadPoolExecutor(args.jobs) as pool:
        list(pool.map(lambda run: simulate(args.lmcli, *run), runs))
    results = {}
    for case in CASES:
        print(f"analysing {case_name(*case)}", flush=True)
        results[case] = analyse(args.out / case_name(*case))
    text = report(results) + "\n" + variant_report(args.out)
    for folder, _ in runs:
        refused = folder / "refused.txt"
        if refused.exists():
            text += f"\n{folder.name} stopped:\n\n    {refused.read_text()}"
    (args.out / "tables.md").write_text(text)
    plot(results, args.out / "sediment.png")
    print(text)


if __name__ == "__main__":
    main()
