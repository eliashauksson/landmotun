"""AF3: what ends the towers and mounds at river mouths, and how long the sea lasts.

Usage: tools/.venv/bin/python -I tools/python/study_coast.py
           [--before out/af3/lmcli-before] [--lmcli build/release/bin/lmcli]
           [--config configs/default.toml] [--out out/af3] [--jobs 3]
           [--only bits heaps towers sea height]

Compares two builds on the default config: BEFORE, the last one without
`[delta] kept_share` (lmcli of commit 10b8b2c), which gets the config without that key and later ones,
and LMCLI, with a share of 1 and of 0.5. BEFORE does not know the rules that the default
config has on since S57, so --config must be the default from before S57
(`git show 33a1ba7:configs/default.toml`). Every run is kept in OUT and not run again;
after a change to lmcli or the simulation, delete OUT's `walks` and `runs`.
Prints the tables and writes them to OUT/tables.md.

A walk makes its steps one `lmcli run` at a time, so that every step is looked at.
A walk of BEFORE also makes each step with LMCLI at a share of 1 from the same start.

  bits     of those pairs of steps, the ones in which LMCLI had no fan shut in, and how
           many of them have the same fields, scalars and ledger lines bit for bit
  heap     a group of touching cells that were sea at the start of a step and end it
           more than HEAP_M above it. From the edge: the least distance of its cells,
           1 for the row beside the map's edge
  tower    as in study_values.py (towers_and_relief)
  sea      cells at or below 0 m that are no lake, the map's edge too
  kept, off the edge, let go
           of all that fans and share shared out, what stayed, what fans put on outlet
           cells or had no sea left for, and what the share let go at once
  height   mean height, and the rivers' cut over uplift by drainage area, as
           study_values.py averages them, at 5 Myr
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
from pathlib import Path

import numpy as np

# -I leaves the script's own folder off the path.
sys.path.insert(0, str(Path(__file__).resolve().parent))

import accuracy_cells  # noqa: E402
import lmio  # noqa: E402
from landform import cells_of, sea_of  # noqa: E402
from study_accuracy import MYR, case_config  # noqa: E402
from study_runs import (  # noqa: E402
    SEGMENTS,
    cell,
    lmcli,
    printed_number,
    run_segments,
    segment_ledger,
    table,
)
from study_values import AVERAGED, averaged, towers_and_relief  # noqa: E402

HEAP_M = 20.0
STEP_YR = 1000
SHARES = (1.0, 0.5)
SEA_SEGMENT_YR = 50_000
SEA_SEGMENTS = 20
SEA_SHOWN = (0, 1, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20)  # segments
PARTS = ("bits", "heaps", "towers", "sea", "height")
# Keys that BEFORE does not know.
ADDED_SINCE = ("kept_share", "lake_topset_slope", "gravel_scale_m")


def as_before(config: str) -> str:
    """A config as BEFORE reads it, without the keys of ADDED_SINCE and [valley_floors] (S56)."""
    # Up to its last key, blank lines and comments between the keys included. What stands
    # before the next header stays, so that the text is that of the runs already made.
    config, found = re.subn(r"^\[valley_floors\].*\n(?:(?:[ \t]*(?:#.*)?\n)*[ \t]*[^\s#\[].*\n)*",
                            "", config, flags=re.MULTILINE)  # fmt: skip
    if found != 1:
        raise SystemExit("the config needs exactly one [valley_floors]")
    for key in ADDED_SINCE:
        config, found = re.subn(rf"^{key} = .*\n", "", config, flags=re.MULTILINE)
        if found != 1:
            raise SystemExit(f"the config needs exactly one line starting '{key} = '")
    return config


@dataclass(frozen=True)
class Build:
    """A program and the share its config gets; None for BEFORE, which knows no such key."""

    program: Path
    share: float | None

    @property
    def name(self) -> str:
        return "before" if self.share is None else f"share{self.share:g}"

    def config(self, base: str, seed: int, cells: int) -> str:
        if self.share is None:
            return case_config(as_before(base), {"seed": f"{seed}"}, cells, STEP_YR)
        return case_config(base, {"seed": f"{seed}", "kept_share": f"{self.share!r}"}, cells, STEP_YR)


@dataclass(frozen=True)
class Walk:
    """`steps` steps of 512 cells from the start of a seed's world, or from a snapshot of
    its long run."""

    build: Build
    seed: int
    steps: int
    after_yr: int = 0

    @property
    def name(self) -> str:
        return f"{self.build.name}-seed{self.seed}-from{self.after_yr // 1000}kyr-{self.steps}"


def run_folder(out: Path, build: Build, seed: int, cells: int, years: int) -> Path:
    return out / "runs" / f"{build.name}-seed{seed}-n{cells}-{years // MYR}Myr"


def long_run(out: Path, build: Build, cells: int) -> Path:
    return run_folder(out, build, 1, cells, 5 * MYR)


def touching(index: np.ndarray, nx: int) -> list[np.ndarray]:
    """The cells of `index` in groups that touch, corners too."""
    left = set(index.tolist())
    groups = []
    while left:
        group = [left.pop()]
        for c in group:  # grows while it is read
            i, j = c % nx, c // nx
            for nb in ((j + dj) * nx + i + di for dj in (-1, 0, 1) for di in (-1, 0, 1)
                       if 0 <= i + di < nx):  # fmt: skip
                if nb in left:
                    left.remove(nb)
                    group.append(nb)
        groups.append(np.array(group))
    return groups


def heaps(before: Path, after: Path) -> list[dict]:
    start, _, z_start, _, base, _ = cells_of(before)
    _, _, z, _, _, _ = cells_of(after)
    nx, ny = start.nx, start.ny
    found = []
    for group in touching(np.flatnonzero(sea_of(z_start, base) & (z > HEAP_M)), nx):
        i, j = group % nx, group // nx
        edge = np.minimum(np.minimum(i, nx - 1 - i), np.minimum(j, ny - 1 - j))
        found.append({"cells": len(group), "top_m": float(z[group].max()), "from_edge": int(edge.min())})
    return found


def ledger_lines(printed: str) -> list[str]:
    """The printed rock ledger, without the lines that came with AF3."""
    lines = printed.split("rock ledger (m3)\n")[1].split("|residual|")[0].splitlines()
    return [line for line in lines if "(share the sea lets go" not in line and "(fans shut in" not in line]


def same(a: Path, b: Path, printed_a: str, printed_b: str) -> bool:
    """Whether two snapshots and their runs' ledgers are equal but for the config text."""
    return set(lmio.snapshot_differences(a, b)) <= {"config_text"} and ledger_lines(printed_a) == ledger_lines(printed_b)


def shut_in(printed: str, where: Path) -> int:
    return int(printed_number(printed, r"\(fans shut in\s+(\d+)\)", where))


def keep_config(path: Path, config: str) -> None:
    """Writes a config beside the results made with it. Stops if another is there."""
    if path.exists() and path.read_text() != config:
        raise SystemExit(f"{path}: made with another config; delete its folder or give another --out")
    path.write_text(config)


def walk_on(folder: Path, build: Build, config: str, pair: tuple[Build, str] | None,
            start: Path, steps: int) -> list[dict]:  # fmt: skip
    """What each step did. `pair` is the build and config to make each step with too."""
    folder.mkdir(parents=True, exist_ok=True)
    path = folder / "config.toml"
    keep_config(path, config)
    if pair is not None:
        keep_config(folder / "pair.toml", pair[1])
    saved = folder / "steps.json"
    if saved.exists():
        return json.loads(saved.read_text())
    found = []
    here = start
    for n in range(1, steps + 1):
        there = folder / f"{n % 2}.lmsnap"
        printed = lmcli(build.program, "run", path, "--from", here, "--years", STEP_YR,
                        "--save", there, "--routing")  # fmt: skip
        step = {"step": n, "heaps": heaps(here, there), "towers": towers_and_relief(there)[0]}
        if build.share is not None:
            step["shut_in"] = shut_in(printed, there)
        if pair is not None:
            other = folder / "pair.lmsnap"
            printed_other = lmcli(pair[0].program, "run", folder / "pair.toml", "--from", here,
                                  "--years", STEP_YR, "--save", other, "--routing")  # fmt: skip
            step["pair"] = {
                "shut_in": shut_in(printed_other, other),
                "same": same(there, other, printed, printed_other),
                "heaps": heaps(here, other),
            }
        found.append(step)
        here = there
    saved.write_text(json.dumps(found))
    for rolling in folder.glob("*.lmsnap"):
        rolling.unlink()
    print(f"{folder.name}: done", flush=True)
    return found


class Study:
    def __init__(self, args: argparse.Namespace) -> None:
        self.out: Path = args.out
        self.jobs: int = args.jobs
        self.base: str = args.config.read_text()
        self.small: str = (args.config.parent / "check-64.toml").read_text()
        self.before = Build(args.before, None)
        self.after = {share: Build(args.lmcli, share) for share in SHARES}

    def pool(self, work, items: list) -> list:
        with ThreadPoolExecutor(self.jobs) as pool:
            return list(pool.map(work, items))

    def generated(self, build: Build, config: str, name: str) -> Path:
        start = self.out / "walks" / f"start-{name}.lmsnap"
        start.parent.mkdir(parents=True, exist_ok=True)
        text = start.with_suffix(".toml")
        keep_config(text, config)
        if not start.exists():
            lmcli(build.program, "route", text, "--save", start, "--routing")
        return start

    def walk(self, walk: Walk) -> list[dict]:
        build = walk.build
        config = build.config(self.base, walk.seed, 512)
        if walk.after_yr == 0:
            start = self.generated(build, config, f"{build.name}-seed{walk.seed}")
        else:
            start = long_run(self.out, build, 512) / f"t{walk.after_yr * SEGMENTS // (5 * MYR)}.lmsnap"
        pair = None
        if build.share is None:
            whole = self.after[1.0]
            pair = (whole, whole.config(self.base, walk.seed, 512))
        return walk_on(self.out / "walks" / walk.name, build, config, pair, start, walk.steps)

    def long_runs(self, cells_list: tuple[int, ...]) -> None:
        runs = [(build, cells) for cells in cells_list for build in (self.before, self.after[0.5])]
        self.pool(lambda r: run_segments(r[0].program, long_run(self.out, *r),
                                         r[0].config(self.base, 1, r[1]), 5 * MYR // SEGMENTS), runs)  # fmt: skip

    # The first 120 steps of seeds 1 to 6; seed 1 has the first 300 of `tower_walks`.
    def heap_walks(self) -> list[Walk]:
        return [Walk(build, seed, 120) for build in (self.before, *self.after.values()) for seed in range(1, 7)]

    def tower_walks(self) -> list[Walk]:
        return [Walk(build, 1, steps, after) for build in (self.before, self.after[0.5])
                for steps, after in ((300, 0), (150, 500_000), (150, 2_000_000))]  # fmt: skip

    def bits(self) -> str:
        bare = without_share(self.small)
        start = self.generated(self.before, bare, "check-64")
        small = walk_on(self.out / "walks" / "check-64", self.before, bare,
                        (self.after[1.0], self.small), start, 200)  # fmt: skip
        walks = [w for w in (*self.heap_walks(), *self.tower_walks()) if w.build.share is None]
        self.long_runs((512,))
        found = [("check-64", small), *zip([w.name for w in walks], self.pool(self.walk, walks))]
        rows = []
        for name, steps in found:
            pairs = [step["pair"] for step in steps]
            free = [p for p in pairs if p["shut_in"] == 0]
            rows.append([name, f"{len(pairs)}", f"{len(free)}", f"{sum(p['same'] for p in free)}",
                         f"{sum(not p['same'] for p in pairs)}"])  # fmt: skip
        return table(["walk of before", "steps", "with no fan shut in", "of them the same",
                      "different, of all"], rows)  # fmt: skip

    def heap_table(self) -> str:
        walks = self.heap_walks()
        rows = []

        def put(name: str, seed: int, steps: list[dict]) -> None:
            of_step = [(s["step"], h) for s in steps for h in s["heaps"]]
            shown = "; ".join(f"{n} kyr: {h['cells']} cells, {h['top_m']:.0f} m, {h['from_edge']}"
                              for n, h in of_step)  # fmt: skip
            fans = f"{sum(s['shut_in'] for s in steps)}" if "shut_in" in steps[0] else "-"
            rows.append([name, f"{seed}", f"{len(of_step)}", fans, shown or "none"])

        for walk, steps in zip(walks, self.pool(self.walk, walks)):
            put(walk.build.name, walk.seed, steps)
            if walk.build.share is None:
                pairs = [{"step": s["step"], **s["pair"]} for s in steps]
                put("share1 from before's starts", walk.seed, pairs)
        return table(["build", "seed", "heaps", "fans shut in",
                      "when, size, top, cells from the edge"], rows)  # fmt: skip

    def tower_table(self) -> str:
        self.long_runs((512,))
        walks = self.tower_walks()
        rows = []
        for walk, steps in zip(walks, self.pool(self.walk, walks)):
            rows.append([walk.build.name, f"{walk.after_yr // 1000}", f"{walk.steps}",
                         f"{sum(s['towers'] > 0 for s in steps)}", f"{sum(len(s['heaps']) > 0 for s in steps)}",
                         f"{max((h['top_m'] for s in steps for h in s['heaps']), default=0.0):.0f}"])  # fmt: skip
        return table(["build", "from kyr", "steps", "with a tower", "with a heap", "highest heap m"], rows)

    def sea(self) -> str:
        runs = [(self.after[share], seed, cells) for cells in (256, 512) for seed in (1, 2, 3) for share in SHARES]

        def folder(build: Build, seed: int, cells: int) -> Path:
            return run_folder(self.out, build, seed, cells, SEA_SEGMENTS * SEA_SEGMENT_YR)

        self.pool(lambda r: run_segments(r[0].program, folder(*r), r[0].config(self.base, r[1], r[2]),
                                         SEA_SEGMENT_YR, SEA_SEGMENTS), runs)  # fmt: skip
        areas, shares = [], []
        for build, seed, cells in runs:
            name = [f"{build.share:g}", f"{seed}", f"{cells}"]
            row = []
            for i in SEA_SHOWN:
                _, _, z, _, base, _ = cells_of(folder(build, seed, cells) / f"t{i}.lmsnap")
                row.append(f"{100.0 * sea_of(z, base).mean():.1f}")
            areas.append(name + row)
            kept = off = let_go = fans = 0.0
            for i in range(1, SEA_SEGMENTS + 1):
                log = folder(build, seed, cells) / f"t{i}.txt"
                text = log.read_text()
                kept += segment_ledger(log)["deltas_kept"]
                off += printed_number(text, r"\(fans off the map edge\s+(\S+)\)", log)
                let_go += printed_number(text, r"\(share the sea lets go\s+(\S+)\)", log)
                fans += shut_in(text, log)
            total = kept + off + let_go
            shares.append(name + [f"{total * 1e-9:.0f}", *(f"{100.0 * v / total:.1f}" for v in (kept, off, let_go)),
                                  f"{fans:.0f}"])  # fmt: skip
        head = ["share", "seed", "cells"]
        return (
            "Sea, % of the map, by time in kyr:\n\n"
            + table(head + [f"{i * SEA_SEGMENT_YR // 1000}" for i in SEA_SHOWN], areas)
            + "\nOver the 1 Myr:\n\n"
            + table(head + ["reached the mouths, km3", "kept %", "off the edge %", "let go %", "fans shut in"], shares)
        )

    def height(self) -> str:
        self.long_runs((256, 512))
        rows = []
        for cells in (256, 512):
            for build in (self.before, self.after[0.5]):
                half = [accuracy_cells.measure(long_run(self.out, build, cells), i) for i in AVERAGED]
                mean = averaged(half)
                rows.append([build.name, f"{cells}", f"{mean['averaged_mean']:.1f}",
                             *(cell(cut, ".3f") for cut in mean["cut_means"][1:])])  # fmt: skip
        bounds = accuracy_cells.AREA_KM2[1:]
        return table(["build", "cells", "mean m", *(f"{a:g}-{b:g} km2" for a, b in zip(bounds, bounds[1:]))], rows)


def main() -> None:
    root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--before", type=Path, default=root / "out/af3/lmcli-before")
    parser.add_argument("--lmcli", type=Path, default=root / "build/release/bin/lmcli")
    parser.add_argument("--config", type=Path, default=root / "configs/default.toml")
    parser.add_argument("--out", type=Path, default=root / "out/af3")
    parser.add_argument("--jobs", type=int, default=3, help="runs side by side")
    parser.add_argument("--only", nargs="+", choices=PARTS, default=PARTS)
    args = parser.parse_args()

    study = Study(args)
    tables = {"bits": study.bits, "heaps": study.heap_table, "towers": study.tower_table,
              "sea": study.sea, "height": study.height}  # fmt: skip
    text = "".join(f"## {part}\n\n{tables[part]()}\n" for part in PARTS if part in args.only)
    if set(args.only) == set(PARTS):
        (args.out / "tables.md").write_text(text)
    print(text)


if __name__ == "__main__":
    main()
