"""Test 4: whether rivers follow the weak zones that weak_zones.py put in.

Usage: python3 -I docs/plans/rock-trials/zones.py

Per factor and angle, over the seeds, at 500 kyr, on ground that rises at the full rate:
  on zone      share of the zones' cells that are river cells (1 km2 or more, and 10 or more)
  same cells   the same share for the same cells in the world of that seed without zones
  along        share of the zones' cells whose river goes on along the zone (its receiver is on it)
  same, along  the same in the world without zones
  longest      the longest stretch of one river that stays on a zone, km: median over the seeds
  rivers       share of all river cells that lie on a zone, and what the zones' share of the ground is
"""

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path[:0] = [str(ROOT / "tools/python"), str(HERE)]
import numpy as np  # noqa: E402

from landform import cells_of, steps_to_receiver  # noqa: E402
from weak_zones import zone_cells  # noqa: E402

OUT = ROOT / "out/rock-trials"


def longest_km(snapshot, receiver, on) -> float:
    """The longest path over cells of `on` from receiver to receiver."""
    index = np.flatnonzero(on)
    step = dict(zip(index.tolist(), steps_to_receiver(snapshot, receiver, index).tolist()))
    to, length = receiver.tolist(), {}
    for start in step:
        path = []
        while start in step and start not in length and to[start] != start:
            path.append(start)
            start = to[start]
        far = length.get(start, 0.0)
        for k in reversed(path):
            far += step[k] if to[k] in step else 0.0
            length[k] = far
    return max(length.values(), default=0.0) / 1000.0


def shares(cells, zone, area_m2) -> list[float]:
    snapshot, f, _, receiver, base, _ = cells
    risen = ~base & (f["uplift_factor"] >= 0.99)
    river = risen & (f["drainage_area_m2"] >= area_m2)
    mine = zone & risen
    along = mine & river & zone[receiver]
    return [100 * river[mine].mean(), 100 * along.sum() / mine.sum(), longest_km(snapshot, receiver, along),
            100 * zone[river].mean(), 100 * zone[risen].mean()]  # fmt: skip


def main() -> None:
    kyr = sys.argv[1] if len(sys.argv) > 1 else "500"
    print("| Factor | Angle | Rivers from | On zone | Same cells, no zones | Along | Same, no zones "
          "| Longest km | Same, no zones | Rivers on zones | Zones' share |")  # fmt: skip
    print("| " + "--- | " * 11)
    for factor in (0.1, 0.3):
        for angle in (0, 20, 45):
            zone = zone_cells(512, 100.0, angle).reshape(-1)
            for area_m2 in (1e6, 1e7):
                with_, without = [], []
                for seed in (1, 2, 3):
                    for kept, a in ((with_, angle), (without, None)):
                        path = OUT / f"t4-f{factor}-a{a}-s{seed}" / f"{kyr}.lmsnap"
                        kept.append(shares(cells_of(path), zone, area_m2))
                w, o = np.mean(with_, axis=0), np.mean(without, axis=0)
                lw, lo = np.median(with_, axis=0)[2], np.median(without, axis=0)[2]
                print(f"| {factor} | {angle} | {area_m2 / 1e6:.0f} km2 | {w[0]:.1f} % | {o[0]:.1f} % | "
                      f"{w[1]:.1f} % | {o[1]:.1f} % | {lw:.1f} | {lo:.1f} | {w[3]:.1f} % | {w[4]:.1f} % |")  # fmt: skip


if __name__ == "__main__":
    main()
