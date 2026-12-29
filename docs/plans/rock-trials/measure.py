"""Measures the worlds that worlds.py made and prints one line per world and time.

Usage: python3 -I docs/plans/rock-trials/measure.py [NAME-START...] [--kyr 500]

Ratios are hard over soft rock at the ground's surface. Hillsides are those of landform.py
(under 1 km2, not low ground) with under 1 m of sediment. Rivers are dry cells that fall to
their receiver; steepness is slope * sqrt(area). r1_10 and r10_100 (km2 drained) leave low ground
out, as the research's table does, which `check` gives again; r1_30_risen is every river cell on
ground that rises at the full rate. `var` is the share of the variance of hillside
slope, or of the logarithm of steepness, that the kind of rock explains (between-group over total). `chance` is
the 95th percentile of the hillside ratio and var over SHIFTS sideways shifts of the rock map.
Writes OUT/measures.json.
"""

import argparse
import json
import math
import sys
from multiprocessing import Pool
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path[:0] = [str(ROOT / "tools/python"), str(HERE)]
import numpy as np  # noqa: E402

from landform import HILL_AREA_M2, cells_of, hillslopes, low_ground, slopes  # noqa: E402
from step_case import Layers  # noqa: E402

OUT = ROOT / "out/rock-trials"
SHIFTS = 100
CLIFF = 1.0  # slope of a cell that counts as a cliff
TOP = 0.1  # slope of a hillside cell that counts as flat


def hard_map(snapshot, f) -> np.ndarray:
    """Whether the rock at the surface is hard, per cell (THE ROCK AT THE SURFACE, geology.hpp)."""
    s = snapshot.scalars
    rock = Layers([], int(s["geology_salt"]), s["geology_layer_thickness_m"],
                  s["geology_hard_fraction"], s["geology_hard_k_factor"])  # fmt: skip
    layer = np.floor((f["bedrock"] + f["geology_offset_m"]) / rock.thickness).astype(np.int64)
    kinds, which = np.unique(layer, return_inverse=True)
    return np.array([rock.factor(int(n)) != 1.0 for n in kinds])[which.reshape(-1)]


def contrast(value, hard) -> tuple[float, float]:
    """Hard over soft median, and the share of the variance that the kind explains."""
    a, b = value[hard], value[~hard]
    if min(a.size, b.size) < 20:
        return math.nan, math.nan
    between = (a.size * (a.mean() - value.mean()) ** 2 + b.size * (b.mean() - value.mean()) ** 2)
    return float(np.median(a) / np.median(b)), float(between / ((value - value.mean()) ** 2).sum())


def measure(path: Path) -> dict:
    cells = cells_of(path)
    snapshot, f, z, receiver, base, lake = cells
    hard, dry = hard_map(snapshot, f), ~base & ~lake
    found = {"case": path.parent.name, "kyr": int(path.stem)}
    low = low_ground(cells)
    index, slope = hillslopes(cells, low)
    bare = f["sediment"][index] < 1.0
    index, slope = index[bare], slope[bare]
    ratio, var = contrast(slope, hard[index])
    found |= {"hard_share": float(hard[dry].mean()), "hill_n": index.size, "hill_ratio": ratio,
              "hill_var": var, "hill_soft": float(np.median(slope[~hard[index]])) if (~hard[index]).any() else math.nan,
              "hill_hard": float(np.median(slope[hard[index]])) if hard[index].any() else math.nan,
              "hill_p50": float(np.median(slope)), "hill_p99": float(np.percentile(slope, 99)),
              "cliff_share": float((slope >= CLIFF).mean()), "top_share": float((slope < TOP).mean())}  # fmt: skip
    rng, grid, by_chance = np.random.default_rng(0), hard.reshape(snapshot.ny, snapshot.nx), []
    for _ in range(SHIFTS):
        far = rng.integers(snapshot.ny // 10, snapshot.ny * 9 // 10, 2)
        by_chance.append(contrast(slope, np.roll(grid, far, (0, 1)).reshape(-1)[index]))
    found["chance_ratio"], found["chance_var"] = map(float, np.nanpercentile(np.array(by_chance), 95, axis=0))
    area, risen = f["drainage_area_m2"], f["uplift_factor"] >= 0.99
    river = np.flatnonzero(dry & (area >= HILL_AREA_M2))
    fall = slopes(snapshot, f, z, receiver, river)[1]
    river, fall = river[fall > 0], fall[fall > 0]
    steep, cut = fall * np.sqrt(area[river]), f["river_cut_m_per_yr"][river]
    rate = snapshot.scalars["uplift_m_per_yr"]
    for name, least, most, where in (("r1_10", 1e6, 1e7, ~low), ("r10_100", 1e7, 1e8, ~low),
                                   ("r1_30_risen", 1e6, 3e7, risen)):  # fmt: skip
        mine = (area[river] >= least) & (area[river] < most) & where[river]
        h = hard[river][mine]
        if min(h.sum(), (~h).sum()) < 20:
            continue
        found[f"{name}_ratio"] = contrast(steep[mine], h)[0]
        found[f"{name}_var"] = contrast(np.log(steep[mine]), h)[1]
        found[f"{name}_steep"] = float(np.median(steep[mine]))
        found[f"{name}_cut_soft"] = float(np.median(cut[mine][~h])) / rate
        found[f"{name}_cut_hard"] = float(np.median(cut[mine][h])) / rate
    found["mean_z"], found["max_z"] = float(z[dry].mean()), float(z[dry].max())
    found["mean_z_risen"] = float(z[dry & risen].mean())
    return found


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("starts", nargs="*", default=[""])
    parser.add_argument("--kyr", type=int, nargs="*")
    parser.add_argument("--jobs", type=int, default=2)
    args = parser.parse_args()
    paths = [p for p in sorted(OUT.glob("*/*.lmsnap"))
             if p.stem.isdigit() and int(p.stem) > 0 and p.parent.name.startswith(tuple(args.starts))
             and (not args.kyr or int(p.stem) in args.kyr)]  # fmt: skip
    kept = OUT / "measures.json"
    known = json.loads(kept.read_text()) if kept.exists() else {}
    with Pool(args.jobs) as pool:
        for m in pool.imap(measure, paths):
            known[f"{m['case']}@{m['kyr']}"] = m
            print(m["case"], m["kyr"], " ".join(f"{k}={v:.3g}" for k, v in m.items() if isinstance(v, float)))
    kept.write_text(json.dumps(known, indent=1))


if __name__ == "__main__":
    main()
