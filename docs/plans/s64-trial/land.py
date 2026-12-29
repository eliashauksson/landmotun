"""S64's trial: AF2's targets for a set of values on new worlds (ground that sinks, a sea that
moves), as study_values.py --stage s57 measures them: 51.2 km, 2 Myr, steps of 1000 yr.

Usage: tools/.venv/bin/python -I docs/plans/s64-trial/land.py NAME K_SEDIMENT SOFT HARD [--cores 0 1 2 3]
           [--cells 256 512] [--seeds 1 2 3] [--fixed]
--fixed: the same values where nothing sinks and the sea stays. The limits are those that
S57's study gives for the real squares.
"""
import argparse, multiprocessing, os, sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path
ROOT = next(p for p in Path(__file__).resolve().parents if (p / "STATUS.md").exists())
sys.path.insert(0, str(ROOT / "tools/python"))
from study_accuracy import simulate
from study_runs import replace_key
from study_values import Run, Values, furthest_cut, halvings, read

LIMITS = {256: "ksn 29.7..48.1  hill <= 0.303  mean 251..1047  relief 641..2739",
          512: "ksn 32.4..45.0  hill <= 0.416  mean 251..1048  relief 653..2771"}


def pin(free):
    os.sched_setaffinity(0, {free.get()})


def one(job):
    run, out, base = job
    simulate(ROOT / "build/release/bin/lmcli", run.folder(out), run.config(base), run.years)
    return read(run, out)


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("name"); p.add_argument("ks", type=float); p.add_argument("soft"); p.add_argument("hard")
    p.add_argument("--cores", type=int, nargs="+", default=[0, 1, 2, 3]); p.add_argument("--fixed", action="store_true")
    p.add_argument("--cells", type=int, nargs="+", default=[256, 512]); p.add_argument("--seeds", type=int, nargs="+", default=[1, 2, 3])
    a = p.parse_args()
    base = (ROOT / "configs/default.toml").read_text()
    for key, value in (("soft_rate_per_yr", a.soft), ("hard_rate_per_yr", a.hard),
                       ("sinking_share", "0.0" if a.fixed else "0.5"), ("fall_m", "0.0" if a.fixed else "120.0")):
        base = replace_key(base, key, value)
    runs = [Run(Values(0.4, "0.8", k=1.5, softer=a.ks / 1.5), s, c) for c in sorted(a.cells, reverse=True) for s in a.seeds]
    out = ROOT / "out/s64/land" / a.name
    free = multiprocessing.Queue()
    for core in a.cores:
        free.put(core)
    with ProcessPoolExecutor(len(a.cores), initializer=pin, initargs=(free,)) as pool:
        got = dict(zip(runs, pool.map(one, [(r, out, base) for r in runs])))
    for c in a.cells:
        print(f"{c} cells: {LIMITS.get(c, 'no real squares')}")
        for s in a.seeds:
            r = got[next(x for x in runs if x.cells == c and x.seed == s)]
            print(f"  seed {s}: a {furthest_cut(r['cut_means'])[1]:20} ksn {r['ksn']:.1f}  hill {r['hill_p50']:.3f}  mean {r['mean']:.0f}  relief {r['relief']:.0f}  towers {r['towers']}  balance {r['balance']:.3f}")
    for s in a.seeds:
        sizes = {x.cells: got[x] for x in runs if x.seed == s}
        print(f"  seed {s}: mean height a halving {[f'{100 * h:+.1f} %' for h in halvings(sizes)]} (at most 9)")
