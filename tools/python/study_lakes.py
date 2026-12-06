"""Lake count, area and volume of the snapshots of two runs, for docs/studies/s30-lakes.md.

Usage: tools/.venv/bin/python tools/python/study_lakes.py DIR_A DIR_B ...
Each DIR holds s0.lmsnap, s1.lmsnap, ... in order (lmcli run --years N --save).
Prints one line per snapshot: time, lake cells, lakes (4-connected), area (km2),
volume (m3), total sediment (m3), mean ground height (m).
"""

from __future__ import annotations

import heapq
import sys
from pathlib import Path

import numpy as np

from lmio import read_snapshot


def count_lakes(lake: np.ndarray) -> int:
    """The 4-connected groups of True cells."""
    seen = np.zeros_like(lake)
    ny, nx = lake.shape
    count = 0
    for j, i in zip(*np.nonzero(lake)):
        if seen[j, i]:
            continue
        count += 1
        seen[j, i] = True
        stack = [(j, i)]
        while stack:
            y, x = stack.pop()
            for yy, xx in ((y - 1, x), (y + 1, x), (y, x - 1), (y, x + 1)):
                if 0 <= yy < ny and 0 <= xx < nx and lake[yy, xx] and not seen[yy, xx]:
                    seen[yy, xx] = True
                    stack.append((yy, xx))
    return count


def lake_depth(ground: np.ndarray) -> np.ndarray:
    """Depth of the lakes of `ground` (all four edges outlets, sea level 0): a
    priority flood from the edge over 8 neighbours, as sim/depressions.hpp says.
    A run's snapshot does not hold the fill."""
    ny, nx = ground.shape
    level = np.full(ground.shape, np.inf)
    heap: list[tuple[float, int]] = []
    for j in range(ny):
        for i in range(nx):
            if i in (0, nx - 1) or j in (0, ny - 1):
                level[j, i] = max(ground[j, i], 0.0)
                heapq.heappush(heap, (level[j, i], j * nx + i))
    while heap:
        z, c = heapq.heappop(heap)
        j, i = divmod(c, nx)
        if z > level[j, i]:
            continue
        for dj in (-1, 0, 1):
            for di in (-1, 0, 1):
                jj, ii = j + dj, i + di
                if (dj or di) and 0 <= jj < ny and 0 <= ii < nx and level[jj, ii] == np.inf:
                    level[jj, ii] = max(ground[jj, ii], z)
                    heapq.heappush(heap, (level[jj, ii], jj * nx + ii))
    return np.where(level > 0.0, level - ground, 0.0)


def main() -> int:
    for directory in map(Path, sys.argv[1:]):
        print(directory)
        for path in sorted(directory.glob("s*.lmsnap")):
            snap = read_snapshot(path)
            depth = lake_depth(snap.fields["bedrock"] + snap.fields["sediment"])
            cell_m2 = snap.dx_m * snap.dx_m
            lake = depth > 0.0
            count = count_lakes(lake)
            sediment = snap.fields["sediment"].sum() * cell_m2
            ground = (snap.fields["bedrock"] + snap.fields["sediment"]).mean()
            print(
                f"  {path.stem:4s} t = {snap.time_s / 3.15576e7:9.0f} yr  "
                f"cells {int(lake.sum()):6d}  lakes {count:4d}  "
                f"area {lake.sum() * cell_m2 / 1e6:9.2f} km2  "
                f"volume {(depth * cell_m2).sum():.4e} m3  "
                f"sediment {sediment:.4e} m3  mean ground {ground:9.3f} m"
            )
    return 0


if __name__ == "__main__":
    sys.exit(main())
