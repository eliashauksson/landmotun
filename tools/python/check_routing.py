"""Check the C++ fill, D8 routing and drainage of a snapshot against a naive Python version.

Usage: tools/.venv/bin/python tools/python/check_routing.py [--expect-moved-sea] FILE

FILE must come from `lmcli route <config> --save FILE --routing` or
`lmcli run ... --save FILE --routing`. The rain is the snapshot's rain_m_per_yr
scalar, or the config text's in a file without it; the edges are the config
text's. The sea is at the level that the curve in the file has at the file's time, which is
that of its last step (THE LEVEL OF A STEP, src/sim/evolution.hpp).

Prints OK and exits with 0 if every compared value matches bit for bit, else prints the first
differences and exits with 1. Pure Python, meant for small grids such as 64 x 64.

This is a second implementation, written from the header comments of
src/sim/depressions.hpp, src/sim/flow.hpp and src/sim/drainage.hpp, not
translated from the C++. It uses no priority queue and no stack:

  FILL. The filled surface is the largest solution of
  f = max(z, lowest neighbour's f), with base-level cells fixed. Starting from
  infinity and only ever lowering values reaches it. (It is not the only
  solution: a pit's cells could all hold one another up at too low a level.)

  ROUTING SURFACE. s = g(lowest neighbour's s), with base-level cells fixed,
  where g(L) = z if z > L, else L + epsilon. g never decreases as L grows, and
  g(L) > L. So every non-base cell has a strictly lower neighbour, and there is
  only one solution: if two differed, take the differing cell that is lowest in
  either. In that solution its value comes from a lower neighbour, where both
  agree, so the other solution cannot be higher there. THE ROUTING SURFACE IN POOLS
  (src/sim/floods.hpp) gives this solution, whatever the pools and the order of equal
  values; the tie-break this script does test is D8's.

  COUNTS. Every cell's water is followed to its root, adding 1 to each cell on
  the way.
"""

from __future__ import annotations

import argparse
import math
import sys
import tomllib
from collections import deque
from pathlib import Path

import numpy as np

from lmio import SECONDS_PER_YEAR, read_snapshot

EPSILON_M = 1e-6

NEEDED = ("bedrock", "sediment")
COMPARED = (
    "filled_m",
    "lake_depth_m",
    "routing_surface_m",
    "receiver_index",
    "drainage_area_m2",
    "discharge_m3_s",
)
MISMATCHES_SHOWN = 5


class Neighbours:
    """The neighbours of a cell k = j * nx + i as (index, is diagonal), made when asked for: all
    at once would take some 12 GB on 4096 x 4096 cells (an estimate)."""

    def __init__(self, nx: int, ny: int):
        self.nx, self.ny = nx, ny

    def __getitem__(self, k: int) -> list[tuple[int, bool]]:
        j, i = divmod(k, self.nx)
        return [(q * self.nx + p, p != i and q != j)
                for q in range(max(j - 1, 0), min(j + 2, self.ny))
                for p in range(max(i - 1, 0), min(i + 2, self.nx)) if (p, q) != (i, j)]  # fmt: skip


def neighbour_lists(nx: int, ny: int) -> list[list[tuple[int, bool]]]:
    """Those of every cell."""
    cells = Neighbours(nx, ny)
    return [cells[k] for k in range(nx * ny)]


def outlet_cells(nx: int, ny: int, boundary: dict[str, str]) -> list[bool]:
    return [
        (i == 0 and boundary["west"] == "outlet")
        or (i == nx - 1 and boundary["east"] == "outlet")
        or (j == 0 and boundary["south"] == "outlet")
        or (j == ny - 1 and boundary["north"] == "outlet")
        for j in range(ny)
        for i in range(nx)
    ]


def find_sea(z: list[float], outlet: list[bool], neighbours, level: float) -> list[bool]:
    sea = [outlet[k] and z[k] <= level for k in range(len(z))]
    waiting = deque(k for k in range(len(z)) if sea[k])
    while waiting:
        k = waiting.popleft()
        for n, _ in neighbours[k]:
            if not sea[n] and z[n] <= level:
                sea[n] = True
                waiting.append(n)
    return sea


def relax(fixed: dict[int, float], count: int, neighbours, rule) -> list[float]:
    """Solve value[k] = rule(k, lowest neighbour's value) from infinity downwards."""
    value = [fixed.get(k, math.inf) for k in range(count)]
    free = [k for k in range(count) if k not in fixed]
    changed = True
    while changed:
        changed = False
        # Both directions, so that long paths settle in few sweeps either way.
        for order in (free, reversed(free)):
            for k in order:
                new = rule(k, min(value[n] for n, _ in neighbours[k]))
                if new < value[k]:
                    value[k] = new
                    changed = True
    return value


def choose_receivers(s: list[float], base: list[bool], dx: float, neighbours):
    """D8 receivers, and the number of cells where two or more tie for the steepest."""
    receiver = []
    ties = 0
    for k in range(len(s)):
        if base[k]:
            receiver.append(k)
            continue
        slopes = []
        for n, diagonal in neighbours[k]:
            drop = s[k] - s[n]
            if drop > 0:
                slopes.append((drop / (math.sqrt(2.0) * dx if diagonal else dx), n))
        if not slopes:
            raise ValueError(f"cell index {k} is not base level and has no lower neighbour")
        steepest = max(slope for slope, _ in slopes)
        best = [n for slope, n in slopes if slope == steepest]
        ties += len(best) > 1
        receiver.append(min(best))
    return receiver, ties


def count_upstream(receiver: list[int]) -> list[int]:
    count = [0] * len(receiver)
    for start in range(len(receiver)):
        k = start
        for _ in range(len(receiver)):
            count[k] += 1
            if receiver[k] == k:
                break
            k = receiver[k]
        else:
            raise ValueError(f"the receivers from cell index {start} form a cycle")
    return count


def compare(name: str, expected: list[float], saved: np.ndarray, nx: int) -> int:
    """The number of cells whose bits differ, printing the first of them."""
    # Bits, not values: == would accept -0.0 for 0.0.
    ours = np.array(expected, dtype=np.float64)
    theirs = np.ascontiguousarray(saved, dtype=np.float64).reshape(-1)
    different = np.flatnonzero(ours.view(np.uint64) != theirs.view(np.uint64))
    if different.size:
        print(f"FAIL: {name}: {different.size} of {ours.size} cells differ")
        for k in different[:MISMATCHES_SHOWN]:
            j, i = divmod(int(k), nx)
            print(f"  cell ({i}, {j}): Python {float(ours[k])!r}, snapshot {float(theirs[k])!r}")
    return int(different.size)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("file", type=Path)
    parser.add_argument(
        "--expect-moved-sea",
        action="store_true",
        help="also fail with a sea at 0 or without sea, for a case meant to check another level",
    )
    args = parser.parse_args()

    try:
        snapshot = read_snapshot(args.file)
        config = tomllib.loads(snapshot.config_text)
        boundary = config["boundary"]
        # A world that has been run carries its rain; the config text of a run
        # need not describe it.
        rain = snapshot.scalars.get("rain_m_per_yr")
        if rain is None:
            rain = float(config["climate"]["rain_m_per_yr"])
        level = snapshot.sea_level_m
    except (OSError, ValueError, KeyError) as e:
        print(f"FAIL: {args.file}: cannot read the snapshot or its settings: {e!r}", file=sys.stderr)
        return 1
    missing = [name for name in NEEDED + COMPARED if name not in snapshot.fields]
    if missing:
        print(
            f"FAIL: the snapshot has no field {', '.join(missing)} "
            "(write it with lmcli route or run, --save FILE --routing)",
            file=sys.stderr,
        )
        return 1

    nx, ny, dx = snapshot.nx, snapshot.ny, snapshot.dx_m
    count = nx * ny
    # Memory order is arr[j, i], so flat index k is j * nx + i.
    z = (snapshot.fields["bedrock"] + snapshot.fields["sediment"]).reshape(-1).tolist()

    neighbours = neighbour_lists(nx, ny)
    outlet = outlet_cells(nx, ny, boundary)
    sea = find_sea(z, outlet, neighbours, level)
    base = [sea[k] or outlet[k] for k in range(count)]
    fixed = {k: level if sea[k] else z[k] for k in range(count) if base[k]}
    if not fixed:
        print("FAIL: there is no base-level cell", file=sys.stderr)
        return 1

    filled = relax(fixed, count, neighbours, lambda k, lowest: max(z[k], lowest))
    surface = relax(
        fixed, count, neighbours, lambda k, lowest: z[k] if z[k] > lowest else lowest + EPSILON_M
    )
    receiver, ties = choose_receivers(surface, base, dx, neighbours)
    upstream = count_upstream(receiver)
    area = [float(c) * (dx * dx) for c in upstream]

    expected = {
        "filled_m": filled,
        "lake_depth_m": [0.0 if sea[k] else filled[k] - z[k] for k in range(count)],
        "routing_surface_m": surface,
        "receiver_index": [float(r) for r in receiver],
        "drainage_area_m2": area,
        "discharge_m3_s": [a * (rain / SECONDS_PER_YEAR) for a in area],
    }

    # What this map puts to the test. A check of something at 0 proves nothing.
    edge = [
        i in (0, nx - 1) or j in (0, ny - 1) for j in range(ny) for i in range(nx)
    ]
    print(
        f"grid {nx} x {ny}, dx {dx!r} m, rain {rain!r} m/yr, outlet edges: "
        + (", ".join(side for side, kind in boundary.items() if kind == "outlet") or "none")
    )
    coverage = (
        ("sea level, m", level),
        ("sea cells", sum(sea)),
        ("other outlet cells", sum(outlet[k] and not sea[k] for k in range(count))),
        ("closed edge cells", sum(edge[k] and not outlet[k] for k in range(count))),
        ("cells at or below sea level, not sea",
         sum(z[k] <= level and not sea[k] for k in range(count))),
        ("lake cells", sum(not sea[k] and filled[k] > z[k] for k in range(count))),
        ("cells raised above the fill by epsilon",
         sum(surface[k] > filled[k] for k in range(count))),
        ("cells with a tie for steepest descent", ties),
        ("largest drainage area, cells", max(upstream)),
    )
    for label, number in coverage:
        print(f"  {label:<38} {number}")

    wrong = sum(
        compare(name, expected[name], snapshot.fields[name], nx) > 0 for name in COMPARED
    )
    if wrong:
        print(f"FAIL: {wrong} of {len(COMPARED)} fields differ")
        return 1
    if args.expect_moved_sea and (level == 0.0 or not any(sea)):
        print("FAIL: the fields match, but with the sea at 0 or no sea, so that was not checked")
        return 1
    print(f"OK: {len(COMPARED)} fields match bit for bit")
    return 0


if __name__ == "__main__":
    sys.exit(main())
