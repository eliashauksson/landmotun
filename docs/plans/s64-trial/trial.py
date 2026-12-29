"""S64's trial: the check's worlds for any set of values, measured by study_sea.py.

Usage: tools/.venv/bin/python -I docs/plans/s64-trial/trial.py CASES.txt [--cores 0 1 2 3]

Each line of CASES.txt: set seed cells dt_yr [program=PATH] key=value ...  ("#" starts a
comment; the file is read again whenever a core is free)
A set is run with sinking_share 0.5 and fall_m 120 unless the line says otherwise. Every job
has one core. A world is measured, its figures go to OUT/results/<name>.json, and all of its
snapshots but KEPT are deleted (5.5 GB a world). A case with figures is not run again.
"""
import argparse, json, os, sys, threading, time
from multiprocessing import Process
from pathlib import Path

ROOT = next(p for p in Path(__file__).resolve().parents if (p / "STATUS.md").exists())
sys.path.insert(0, str(ROOT / "tools/python"))
import study_sea, study_valleys
from landform import cells_of
from study_plains import classify
from study_runs import replace_key

OUT = ROOT / "out/s64"
KEPT = ("t0", "t40", "t48", "t50", "h497")


def dense(folder):
    """Part 2's share every 10 kyr from 200 to 500: all low ground, and river cells and straight
    ones by class (never drawn lakes)."""
    rows = {}
    for i in range(20, 51):
        cells = cells_of(folder / f"t{i}.lmsnap")
        reach, classes = study_valleys.river_reaches(cells), classify(cells)
        rows[i * 10] = {"all": study_valleys.straight_on(cells, reach, classes, study_valleys.NOT_DRAWN),
                        **{kind: study_valleys.straight_on(cells, reach, classes, (kind,))
                           for kind in study_valleys.NOT_DRAWN}}
    return rows


def one(core, line):
    os.sched_setaffinity(0, {core})
    name, seed, cells, dt, *keys = line.split()
    case = f"{name}-n{cells}-s{seed}" + ("" if dt == "1000" else f"-dt{dt}")
    result = OUT / "results" / f"{case}.json"
    if result.exists():
        return
    begun = time.time()
    program = ROOT / "build/release/bin/lmcli"
    if keys and keys[0].startswith("program="):
        program = ROOT / keys.pop(0).removeprefix("program=")
    text = (ROOT / "configs/default.toml").read_text()
    for key, value in {"sinking_share": "0.5", "fall_m": "120.0",
                       **dict(k.split("=") for k in keys)}.items():
        text = replace_key(text, key, value)
    base = OUT / "bases" / f"{case}.toml"
    base.parent.mkdir(exist_ok=True)
    base.write_text(text)
    args = argparse.Namespace(lmcli=program, config=base, out=OUT)
    study_valleys.WORLDS[case] = (int(cells), int(seed), int(dt))
    folder = study_sea.make_world(args, case)
    ran = time.time()
    found = study_sea.measure_sea(folder)
    found["dense"] = dense(folder)
    found["case"], found["seconds"] = line, [ran - begun, time.time() - ran]
    result.parent.mkdir(exist_ok=True)
    result.write_text(json.dumps(found, default=float))
    for file in folder.glob("*.lmsnap"):
        if file.stem not in KEPT:
            file.unlink()
    print(f"{case}: done in {time.time() - begun:.0f} s", flush=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("cases", type=Path)
    parser.add_argument("--cores", type=int, nargs="+", default=[0, 1, 2, 3])
    args = parser.parse_args()
    taken, lock = set(), threading.Lock()

    def next_line():
        """Read anew each time, so that cases can be added or taken out on the way."""
        with lock:
            for line in args.cases.read_text().splitlines():
                line = line.split("#")[0].strip()
                if line and line not in taken:
                    taken.add(line)
                    return line

    def worker(core):
        while line := next_line():
            job = Process(target=one, args=(core, line))
            job.start()
            job.join()
            if job.exitcode:
                print(f"FAILED: {line}", flush=True)

    threads = [threading.Thread(target=worker, args=(core,)) for core in args.cores]
    [t.start() for t in threads]
    [t.join() for t in threads]


main()
