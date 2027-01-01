"""What check_step.py reads and shares: the case (BEFORE and AFTER, the layers, the
water at the start), the lakes it finds, and the numeric helpers the other modules
share (compensated sums, the power function, the 64-bit mix).

Second definition, not translated from the C++; see check_step.py."""

from __future__ import annotations

import math
import tomllib

from dataclasses import dataclass, replace
from pathlib import Path

from check_routing import (
    EPSILON_M,
    SECONDS_PER_YEAR,
    choose_receivers,
    count_upstream,
    find_sea,
    neighbour_lists,
    outlet_cells,
    relax,
)
from lmio import Snapshot, read_snapshot


MASK_64 = (1 << 64) - 1


def splitmix64_mix(z: int) -> int:
    z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9) & MASK_64
    z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & MASK_64
    return z ^ (z >> 31)


@dataclass
class Layers:
    """The rock layers of BEFORE (geology.hpp)."""

    offset: list[float]
    salt: int
    thickness: float
    fraction: float
    hard: float

    def layer(self, zr: float) -> int:
        q = zr / self.thickness
        # Held within +/- 9e18, and NaN at the bottom, as the header says.
        return -int(9e18) if not q > -9e18 else int(9e18) if q > 9e18 else math.floor(q)

    def factor(self, layer: int) -> float:
        h = splitmix64_mix((layer & MASK_64) ^ self.salt)
        return self.hard if float(h >> 11) * 2.0**-53 < self.fraction else 1.0


def read_layers(before: Snapshot) -> Layers | None:
    """None for uniform rock."""
    offset = before.fields.get("geology_offset_m")
    if offset is None:
        return None
    return Layers(
        offset=offset.reshape(-1).tolist(),
        salt=int(before.scalars["geology_salt"]),
        thickness=before.scalars["geology_layer_thickness_m"],
        fraction=before.scalars["geology_hard_fraction"],
        hard=before.scalars["geology_hard_k_factor"],
    )


def rock_factors(layers: Layers | None, bedrock: list[float]) -> list[float]:
    """THE ROCK AT THE SURFACE of geology.hpp: each cell's factor on bedrock's k."""
    if layers is None:
        return [1.0] * len(bedrock)
    return [layers.factor(layers.layer(z + o)) for z, o in zip(bedrock, layers.offset)]


def moved_layers(layers: Layers, rises: list[float]) -> Layers:
    """The rock layers after UPLIFT of geology.hpp."""
    return replace(layers, offset=[o if r == 0.0 else o - r for o, r in zip(layers.offset, rises)])


class CompensatedSum:
    """Neumaier's sum, as core/ledger.hpp writes it."""

    def __init__(self) -> None:
        self.total = 0.0
        self.correction = 0.0

    def add(self, x: float) -> None:
        nxt = self.total + x
        if abs(self.total) >= abs(x):
            self.correction += (self.total - nxt) + x
        else:
            self.correction += (x - nxt) + self.total
        self.total = nxt

    def value(self) -> float:
        return self.total + self.correction


LEAST_SEA_RISE_M = 1e-6  # least_sea_rise_m in deltas.hpp


def cpow(x: float, y: float) -> float:
    """math.pow, with C's results for what Python raises on."""
    try:
        return math.pow(x, y)
    except OverflowError:
        return math.inf
    except ValueError:
        if x == 0.0 and y < 0.0:
            return math.inf
        raise


class Refusal(Exception):
    """The two snapshots cannot be compared; the text says why."""


@dataclass
class Case:
    """The ground and settings of the one step, and the C++ result."""

    nx: int
    ny: int
    dx: float
    dt_s: float
    bedrock: list[float]
    sediment: list[float]
    boundary: dict
    k: float
    m: float
    n: float
    g: float
    k_sediment: float
    g_sediment: float
    channel_area: float  # 0: no river cells
    gravel_scale: float  # H* of gravel.hpp; below MIN_GRAVEL_SCALE_M: no gravel cover
    floor_rates: tuple[float, float]  # of soft and of hard rock; 0: no valley floors
    belt_depths: float
    diffusivity: float
    topset: float
    foreset: float
    roughness: float
    kept_share: float
    lake_topset: float  # of the fans in lakes; 0: none
    slide_slopes: tuple[float, float, float]  # sediment, soft rock, hard rock
    uplift: float
    rain: float
    factor: list[float] | None  # the uplift map of BEFORE; None in a file without one
    rock: list[float]  # each cell's factor on bedrock's k, from BEFORE's rock layers
    layers: Layers | None  # those layers of BEFORE; None for uniform rock
    floor_width: list[float] | None  # the two fields of floors.hpp; None in a file without
    river_cut: list[float] | None
    start_s: float
    level: float  # of the sea in the step: THE LEVEL OF A STEP of evolution.hpp
    sea_rises: bool  # to that level from the one of the step's start (deltas.hpp)
    after: Snapshot


@dataclass
class Water:
    """Step 1: base level, fill, routing and drainage of the ground at the start, with the
    sea at THE LEVEL OF A STEP."""

    level: float
    base: list[bool]
    sea: list[bool]
    filled: list[float]
    surface: list[float]
    receiver: list[int]
    area: list[float]
    upstream: list[int]  # N: the cells of the catchment, the cell included
    lake_depth: list[float]
    wet: list[bool]  # base level or lake
    order: list[int]  # ascending on the routing surface: receivers first
    donors: list[list[int]]  # of each cell, in decreasing index order


def read_case(before_path: Path, after_path: Path) -> Case:
    try:
        before = read_snapshot(before_path)
        after = read_snapshot(after_path)
        config = tomllib.loads(after.config_text)
        boundary = config["boundary"]
        erosion = config["erosion"]
        k = float(erosion["k"])
        m = float(erosion["m"])
        n = float(erosion["n"])
        g = float(erosion["g"])
        k_sediment = float(erosion["k_sediment"])
        g_sediment = float(erosion["g_sediment"])
        channel_area = float(erosion["channel_area_m2"])
        gravel_scale = float(erosion.get("gravel_scale_m", 0.0))  # new in S55
        floors = config.get("valley_floors", {})  # new in S56
        floor_rates = (
            float(floors.get("soft_rate_per_yr", 0.0)),
            float(floors.get("hard_rate_per_yr", 0.0)),
        )
        belt_depths = float(floors.get("belt_depths", 0.0))
        dt_s = float(config["time"]["dt_yr"]) * SECONDS_PER_YEAR
        diffusivity = float(config["hillslope"]["diffusivity_m2_per_yr"])
        topset = float(config["delta"]["topset_slope"])
        foreset = float(config["delta"]["foreset_slope"])
        roughness = float(config["delta"]["roughness"])
        kept_share = float(config["delta"]["kept_share"])
        lake_topset = float(config["delta"].get("lake_topset_slope", 0.0))  # new in S54
        slides = config["landslides"]
        slide_slopes = (
            float(slides["sediment_slope"]),
            float(slides["soft_rock_slope"]),
            float(slides["hard_rock_slope"]),
        )
        uplift = after.scalars["uplift_m_per_yr"]
        rain = after.scalars["rain_m_per_yr"]
        level = before.sea_level_at(before.time_s + dt_s)
        sea_rises = level - before.sea_level_at(before.time_s) > LEAST_SEA_RISE_M
    except (OSError, ValueError, KeyError) as e:
        raise Refusal(f"cannot read the snapshots or their settings: {e!r}") from e
    if after.time_s != before.time_s + dt_s:
        raise Refusal(f"{after_path} is not one step of {dt_s!r} s after {before_path}")
    if (before.nx, before.ny, before.dx_m) != (after.nx, after.ny, after.dx_m):
        raise Refusal("the two snapshots are on different grids")
    for name, snapshot in (("BEFORE", before), ("AFTER", after)):
        if "bedrock" not in snapshot.fields or "sediment" not in snapshot.fields:
            raise Refusal(f"{name} has no bedrock or sediment")
    bedrock = before.fields["bedrock"].reshape(-1).tolist()
    sediment = before.fields["sediment"].reshape(-1).tolist()
    factor = before.fields.get("uplift_factor")
    factor = None if factor is None else factor.reshape(-1).tolist()
    if factor is not None and not all(-1.0 <= f <= 1.0 for f in factor):
        raise Refusal("the uplift map has a value outside -1 to 1")
    if any(s < 0.0 for s in sediment):
        raise Refusal("sediment is negative")
    floor_fields = [before.fields.get(n) for n in ("floor_width_m", "river_cut_m_per_yr")]
    floor_width, river_cut = (
        None if field is None else field.reshape(-1).tolist() for field in floor_fields
    )
    if (floor_width is None) != (river_cut is None):
        raise Refusal("BEFORE has only one of the valley floors' two fields")
    try:
        layers = read_layers(before)
    except KeyError as e:
        raise Refusal(f"BEFORE has only part of the rock layers: {e!r}") from e
    return Case(
        nx=before.nx,
        ny=before.ny,
        dx=before.dx_m,
        dt_s=dt_s,
        bedrock=bedrock,
        sediment=sediment,
        boundary=boundary,
        k=k,
        m=m,
        n=n,
        g=g,
        k_sediment=k_sediment,
        g_sediment=g_sediment,
        channel_area=channel_area,
        gravel_scale=gravel_scale,
        floor_rates=floor_rates,
        belt_depths=belt_depths,
        diffusivity=diffusivity,
        topset=topset,
        foreset=foreset,
        roughness=roughness,
        kept_share=kept_share,
        lake_topset=lake_topset,
        slide_slopes=slide_slopes,
        uplift=uplift,
        rain=rain,
        factor=factor,
        rock=rock_factors(layers, bedrock),
        layers=layers,
        floor_width=floor_width,
        river_cut=river_cut,
        start_s=before.time_s,
        level=level,
        sea_rises=sea_rises,
        after=after,
    )


def ground(bedrock: list[float], sediment: list[float]) -> list[float]:
    return [b + s for b, s in zip(bedrock, sediment)]


def water_at_start(case: Case) -> Water:
    nx, ny, dx = case.nx, case.ny, case.dx
    count = nx * ny
    z = ground(case.bedrock, case.sediment)
    neighbours = neighbour_lists(nx, ny)
    outlet = outlet_cells(nx, ny, case.boundary)
    sea = find_sea(z, outlet, neighbours, case.level)
    base = [sea[i] or outlet[i] for i in range(count)]
    fixed = {i: case.level if sea[i] else z[i] for i in range(count) if base[i]}
    filled = relax(fixed, count, neighbours, lambda i, lowest: max(z[i], lowest))
    surface = relax(
        fixed, count, neighbours, lambda i, lowest: z[i] if z[i] > lowest else lowest + EPSILON_M
    )
    receiver, _ = choose_receivers(surface, base, dx, neighbours)
    upstream = count_upstream(receiver)
    area = [float(c) * (dx * dx) for c in upstream]
    lake_depth = [0.0 if sea[i] else filled[i] - z[i] for i in range(count)]
    wet = [base[i] or lake_depth[i] > 0.0 for i in range(count)]
    order = sorted(range(count), key=lambda i: surface[i])
    donors: list[list[int]] = [[] for _ in range(count)]
    for c in reversed(range(count)):
        if receiver[c] != c:
            donors[receiver[c]].append(c)
    return Water(case.level, base, sea, filled, surface, receiver, area, upstream, lake_depth, wet,
                 order, donors)  # fmt: skip


def find_rivers(case: Case, water: Water) -> list[bool] | None:
    """RIVER CELLS of channels.hpp: which cells are river cells. None in a step that
    does not tell river and hillside cells apart."""
    if not case.channel_area > 0.0 or (case.k == 0.0 and case.k_sediment == 0.0):
        return None
    return [not wet and a >= case.channel_area for wet, a in zip(water.wet, water.area)]


@dataclass
class Lakes:
    """GROUPS, ROOM and CAPACITY of lakes.hpp, for the ground at the start."""

    exit: dict[int, int]  # lake cell -> the first cell on its way that is not a lake cell
    top: dict[int, float]  # lake cell -> its water level after uplift
    room: dict[int, float]  # lake cell -> its room
    capacity: dict[int, float]  # exit cell -> the compensated sum of the room of its cells


def cell_rises(case: Case, water: Water, rise: float) -> list[float]:
    """RISE of uplift.hpp: what each cell moves up by in the step, below 0 where it sinks."""
    rises = []
    for c in range(len(water.base)):
        if case.factor is None:
            rises.append(0.0 if water.base[c] else rise)
        elif water.base[c] and not water.sea[c] and case.factor[c] >= 0.0:
            rises.append(0.0)  # a dry outlet cell never rises
        else:
            rises.append(rise * case.factor[c])
    return rises


def find_lakes(water: Water, start: list[float], rises: list[float]) -> Lakes:
    exit_of: dict[int, int] = {}
    for c in range(len(start)):
        if water.lake_depth[c] > 0.0:
            x = c
            while water.lake_depth[x] > 0.0:
                x = water.receiver[x]
            exit_of[c] = x
    top: dict[int, float] = {}
    room: dict[int, float] = {}
    sums: dict[int, CompensatedSum] = {}
    for c in range(len(start)):  # increasing index
        if c not in exit_of:
            continue
        x = exit_of[c]
        top[c] = water.filled[c] + rises[x]
        room[c] = max(0.0, top[c] - (start[c] + rises[c]))
        sums.setdefault(x, CompensatedSum()).add(room[c])
    return Lakes(exit_of, top, room, {x: total.value() for x, total in sums.items()})


def split_into_layers(bedrock: list, sediment: list, c: int, before: float, after: float) -> str:
    """TWO LAYERS for one cell. Returns which layer took the change."""
    d = after - before
    if -d <= sediment[c]:
        sediment[c] = sediment[c] + d
        return "sediment"
    sediment[c] = 0.0
    bedrock[c] = min(bedrock[c], after)
    return "bedrock"
