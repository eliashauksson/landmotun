"""Makes the worlds of the first rock trials (docs/research/rock-kinds.md, section 7).

Usage: python3 -I docs/plans/rock-trials/worlds.py GROUP... [--jobs 4]

GROUP is a test (t1, t2, t3, t4, t5), `long` (test 5 to 2 million years) or `check`
(S57's worlds, whose figures the research has).
A world lies in out/rock-trials/<case>/ as <kyr>.lmsnap; one that is there is not made again.
Each job has one core. s64-default.toml is configs/default.toml of step/s64-values, 2026-12-29.
"""

import argparse
import sys
import time
from multiprocessing import Pool
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path[:0] = [str(ROOT / "tools/python"), str(HERE)]
from study_runs import lmcli, replace_key  # noqa: E402
from weak_zones import put_zones  # noqa: E402

OUT = ROOT / "out/rock-trials"
PROGRAM = ROOT / "build/release/bin/lmcli"
BASES = {"main": ROOT / "configs/default.toml", "s64": HERE / "s64-default.toml"}
SEEDS = (1, 2, 3)
LATE = (300, 400, 500)
FLAT = {"dip_deg": 0.0, "fold_amplitude_m": 0.0}
FAR = {"soft_rock_slope": 0.7, "hard_rock_slope": 2.0}


def all_cases() -> dict[str, dict[str, tuple]]:
    """Per group: name -> (base, seed, cells, width in m, times in kyr, keys, zones' angle or None)."""
    groups = {g: {} for g in ("check", "t1", "t2", "t3", "t4", "t5", "long")}
    for s in SEEDS:
        groups["check"][f"check-s{s}"] = ("main", s, 1024, 102400.0, (500,), {}, None)
        for f in (0.5, 0.3, 0.2):
            keys = {"dip_deg": 89.0, "fold_amplitude_m": 0.0, "layer_thickness_m": 286000.0,
                    "hard_k_factor": f}  # fmt: skip
            groups["t1"][f"t1-f{f}-s{s}"] = ("main", s, 256, 51200.0, (1000, 2000, 3000, 4000), keys, None)
        for d in (0.4, 0.1):
            groups["t2"][f"t2-flat-d{d}-s{s}"] = (
                "main", s, 512, 51200.0, LATE, {**FLAT, "diffusivity_m2_per_yr": d}, None)  # fmt: skip
        for cells in (256, 512, 1024):
            for name, keys in (("flat", FLAT), ("tilt3", {})):
                # At 512 cells these are worlds of tests 2 and 5.
                same = {"flat": f"t2-flat-d0.4-s{s}", "tilt3": f"t5-main-today-s{s}"}[name]
                if name == "flat" and cells == 512:
                    keys = {**FLAT, "diffusivity_m2_per_yr": 0.4}
                groups["t3"][same if cells == 512 else f"t3-{name}-n{cells}-s{s}"] = ("main", s, cells, 51200.0, LATE, keys, None)  # fmt: skip
        for f in (0.1, 0.3):
            for angle in (None, 0, 20, 45):
                keys = {**FLAT, "layer_thickness_m": 10000.0, "hard_k_factor": f}
                groups["t4"][f"t4-f{f}-a{angle}-s{s}"] = (
                    "main", s, 512, 51200.0, (250, 500), keys, -1 if angle is None else angle)  # fmt: skip
        for base in ("main", "s64"):
            for name, keys in {
                "today": {},
                "strong": {"hard_k_factor": 0.2, **FAR},
                "strong-d0.1": {"hard_k_factor": 0.2, **FAR, "diffusivity_m2_per_yr": 0.1},
                "today-d0.1": {"diffusivity_m2_per_yr": 0.1},
            }.items():
                groups["t5"][f"t5-{base}-{name}-s{s}"] = (base, s, 512, 51200.0, LATE, keys, None)
        # Added after test 5: does the hillsides' contrast come once hard rock has had time?
        for d in (0.4, 0.1):
            for f in (0.5, 0.2):
                keys = {"hard_k_factor": f, "diffusivity_m2_per_yr": d, **(FAR if f == 0.2 else {})}
                groups["long"][f"long-f{f}-d{d}-s{s}"] = ("main", s, 512, 51200.0, (1000, 2000), keys, None)
    return groups


def make(job) -> str:
    name, (base, seed, cells, width, times, keys, zones) = job
    folder, begun = OUT / name, time.time()
    text = BASES[base].read_text()
    settings = {"seed": seed, "nx": cells, "ny": cells, "width_m": width, **keys}
    for key, value in settings.items():
        text = replace_key(text, key, str(value))
    folder.mkdir(parents=True, exist_ok=True)
    config = folder / "config.toml"
    if config.exists() and config.read_text() != text:
        return f"{name}: REFUSED, the folder holds another config"
    config.write_text(text)
    before, done = folder / "0.lmsnap", 0
    if not before.exists():
        lmcli(PROGRAM, "route", config, "--save", folder / "part.lmsnap")
        if zones is not None:
            put_zones(folder / "part.lmsnap", zones)
        (folder / "part.lmsnap").rename(before)
    for kyr in times:
        after = folder / f"{kyr}.lmsnap"
        if not after.exists():
            log = lmcli(PROGRAM, "run", config, "--from", before, "--years",
                        (kyr - done) * 1000, "--save", folder / "part.lmsnap", "--routing")  # fmt: skip
            (folder / f"{kyr}.txt").write_text(log)
            (folder / "part.lmsnap").rename(after)
        before, done = after, kyr
    return f"{name}: {time.time() - begun:.0f} s"


def pin(cores) -> None:
    import os

    os.sched_setaffinity(0, {cores.get()})


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("groups", nargs="+")
    parser.add_argument("--jobs", type=int, default=4)
    args = parser.parse_args()
    from multiprocessing import Queue

    cores = Queue()
    for core in range(args.jobs):
        cores.put(core)
    # The largest first, so that no core is left with one at the end.
    chosen = {n: c for g in args.groups for n, c in all_cases()[g].items()}
    jobs = sorted(chosen.items(), key=lambda job: -(job[1][2] ** 2) * job[1][4][-1])  # fmt: skip
    with Pool(args.jobs, pin, (cores,)) as pool:
        for line in pool.imap_unordered(make, jobs, chunksize=1):
            print(line, flush=True)


if __name__ == "__main__":
    main()
