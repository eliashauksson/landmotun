"""AF2, S57 and S64: the tuned values against real land, with rivers and hillsides on
separate cells.

Usage: tools/.venv/bin/python -I tools/python/study_values.py --stage a
           [--out out/af2] [--config out/af2/base.toml] [--jobs 3]
           [--lmcli build/release/bin/lmcli] [--dem out/s36/dem]

A set is a channel area, k, creep's D, hard_k_factor and a level of the slide limits
(LIMITS); k_sediment is twice k unless the set says otherwise. Its name gives them:
a50-k1.25-d0.2-h0.5-s0.8 is 50 000 m2, 1.25e-5, 0.2 m2/yr, 0.5 and the limits whose
soft rock slope is 0.8. A run is a set, a seed, cells a side, a time step and a
length. Each run's config is --config with all of these replaced; --config is a copy
of the default config from before AF2 (`git show 94551e7:configs/default.toml`), so
that the runs stay the same when the default changes. Since AF3 that file needs
`kept_share = 1.0` added under [delta] (the study's own runs had no such key, and
fans that are shut in end lower now), since S54 `lake_topset_slope = 0.0`, and
since S55 `gravel_scale_m = 0.0` under [erosion], since S56 the [valley_floors] of
configs/check-64.toml and since S62 its [sea], which stays at 0.

The stages `s57` and `s64` are the sets of S57 and S64 (docs/studies/s57-values.md and
s64-values.md). Each sets k and k_sediment, which are the default's of its time, and the
rules of M4e and M4f and their other values come from the config: `s64` is run with
`--config configs/default.toml --out out/s64/values`, `s57` with the default from before S64
(`git show 2fb7f93:configs/default.toml`, which S57's study_valleys.py needs too) and
`--out out/s57/values`. Both have three seeds at 200, 100 and 50 m cells to 2 Myr, longer
runs, and other time steps.
A run's snapshots lie 200 000 years apart or more, whole cycles of the sea. So with a sea
that moves every figure of `s64`, the means over the second half too, is of the same moment:
the end of the high sea, when rivers cut slower than while the sea falls.

Runs are made as study_accuracy.py makes them (`simulate`): in ten segments, and a
segment already there is not run again; after a change to lmcli or the simulation,
delete OUT. A run that lmcli refuses, or whose rock ledger does not close, stops the
script once the others are done.

The stages are the lists of STAGES, each written after the one before was read.
Writes OUT/tables-<stage>.md: the targets and the other measures of the stage's sets,
and the ranking of every set searched so far; for the candidates, hillshades-512.png.
The last stage, `chosen`, is the set the user chose, with other time steps, seeds and
cells and with sediment as hard as rock. The run of 25 m cells is to 2 Myr, and is
read beside runs of the same length, whose snapshots are of the same times.

THE TARGETS, in the user's order (docs/studies/af2-values.md). Each is given as the
worst of its measures over its limit, so that up to 1 is met:
  a  cut / uplift (accuracy_cells.py), the mean of a class's cells, within CUT_BAND of
     1 in every class of drainage area from 0.1 to 100 km2 with MIN_CELLS cells or
     more, and the mean height changed by at most HALVING with each halving of the
     cells. With a gravel cover (S57) the cut is also divided by what a steady river cuts
     there for each metre of uplift, 1 + g k_r / k_s, with k_r the k of the cell's rock.
     Both are averaged over the snapshots of the run's second half (AVERAGED):
     the median, and any one snapshot, follow the rock layers that happen to be at the
     surface. The tables give the median at the end beside it, and whether the mean is
     within D3_BAND too, which is D3's figure (PLAN.md)
  b  ksn inside the range of the real squares
  c  hillslope median at most P50_FACTOR, 95th percentile at most P95_FACTOR times
     the top of the real range (study_hillslopes.py)
  d  mean height and relief inside the real range
50 m cells count for a only: there are no real squares of that cell size. b, c and d are
judged at the cell sizes that were run. A set is ranked by the first target it misses,
then by how far; sets that meet all, by D. A run whose last segment's balance is outside
STEADY is marked "not steady".

Relief is without towers: a river mouth shut in beside the map's edge takes its
river's load of a whole step on one cell or two, kilometres high, until slides spread
it in the next step, so a snapshot now and then holds one. A tower is a dry cell
TOWER_M or more above the sea and above the median of its eight neighbours, with at
least that much sediment on it (accuracy_cells.py asks it of all eight, which leaves
out a pair).
`towers` counts the snapshots of the run, of SEGMENTS, that hold one.
"""

from __future__ import annotations

import argparse
import math
import re
import sys
from concurrent.futures import ProcessPoolExecutor
from dataclasses import dataclass, replace
from pathlib import Path

import numpy as np

# -I leaves the script's own folder off the path.
sys.path.insert(0, str(Path(__file__).resolve().parent))

import accuracy_cells  # noqa: E402
from compare_real_land import CELLS, plot_hillshades  # noqa: E402
from landform import cells_of, hillslopes_by_kind, hillslopes_by_surface, landform  # noqa: E402
from study_accuracy import MYR, case_config, case_name, measure, simulate_all  # noqa: E402
from study_hillslopes import (  # noqa: E402
    P50_FACTOR,
    P95_FACTOR,
    STAGES as S42_STAGES,
    real_ranges,
    rivers_on_low_ground,
    seconds,
    shares_and_medians,
)
from study_runs import SEGMENTS, cell, printed_number, table  # noqa: E402

CUT_BAND = 0.10
D3_BAND = 0.05
AVERAGED = range(SEGMENTS // 2 + 1, SEGMENTS + 1)  # segments
HALVING = 0.09  # the least by which three seeds' steady mean heights differed
STEADY = (0.97, 1.03)
TOWER_M = 500.0  # a slope of sediment at its limit has cells 120 m up at 200 m
SLOW = 3.0  # times the stage time of AF1's values at the same cells
# Sediment, soft rock and hard rock, by the soft rock's.
LIMITS = {
    "0.8": (0.6, 0.8, 1.5),
    "0.6": (0.45, 0.6, 1.0),
    "0.45": (0.35, 0.45, 0.7),
    "0.35": (0.28, 0.35, 0.57),
    "0.3": (0.25, 0.3, 0.5),
}


@dataclass(frozen=True)
class Values:
    d: float  # m2/yr
    limits: str  # a key of LIMITS
    area: int = 50  # 1000 m2
    k: float = 1.25  # 1e-5 per year
    hard: float = 0.5
    softer: float = 2.0  # k_sediment / k

    def name(self) -> str:
        sediment = "" if self.softer == 2.0 else f"-ks{self.softer:g}"
        return f"a{self.area}-k{self.k:g}-d{self.d:g}-h{self.hard:g}-s{self.limits}{sediment}"

    def keys(self) -> dict[str, str]:
        sediment, soft, hard = LIMITS[self.limits]
        return {
            "channel_area_m2": f"{self.area * 1000}.0",
            "k": f"{self.k:g}e-5",
            "k_sediment": f"{self.k * self.softer:g}e-5",
            "diffusivity_m2_per_yr": f"{self.d!r}",
            "hard_k_factor": f"{self.hard!r}",
            "sediment_slope": f"{sediment!r}",
            "soft_rock_slope": f"{soft!r}",
            "hard_rock_slope": f"{hard!r}",
        }


@dataclass(frozen=True)
class Run:
    values: Values
    seed: int = 1
    cells: int = 512
    dt_yr: int = 1000
    years: int = 2 * MYR

    @property
    def steps(self) -> int:
        return self.years // self.dt_yr

    def folder(self, out: Path) -> Path:
        return out / case_name(f"{self.values.name()}-seed{self.seed}", self.cells, self.dt_yr, self.years)

    def config(self, base: str) -> str:
        return case_config(base, {**self.values.keys(), "seed": f"{self.seed}"}, self.cells, self.dt_yr)


AF1 = Values(0.2, "0.8")  # the values of AF1's ladder: the default's from before AF2, with the rule on

STAGES: dict[str, list[Values]] = {
    "a": [Values(d, limits) for limits in ("0.8", "0.6", "0.45", "0.3") for d in (0.01, 0.036, 0.1, 0.2, 0.4)],
    # The three best of A, with larger channel areas.
    "b": [Values(0.4, limits, area) for limits in ("0.45", "0.6", "0.8") for area in (100, 200)],
    # The two best so far, each with one value changed.
    "c": [replace(best, **{key: value})
          for best in (Values(0.01, "0.3", 100), Values(0.4, "0.45"))
          for key, value in (("k", 1.0), ("k", 1.5), ("hard", 0.35), ("hard", 0.7))],
    "more": [
        # s0.3 meets c with the least creep, and misses a in the rivers of 0.1 to 0.3 km2
        # only, the class that a larger channel area changes.
        *(Values(0.01, "0.3", area) for area in (100, 200)),
        # Between a set that misses c (s0.45) and one that misses a (s0.3).
        Values(0.4, "0.35"),
        # The set that meets all, with the creep of today: what D adds there.
        Values(0.2, "0.3", 100),
        # A set that creep leads: at 50 000 m2 it misses a by 1 %.
        Values(0.4, "0.3", 100),
    ],
    # The three sets that meet every target at 2 Myr, which differ in creep alone; then
    # three that miss only c, since none of the first three kept a at 5 Myr.
    "candidates": [*(Values(d, "0.3", 100) for d in (0.01, 0.2, 0.4)),
                   *(Values(0.4, limits) for limits in ("0.45", "0.6", "0.8"))],
    # The user's choice, 2026-12-16; then with sediment as hard as rock.
    "chosen": [Values(0.4, "0.8"), Values(0.4, "0.8", softer=1.0)],
    # The user's choice, 2026-12-24.
    "s57": [Values(0.4, "0.8", k=1.5, softer=2.5)],
    # The user's choice, 2026-12-28.
    "s64": [Values(0.4, "0.8", k=1.5, softer=2.8)],
}


def runs_of(stage: str) -> list[Run]:
    if stage == "chosen":
        chosen, as_hard = STAGES[stage]
        return [
            *(Run(chosen, seed, cells, years=5 * MYR) for seed in (1, 2, 3) for cells in (256, 512, 1024)),
            *(Run(chosen, 1, cells, dt, 5 * MYR) for dt in (250, 500, 2000, 5000) for cells in (256, 512)),
            *(Run(as_hard, 1, cells, years=5 * MYR) for cells in (256, 512, 1024)),
            *(Run(chosen, 1, cells) for cells in (256, 512, 1024, 2048)),
        ]
    if stage in ("s57", "s64"):
        (chosen,) = STAGES[stage]
        return [
            *(Run(chosen, seed, cells) for seed in (1, 2, 3) for cells in (256, 512, 1024)),
            *(Run(chosen, seed, 256, years=5 * MYR) for seed in (1, 2, 3)),
            Run(chosen, 1, 512, years=5 * MYR),
            *(Run(chosen, 1, cells, dt) for dt in (500, 5000) for cells in (256, 512)),
        ]
    if stage != "candidates":
        return [Run(values, cells=cells) for values in STAGES[stage] for cells in (256, 512)]
    long = [Run(values, seed, cells, years=5 * MYR)
            for values in STAGES[stage] for seed in (1, 2, 3) for cells in (256, 512)]  # fmt: skip
    return long + [Run(values, 1, 1024, years=5 * MYR) for values in STAGES[stage]]


def log_figures(folder: Path) -> dict[str, float]:
    """What the run's output says of the hand-over, the slides and the time."""
    creep = slides = sweeps = left = 0.0
    for i in range(1, SEGMENTS + 1):
        log = folder / f"t{i}.txt"
        text = log.read_text()
        creep += printed_number(text, r"handed to them (\S+) m3 by creep", log)
        slides += printed_number(text, r"m3 by creep and (\S+) m3 by slides", log)
        sweeps = max(sweeps, printed_number(text, r"on average, (\d+) at most", log))
        found = re.search(r"the sweep limit was reached: up to (\S+)", text)
        left = max(left, float(found[1]) if found else 0.0)
    return {
        "by_slides": 100.0 * slides / (creep + slides) if creep + slides > 0.0 else math.nan,
        "sweeps": sweeps,
        "sweep_limit": left,
        "seconds": seconds(folder, (*S42_STAGES, "handover")),
    }


def towers_and_relief(path: Path) -> tuple[int, float]:
    """The tower cells, and the relief of the dry land without them."""
    snapshot, f, z, _, base, lake = cells_of(path)
    p = np.pad(z.reshape(snapshot.ny, snapshot.nx), 1, constant_values=np.nan)
    around = [np.roll(p, (dj, di), (0, 1))[1:-1, 1:-1]
              for dj in (-1, 0, 1) for di in (-1, 0, 1) if (dj, di) != (0, 0)]  # fmt: skip
    dry = ~base & ~lake
    # The few cells that can be one first: the median of every cell's neighbours is slow.
    tower = np.flatnonzero(dry & (z >= TOWER_M) & (f["sediment"] >= TOWER_M))
    if tower.size:
        beside = np.stack([a.reshape(-1)[tower] for a in around])
        tower = tower[z[tower] - np.nanmedian(beside, axis=0) >= TOWER_M]
    dry[tower] = False
    return len(tower), float(z[dry].max() - z[dry].min())


def averaged(half: list[dict]) -> dict:
    """The means over the snapshots AVERAGED of what accuracy_cells.measure gives of each."""
    return {
        "cut_means": [sum(c["cut_mean"] for c in same) / len(same)
                      for same in zip(*(m["classes"] for m in half))],
        "averaged_mean": sum(m["mean"] for m in half) / len(half),
    }  # fmt: skip


def read(run: Run, out: Path) -> dict:
    """Everything the tables say of a finished run."""
    folder = run.folder(out)
    last = folder / f"t{SEGMENTS}.lmsnap"
    at_1_myr = folder / f"t{SEGMENTS * MYR // run.years}.lmsnap"
    result = measure(folder, run.years)
    snapshots = [folder / f"t{i}.lmsnap" for i in range(1, SEGMENTS + 1)]
    shape = {path: towers_and_relief(path) for path in snapshots}
    half = [accuracy_cells.measure(folder, i) for i in AVERAGED]
    return {
        **half[-1],
        **result["end"],
        **averaged(half),
        "relief": shape[last][1],
        "towers": sum(towers > 0 for towers, _ in shape.values()),
        "balance": result["over_time"][-1]["balance"],
        "slides_cut": result["over_time"][-1]["slides_cut"],
        "at_1_myr": {**landform(at_1_myr)[0], "relief": shape[at_1_myr][1]},
        "kinds": hillslopes_by_kind(last, 1000.0 * run.values.area),
        "surfaces": hillslopes_by_surface(last),
        "rivers": rivers_on_low_ground(last),
        **log_figures(folder),
    }


def furthest_cut(values: list[float]) -> tuple[float, str]:
    """Of a value of cut / uplift for each class of drainage area, the one furthest
    from 1: how far it is, and the value with its class."""
    classes = zip(accuracy_cells.AREA_KM2, accuracy_cells.AREA_KM2[1:], values)
    return max((abs(value - 1.0), f"{value:.3f} ({low:g}-{high:g})")
               for low, high, value in classes
               if low >= 0.1 and high <= 100.0 and not math.isnan(value))  # fmt: skip


def outside(value: float, limits: tuple[float, float]) -> float:
    return max(limits[0] / value, value / limits[1])


def halvings(sizes: dict[int, dict]) -> list[float]:
    """The averaged mean height's change with each halving of the cells, coarse to fine."""
    means = [sizes[cells]["averaged_mean"] for cells in sorted(sizes)]
    return [fine / coarse - 1.0 for coarse, fine in zip(means, means[1:])]


def targets(sizes: dict[int, dict], real: dict[int, dict]) -> dict[str, float]:
    """One set's results at one seed, by cells a side, against the targets."""
    compared = [(sizes[cells], real[cells]) for cells in CELLS if cells in sizes]
    return {
        "a": max([furthest_cut(r["cut_means"])[0] / CUT_BAND for r in sizes.values()]
                 + [abs(change) / HALVING for change in halvings(sizes)]),
        "b": max(outside(r["ksn"], land["ksn"]) for r, land in compared),
        "c": max(max(r["hill_p50"] / (P50_FACTOR * land["hill_p50"][1]),
                     r["hill_p95"] / (P95_FACTOR * land["hill_p95"][1])) for r, land in compared),
        "d": max(outside(r[key], land[key]) for r, land in compared for key in ("mean", "relief")),
    }  # fmt: skip


def rank(values: Values, over: dict[str, float]) -> tuple[int, float]:
    """Sorts the best set first."""
    for place, target in enumerate("abcd"):
        if over[target] > 1.0:
            return -place, over[target]
    return -4, values.d


def by_set(results: dict[Run, dict]) -> dict[Run, dict[int, dict]]:
    """The results of one set, seed, step and length, by cells a side."""
    groups: dict[Run, dict[int, dict]] = {}
    for run, result in results.items():
        groups.setdefault(replace(run, cells=0), {})[run.cells] = result
    return groups


def set_name(run: Run) -> str:
    return (run.values.name() + ("" if run.seed == 1 else f", seed {run.seed}")
            + ("" if run.dt_yr == 1000 else f", {run.dt_yr} yr steps") + f", {run.years // MYR} Myr")  # fmt: skip


def target_rows(results: dict[Run, dict], real: dict[int, dict]) -> list[list[str]]:
    """The best first."""
    judged = [(run, sizes, targets(sizes, real)) for run, sizes in by_set(results).items()]
    judged.sort(key=lambda j: rank(j[0].values, j[2]))
    rows = []
    for run, sizes, over in judged:
        cuts = [furthest_cut(sizes[c]["cut_means"]) for c in sorted(sizes)]
        missed = [t for t in "abcd" if over[t] > 1.0]
        unsteady = [f"{c}" for c, r in sorted(sizes.items())
                    if not STEADY[0] <= r["balance"] <= STEADY[1]]  # fmt: skip
        rows.append([
            set_name(run),
            *(f"{over[t]:.2f}" for t in "abcd"),
            "met" if not missed else "misses " + ", ".join(missed),
            " / ".join(f"{100.0 * change:+.1f}" for change in halvings(sizes)),
            "; ".join(value for _, value in cuts),
            "yes" if all(off <= D3_BAND for off, _ in cuts) else "no",
            "; ".join(furthest_cut([k["cut"] for k in sizes[c]["classes"]])[1] for c in sorted(sizes)),
            "not steady: " + ", ".join(unsteady) if unsteady else "",
        ])  # fmt: skip
    return rows


TARGET_HEAD = ["set", "a", "b", "c", "d", "targets", "mean height, % a halving",
               "mean cut / uplift furthest from 1 (km2), coarse to fine", "within 5 %",
               "median at the end, the same", "balance"]  # fmt: skip


def measure_row(run: Run, r: dict, af1_seconds: float) -> list[str]:
    def both(key: str, form: str) -> str:
        return f"{cell(r[key], form)} ({cell(r['at_1_myr'][key], form)})"

    notes = []
    if r["sweep_limit"] > 0.0:
        notes.append(f"sweep limit reached, {r['sweep_limit']:g} m left")
    if r["seconds"] > SLOW * af1_seconds:
        notes.append("slow")
    return [
        set_name(run), f"{run.cells}", both("mean", ".0f"), both("relief", ".0f"),
        both("ksn", ".1f"), both("hill_p50", ".3f"), both("hill_p95", ".3f"),
        cell(r["slope_p50"], ".3f"),
        cell(r["channel_part"], ".0f") + " / " + cell(r["hillside_part"], ".0f"),
        cell(100.0 * r["river_share"], ".0f"),
        *shares_and_medians(r["kinds"]), *shares_and_medians(r["surfaces"]),
        cell(r["density"], ".2f"), cell(r["by_slides"], ".0f"), cell(r["slides_cut"], ".0f"),
        f"{r['sweeps']:.0f}", f"{r['towers']}", *r["rivers"], cell(r["balance"], ".3f"), f"{r['seconds']:.0f}",
        ", ".join(notes),
    ]  # fmt: skip


MEASURE_HEAD = ["set", "cells", "mean m", "relief m", "ksn", "hill median", "hill p95",
                "all slopes median", "channel / hillside part m", "river cells % of dry",
                "hill share % hillside/river", "hill median hillside/river",
                "hill share % sed/soft/hard", "hill median sed/soft/hard", "density 1/km",
                "handed over by slides %", "slides cut 1e9 m3", "most sweeps", "towers",
                "straight %", "crossings /10 km", "largest river %", "balance", "stage time s", "marks"]  # fmt: skip


def class_rows(results: dict[Run, dict]) -> list[list[str]]:
    """Each run's averaged mean height, against the same run of the stage's first set
    with seed 1 and 1000 yr steps, and its averaged cut / uplift by drainage area."""
    rows = []
    for run, r in results.items():
        usual = results.get(replace(run, values=next(iter(results)).values, seed=1, dt_yr=1000))
        change = 100.0 * (r["averaged_mean"] / usual["averaged_mean"] - 1.0) if usual else math.nan
        rows.append([set_name(run), f"{run.cells}", f"{r['averaged_mean']:.1f}", cell(change, "+.1f"),
                     *(cell(value, ".3f") for value in r["cut_means"][1:])])  # fmt: skip
    return rows


CLASS_HEAD = ["set", "cells", "mean m, averaged", "against the first set, %",
              *(f"{low:g}-{high:g} km2" for low, high in
                zip(accuracy_cells.AREA_KM2[1:], accuracy_cells.AREA_KM2[2:]))]  # fmt: skip


def report(stage: str, results: dict[Run, dict], searched: dict[Run, dict], real) -> str:
    text = [f"# Stage {stage}\n"]
    for cells in sorted(CELLS):
        ranges = ", ".join(f"{k} {low:.3f} to {high:.3f}" for k, (low, high) in real[cells].items())
        text.append(f"Real squares at {cells} cells: {ranges}.\n")
    text.append("## The targets, the best set first\n")
    text.append(table(TARGET_HEAD, target_rows(results, real)))
    text.append("## Measures at the end (and at 1 Myr)\n")
    at_af1 = {run.cells: r["seconds"] / run.steps
              for run, r in searched.items() if run.values == AF1}  # fmt: skip
    text.append(table(MEASURE_HEAD, [
        measure_row(run, r, at_af1.get(run.cells, math.inf) * run.steps)
        for run, r in results.items()
    ]))  # fmt: skip
    text.append("## Over the run's second half\n")
    text.append(table(CLASS_HEAD, class_rows(results)))
    text.append("## Every set searched so far\n")
    text.append(table(TARGET_HEAD, target_rows(searched, real)))
    return "\n".join(text)


def plot_candidates(root: Path, out: Path) -> None:
    last = f"t{SEGMENTS}.lmsnap"
    maps = {
        "default, rule off": root / "out/accuracy" / case_name("default", 512, 1000, 5 * MYR) / last,
        "default's values, rule on": root / "out/af1" / case_name("channels", 512, 1000, 5 * MYR) / last,
    }
    for values in STAGES["candidates"]:
        maps[values.name()] = Run(values, years=5 * MYR).folder(out) / last
    plot_hillshades(maps, out / "hillshades-512.png")


def main() -> None:
    root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--stage", choices=STAGES, required=True)
    parser.add_argument("--lmcli", type=Path, default=root / "build/release/bin/lmcli")
    parser.add_argument("--config", type=Path, default=root / "out/af2/base.toml")
    parser.add_argument("--dem", type=Path, default=root / "out/s36/dem")
    parser.add_argument("--out", type=Path, default=root / "out/af2")
    parser.add_argument("--jobs", type=int, default=3, help="runs side by side")
    args = parser.parse_args()

    base = args.config.read_text()
    runs = runs_of(args.stage)
    # The cheapest first, so that a mistake shows early.
    by_cost = sorted(runs, key=lambda run: run.cells**2 * run.steps)
    simulate_all(args.lmcli, [(run.folder(args.out), run.config(base), run.years) for run in by_cost],
                 args.jobs)  # fmt: skip
    stopped = [run.folder(args.out).name for run in runs
               if (run.folder(args.out) / "refused.txt").exists()]  # fmt: skip
    if stopped:
        raise SystemExit(f"stopped, see refused.txt: {', '.join(stopped)}")

    real = {cells: real_ranges(args, cells) for cells in CELLS}
    search = [run for stage in ("a", "b", "c", "more") for run in runs_of(stage)]
    finished = [run for run in search if (run.folder(args.out) / f"t{SEGMENTS}.lmsnap").exists()]
    wanted = list(dict.fromkeys(runs + finished))
    with ProcessPoolExecutor(args.jobs) as pool:
        everything = dict(zip(wanted, pool.map(read, wanted, [args.out] * len(wanted))))
    text = report(args.stage, {run: everything[run] for run in runs},
                  {run: everything[run] for run in finished}, real)  # fmt: skip
    (args.out / f"tables-{args.stage}.md").write_text(text)
    print(text)
    if args.stage == "candidates":
        plot_candidates(root, args.out)


if __name__ == "__main__":
    main()
