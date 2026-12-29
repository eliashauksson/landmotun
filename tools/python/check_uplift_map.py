"""Check the uplift map of a world whose ground sinks against a second version.

Usage: tools/.venv/bin/python tools/python/check_uplift_map.py SNAPSHOT [--expect-hollow]
    [--expect-blocks]

SNAPSHOT is a world at time 0, from `lmcli route <config> --save SNAPSHOT` with [uplift]
sinking_share above 0. This works its uplift map out again from its ground and the config
text it holds, and compares the two bit for bit. Prints OK and exits with 0 if they are the
same, else prints the first differences and exits with 1. It also fails where the check
would show nothing: with a share of 0, at a later time, or if no value lies below 0; with
--expect-hollow if no hollow inland was kept from sinking; and with --expect-blocks if the
smoothing did not work on blocks of cells.

This is a second implementation of THE BROAD PATTERN and THE HOLLOWS, written from the header comment of
src/sim/uplift.hpp, not translated from the C++. It works on whole arrays, one distance d
at a time, where the C++ takes row by row and strips of columns. The weights come from
math.exp, which calls the C library's exp as the C++ does; numpy's can differ in the last
bit. The sea is that of check_routing.py. THE FADE, the map of a world where nothing sinks, has no second version.
"""

from __future__ import annotations

import math
import sys
import tomllib
from pathlib import Path

import numpy as np

from check_routing import compare, find_sea, outlet_cells
from lmio import read_snapshot


SMOOTHING_BLOCKS = 120.0


def block(nx: int, ny: int, dx: float, used_m: float) -> int:
    """THE BLOCK: how many cells of a line are smoothed as one."""
    fits = [m for m in range(1, min(nx, ny) + 1)
            if nx % m == 0 and ny % m == 0 and float(m) * dx * SMOOTHING_BLOCKS <= used_m]  # fmt: skip
    return max(fits, default=1)


def weights(used_m: float, wide: float) -> list[float]:
    """The w of THE BROAD PATTERN, divided by their total."""
    reach = math.floor(3.0 * used_m / wide) if used_m != 0.0 else 0
    w = [1.0]
    for d in range(1, reach + 1):
        q = float(d) * wide / used_m
        w.append(math.exp(-0.5 * (q * q)))
    beside = 0.0
    for value in w[1:]:
        beside += value
    total = w[0] + 2.0 * beside
    return [value / total for value in w]


def mirrored(p: np.ndarray, n: int) -> np.ndarray:
    """The cells of a line of n that the cells p, some beyond its ends, are mirrored to."""
    p = np.mod(p, 2 * n)
    return np.where(p < n, p, 2 * n - 1 - p)


def lines(z: np.ndarray, w: list[float], m: int, axis: int) -> np.ndarray:
    """The `line` of every cell, along the rows (axis 1) or the columns (axis 0)."""
    n = z.shape[axis] // m
    p = np.arange(n)
    c = z
    if m > 1:
        first = p * m
        c = np.zeros_like(np.take(z, first, axis))
        for k in range(m // 2):
            c = c + (np.take(z, first + k, axis) + np.take(z, first + m - 1 - k, axis))
        if m % 2 == 1:
            c = c + np.take(z, first + m // 2, axis)
        c = c / float(m)
    s = w[0] * c
    for d in range(1, len(w)):
        before = np.take(c, mirrored(p - d, n), axis)
        after = np.take(c, mirrored(p + d, n), axis)
        s = s + w[d] * (before + after)
    if m == 1:
        return s
    out = np.empty_like(z)
    for o in range(m):
        t = 2 * o + 1
        far = float(abs(m - t)) / float(2 * m)
        beside = np.take(s, mirrored(p + (1 if t > m else -1), n), axis)
        cells = s if t == m else (1.0 - far) * s + far * beside
        if axis == 0:
            out[o::m, :] = cells
        else:
            out[:, o::m] = cells
    return out


def broad_pattern(z: np.ndarray, dx: float, uplift: dict[str, float]) -> tuple[np.ndarray, int]:
    """The map, and the m of THE BLOCK."""
    ny, nx = z.shape
    used_m = min(uplift["smoothing_m"], float(max(nx, ny)) * dx)
    m = block(nx, ny, dx, used_m)
    w = weights(used_m, float(m) * dx)
    s = 0.5 * (lines(lines(z, w, m, 1), w, m, 0) + lines(lines(z, w, m, 0), w, m, 1))
    rising = np.minimum(s / uplift["full_rise_height_m"], 1.0)
    sinking = uplift["sinking_share"] * np.maximum(s / uplift["full_sinking_depth_m"], -1.0)
    return np.where(s >= 0.0, rising, sinking), m


class Neighbours:
    """neighbour_lists of check_routing.py, each made when asked for: all at once would take some
    12 GB on 4096 x 4096 cells (an estimate)."""

    def __init__(self, nx: int, ny: int):
        self.nx, self.ny = nx, ny

    def __getitem__(self, k: int) -> list[tuple[int, bool]]:
        j, i = divmod(k, self.nx)
        return [(q * self.nx + p, p != i and q != j)
                for q in range(max(j - 1, 0), min(j + 2, self.ny))
                for p in range(max(i - 1, 0), min(i + 2, self.nx)) if (p, q) != (i, j)]  # fmt: skip


def hollow_cells(z: np.ndarray, boundary: dict[str, str]) -> np.ndarray:
    """Where the ground lies at or below 0 m and no sea reaches it."""
    ny, nx = z.shape
    outlet = outlet_cells(nx, ny, boundary)
    sea = find_sea(z.reshape(-1).tolist(), outlet, Neighbours(nx, ny), 0.0)
    return (z <= 0.0) & ~np.array(sea).reshape(ny, nx)


def main() -> int:
    flags = sys.argv[2:]
    known = {"--expect-hollow", "--expect-blocks"}
    if len(sys.argv) < 2 or sys.argv[1].startswith("--") or not set(flags) <= known:
        raise SystemExit(__doc__)
    snapshot = read_snapshot(Path(sys.argv[1]))
    config = tomllib.loads(snapshot.config_text)
    uplift = {key: float(v) for key, v in config["uplift"].items()}
    if not uplift["sinking_share"] > 0.0:
        print("FAIL: the config's sinking_share is 0, so its map is not THE BROAD PATTERN")
        return 1
    if snapshot.time_s != 0.0:
        print("FAIL: the world is not at time 0, so its starting ground is not known")
        return 1
    ground = snapshot.fields["bedrock"] + snapshot.fields["sediment"]
    pattern, m = broad_pattern(ground, snapshot.dx_m, uplift)
    held = hollow_cells(ground, config["boundary"]) & (pattern < 0.0)
    mine = np.where(held, 0.0, pattern)
    theirs = snapshot.fields["uplift_factor"]
    print(f"grid {snapshot.nx} x {snapshot.ny}, dx {snapshot.dx_m!r} m, {uplift}, blocks of {m}")
    print(f"  cells that sink {int((mine < 0.0).sum())} of {mine.size}, "
          f"map from {float(mine.min())!r} to {float(mine.max())!r}")  # fmt: skip
    print(f"  hollow cells held {int(held.sum())}")
    if compare("uplift_factor", mine.reshape(-1).tolist(), theirs, snapshot.nx):
        print("FAIL: the uplift map differs")
        return 1
    if not (mine < 0.0).any():
        print("FAIL: the map matches, but no value lies below 0, so that was not checked")
        return 1
    if "--expect-hollow" in flags and not held.any():
        print("FAIL: the map matches, but no hollow was held, so that was not checked")
        return 1
    if "--expect-blocks" in flags and m == 1:
        print("FAIL: the map matches, but it was not smoothed in blocks")
        return 1
    print("OK: the uplift map matches bit for bit")
    return 0


if __name__ == "__main__":
    sys.exit(main())
