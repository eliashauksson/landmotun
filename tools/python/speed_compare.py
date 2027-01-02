"""Compares two builds of lmcli: that they give the same bits, and how fast each is.

usage: speed_compare.py bits   --old OLD --new NEW [--out out/speed2/bits] [--other-sums]
       speed_compare.py times  --old OLD --new NEW [--repeats 3]
       speed_compare.py worlds --old OLD

bits runs every case of bit_cases with both programs and compares what they leave:
each snapshot (all but the name of the program that wrote it, which is in
program_version and in the first line of the config text), standard output (all but
the times per stage and the "wrote" lines), standard error and the exit code. One
line a case; exits with 1 if any differs. Both programs get configs made from today's
configs/default.toml, so it cannot compare across a change of the config keys.
--other-sums is for builds that add up what they report in another order: the residuals of
the ledgers may then be anything, and every other number printed may differ by 1e-12 of
itself. The snapshots must still be the same.

times runs each case of time_cases with both programs in turn, --repeats times, and
prints the medians of the wall time, the stages, the peak memory and the page faults.
Run it on mains with nothing else running: times differ by about 10 % between runs.

worlds makes the two evolved worlds that times starts from, where they are missing
(about 25 minutes). OLD and NEW are programs kept from two commits, such as
out/speed2/main/lmcli and build/release/bin/lmcli. One lmcli runs at a time.
"""

from __future__ import annotations

import argparse
import math
import os
import re
import statistics
import subprocess
import time
from collections.abc import Callable
from dataclasses import dataclass
from pathlib import Path

import lmio
from study_runs import replace_key

ROOT = Path(__file__).resolve().parents[2]
SPEED = ROOT / "out" / "speed2"
WORLDS = SPEED / "worlds"
EVOLVED_4096 = WORLDS / "n4096-200kyr.lmsnap"
EVOLVED_1024 = WORLDS / "n1024-500kyr.lmsnap"
DT_YR = 1000
# The default from S57 until S64, as far as the code it runs: a fixed sea, nothing sinking, so
# THE FADE makes the uplift map.
FIXED_SEA = {"sinking_share": 0.0, "fall_m": 0.0}
# Without the rules on since S57 either: the default until then ran this code.
RULES_OFF = FIXED_SEA | {"g": 0.0, "g_sediment": 0.0, "gravel_scale_m": 0.0, "lake_topset_slope": 0.0,
                         "soft_rate_per_yr": 0.0, "hard_rate_per_yr": 0.0}  # fmt: skip
STAGES_HEADING = "time per stage"


def config(**values: object) -> str:
    """configs/default.toml with the values of these keys replaced."""
    text = replace_key((ROOT / "configs" / "default.toml").read_text(), "dt_yr", f"{DT_YR}.0")
    for key, value in values.items():
        text = replace_key(text, key, str(value))
    return text


def sized(cells: int) -> dict[str, object]:
    """The keys of a square map of 100 m cells."""
    return {"width_m": cells * 100.0, "nx": cells, "ny": cells}


@dataclass
class Outcome:
    code: int
    out: str
    err: str
    wall_s: float
    peak_kib: int
    faults: int


def run(program: Path, folder: Path, *args: object) -> Outcome:
    """Runs the program in FOLDER, so that relative paths in its output are the same
    for both programs."""
    out, err = folder / "stdout.txt", folder / "stderr.txt"
    with out.open("w") as to_out, err.open("w") as to_err:
        begun = time.monotonic()
        child = subprocess.Popen([program, *map(str, args)], cwd=folder, stdout=to_out, stderr=to_err)
        _, status, used = os.wait4(child.pid, 0)
        wall_s = time.monotonic() - begun
    child.returncode = os.waitstatus_to_exitcode(status)  # reaped here, not by Popen
    return Outcome(child.returncode, out.read_text(), err.read_text(), wall_s,
                   used.ru_maxrss, used.ru_minflt)  # fmt: skip


def must_run(program: Path, folder: Path, *args: object) -> Outcome:
    done = run(program, folder, *args)
    if done.code != 0:
        raise SystemExit(f"{program} {' '.join(map(str, args))} failed:\n{done.out}{done.err}")
    return done


# --- bits --------------------------------------------------------------------


@dataclass
class BitCase:
    """Commands run one after another in one folder, which holds config.toml and the
    files of `inputs`."""

    name: str
    text: str
    commands: list[list[object]]
    inputs: Callable[[Path], None] = lambda folder: None
    refusal: str = ""  # what the error text must hold; empty: every command succeeds
    reaches: str = ""  # a pattern in each command's output: that the case gets where it should

    def saves(self) -> list[str]:
        """The snapshots that the commands leave."""
        return [] if self.refusal else [str(c[c.index("--save") + 1]) for c in self.commands]


def make_world(old: Path, path: Path, cells: int, steps: int) -> None:
    """Makes the world at PATH with OLD, in the folder beside it, if it is missing."""
    if path.exists():
        return
    folder = path.with_suffix("")
    folder.mkdir(parents=True, exist_ok=True)
    (folder / "config.toml").write_text(config(**sized(cells)))
    must_run(old, folder, *step_run(steps, save="part.lmsnap"))
    (folder / "part.lmsnap").rename(path)


def step_run(steps: int, *extra: object, save: str = "end.lmsnap") -> list[object]:
    return ["run", "config.toml", *extra, "--years", steps * DT_YR, "--save", save]


def simple(name: str, steps: int, routing: bool = False, **values: object) -> BitCase:
    command = step_run(steps) + (["--routing"] if routing else [])
    return BitCase(name, config(**values), [command])


def bit_cases(old: Path, shared: Path) -> list[BitCase]:
    """The cases. SHARED holds the inputs that both programs get, made by OLD."""
    small = config(**sized(256))
    world = shared / "evolved.lmsnap"
    make_world(old, world, 256, 300)

    def evolved(folder: Path) -> None:
        (folder / "start.lmsnap").symlink_to(world)

    def ground(folder: Path) -> None:
        fields = lmio.read_snapshot(world).fields
        (fields["bedrock"] + fields["sediment"]).astype("<f8").tofile(folder / "ground.f64")

    return [
        simple("default", 20, routing=True),
        BitCase("evolved", small, [[*step_run(20, "--from", "start.lmsnap"), "--routing"]],
                evolved),  # fmt: skip
        simple("n2", 10, n=2.0),
        simple("n05", 10, n=0.5),
        simple("fixed-sea", 10, **FIXED_SEA),
        simple("rules-off", 10, **RULES_OFF),
        simple("deposition", 10, **(RULES_OFF | {"g": 1.0, "g_sediment": 1.0})),
        simple("one-rule", 10, channel_area_m2=0.0),
        simple("rivers-only", 10, diffusivity_m2_per_yr=0.0, sediment_slope=0.0),
        simple("closed", 10, west='"closed"', north='"closed"'),
        BitCase("sweeps", config(sediment_slope=0.05, soft_rock_slope=0.1, hard_rock_slope=0.3),
                [step_run(10)], reaches="settling sweeps per step [1-9]"),  # fmt: skip
        BitCase("substeps", config(diffusivity_m2_per_yr=10.0),
                [step_run(10)], reaches="substeps per step: [2-9]"),  # fmt: skip
        simple("large", 5, **sized(1024)),
        BitCase("command", config(),
                [[*step_run(10), "--command", 4000, "uplift_m_per_yr", 0.002,
                  "--command", 6000, "rain_m_per_yr", 0.5]]),  # fmt: skip
        BitCase("from-file", config(),
                [step_run(10, save="half.lmsnap"), step_run(10, "--from", "half.lmsnap")]),  # fmt: skip
        BitCase("route", small,
                [["route", "config.toml", "--save", "new.lmsnap", "--routing"],
                 ["route", "config.toml", "--heights", "ground.f64", "--save", "stepped.lmsnap",
                  "--routing"]], ground),  # fmt: skip
        BitCase("refused-passes", config(g=10.0, g_sediment=10.0, k=1.0e-2, k_sediment=1.0e-6,
                                         dt_yr=100000.0),
                [step_run(100)], refusal="passes"),  # fmt: skip
        BitCase("refused-substeps", config(diffusivity_m2_per_yr=1.0e6),
                [step_run(1)], refusal="substeps"),  # fmt: skip
    ]


def compared_output(text: str) -> list[str]:
    """Standard output without the times per stage and the lines that name files."""
    kept = []
    in_stages = False
    for line in text.splitlines():
        in_stages = line.startswith(STAGES_HEADING) or (in_stages and line.startswith(" "))
        if not in_stages and not line.startswith("wrote "):
            kept.append(line)
    return kept


def same_output(old: str, new: str, other_sums: bool) -> bool:
    """Whether two runs printed the same; with other_sums by the rule at the top."""
    a, b = compared_output(old), compared_output(new)
    if a == b or not other_sums:
        return a == b

    def same_word(x: str, y: str) -> bool:
        try:
            return x == y or math.isclose(float(x), float(y), rel_tol=1e-12)
        except ValueError:
            return False

    def same_line(x: str, y: str) -> bool:
        # A residual's own number is free, and what stands before and after it is not.
        residual = r"( *(?:\|residual\| / limit|relative residual|residual)) +\S+(.*)"
        free = re.fullmatch(residual, x), re.fullmatch(residual, y)
        if all(free):
            return free[0].groups() == free[1].groups()
        words = x.split(), y.split()
        return len(words[0]) == len(words[1]) and all(map(same_word, *words))

    return len(a) == len(b) and all(map(same_line, a, b))


def run_bit_case(case: BitCase, program: Path, folder: Path) -> list[Outcome]:
    folder.mkdir(parents=True, exist_ok=True)
    for left in folder.iterdir():
        left.unlink()
    (folder / "config.toml").write_text(case.text)
    case.inputs(folder)
    outcomes = []
    for command in case.commands:
        done = run(program, folder, *command)
        if (done.code != 0) != bool(case.refusal) or case.refusal not in done.err:
            expected = f"a refusal that says '{case.refusal}'" if case.refusal else "success"
            raise SystemExit(
                f"{case.name}: {program} exited with {done.code}, not {expected}:\n{done.out}{done.err}"
            )
        if not re.search(case.reaches, done.out):
            raise SystemExit(f"{case.name}: '{case.reaches}' is not in the output:\n{done.out}")
        outcomes.append(done)
    return outcomes


def compare_bits(old: Path, new: Path, out: Path, other_sums: bool) -> bool:
    """Runs every case and prints a line for each. True if none differs."""
    shared = out / "shared"
    shared.mkdir(parents=True, exist_ok=True)
    all_same = True
    for case in bit_cases(old, shared):
        folders = [out / case.name / "old", out / case.name / "new"]
        runs = [run_bit_case(case, p, f) for p, f in zip((old, new), folders)]
        found = []
        for i, (a, b) in enumerate(zip(*runs), start=1):
            for name, same in (("exit code", a.code == b.code), ("standard error", a.err == b.err),
                               ("standard output", same_output(a.out, b.out, other_sums))):  # fmt: skip
                if not same:
                    found.append(f"{name} of command {i}")
        for name in case.saves():
            found += [f"{n} in {name}" for n in lmio.snapshot_differences(*(f / name for f in folders))]
        print(f"{case.name:17} {'DIFFERS: ' + ', '.join(found) if found else 'same'}", flush=True)
        all_same = all_same and not found
    return all_same


# --- times -------------------------------------------------------------------


@dataclass
class TimeCase:
    name: str
    text: str
    steps: int
    start: Path | None = None


def time_cases() -> list[TimeCase]:
    large, middle = config(**sized(4096)), config(**sized(1024))
    return [
        TimeCase("new-4096", large, 5),
        TimeCase("new-4096-one", large, 1),
        TimeCase("evolved-4096", large, 5, EVOLVED_4096),
        TimeCase("evolved-1024", middle, 20, EVOLVED_1024),
        TimeCase("rules-off-1024", config(**sized(1024), **RULES_OFF), 10),
    ]


def stage_times(text: str) -> dict[str, float]:
    """The times per stage that a run prints, in its order."""
    block = text.partition(STAGES_HEADING)[2]
    return {name: float(s) for name, s in re.findall(r"^  ([a-z]+) *([\d.]+)$", block, re.MULTILINE)}


def measure(case: TimeCase, program: Path, folder: Path) -> dict[str, float]:
    """One run's figures: "wall", "peak", "faults" and the stages."""
    folder.mkdir(parents=True, exist_ok=True)
    (folder / "config.toml").write_text(case.text)
    extra = ["--from", case.start] if case.start else []
    done = must_run(program, folder, *step_run(case.steps, *extra))
    (folder / "end.lmsnap").unlink()
    return {"wall": done.wall_s, "peak": done.peak_kib / 2**20, "faults": done.faults / 1e6,
            **stage_times(done.out)}  # fmt: skip


def print_row(name: str, unit: str, old: float | None, new: float | None) -> None:
    shown = [f"{v:10.3f}" if v is not None else f"{'-':>10}" for v in (old, new)]
    ratio = f"{new / old:9.3f}" if old and new is not None else f"{'-':>9}"
    print(f"  {name:12} {unit:8} {shown[0]} {shown[1]} {ratio}")


def compare_times(old: Path, new: Path, repeats: int) -> None:
    walls: dict[str, list[float]] = {}
    cases = time_cases()
    for case in cases:
        if case.start and not case.start.exists():
            raise SystemExit(f"{case.start} is missing: make it with the command worlds")
    for case in cases:
        runs: tuple[list[dict[str, float]], list[dict[str, float]]] = ([], [])
        for _ in range(repeats):
            for program, done in zip((old, new), runs):
                done.append(measure(case, program, SPEED / "tmp"))
        # A stage that only one build prints has no value for the other.
        medians = [{name: statistics.median(r[name] for r in done) for name in done[0]}
                   for done in runs]  # fmt: skip
        walls[case.name] = [m["wall"] for m in medians]
        print(f"{case.name}: {case.steps} steps, medians of {repeats}"
              f"\n  {'':12} {'':8} {'old':>10} {'new':>10} {'new/old':>9}")  # fmt: skip
        for name in dict.fromkeys([*medians[1], *medians[0]]):
            unit = {"peak": "GiB", "faults": "million"}.get(name, "s")
            print_row(name, unit, medians[0].get(name), medians[1].get(name))
        spread = [f"{min(r['wall'] for r in done):.2f} to {max(r['wall'] for r in done):.2f}"
                  for done in runs]  # fmt: skip
        print(f"  wall, least to most: old {spread[0]} s, new {spread[1]} s", flush=True)
    print("a step of new-4096 (its run less new-4096-one's, over the steps between)")
    steps = {case.name: case.steps for case in cases}
    between = steps["new-4096"] - steps["new-4096-one"]
    print_row("step", "s", *((a - b) / between
                             for a, b in zip(walls["new-4096"], walls["new-4096-one"])))  # fmt: skip


# --- worlds ------------------------------------------------------------------


def make_worlds(old: Path) -> None:
    for path, cells, steps in ((EVOLVED_1024, 1024, 500), (EVOLVED_4096, 4096, 200)):
        make_world(old, path, cells, steps)
        print(f"{path} is there", flush=True)


def main() -> None:
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    commands = parser.add_subparsers(dest="command", required=True)
    for name in ("bits", "times", "worlds"):
        command = commands.add_parser(name)
        command.add_argument("--old", type=Path, required=True)
        if name != "worlds":
            command.add_argument("--new", type=Path, required=True)
        if name == "bits":
            command.add_argument("--out", type=Path, default=SPEED / "bits")
            command.add_argument("--other-sums", action="store_true")
        if name == "times":
            command.add_argument("--repeats", type=int, default=3)
    args = parser.parse_args()
    old = args.old.resolve()  # the programs run in other folders
    if args.command == "worlds":
        make_worlds(old)
    elif args.command == "times":
        compare_times(old, args.new.resolve(), args.repeats)
    elif not compare_bits(old, args.new.resolve(), args.out.resolve(), args.other_sums):
        raise SystemExit(1)


if __name__ == "__main__":
    main()
