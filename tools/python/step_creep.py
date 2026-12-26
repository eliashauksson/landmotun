"""The creep of check_step.py, ONE DIFFUSION of src/sim/diffusion.hpp, and what goes down
the rivers after it: PASSING DOWN of src/sim/channels.hpp.

Second definition, not translated from the C++; see check_step.py."""

from __future__ import annotations

import math

from step_case import CompensatedSum, Lakes, Water
from step_erosion import flux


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
