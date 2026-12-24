"""Check one C++ step against a naive Python version.

Usage: tools/.venv/bin/python tools/python/check_step.py [--expect-bisection]
           [--expect-substeps] [--expect-deposits] [--expect-sediment-cut]
           [--expect-lake-river] [--expect-lake-creep] [--expect-full-lake]
           [--expect-base-exit-lake] [--expect-delta] [--expect-delta-land]
           [--expect-delta-edge]
           [--expect-delta-floor] [--expect-delta-shut-in] [--expect-full-cover] [--expect-part-cover]
           [--expect-hard-rock] [--expect-soft-rock] [--expect-hard-rock-part-cover]
           [--expect-cover-split] [--expect-split-into-harder] [--expect-split-into-softer]
           [--expect-split-twice] [--expect-split-deposit]
           [--expect-slides] [--expect-slide-sweeps] [--expect-slide-hard-rock] [--expect-slide-lake]
           [--expect-slide-sea]
           [--expect-handover-creep] [--expect-handover-debris] [--expect-handover-lake]
           [--expect-handover-mouth] [--expect-river-above] [--expect-load]
           [--expect-lake-fan] [--expect-lake-fan-land] [--expect-lake-level]
           [--expect-lake-fan-rest]
           [--expect-gravel] [--expect-gravel-hard] [--expect-gravel-layers]
           [--expect-gravel-log] [--expect-gravel-log-cover]
           [--expect-floors] [--expect-floor-owners] [--expect-floor-closure]
           [--expect-floor-hard] [--expect-floor-narrowing]
           BEFORE AFTER

BEFORE is any snapshot that holds the ground at the start of the step: from
`lmcli route <config> --save BEFORE` or from a run. AFTER must come from
`lmcli run <config> --from BEFORE --years <one step> --save AFTER`, so that it is
exactly one step later and no command changed the forcing. Prints OK and exits with
0 if bedrock, sediment and the valley floors' two fields after the step match bit for
bit, else prints the first
differences and exits with 1. Pure Python, meant for small grids such as 64 x 64.

The code is in six files in this folder: this one (diffusion, the hand-over, the
step, the comparison, main), step_case.py (what it reads, the water at the start, the
river cells and lakes it finds), step_erosion.py (the rivers and what enters each lake
cell), step_fills.py (lakes filling, the deltas and the fans of both),
step_landslides.py and step_floors.py.

This is a second implementation of ONE STEP, written from the header comments of
src/sim/evolution.hpp (steps 1 to 5 and TWO LAYERS), src/sim/erosion.hpp
(ONE EROSION: FLUX, ONE PASS, THE TWO MATERIALS, THE COLUMN, THE SPLIT, THE HELD COEFFICIENT, PASSES,
SLOPE EXPONENT), src/sim/gravel.hpp (THE GRAVEL COVER),
src/sim/floors.hpp (VALLEY FLOORS),
src/sim/geology.hpp
(THE ROCK AT THE SURFACE, UPLIFT), src/sim/diffusion.hpp (ONE
DIFFUSION), src/sim/landslides.hpp (LIMITS, THE STAGE, CUT, RUNOUT, SWEEPS, GATHERING),
src/sim/channels.hpp (RIVER CELLS, WHAT EACH STAGE DOES, THE HAND-OVER, PASSING DOWN, THE LOAD),
src/sim/lakes.hpp (GROUPS, ROOM, RIVER CAPTURE, CREEP, INFLOW, FILLING, FANS, LEVEL FILL),
src/sim/deltas.hpp (SOURCES, THE SHARE, ORDER) and src/sim/fan.hpp (SHAPE, ROUGHNESS, FILL,
DEPOSITS), not translated from the C++. It reuses the fill, the D8 routing and
the drainage of check_routing.py, which is itself a second implementation (see its
docstring). What it does differently from the headers' wording:

  ORDER. The header walks the routing stack. Here a pass takes the cells in
  ascending order of the routing surface instead. A receiver is strictly lower on
  that surface than its donor, so it is done first, and a cell's result in a pass
  depends only on its receiver's new height and on the flux, so any such order
  gives the same heights. The flux adds up each cell's donors in decreasing index
  order, which is the order the header's backward walk of the stack adds them in.
  Neither uses the stack, so a wrong stack walk would show.

  LAKES. The exit of a lake cell is found by following receivers (the header
  finds it in one walk of the stack), the capacity is the compensated sum of the
  rooms in increasing cell index, and the creep is added up in the order of the
  contacts, as the header says. The capture sits in the same pull-style flux as the
  other additions, at the exit. PASSING DOWN is that same function with another
  source and the room that is left.

  LANDSLIDES. CUT's greatest solution is found by trying every free cell again and
  again from the surface before the cut until none changes (the header uses a
  queue), RUNOUT takes all free cells from the highest down (the header only
  those debris reaches), and a sweep looks at every cell (the header only at those
  that something changed).

  POWER. math.pow on Python floats, which calls the C library's pow as the C++ does.
  numpy's power may use a different vectorised pow and differ in the last bit. Python
  raises where C returns infinity, so cpow below returns it.

  VALLEY FLOORS. Each cell looks for the rivers whose floors it is under (the header
  goes from river to river), and THE CLOSURE takes the cells in ascending order of the
  routing surface.

  LAYERS UNDER GRAVEL. The leak is taken down the layers with the last layer's index and
  thickness at hand, not with their number below the surface.

For n = 1 the direct formula is used; for any other n, SLOPE EXPONENT's bracketed
Newton iteration, step by step as the header writes it (same operations, same order,
so the heights can match bit for bit).

What it reads: the layers from BEFORE; the step length from [time] dt_yr in AFTER's
config text, which is the run's config, checked against the two times; the uplift
and the rain from AFTER's saved forcing (no command can have changed them in a
one-step run); the uplift map from BEFORE's field "uplift_factor" (it is not made
again here: only the step has a second version; a file without it rises by M3's
rule); the rock layers from BEFORE's field "geology_offset_m" and geology_*
scalars (not from [geology], which only Generate reads; a file without them has
uniform rock), with the offsets that uplift moved also checked in AFTER; the widths and
the cuts of the valley floors from BEFORE's fields, if it has them; the edges,
[erosion], [valley_floors], [hillslope], [delta] and [landslides] from AFTER's config text.
"""

from __future__ import annotations

import argparse
import math
import sys
from dataclasses import dataclass
from pathlib import Path

from check_routing import (
    SECONDS_PER_YEAR,
    compare,
    neighbour_lists,
    outlet_cells,
)
from step_case import (
    Case,
    CompensatedSum,
    Lakes,
    Refusal,
    Water,
    cell_rises,
    find_lakes,
    find_rivers,
    ground,
    moved_layers,
    read_case,
    split_into_layers,
    water_at_start,
)
from step_erosion import (
    erode,
    flux,
    lake_inflow,
    river_flux,
)
from step_fills import (
    MIN_DELTA_SLOPE,
    fill_deltas,
    fill_lakes,
    find_mouths,
)
from step_floors import (
    Floors,
    find_floors,
    new_widths,
    owners_water,
)
from step_landslides import (
    Slopes,
)


def diffuse(
    heights: list[float],
    wet: list[bool],
    filled: list[float],
    nx: int,
    ny: int,
    r_total: float,
    lake_exit: dict[int, int],
    arrival: dict[int, float],
    rivers: list[bool] | None,
    handed: list[float],
    stats: dict,
) -> tuple[int, dict[int, CompensatedSum]]:
    """ONE DIFFUSION, in place. Returns the substeps and the creep into each lake
    (by exit cell), which CREEP of lakes.hpp adds up in the order of the contacts.
    What moves into a mouth cell is also added to its arrival (SOURCES of deltas.hpp),
    and what moves into a river cell to handed (THE HAND-OVER of channels.hpp)."""
    river = [False] * (nx * ny) if rivers is None else rivers
    substeps = max(1, math.ceil(4.0 * r_total))
    r = r_total / substeps
    creep: dict[int, CompensatedSum] = {}
    for _ in range(substeps):
        old = list(heights)
        value = [filled[c] if wet[c] else old[c] for c in range(nx * ny)]
        for j in range(ny):
            for i in range(nx):
                c = j * nx + i
                if wet[c] or river[c]:
                    continue

                def contact(nb: int) -> float:
                    f = r * (value[nb] - value[c])
                    if river[nb]:
                        if f > 0.0:
                            stats["contacts with a river cell above"] += 1
                            return 0.0
                        if f < 0.0:
                            stats["contacts that creep into a river cell"] += 1
                            handed[nb] = handed[nb] + -f
                        return f
                    if nb in lake_exit and f < 0.0:
                        creep.setdefault(lake_exit[nb], CompensatedSum()).add(-f)
                    if nb in arrival and f < 0.0:
                        arrival[nb] += -f
                    return f

                west = contact(c - 1) if i > 0 else 0.0
                east = contact(c + 1) if i + 1 < nx else 0.0
                south = contact(c - nx) if j > 0 else 0.0
                north = contact(c + nx) if j + 1 < ny else 0.0
                heights[c] = value[c] + ((west + east) + (south + north))
    return substeps, creep


def pass_down(
    water: Water,
    lakes: Lakes,
    handed: list[float],
    river: dict[int, float],
    arrival: dict[int, float],
    stats: dict,
) -> None:
    """PASSING DOWN of channels.hpp: adds to river (what each lake took, by exit cell)
    and to arrival."""
    left = {x: lakes.capacity[x] - river.get(x, 0.0) for x in lakes.capacity}
    q_in, taken = flux(water, lakes, handed, left)
    for x, took in taken.items():
        stats["lakes that took handed rock"] += took > 0.0
        river[x] = min(lakes.capacity[x], river.get(x, 0.0) + took)
    for c in arrival:
        stats["mouths that handed rock reached"] += q_in[c] != 0.0
        arrival[c] = arrival[c] + q_in[c]


STATS = (
    "no erosion because h_dep <= b",
    "clamped solves",
    "solves with a lake receiver",
    "solves with a base-level receiver",
    "solves with a dry receiver",
    "solves with a diagonal receiver",
    "largest F (G if n != 1)",
    "Newton iterations",
    "solves that bisected",
    "solves that did not converge",
    "passes",
    "solves under full cover",
    "solves under part cover",
    "solves on hard rock",
    "solves on soft rock",
    "solves on hard rock under part cover",
    "solves split at the cover",
    "solves split into harder rock",
    "solves split into softer rock",
    "solves split twice or more",
    "split solves with deposition",
    "solves with a gravel cover",
    "iterations under gravel",
    "solves that cut through a layer under gravel",
    "leaks by logarithm, no cover left",
    "leaks by logarithm, cover left",
    "river cells that cut rock under gravel",
    "hard river cells that cut rock under gravel",
    "cells raised by rivers",
    "river changes taken by sediment",
    "river changes that cut through sediment",
    "diffusion substeps",
    "landslide sweeps",
    "cells lowered by slides",
    "hard rock cells lowered by slides",
    "cells that kept debris",
    "lake cells that debris reached",
    "sea cells that debris reached",
    "river cells",
    "hillside cells",
    "cells that a floor covers",
    "cells that a floor covers and the river cuts",
    "cells under two floors",
    "cells that the closure gave back",
    "rivers that widen in hard rock",
    "floors that narrow",
    "contacts that creep into a river cell",
    "contacts with a river cell above",
    "river cells that debris reached",
    "lakes that took handed rock",
    "mouths that handed rock reached",
    "river cells with handed rock in their load",
    "lakes that took river flux",
    "lakes the river flux over-filled",
    "lakes that took creep",
    "lakes that ended full",
    "lakes with a base-level exit",
    "lake fans",
    "lake cells raised above their water",
    "lakes level-filled after fans",
    "lakes with rock no fan had room for",
    "sea cells raised by the map",
    "lake cells that rise unlike their exit",
    "delta sources",
    "delta fans with an outlet cell",
    "delta fans held back at an outlet cell",
    "delta fans with an edge floor raised",
    "delta fans with a partly covered last cell",
    "delta fans shut in",
    "delta fans with a switch of slope",
    "sea cells raised above sea level",
)


@dataclass
class Result:
    """What one step makes, and counts of what was tried."""

    bedrock: list[float]
    sediment: list[float]
    floor_width: list[float] | None
    river_cut: list[float] | None
    stats: dict


def one_step(case: Case, water: Water) -> Result:
    """FLOOR CELLS of step 1, and steps 2 to 4b."""
    bedrock = list(case.bedrock)
    sediment = list(case.sediment)
    count = len(bedrock)
    stats = dict.fromkeys(STATS, 0)  # all listed, so that a 0 shows
    rise = case.uplift * (case.dt_s / SECONDS_PER_YEAR)
    k_dt = case.k * (case.dt_s / SECONDS_PER_YEAR)
    k_dt_sediment = case.k_sediment * (case.dt_s / SECONDS_PER_YEAR)
    erodes = k_dt != 0.0 or k_dt_sediment != 0.0
    d_dt = case.diffusivity * (case.dt_s / SECONDS_PER_YEAR)
    start = ground(bedrock, sediment)
    rises = cell_rises(case, water, rise)
    h_up = [start[c] if rise == 0.0 else start[c] + rises[c] for c in range(count)]
    lakes = find_lakes(water, start, rises)
    rivers = find_rivers(case, water)
    handed = [0.0] * count
    floors: Floors | None = None
    floor_width, river_cut = case.floor_width, case.river_cut
    # THE LOAD of channels.hpp, which decides the order of the stages.
    carries_load = rivers is not None and (case.g > 0.0 or case.g_sediment > 0.0)
    if carries_load and case.floor_rates[0] > 0.0:
        floors = find_floors(case, water, rivers, stats)
    if rivers is not None:
        stats["river cells"] = sum(rivers)
        stats["hillside cells"] = water.wet.count(False) - sum(rivers)
    stats["sea cells raised by the map"] = sum(
        1 for c in range(count) if water.sea[c] and rises[c] != 0.0
    )
    stats["lake cells that rise unlike their exit"] = sum(
        1 for c, x in lakes.exit.items() if not water.base[x] and rises[c] != rises[x]
    )
    neighbours = neighbour_lists(case.nx, case.ny)
    outlet = outlet_cells(case.nx, case.ny, case.boundary)
    arrival = dict.fromkeys(find_mouths(water, outlet, neighbours), 0.0)
    slides = case.slide_slopes[0] != 0.0
    inflow: dict[int, float] | None = None  # of a step with fans in lakes

    def rivers_act() -> dict[int, float]:
        nonlocal inflow, floor_width, river_cut
        cutting = water if floors is None else owners_water(water, floors)
        h, rock_cut = erode(case, cutting, lakes, rivers, start, h_up, handed, stats)
        q_in, river = river_flux(water, lakes, h_up, h, handed)  # of the final heights
        if carries_load and case.lake_topset >= MIN_DELTA_SLOPE:
            inflow = lake_inflow(water, lakes, h_up, h, handed, q_in)
        for c in arrival:  # 0 so far, but for creep and slides in a step with THE LOAD
            arrival[c] = arrival[c] + q_in[c]
        for c in range(count):
            stats["cells raised by rivers"] += h[c] > h_up[c]
            if rock_cut is not None and rock_cut[c] > 0.0:  # TWO LAYERS, with a cover
                bedrock[c] = min(bedrock[c] - rock_cut[c], h[c])
                sediment[c] = h[c] - bedrock[c]
                # Under thick sediment the cut is above 0 and nothing: not counted.
                gravel = sediment[c] > 0.0 and rock_cut[c] > 1e-3
                stats["river cells that cut rock under gravel"] += gravel
                stats["hard river cells that cut rock under gravel"] += (
                    gravel and case.rock[c] < 1.0
                )
                continue
            if h[c] == h_up[c]:
                continue
            had = sediment[c] > 0.0
            layer = split_into_layers(bedrock, sediment, c, h_up[c], h[c])
            stats["river changes taken by sediment"] += had and layer == "sediment"
            stats["river changes that cut through sediment"] += had and layer == "bedrock"
        if floors is not None:
            stats["cells that a floor covers and the river cuts"] = sum(
                h[c] < h_up[c] for c in floors.covered
            )
            floor_width, river_cut = new_widths(
                case, water, rivers, floors, rises, h_up, h, bedrock, sediment, stats
            )
        return river

    def hillsides_act() -> dict[int, CompensatedSum]:
        creep: dict[int, CompensatedSum] = {}
        if d_dt != 0.0:
            old = ground(bedrock, sediment)
            new = list(old)
            r_total = d_dt / (case.dx * case.dx)
            substeps, creep = diffuse(
                new, water.wet, water.filled, case.nx, case.ny, r_total, lakes.exit, arrival,
                rivers, handed, stats,
            )  # fmt: skip
            stats["diffusion substeps"] = substeps
            for c in range(count):
                if new[c] != old[c]:
                    split_into_layers(bedrock, sediment, c, old[c], new[c])
        if slides:
            Slopes(
                case, water, bedrock, sediment, lakes.exit, creep, arrival, rivers, handed, stats
            ).collapse()
        return creep

    for c in range(count):
        if rises[c] != 0.0:
            bedrock[c] += rises[c]
    if carries_load:
        creep = hillsides_act()
        stats["river cells with handed rock in their load"] = sum(v != 0.0 for v in handed)
        river = rivers_act()
    else:
        river = rivers_act() if erodes else {}
        creep = hillsides_act()
        if rivers is not None:
            pass_down(water, lakes, handed, river, arrival, stats)
    if erodes or d_dt != 0.0 or slides:
        fill_lakes(
            case, water, lakes, bedrock, sediment, river, creep, inflow, stats, neighbours
        )
        fill_deltas(case, water, arrival, bedrock, sediment, stats, outlet, neighbours)
    return Result(bedrock, sediment, floor_width, river_cut, stats)


def differences(case: Case, water: Water, result: Result) -> int:
    """Prints where the C++ result differs from this one; returns how many checks failed."""
    wrong = compare("bedrock", result.bedrock, case.after.fields["bedrock"], case.nx)
    wrong += compare("sediment", result.sediment, case.after.fields["sediment"], case.nx)
    for name, mine in (
        ("floor_width_m", result.floor_width),
        ("river_cut_m_per_yr", result.river_cut),
    ):
        theirs = case.after.fields.get(name)
        if (theirs is None) != (mine is None):
            print(f"only one of the C++ step and this one has {name}")
            wrong += 1
        elif mine is not None:
            wrong += compare(name, mine, theirs, case.nx)
    got = case.after.fields.get("geology_offset_m")  # UPLIFT of geology.hpp
    if (got is None) != (case.layers is None):
        print("only one of BEFORE and AFTER has geology_offset_m")
        wrong += 1
    elif got is not None:
        rises = cell_rises(case, water, case.uplift * (case.dt_s / SECONDS_PER_YEAR))
        offsets = moved_layers(case.layers, rises).offset
        wrong += compare("geology_offset_m", offsets, got, case.nx)
    return wrong


# What a flag asks for: the count that must not be 0 (or, for substeps, 1).
EXPECTATIONS = {
    "split_twice": ("solves split twice or more", 1, "no step crossed two boundaries"),
    "split_deposit": ("split solves with deposition", 1, "no split solve with deposition"),
    "cover_split": ("solves split at the cover", 1, "no step cut through a cover"),
    "split_into_harder": ("solves split into harder rock", 1, "no step cut into harder rock"),
    "split_into_softer": ("solves split into softer rock", 1, "no step cut into softer rock"),
    "bisection": ("solves that bisected", 1, "no cell bisected"),
    "full_cover": ("solves under full cover", 1, "no cell under full cover"),
    "part_cover": ("solves under part cover", 1, "no cell under part cover"),
    "hard_rock": ("solves on hard rock", 1, "no cell on hard rock"),
    "soft_rock": ("solves on soft rock", 1, "no cell on soft rock"),
    "hard_rock_part_cover": (
        "solves on hard rock under part cover",
        1,
        "no cell on hard rock under part cover",
    ),
    "substeps": ("diffusion substeps", 2, "under 2 substeps"),
    "slides": ("cells lowered by slides", 1, "no cell lowered by a slide"),
    "slide_hard_rock": (
        "hard rock cells lowered by slides",
        1,
        "no hard rock cell lowered by a slide",
    ),
    "slide_sweeps": ("landslide sweeps", 2, "under 2 landslide sweeps"),
    "slide_lake": ("lake cells that debris reached", 1, "no debris in a lake"),
    "slide_sea": ("sea cells that debris reached", 1, "no debris in the sea"),
    "handover_creep": (
        "contacts that creep into a river cell",
        1,
        "no creep handed to a river cell",
    ),
    "handover_debris": ("river cells that debris reached", 1, "no debris handed to a river cell"),
    "handover_lake": ("lakes that took handed rock", 1, "no lake took handed rock"),
    "handover_mouth": ("mouths that handed rock reached", 1, "no handed rock at a mouth"),
    "load": (
        "river cells with handed rock in their load",
        1,
        "no handed rock in a river's load",
    ),
    "river_above": (
        "contacts with a river cell above",
        1,
        "no hillside cell below a river cell beside it",
    ),
    "deposits": ("cells raised by rivers", 1, "no cell raised by a river"),
    "sediment_cut": (
        "river changes that cut through sediment",
        1,
        "no river cut through sediment into rock",
    ),
    "lake_river": ("lakes that took river flux", 1, "no lake took river flux"),
    "lake_creep": ("lakes that took creep", 1, "no lake took creep"),
    "full_lake": ("lakes that ended full", 1, "no lake ended full"),
    "base_exit_lake": ("lakes with a base-level exit", 1, "no lake spilled to a base-level cell"),
    "lake_fan": ("lake fans", 1, "no fan in a lake"),
    "lake_fan_land": (
        "lake cells raised above their water",
        1,
        "no lake cell raised above its water",
    ),
    "lake_level": ("lakes level-filled after fans", 1, "no lake filled level after its fans"),
    "lake_fan_rest": (
        "lakes with rock no fan had room for",
        1,
        "no lake fan shut in with a rest",
    ),
    "gravel": (
        "river cells that cut rock under gravel",
        1,
        "no river cell that cut rock and kept gravel",
    ),
    "gravel_hard": (
        "hard river cells that cut rock under gravel",
        1,
        "no river cell on hard rock that cut it and kept gravel",
    ),
    "gravel_layers": (
        "solves that cut through a layer under gravel",
        1,
        "no river that cut through a rock layer under gravel",
    ),
    "gravel_log": (
        "leaks by logarithm, no cover left",
        1,
        "no y and t above full_exponent in THE GRAVEL COVER",
    ),
    "gravel_log_cover": (
        "leaks by logarithm, cover left",
        1,
        "no y above and t up to full_exponent in THE GRAVEL COVER",
    ),
    "floors": (
        "cells that a floor covers and the river cuts",
        1,
        "no cell under a valley floor that the river cut",
    ),
    "floor_owners": ("cells under two floors", 1, "no cell under two valley floors"),
    "floor_closure": (
        "cells that the closure gave back",
        1,
        "no cell under a valley floor that THE CLOSURE gave back",
    ),
    "floor_hard": ("rivers that widen in hard rock", 1, "no valley floor in hard rock"),
    "floor_narrowing": ("floors that narrow", 1, "no valley floor that got narrower"),
    "delta": ("delta sources", 1, "no delta source"),
    "delta_land": ("sea cells raised above sea level", 1, "no sea cell raised above sea level"),
    "delta_floor": ("delta fans with an edge floor raised", 1, "no edge floor was raised"),
    "delta_shut_in": ("delta fans shut in", 1, "no fan shut in with a rest that leaves the map"),
    "delta_edge": (
        "delta fans held back at an outlet cell",
        1,
        "no outlet cell kept a fan from a sea cell",
    ),
    "sea_uplift": ("sea cells raised by the map", 1, "no sea cell raised by the map"),
    "lake_rise": (
        "lake cells that rise unlike their exit",
        1,
        "no lake cell that rises differently from its exit",
    ),
}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    for name, (_, _, missing) in EXPECTATIONS.items():
        parser.add_argument(
            f"--expect-{name.replace('_', '-')}",
            action="store_true",
            help=f"also fail with {missing}, for a case meant to check it",
        )
    args = parser.parse_args()

    try:
        case = read_case(args.before, args.after)
        water = water_at_start(case)
        result = one_step(case, water)
    except Refusal as e:
        print(f"FAIL: {e}", file=sys.stderr)
        return 1

    print(
        f"grid {case.nx} x {case.ny}, dx {case.dx!r} m, one step of {case.dt_s!r} s from "
        f"{case.start_s!r} s, uplift {case.uplift!r} m/yr, k {case.k!r}, m {case.m!r}, "
        f"n {case.n!r}, g {case.g!r}, k_sediment {case.k_sediment!r}, "
        f"g_sediment {case.g_sediment!r}, channel area {case.channel_area!r} m2, "
        f"gravel scale {case.gravel_scale!r} m, floor rates "
        f"{case.floor_rates!r} per yr, belt {case.belt_depths!r} depths, D {case.diffusivity!r} m2/yr, delta slopes "
        f"{case.topset!r} and {case.foreset!r}, roughness {case.roughness!r}, "
        f"kept share {case.kept_share!r}, topset slope in lakes {case.lake_topset!r}"
    )
    # What this step puts to the test. A check of something at 0 proves nothing.
    for label, number in result.stats.items():
        print(f"  {label:<42} {number}")

    if differences(case, water, result):
        print("FAIL: the step differs")
        return 1
    for name, (label, least, missing) in EXPECTATIONS.items():
        if getattr(args, f"expect_{name}") and result.stats[label] < least:
            print(f"FAIL: the step matches, but with {missing}, so that was not checked")
            return 1
    print("OK: bedrock, sediment and any valley floors match bit for bit")
    return 0


if __name__ == "__main__":
    sys.exit(main())
