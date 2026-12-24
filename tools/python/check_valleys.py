"""Checks the measures of landform_valleys.py, and the straight reaches that M4e's
check counts, on hand-made valleys whose floors, directions and slopes are known, with
and without floors that a world stores, and on hand-made lakes with dams. Exits 1 and
names each case that is off.

usage: check_valleys.py [--lmcli build/release/bin/lmcli]
           [--config configs/default.toml] [--out out/valleys]

A valley is a height grid that `lmcli route --heights` routes. The limits on what a
floor reads are around what S52's trial read, so they pin the measure's bias too.
Only cells more than EDGE cells from the map's edge count.
"""

from __future__ import annotations

import argparse
import math
from pathlib import Path
from types import SimpleNamespace

import numpy as np

from landform import (
    RIVER_AREA_M2,
    cells_of,
    hard_rock,
    low_ground,
    plain_measures,
    rivers_of,
)
from landform_valleys import (
    LOW_BINS_KM2,
    braiding_shares,
    floor_table,
    floor_widths,
    gravel_depths,
    low_floors,
    river_width_m,
    room_beside,
    stored_floors,
    unevenness,
    valley_rivers,
    water_measures,
)
from study_plains import classify
from study_runs import lmcli, replace_key
from study_valleys import (
    LAKES,
    NEVER_LAKE,
    check_rows,
    level_as_lake,
    river_reaches,
    straight_on,
    valley_measures,
)

N = 160
SUB = 8  # samples a side of a cell, whose height is their mean
EDGE = 20

failures = []


def expect(case: str, value: float, low: float, high: float) -> None:
    good = low <= value <= high  # false for NaN
    print(f"{'ok ' if good else 'OFF'} {case}: {value:.2f}, asked {low:g} to {high:g}")
    if not good:
        failures.append(case)


def valley(dx: float, degrees: float, along: float, wall: float, floor=0.0, across=0.0,
           bend=(0.0, 1.0)):  # fmt: skip
    """The heights of a valley that falls by `along` in a direction, with walls of
    slope `wall` beside a floor `floor` metres wide (or a function of the distance
    along it) that itself rises by `across` from its middle. `bend` is the amplitude
    and wavelength of the middle, metres."""
    t = math.radians(degrees)
    c = ((np.arange(N * SUB) + 0.5) / SUB - N / 2) * dx
    y, x = np.meshgrid(c, c, indexing="ij")
    s = x * math.cos(t) + y * math.sin(t)
    # A tenth of a cell off the middle, so that no two cells are level.
    n = y * math.cos(t) - x * math.sin(t) - 0.1 * dx - bend[0] * np.sin(2 * np.pi * s / bend[1])
    half = (floor(s) if callable(floor) else floor) / 2.0
    away = np.abs(n)
    z = 300.0 - along * s + wall * np.maximum(away - half, 0.0) + across * np.minimum(away, half)
    return z.reshape(N, SUB, N, SUB).mean(axis=(1, 3))


def routed(args, name: str, dx: float, heights: np.ndarray):
    """The routed cells of a height grid, with a mask of those that count."""
    text = args.config.read_text()
    for key, value in (("width_m", N * dx), ("nx", N), ("ny", N)):
        text = replace_key(text, key, f"{value}")
    config, grid, snapshot = (args.out / f"{name}.{end}" for end in ("toml", "f64", "lmsnap"))
    config.write_text(text)
    heights.astype("<f8").tofile(grid)
    lmcli(args.lmcli, "route", config, "--heights", grid, "--save", snapshot, "--routing")
    j, i = np.divmod(np.arange(N * N), N)
    return cells_of(snapshot), (np.minimum(i, j) > EDGE) & (np.maximum(i, j) < N - 1 - EDGE)


def check_floors(args) -> None:
    # Cell size, true floor, lowest and highest median reading.
    for dx, floor, low, high in ((50.0, 0, 0, 50), (50.0, 200, 160, 185), (50.0, 300, 260, 285),
                                 (100.0, 100, 0, 100), (100.0, 300, 190, 265)):  # fmt: skip
        for degrees in (0, 30, 45, 90):
            heights = valley(dx, degrees, 0.01, 0.3, floor)
            cells, inner = routed(args, f"floor-{dx:g}-{floor}-{degrees}", dx, heights)
            index = valley_rivers(cells, RIVER_AREA_M2)
            index = index[inner[index]]
            in_valley, width = floor_widths(cells, index)
            case = f"floor of {floor} m at {degrees} degrees, {dx:g} m cells"
            expect(f"{case}: river cells in the valley", in_valley.sum(), 20, N * N)
            expect(case, np.median(width[in_valley]), low, high)


def check_room() -> None:
    """One river link in the middle of a 9 x 9 map, on a ground that rises from the
    link's line by a known slope on one side and by twice that on the other."""
    n, dx, middle = 9, 100.0, 4 * 9 + 4
    j, i = np.divmod(np.arange(n * n), n)
    link = {"a row": (1, 0), "a diagonal": (1, 1)}
    for name, (di, dj) in link.items():
        # Links off the river's line, which is di * (j - 4) - dj * (i - 4) = 0.
        steps = (di * (j - 4) - dj * (i - 4)) / (di * di + dj * dj)
        for rise, links in ((0.8, 1.25), (0.4, 2.5), (0.1, 3.0)):
            z = 10.0 + np.where(steps > 0, rise / 2, rise) * np.abs(steps)
            receiver = np.arange(n * n)
            receiver[middle] = middle + di + n * dj
            f = {"filled_m": z, "lake_depth_m": np.zeros(n * n)}
            base = receiver == np.arange(n * n)
            snapshot = SimpleNamespace(nx=n, ny=n, dx_m=dx)
            cells = (snapshot, f, z, receiver, base, np.zeros(n * n, bool))
            want = links * dx * math.hypot(di, dj)
            got = float(room_beside(cells, np.array([middle]))[0])
            expect(f"room beside a link along {name}, {rise} m a link", got,
                   want - 1e-6, want + 1e-6)  # fmt: skip
        # On level ground, a deep lake on one side whose surface is 2 m above the bed.
        lake = steps > 0
        f = {"filled_m": np.where(lake, 12.0, 10.0), "lake_depth_m": np.where(lake, 8.0, 0.0)}
        cells = (snapshot, f, np.where(lake, 4.0, 10.0), receiver, base, lake)
        want = 0.5 * dx * math.hypot(di, dj)
        got = float(room_beside(cells, np.array([middle]))[0])
        expect(f"room beside a link along {name}, below a lake", got, want - 1e-6, want + 1e-6)


def check_straight(args) -> None:
    cases = [(f"at {d:g} degrees", d, (0.0, 1.0), want)
             for d, want in ((0, 100), (90, 100), (45, 100), (22.5, 0))]  # fmt: skip
    cases.append(("that bends", 0, (300.0, 1500.0), 0))
    for name, degrees, bend, want in cases:
        heights = valley(100.0, degrees, 0.004, 0.1, bend=bend)
        cells, inner = routed(args, f"straight-{name.replace(' ', '-')}", 100.0, heights)
        low = low_ground(cells) & inner
        result = plain_measures(cells, np.where(low, 0, -1), [])["all"]
        expect(f"valley {name}: river cells on low ground", result["river_cells"], 50, N * N)
        expect(f"valley {name}: straight, %", result["straight_1km"], want, want)
        # The same ground, every cell of it once a lake. A valley between the eight
        # directions has pits, whose cells are lakes now and so not dried ones.
        ever = np.ones(N * N, bool)
        classes = np.where(inner, classify(cells, ever, ~ever), -1)
        reach = river_reaches(cells)
        _, count, share = straight_on(cells, reach, classes, ("dried lake bed",))
        dry = int((rivers_of(cells, RIVER_AREA_M2) & low & ~cells[5]).sum())
        expect(f"valley {name}: river cells on dried lakes", count, max(dry, 20), dry)
        expect(f"valley {name}: straight on dried lakes, %", share, want, want)
        # And with none of it ever a lake.
        classes = level_as_lake(cells, np.where(inner, classify(cells, ~ever, ~ever), -1))
        _, count, share = straight_on(cells, reach, classes, NEVER_LAKE)
        expect(f"valley {name}: river cells never a lake", count, max(dry, 20), dry)
        expect(f"valley {name}: straight never a lake, %", share, want, want)

    # A floor that does not fall: a lake that filled, whatever the snapshots say.
    cells, inner = routed(args, "straight-level", 100.0, valley(100.0, 0, 0.0, 0.1))
    never = np.zeros(N * N, bool)
    classes = level_as_lake(cells, np.where(inner, classify(cells, never, never), -1))
    rivers = int((rivers_of(cells, RIVER_AREA_M2) & low_ground(cells) & inner).sum())
    reach = river_reaches(cells)
    _, count, share = straight_on(cells, reach, classes, LAKES)
    expect("level valley: river cells with the lakes", count, max(rivers, 20), rivers)
    expect("level valley: straight with the lakes, %", share, 100, 100)
    _, count, _ = straight_on(cells, reach, classes, NEVER_LAKE)
    expect("level valley: river cells never a lake", count, 0, 0)


def check_braiding(args) -> None:
    # The floor rises from its middle by more than 0.41 times the slope along it, or
    # D8 rivers would run down its sides instead of its middle. It is wide enough that
    # no cell beside the river's two rows reaches past the foot of a wall.
    for name, floor, sediment, want in (("a wide floor, 0.3 m of sediment", 500.0, 0.3, 100),
                                        ("a wide floor, 0.29 m of sediment", 500.0, 0.29, 0),
                                        ("a V valley, 0.3 m of sediment", 0.0, 0.3, 0)):  # fmt: skip
        heights = valley(100.0, 0, 0.02, 0.3, floor, across=0.01)
        cells, inner = routed(args, f"braiding-{floor:g}-{sediment:g}", 100.0, heights)
        fields = cells[1]
        fields["sediment"][:] = sediment
        fields["drainage_area_m2"][~inner] = 0.0  # no rivers there
        got = braiding_shares(cells)
        expect(f"{name}: river cells", got["river_cells"], 50, N * N)
        expect(f"{name}: over the line, %", got["line"], 100, 100)
        expect(f"{name}: could braid, %", got["gravel"], want, want)


def check_gravel(args) -> None:
    """A river over the braiding line, on ground with rock layers: twice as deep in gravel
    on soft rock as on hard. Then one too gentle for the line."""
    heights = valley(100.0, 0, 0.02, 0.3, 500.0, across=0.01)
    cells, inner = routed(args, "gravel", 100.0, heights)
    snapshot, fields = cells[:2]
    hard = hard_rock(snapshot, fields, np.arange(N * N))
    fields["sediment"][:] = np.where(hard, 0.2, 0.4)
    fields["drainage_area_m2"][~inner] = 0.0  # no rivers there
    index = valley_rivers(cells, RIVER_AREA_M2)
    got = gravel_depths(cells)
    for rock, mine, depth, share in (("soft rock", ~hard[index], 0.4, 100),
                                     ("hard rock", hard[index], 0.2, 0)):  # fmt: skip
        count, median, gravel = got[rock]
        expect(f"gravel on {rock}: river cells", count, max(int(mine.sum()), 1), mine.sum())
        expect(f"gravel on {rock}: median, m", median, depth, depth)
        expect(f"gravel on {rock}: 0.3 m or more, %", gravel, share, share)
    want = 100.0 * float((~hard[index]).mean())
    expect("gravel on all rock: river cells", got["all"][0], index.size, index.size)
    expect("gravel on all rock: 0.3 m or more, %", got["all"][2], want - 1e-9, want + 1e-9)

    cells, inner = routed(args, "gravel-gentle", 100.0, valley(100.0, 0, 0.0005, 0.1))
    cells[1]["drainage_area_m2"][~inner] = 0.0
    rivers = valley_rivers(cells, RIVER_AREA_M2).size
    expect("gravel below the line: river cells", rivers, 20, N * N)
    expect("gravel below the line: counted", gravel_depths(cells)["all"][0], 0, 0)


def check_stored(args) -> None:
    """Floors that a world stores (S56), made up on a V valley whose ground shows none: 150 m
    on soft rock and 50 m on hard, or exactly room to braid, or just less than that."""
    cells, inner = routed(args, "stored", 100.0, valley(100.0, 0, 0.02, 0.3))
    snapshot, fields = cells[:2]
    fields["drainage_area_m2"][~inner] = 0.0  # no rivers there
    # As if the river were one of part 1's.
    river = fields["drainage_area_m2"] >= RIVER_AREA_M2
    fields["drainage_area_m2"][river] = 2e8
    fields["discharge_m3_s"][river] = 0.5
    fields["sediment"][:] = 0.3
    index = valley_rivers(cells, RIVER_AREA_M2)
    expect("stored floors: river cells", index.size, 50, N * N)
    none = stored_floors(cells, index) is None and low_floors(cells, inner) is None
    expect("no stored floors in an older world", none, 1, 1)
    before = valley_measures(cells)
    expect("an older world: the ground's floors only", before["stored_floors"] is None, 1, 1)

    hard = hard_rock(snapshot, fields, np.arange(N * N))
    fields["floor_width_m"] = np.where(river, np.where(hard, 50.0, 150.0), 0.0)
    got = valley_measures(cells)
    wide = 100.0 * float((~hard[index]).mean())
    expect("stored floors: soft rock's median, m", got["stored_floors"]["soft rock"][2][1], 150, 150)
    expect("stored floors: hard rock's median, m", got["stored_floors"]["hard rock"][2][1], 50, 50)
    expect("stored floors: 100 m or more, %",
           got["stored_floors"]["all"][2][2], wide - 1e-9, wide + 1e-9)  # fmt: skip
    expect("stored floors: the ground's beside them, 100 m or more, %",
           got["ground_floors"]["all"][2][2], 0, 0)  # fmt: skip
    expect("stored floors: the ground's stay as they were",
           got["ground_floors"] == before["ground_floors"], 1, 1)  # fmt: skip
    part = {"plains": {"straight_1km": 0.0}, "dried": {}}
    figure = float(check_rows({"made up": got | part})[0][2][0])
    expect("part 1 counts the stored floors, %", figure, wide - 0.05, wide + 0.05)

    # A floor never reads narrower than its river.
    fields["floor_width_m"][:] = 1.0
    water = river_width_m(0.5)
    expect("a floor narrower than its river, m", stored_floors(cells, index).max(), water, water)
    for name, width, want in (("4 water widths", 4.0 * water, 100),
                              ("just under 4 water widths", 3.99 * water, 0)):  # fmt: skip
        fields["floor_width_m"][river] = width
        shares = braiding_shares(cells)
        expect(f"a stored floor of {name}: could braid, %", shares["gravel"], want, want)
        expect(f"a stored floor of {name}: by the ground, %", shares["ground_gravel"],
               before["braiding"]["gravel"], before["braiding"]["gravel"])  # fmt: skip

    # Low ground is the inner half here, with a tenth of its cells beside the river under
    # the floor.
    low = inner & (np.arange(N * N) % N < N // 2)
    fields["floor_width_m"][:] = np.where(river, 150.0, 0.0)
    fields["floor_width_m"][np.flatnonzero(river)[::7]] = 0.0  # rivers since the last step
    beside = np.flatnonzero(low & ~river)[::10]
    fields["floor_width_m"][beside] = 150.0
    fields["drainage_area_m2"][~river] = 0.0
    got = low_floors(cells, low)
    dry = low & ~cells[4] & ~cells[5]
    rivers = int((river & dry).sum())
    share = 100.0 * (rivers + np.isin(beside, np.flatnonzero(dry)).sum()) / dry.sum()
    at = LOW_BINS_KM2.index(100)
    expect("stored floors on low ground: river cells", got["bins"][at][0], rivers, rivers)
    expect("stored floors on low ground: median, m", got["bins"][at][1], 150, 150)
    expect("stored floors on low ground: ground that is floor, %",
           got["share"], share - 1e-9, share + 1e-9)  # fmt: skip


def check_unevenness(args) -> None:
    def changing(s):
        return np.where(np.floor(s / 2000.0) % 2 == 0, 200.0, 400.0)

    for name, floor, low, high in (("constant", 300.0, 1.0, 1.1), ("changing", changing, 1.5, 9.0)):
        cells, inner = routed(args, f"uneven-{name}", 50.0, valley(50.0, 0, 0.01, 0.3, floor))
        # As if the valley brought its water from far away: the map is too small for
        # enough stretches that start at UNEVEN_AREA_M2.
        cells[1]["drainage_area_m2"] *= 10.0
        index = valley_rivers(cells, RIVER_AREA_M2)
        index = index[inner[index]]
        got = unevenness(cells, index, *floor_widths(cells, index))
        expect(f"{name} floor: 90th over 10th percentile of its width", got["p50"], low, high)


def check_water() -> None:
    """A lake on a 40 x 40 map with sea around it, with dry cells in it."""
    n, dx = 40, 100.0
    j, i = np.divmod(np.arange(n * n), n)
    edge = np.minimum(np.minimum(i, j), n - 1 - np.maximum(i, j)) == 0
    none = np.zeros(n * n, bool)
    row = (j == 20) & (i >= 10) & (i < 25)  # 1.5 km
    diagonal = (i - j == 3) & (j >= 10) & (j < 20)  # ten cells
    wide = (j >= 20) & (j < 22) & (i >= 10) & (i < 25)  # water on one side of each cell
    specks = (j == 20) & (i % 7 < 5)  # half a km each
    for name, dry, dams, length in (
        ("a dam along a row", row, 1, 1.5),
        ("a dam along a diagonal", diagonal, 1, math.sqrt(2.0)),
        ("a strip two cells wide", wide, 0, 0.0),
        ("short specks", specks, 0, 0.0),
        ("no lake", ~none, 0, 0.0),
    ):
        lake = ~edge & ~dry
        depth = np.where(lake, np.where(i < 20, 0.2, 3.0), 0.0)
        cells = (SimpleNamespace(nx=n, ny=n, dx_m=dx), {"lake_depth_m": depth}, None, None,
                 edge, lake)  # fmt: skip
        got = water_measures(cells)
        for key, want in (("lake_km2", lake.sum() * 0.01), ("dams", dams), ("dams_km", length),
                          ("shallow_km2", (lake & (i < 20)).sum() * 0.01)):  # fmt: skip
            expect(f"{name}: {key}", got[key], want - 1e-9, want + 1e-9)


def main() -> None:
    root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--lmcli", type=Path, default=root / "build/release/bin/lmcli")
    parser.add_argument("--config", type=Path, default=root / "configs/default.toml")
    parser.add_argument("--out", type=Path, default=root / "out/valleys")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)

    check_floors(args)
    check_room()
    check_water()
    check_straight(args)
    check_braiding(args)
    check_gravel(args)
    check_stored(args)
    check_unevenness(args)
    if failures:
        raise SystemExit("off: " + "; ".join(failures))
    print("all valleys read as expected")


if __name__ == "__main__":
    main()
