"""Checks the measures of landform_coast.py on hand-made coasts whose length, bays, arms,
ponds and islands are known, at two cell sizes, and M4f's check in study_sea.py on made-up
shares and logs. Exits 1 and names each case that is off.

usage: check_coast.py [--lmcli build/release/bin/lmcli]
           [--config configs/default.toml] [--out out/coast]

A coast is a height grid that `lmcli route --heights` routes: sea at -10 m up to COAST_M,
and land that rises gently from there. The expected values are worked out by hand from the
definitions.
"""

from __future__ import annotations

import argparse
import math
import tempfile
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

import numpy as np

import study_runs
from check_valleys import expect, failures, moved_down, routed
from landform import sea_of
from landform_coast import arm_lengths_m, coast_measures, pond_measures, shore_length_m, shore_of
from study_sea import high_sea_run, ledger_ratio, ledger_verdict, sea_verdict

N = 256
COAST_M = 8000.0


def coast_cells(args, name: str, dx: float, water, basin=False):
    """The cells of a coast with sea on the cells `water`, and a basin at -50 m on the cells
    `basin`."""
    x = (np.arange(N) + 0.5) * dx
    land = 10.0 + 0.001 * np.maximum(x - COAST_M, 0.0)
    heights = np.where(basin, -50.0, np.where(water, -10.0, land))
    return routed(args, f"{name}-{dx:g}", dx, heights)[0]


def measured(cells) -> dict:
    """The measures of a coast, with the sea's area, the length in boxes of 200 m and the
    number of parts that are not open water."""
    dx = cells[0].dx_m
    sea = sea_of(cells[2], cells[4], cells[0].sea_level_m).reshape(N, N)
    measures = coast_measures(cells)
    return {
        **measures,
        "sea_km2": measures["sea_pct"] / 100.0 * (N * dx) ** 2 / 1e6,
        "fine_km": shore_length_m(shore_of(sea), dx, 200.0) / 1000.0,
        "parts": len(arm_lengths_m(sea, dx)),
    }


def coast(args, name: str, dx: float, water, basin=False) -> dict:
    return measured(coast_cells(args, name, dx, water, basin))


def expect_no_arm(case: str, got: dict) -> None:
    expect(f"{case}: arms", got["arms"], 0, 0)
    expect(f"{case}: longest part, km", got["longest_arm_km"], 0.0, 1.0)


def check_coasts(args, dx: float) -> None:
    middle = N * dx / 2.0
    c = (np.arange(N) + 0.5) * dx
    y, x = np.meshgrid(c, c, indexing="ij")
    sea, off = x < COAST_M, np.abs(y - middle)

    def case(name: str) -> str:
        return f"{name}, {dx:g} m cells"

    # Rows 1 to 254 are shore.
    straight = coast(args, "straight", dx, sea)
    want = (127.5 * 0.2) / (4.5 * 6.4) if dx == 100.0 else (254 * 0.2) / (8.5 * 6.4)
    expect(case("straight coast: crook, thousandths"), 1000.0 * straight["crook"],
           1000.0 * want - 0.1, 1000.0 * want + 0.1)  # fmt: skip
    expect(case("straight coast: parts that are not open"), straight["parts"], 0, 0)

    # Two walls of 800 m for each 1600 m of coast.
    inlets = coast(args, "inlets", dx, sea | ((x < COAST_M + 800.0) & (y // 800.0 % 2 == 0)))
    expect(case("inlets: crook over the straight coast's"),
           inlets["crook"] / straight["crook"], 1.9, 2.05)  # fmt: skip

    # A half circle crosses 4 R of rows and columns in place of 2 R.
    cells = coast_cells(args, "bay", dx, sea | (np.hypot(x - COAST_M, y - middle) < 5000.0))
    bay = measured(cells)
    area = math.pi * 5.0**2 / 2.0
    expect(case("round bay: km2 more"), bay["sea_km2"] - straight["sea_km2"],
           0.99 * area, 1.01 * area)  # fmt: skip
    expect(case("round bay: km of coast more"), bay["fine_km"] - straight["fine_km"], 9.8, 10.2)
    expect_no_arm(case("round bay"), bay)

    expect(case("round bay, 60 m lower with the sea at -60 m: as at 0 m"),
           measured(moved_down(cells)) == bay, 1, 1)  # fmt: skip

    # The disc of open water is 3 km across.
    long = x < COAST_M + 10_000.0
    expect_no_arm(case("inlet 4 km wide"), coast(args, "wide", dx, sea | (long & (off < 2000.0))))
    inlet = coast(args, "narrow", dx, sea | (long & (off < 1250.0)))
    expect(case("inlet 2.5 km wide: arms"), inlet["arms"], 1, 1)
    expect(case("inlet 2.5 km wide: longest, km"), inlet["longest_arm_km"], 9.2, 10.0)

    for degrees in (0, 22.5, 45):
        t = math.radians(degrees)
        along = (x - COAST_M) * math.cos(t) + (y - middle) * math.sin(t)
        across = (y - middle) * math.cos(t) - (x - COAST_M) * math.sin(t)
        for km in (10.0, 5.5, 4.5):
            arm = (along > -3000.0) & (along < 1000.0 * km) & (np.abs(across) < 500.0)
            got = coast(args, f"arm-{degrees}-{km}", dx, sea | arm)
            name = case(f"arm of {km} km at {degrees} degrees")
            # The disc reaches into its mouth; the D8 path is up to 8.2 % too long.
            expect(f"{name}: longest, km", got["longest_arm_km"],
                   km - 0.2 - dx / 1000.0, 1.083 * km)  # fmt: skip
            many = int(km >= 5.0)
            expect(f"{name}: arms", got["arms"], many, many)

    # One row of land at 200 m cells, two at 100 m.
    from_land = np.abs(y - middle - 100.0)
    beside = (from_land > 100.0) & (from_land < 1100.0) & long
    two = coast(args, "two", dx, sea | beside)
    expect(case("two arms with 200 m between them"), two["arms"], 2, 2)

    basin = (x > COAST_M + 2000.0) & (x < COAST_M + 5000.0) & (off < 1500.0)
    apart = coast(args, "basin", dx, sea, basin)
    for key in ("sea_km2", "crook"):
        expect(case(f"basin that land cuts off: {key}"), apart[key], straight[key], straight[key])

    # From its south-west cell to the sea by single cells that touch at a corner.
    j, i = np.argwhere(basin)[0] - 1
    link = np.zeros((N, N), bool)
    while not sea[j, i]:
        link[j, i] = True
        j, i = j - 1, i - 1
    joined = coast(args, "joined", dx, sea, basin | link)
    want = float((basin | link).sum()) * dx * dx / 1e6
    expect(case("basin joined at corners: km2 more"), joined["sea_km2"] - straight["sea_km2"],
           want - 1e-9, want + 1e-9)  # fmt: skip
    expect(case("basin joined at corners: parts"), joined["parts"], 1, 1)
    # To the basin's far corner: 49 diagonal steps, or 23 and one straight one.
    want = 6.93 if dx == 100.0 else 6.71
    expect(case("basin joined at corners: length, km"), joined["longest_arm_km"],
           want - 0.01, want + 0.01)  # fmt: skip


def check_ponds(args, dx: float) -> None:
    c = (np.arange(N) + 0.5) * dx
    y, x = np.meshgrid(c, c, indexing="ij")
    inland = x - COAST_M
    heights = np.where(inland < 0.0, -10.0, 10.0 + 0.001 * inland)

    def square(from_shore: float, south: float, side: float = 400.0):
        return ((inland > from_shore) & (inland < from_shore + side)
                & (y > south) & (y < south + side))  # fmt: skip

    heights[square(0.0, 20_000.0, 2000.0)] = 0.2  # the strip
    # Ponds: one alone, one above the sea's level, a pair that touch at a corner, and one in
    # the strip, 0.3 m deep and so not drawn.
    heights[square(1000.0, 1000.0)] = -1.0
    heights[square(1000.0, 10_000.0)] = 9.0
    heights[square(1000.0, 12_000.0)] = -1.0
    heights[square(1400.0, 12_400.0)] = -1.0
    heights[square(1000.0, 20_800.0)] = -0.1
    # Exactly 0.5 m deep, on a raised square above the sea's level: drawn, but no pond.
    heights[square(400.0, 15_000.0, 1200.0)] = 16.0
    heights[square(800.0, 15_400.0)] = 15.5
    # No ponds: too large, too far from the sea, and too shallow above the sea's level.
    heights[square(400.0, 3000.0, 1200.0)] = -1.0
    heights[square(3000.0, 6000.0)] = -1.0
    heights[square(1000.0, 8000.0)] -= 0.3
    # Islands: one alone and a pair that touch at a corner. The last is too large.
    heights[square(-4000.0, 1000.0)] = 5.0
    heights[square(-4000.0, 8000.0)] = 5.0
    heights[square(-3600.0, 8400.0)] = 5.0
    heights[square(-5000.0, 4000.0, 1200.0)] = 5.0

    cells = routed(args, f"ponds-{dx:g}", dx, heights)[0]
    got = pond_measures(cells)
    # The straight coast's 256 cells and the rims of the islands: three of 4 x 4 cells and one
    # of 12 x 12 at 100 m, three of 2 x 2 and one of 6 x 6 at 200 m.
    coast_km = (256 + 3 * 12 + 44) * 0.1 if dx == 100.0 else (256 + 3 * 4 + 20) * 0.2
    for name, count in (("ponds", 4), ("drawn_ponds", 4), ("islands", 3)):
        want = 100.0 * count / coast_km
        expect(f"{name} for every 100 km of coast, {dx:g} m cells", got[name],
               want - 1e-9, want + 1e-9)  # fmt: skip
    expect(f"ponds and islands, 60 m lower with the sea at -60 m, {dx:g} m cells: as at 0 m",
           pond_measures(moved_down(cells)) == got, 1, 1)  # fmt: skip


def check_cells() -> None:
    """The crook is read only where 200 m is a whole number of cells, and ponds and islands
    only where there is a coast."""
    n = 64
    base = np.tile(np.arange(n) < n // 2, (n, 1)).reshape(-1)
    z = np.where(base, -10.0, 10.0)
    for dx, reads in ((50.0, True), (200.0, True), (150.0, False), (400.0, False)):
        cells = (SimpleNamespace(nx=n, ny=n, dx_m=dx, sea_level_m=0.0), None, z, None, base, None)
        read = not math.isnan(coast_measures(cells)["crook"])
        expect(f"crook at {dx:g} m cells {'is' if reads else 'is not'} read", read == reads, 1, 1)
    dry = {"lake_depth_m": np.zeros(n * n)}
    cells = (SimpleNamespace(nx=n, ny=n, dx_m=100.0, sea_level_m=0.0), dry,
             np.full(n * n, 10.0), None, np.zeros(n * n, bool), None)  # fmt: skip
    none = all(math.isnan(value) for value in pond_measures(cells).values())
    expect("ponds and islands of a map without coast are NaN", none, 1, 1)


def check_sea_lasts() -> None:
    """Part 1 of M4f's check."""
    good = [50.0, 40.0, 60.0, 50.0, 50.0]
    for name, shares, want in (
        ("80 and 120 % of the first", good, "pass"),
        ("under 80 % once", [50.0, 39.9, 50.0, 50.0, 50.0], "fail"),
        ("over 120 % once", [50.0, 60.1, 50.0, 50.0, 50.0], "fail"),
        ("under 80 % at the last", [50.0, 50.0, 50.0, 50.0, 39.9], "fail"),
        ("no sea at first", [0.0, 40.0, 60.0, 50.0, 50.0], "no verdict"),
    ):
        expect(f"the sea lasts, {name}: {want}", sea_verdict([good, shares]) == want, 1, 1)


def check_ledger() -> None:
    """Part 3 of M4f's check."""
    with tempfile.TemporaryDirectory() as made:
        folder = Path(made)
        # Each larger than the ones before it.
        for name, ratio, want in (("t1", 0.2, "pass"), ("h97", 0.9, "pass"),
                                  ("t2", 1.05, "fail"), ("h197", 1.1, "fail")):  # fmt: skip
            (folder / f"{name}.txt").write_text(
                f"  rounding limit           0.00462  (OK)\n  |residual| / limit       {ratio}\n"
            )
            got = ledger_ratio(folder)
            expect(f"ledger with {ratio} in {name}.txt", got, ratio, ratio)
            good = ledger_verdict([got]) == want
            expect(f"ledger with {ratio} in {name}.txt: {want}", good, 1, 1)


def check_high_sea() -> None:
    """The side runs to high sea."""
    calls = []

    def run_only(program: Path, *words: object) -> str:
        """In place of lmcli: leaves an empty file where it saves its snapshot."""
        calls.append(words)
        Path(str(words[words.index("--save") + 1])).touch()
        return "printed"

    with (tempfile.TemporaryDirectory() as made,
          mock.patch.object(study_runs, "lmcli", run_only)):  # fmt: skip
        for dt, years in ((500, 7000), (1000, 7000), (5000, 5000)):
            folder = Path(made) / f"{dt}"
            folder.mkdir()
            snapshot, log = folder / "h197.lmsnap", folder / "h197.txt"
            calls.clear()
            high_sea_run(Path("lmcli"), folder, 197, dt)
            words = calls[0]
            start, lasts = (words[words.index(key) + 1] for key in ("--from", "--years"))
            case = f"high sea at 197 kyr, steps of {dt} yr"
            expect(f"{case}: from t19", start == folder / "t19.lmsnap", 1, 1)
            expect(f"{case}: years", lasts, years, years)
            made_both = snapshot.exists() and log.read_text() == "printed"
            expect(f"{case}: snapshot and log are there", made_both, 1, 1)
            high_sea_run(Path("lmcli"), folder, 197, dt)
            expect(f"{case}: runs once both are there", len(calls), 1, 1)
            log.unlink()
            high_sea_run(Path("lmcli"), folder, 197, dt)
            expect(f"{case}: runs with the snapshot alone", len(calls), 2, 2)


def main() -> None:
    root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--lmcli", type=Path, default=root / "build/release/bin/lmcli")
    parser.add_argument("--config", type=Path, default=root / "configs/default.toml")
    parser.add_argument("--out", type=Path, default=root / "out/coast")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)

    for dx in (100.0, 200.0):
        check_coasts(args, dx)
        check_ponds(args, dx)
    check_cells()
    check_sea_lasts()
    check_ledger()
    check_high_sea()
    if failures:
        raise SystemExit("off: " + "; ".join(failures))
    print("all coasts read as expected")


if __name__ == "__main__":
    main()
