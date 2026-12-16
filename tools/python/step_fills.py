"""What check_step.py puts back after the rivers: lakes filling (src/sim/lakes.hpp,
FILLING) and the deltas' fans (src/sim/deltas.hpp, THE SHARE, SHAPE, ROUGHNESS,
FILL, DEPOSITS)."""

from __future__ import annotations

import heapq
import math

from check_routing import (
    SEA_LEVEL_M,
)
from step_case import (
    Case,
    CompensatedSum,
    Lakes,
    Water,
)


EXIT_NUDGE_ULPS = 8.0  # exit_nudge_ulps in lakes.hpp


def raise_to_top(bedrock: float, start: float, top: float) -> float:
    """FILLING of lakes.hpp: the sediment of a full lake cell, at or above top in sum."""
    s = start
    while bedrock + s < top:
        deficit = top - (bedrock + s)
        s = max(math.nextafter(s, math.inf), s + deficit)
    return s


def fill_lakes(
    water: Water,
    lakes: Lakes,
    rises: list[float],
    bedrock: list[float],
    sediment: list[float],
    river: dict[int, float],
    creep: dict[int, CompensatedSum],
    stats,
) -> None:
    """FILLING of lakes.hpp."""
    fraction: dict[int, float] = {}
    for x, capacity in lakes.capacity.items():
        if not capacity > 0.0:
            continue
        took = river.get(x, 0.0)
        remaining = capacity - took
        given = creep[x].value() if x in creep else 0.0
        if given >= remaining:
            fraction[x] = 1.0
        else:
            fraction[x] = min(1.0, (took + given) / capacity)
        stats["lakes that took river flux"] += took > 0.0
        stats["lakes the river flux over-filled"] += x in river and took == capacity
        stats["lakes that took creep"] += given > 0.0
        stats["lakes that ended full"] += fraction[x] >= 1.0
        stats["lakes with a base-level exit"] += water.base[x]
    for c in sorted(lakes.exit):  # increasing index
        x = lakes.exit[c]
        f = fraction.get(x, 0.0)
        if f == 0.0:
            continue
        before = sediment[c]
        if f < 1.0:
            sediment[c] = before + f * lakes.room[c]
        else:
            top = water.filled[c] if water.base[x] else water.filled[c] + rises[x]
            exit_ground = bedrock[x] + sediment[x]
            if (
                not water.base[x]
                and exit_ground > top
                and exit_ground - top <= EXIT_NUDGE_ULPS * (math.nextafter(top, math.inf) - top)
            ):
                top = exit_ground  # a lake is not left a rounding below its exit
            sediment[c] = raise_to_top(bedrock[c], before + lakes.room[c], top)


def splitmix64_mix(z: int) -> int:
    """splitmix64_mix of src/core/rng.hpp."""
    mask = (1 << 64) - 1
    z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9) & mask
    z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & mask
    return z ^ (z >> 31)


def offset(amplitude: float, c: int) -> float:
    """The o of ROUGHNESS, deltas.hpp, for a = amplitude."""
    u = float(splitmix64_mix(c + 1) >> 11) * 2.0**-53
    return amplitude * (2.0 * u - 1.0)


def find_mouths(water: Water, outlet: list[bool], neighbours) -> list[int]:
    """The mouth cells of SOURCES, deltas.hpp."""
    return [
        c
        for c in range(len(outlet))
        if water.sea[c] and not outlet[c] and not all(water.sea[nb] for nb, _ in neighbours[c])
    ]


def fill_fan(
    case: Case,
    water: Water,
    outlet: list[bool],
    neighbours,
    mouth: int,
    volume: float,
    bedrock: list[float],
    sediment: list[float],
    stats,
) -> None:
    """SHAPE, FILL and DEPOSITS of deltas.hpp for one source; volume is its K."""
    nx, dx = case.nx, case.dx
    topset, foreset = case.topset, case.foreset

    def dist2(c: int) -> int:
        return (c % nx - mouth % nx) ** 2 + (c // nx - mouth // nx) ** 2

    def distance(c: int) -> float:
        return dx * math.sqrt(float(dist2(c)))

    amplitude = case.roughness * topset * dx

    def ground(c: int) -> float:
        return (bedrock[c] - offset(amplitude, c)) + sediment[c]

    def level(r: float, d: float) -> float:
        return SEA_LEVEL_M + (topset if r >= d else foreset) * (r - d)

    def entry(c: int, z: float) -> float:
        return distance(c) + (z - SEA_LEVEL_M) / (topset if z > SEA_LEVEL_M else foreset)

    switch, enter = 0, 1
    events = [(entry(mouth, ground(mouth)), enter, 0, mouth, ground(mouth))]
    queued = {mouth}
    covered: list[int] = []
    floor: dict[int, float] = {}
    r_now = events[0][0]
    v_now = 0.0
    fore = top = 0
    last = None
    switched = False
    held_back = False
    r_end = None
    shut_in = False
    while events:
        rate = foreset * fore + topset * top
        r_next, kind, d2, c, z = events[0]
        at = v_now + rate * (r_next - r_now)
        if not at < volume:
            break
        heapq.heappop(events)
        r_now, v_now = r_next, at
        if kind == switch:
            fore -= 1
            top += 1
            switched = True
            continue
        covered.append(c)
        floor[c] = z
        d = distance(c)
        jump = 0.0
        if r_next > entry(c, z):
            jump = max(0.0, level(r_now, d) - z)
        if v_now + jump >= volume:
            last, r_end = c, r_now
            break
        v_now += jump
        if d > r_now:
            fore += 1
            heapq.heappush(events, (d, switch, d2, c, 0.0))
        else:
            top += 1
        if outlet[c]:
            held_back = held_back or any(
                nb not in queued and water.sea[nb] for nb, _ in neighbours[c]
            )
            continue
        for nb, _ in neighbours[c]:
            if nb not in queued and water.sea[nb]:
                queued.add(nb)
                under = max(ground(nb), ground(c)) if outlet[nb] else ground(nb)
                heapq.heappush(
                    events, (max(entry(nb, under), r_now), enter, dist2(nb), nb, under)
                )
    else:  # no event remains
        shut_in, r_end = True, r_now
    if r_end is None:
        r_end = r_now + (volume - v_now) / (foreset * fore + topset * top)

    before = {c: ground(c) for c in covered}
    deposit: dict[int, float] = {}
    total = CompensatedSum()
    for c in covered:
        dep = 0.0 if c == last else max(0.0, level(r_end, distance(c)) - floor[c])
        deposit[c] = dep
        total.add(dep)
    rest = volume - total.value()
    leaves = shut_in and rest > 0.0  # off the map, so no cell takes it
    if not leaves:
        if last is not None and rest >= 0.0:
            target = last
        else:
            target = min((c for c in covered if not outlet[c]), key=lambda c: (-deposit[c], c))
        deposit[target] = max(0.0, deposit[target] + rest)
    for c in covered:
        if deposit[c] != 0.0 and not outlet[c]:
            sediment[c] = sediment[c] + deposit[c]
    stats["delta fans with a switch of slope"] += switched
    stats["delta fans with an outlet cell"] += any(outlet[c] for c in covered)
    stats["delta fans held back at an outlet cell"] += held_back
    stats["delta fans with an edge floor raised"] += any(
        outlet[c] and floor[c] > before[c] for c in covered
    )
    stats["delta fans with a partly covered last cell"] += last is not None
    stats["delta fans shut in"] += leaves


def fill_deltas(
    case: Case,
    water: Water,
    arrival: dict[int, float],
    bedrock: list[float],
    sediment: list[float],
    stats,
    outlet: list[bool],
    neighbours,
) -> None:
    """ORDER of deltas.hpp, then THE SHARE and each source's fan."""
    sources = sorted((c for c in arrival if arrival[c] > 0.0), key=lambda c: (-arrival[c], c))
    stats["delta sources"] = len(sources)
    was_below = [c for c in range(len(bedrock)) if water.sea[c] and bedrock[c] + sediment[c] <= SEA_LEVEL_M]
    for mouth in sources:
        kept = case.kept_share * arrival[mouth]
        if kept > 0.0:
            fill_fan(case, water, outlet, neighbours, mouth, kept, bedrock, sediment, stats)
    stats["sea cells raised above sea level"] = sum(
        1 for c in was_below if bedrock[c] + sediment[c] > SEA_LEVEL_M
    )
