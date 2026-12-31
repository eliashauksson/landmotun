"""What check_step.py puts back after the rivers: lakes filling (src/sim/lakes.hpp,
FILLING, FANS, LEVEL FILL), the deltas (src/sim/deltas.hpp, THE SHARE, ORDER), the fans
of both (src/sim/fan.hpp, SHAPE, ROUGHNESS, FILL, DEPOSITS) and the marshes
(src/sim/marshes.hpp, MARSHES). Deltas and marshes stand in a sea at THE LEVEL OF A STEP
(src/sim/evolution.hpp), which is that of the water."""

from __future__ import annotations

import heapq
import math
from dataclasses import dataclass

from step_case import (
    Case,
    CompensatedSum,
    Lakes,
    Water,
)


EXIT_NUDGE_ULPS = 8.0  # exit_nudge_ulps in lakes.hpp
MIN_DELTA_SLOPE = 1e-6  # min_delta_slope in core/config.hpp
MARSH_HEIGHT_M = 0.5  # marsh_height_m in marshes.hpp
MARSH_LEAST_SEDIMENT_M = 1.0  # marsh_least_sediment_m there


def raise_to_top(bedrock: float, start: float, top: float) -> float:
    """FILLING of lakes.hpp: the sediment of a full lake cell, at or above top in sum."""
    s = start
    while bedrock + s < top:
        deficit = top - (bedrock + s)
        s = max(math.nextafter(s, math.inf), s + deficit)
    return s


@dataclass
class Basin:
    """What a fan is built in (fan.hpp), with its slopes and roughness."""

    nx: int
    dx: float
    cells: set[int]
    level: float  # L, of its water
    outlet: set[int]
    topset: float
    foreset: float
    roughness: float
    land: frozenset[int] = frozenset()  # LAND of THE BACKFILL; empty without it


@dataclass
class Fan:
    """What fill_fan did: what the fan kept, and what the counts ask."""

    placed: float
    shut_in: bool  # with a rest that was not laid down
    switched: bool
    held_back: bool  # an outlet cell kept it from a cell of the basin
    at_outlet: bool
    floor_raised: bool
    partly: bool  # it has a LAST CELL
    land_raised: int  # LAND cells that took rock
    ended_below_land: bool  # shut in with LAND still queued


def lake_fans(
    case: Case,
    lakes: Lakes,
    neighbours,
    bedrock: list[float],
    sediment: list[float],
    river: dict[int, float],
    inflow: dict[int, float],
    stats,
) -> dict[int, float]:
    """FANS of lakes.hpp: what the fans of each group that has any placed, by its exit."""
    top = lakes.top
    cells: dict[int, set[int]] = {}
    for c, x in lakes.exit.items():
        cells.setdefault(x, set()).add(c)
    placed: dict[int, float] = {}
    under = [c for c in lakes.exit if bedrock[c] + sediment[c] <= top[c]]
    for x, group in cells.items():
        sources = sorted((c for c in group if inflow[c] > 0.0), key=lambda c: (-inflow[c], c))
        if not (river.get(x, 0.0) > 0.0 and sources):
            continue
        total = CompensatedSum()
        for c in sources:
            total.add(inflow[c])
        share = river[x] / total.value()
        basin = Basin(
            case.nx, case.dx, group, top[sources[0]], set(), case.lake_topset, case.foreset, 0.0
        )
        kept = CompensatedSum()
        rest_left = False
        for c in sources:
            fan = fill_fan(basin, neighbours, c, inflow[c] * share, bedrock, sediment)
            kept.add(fan.placed)
            rest_left = rest_left or fan.shut_in
            stats["lake fans"] += 1
        placed[x] = kept.value()
        stats["lakes with rock no fan had room for"] += rest_left
    stats["lake cells raised above their water"] = sum(
        1 for c in under if bedrock[c] + sediment[c] > top[c]
    )
    return placed


def fill_lakes(
    case: Case,
    water: Water,
    lakes: Lakes,
    bedrock: list[float],
    sediment: list[float],
    river: dict[int, float],
    creep: dict[int, CompensatedSum],
    inflow: dict[int, float] | None,
    stats,
    neighbours,
) -> None:
    """FILLING of lakes.hpp; with an inflow by its FANS and LEVEL FILL."""
    top = lakes.top
    room = lakes.room
    placed: dict[int, float] = {}
    space: dict[int, CompensatedSum] = {}  # the open of LEVEL FILL
    if inflow is not None:
        placed = lake_fans(case, lakes, neighbours, bedrock, sediment, river, inflow, stats)
        room = {c: max(0.0, top[c] - (bedrock[c] + sediment[c])) for c in lakes.exit}
        for c in sorted(lakes.exit):  # increasing index
            space.setdefault(lakes.exit[c], CompensatedSum()).add(room[c])
    fraction: dict[int, float] = {}
    for x, capacity in lakes.capacity.items():
        if not capacity > 0.0:
            continue
        took = river.get(x, 0.0)
        remaining = capacity - took
        given = creep[x].value() if x in creep else 0.0
        if inflow is not None:
            rest = took - placed.get(x, 0.0)
            level = min(given, remaining) + max(0.0, rest)
            left = space[x].value()
            fraction[x] = 1.0 if level >= left else level / left
            stats["lakes level-filled after fans"] += x in placed and level > 0.0 < left
        elif given >= remaining:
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
        if f == 0.0 or (inflow is not None and room[c] == 0.0):
            continue
        before = sediment[c]
        if f < 1.0:
            sediment[c] = before + f * room[c]
        else:
            to = top[c]
            exit_ground = bedrock[x] + sediment[x]
            if (
                exit_ground > to
                and exit_ground - to <= EXIT_NUDGE_ULPS * (math.nextafter(to, math.inf) - to)
            ):
                to = exit_ground  # a lake is not left a rounding below its exit
            sediment[c] = raise_to_top(bedrock[c], before + room[c], to)


def splitmix64_mix(z: int) -> int:
    """splitmix64_mix of src/core/rng.hpp."""
    mask = (1 << 64) - 1
    z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9) & mask
    z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & mask
    return z ^ (z >> 31)


def offset(amplitude: float, c: int) -> float:
    """The o of ROUGHNESS, fan.hpp, for a = amplitude."""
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
    basin: Basin,
    neighbours,
    source: int,
    volume: float,
    bedrock: list[float],
    sediment: list[float],
) -> Fan:
    """SHAPE, ROUGHNESS, FILL and DEPOSITS of fan.hpp for one source; volume is its K."""
    nx, dx, water_level = basin.nx, basin.dx, basin.level
    topset, foreset, outlet = basin.topset, basin.foreset, basin.outlet

    def dist2(c: int) -> int:
        return (c % nx - source % nx) ** 2 + (c // nx - source // nx) ** 2

    def distance(c: int) -> float:
        return dx * math.sqrt(float(dist2(c)))

    amplitude = basin.roughness * topset * dx

    def ground(c: int) -> float:
        return (bedrock[c] - offset(amplitude, c)) + sediment[c]

    def level(r: float, d: float) -> float:
        return water_level + (topset if r >= d else foreset) * (r - d)

    def entry(c: int, z: float) -> float:
        return distance(c) + (z - water_level) / (topset if z > water_level else foreset)

    switch, enter = 0, 1
    events = [(entry(source, ground(source)), enter, 0, source, ground(source))]
    queued = {source}
    covered: list[int] = []
    floor: dict[int, float] = {}
    r_now = events[0][0]
    v_now = 0.0
    fore = top = 0
    last = None
    switched = False
    held_back = False
    shut_in = False
    ended_below_land = False
    waiting = {source}  # cells of the basin that are queued and not covered
    while events:
        if (
            events[0][0] > r_now
            and fore == 0
            and not waiting
        ):
            shut_in, r_end, ended_below_land = True, r_now, True
            break
        rate = foreset * fore + topset * top
        r_next, kind, d2, c, z = events[0]
        at = v_now + rate * (r_next - r_now)
        if not at < volume:
            r_end = r_now + (volume - v_now) / rate
            break
        heapq.heappop(events)
        r_now, v_now = r_next, at
        if kind == switch:
            fore -= 1
            top += 1
            switched = True
            continue
        covered.append(c)
        waiting.discard(c)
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
        if c in outlet:
            held_back = held_back or any(
                nb not in queued and nb in basin.cells for nb, _ in neighbours[c]
            )
            continue
        for nb, _ in neighbours[c]:
            if c in basin.land and nb in outlet:
                continue
            if nb not in queued and (nb in basin.cells or nb in basin.land):
                queued.add(nb)
                if nb in basin.cells:
                    waiting.add(nb)
                under = max(ground(nb), ground(c)) if nb in outlet else ground(nb)
                heapq.heappush(
                    events, (max(entry(nb, under), r_now), enter, dist2(nb), nb, under)
                )
    else:  # no event remains
        shut_in, r_end = True, r_now

    before = {c: ground(c) for c in covered}
    deposit: dict[int, float] = {}
    total = CompensatedSum()
    for c in covered:
        dep = 0.0 if c == last else max(0.0, level(r_end, distance(c)) - floor[c])
        deposit[c] = dep
        total.add(dep)
    rest = volume - total.value()
    leaves = shut_in and rest > 0.0  # not laid down, so no cell takes it
    if not leaves:
        if last is not None and rest >= 0.0:
            target = last
        else:
            target = min((c for c in covered if c not in outlet), key=lambda c: (-deposit[c], c))
        deposit[target] = max(0.0, deposit[target] + rest)
    exported = CompensatedSum()
    for c in covered:
        if deposit[c] == 0.0:
            continue
        if c in outlet:
            exported.add(deposit[c])
        else:
            sediment[c] = sediment[c] + deposit[c]
    if leaves:
        exported.add(rest)
    return Fan(
        placed=volume - exported.value(),
        shut_in=leaves,
        switched=switched,
        held_back=held_back,
        at_outlet=any(c in outlet for c in covered),
        floor_raised=any(c in outlet and floor[c] > before[c] for c in covered),
        partly=last is not None,
        land_raised=sum(1 for c in covered if c in basin.land and deposit[c] > 0.0),
        ended_below_land=ended_below_land,
    )


def fill_deltas(
    case: Case,
    water: Water,
    arrival: dict[int, float],
    bedrock: list[float],
    sediment: list[float],
    stats,
    outlet: list[bool],
    neighbours,
) -> float:
    """ORDER of deltas.hpp, then THE SHARE and each source's fan. Returns the mud of
    marshes.hpp: the B of all sources."""
    sources = sorted((c for c in arrival if arrival[c] > 0.0), key=lambda c: (-arrival[c], c))
    stats["delta sources"] = len(sources)
    basin = Basin(
        case.nx,
        case.dx,
        {c for c, sea in enumerate(water.sea) if sea},
        water.level,
        {c for c, edge in enumerate(outlet) if edge},
        case.topset,
        case.foreset,
        case.roughness,
        frozenset(
            c
            for c in range(len(bedrock))
            if case.sea_rises and not water.base[c] and not water.lake_depth[c] > 0.0
        ),
    )
    was_below = [
        c
        for c in range(len(bedrock))
        if water.sea[c] and bedrock[c] + sediment[c] <= water.level
    ]
    mud = CompensatedSum()
    for mouth in sources:
        kept = case.kept_share * arrival[mouth]
        mud.add(arrival[mouth] - kept)
        if not kept > 0.0:
            continue
        fan = fill_fan(basin, neighbours, mouth, kept, bedrock, sediment)
        stats["delta fans with a switch of slope"] += fan.switched
        stats["delta fans with an outlet cell"] += fan.at_outlet
        stats["delta fans held back at an outlet cell"] += fan.held_back
        stats["delta fans with an edge floor raised"] += fan.floor_raised
        stats["delta fans with a partly covered last cell"] += fan.partly
        stats["delta fans shut in"] += fan.shut_in
        stats["land cells raised by deltas"] += fan.land_raised
        stats["delta fans that end below land"] += fan.ended_below_land
    stats["sea cells raised above sea level"] = sum(
        1 for c in was_below if bedrock[c] + sediment[c] > water.level
    )
    return mud.value()


def fill_marshes(
    water: Water,
    rises: list[float],
    mud: float,
    bedrock: list[float],
    sediment: list[float],
    stats,
) -> None:
    """MARSHES of marshes.hpp, on the ground as the deltas left it."""
    top = water.level + MARSH_HEIGHT_M
    needs: dict[int, float] = {}
    for c in range(len(bedrock)):
        if water.base[c] or not sediment[c] >= MARSH_LEAST_SEDIMENT_M:
            continue
        need = min(-rises[c], top - (bedrock[c] + sediment[c]))
        if need > 0.0:
            needs[c] = need
    wanted = CompensatedSum()
    for need in needs.values():  # in increasing cell index
        wanted.add(need)
    if not (mud > 0.0 and wanted.value() > 0.0):
        return
    part = min(1.0, mud / wanted.value())
    raised = []
    for c, need in needs.items():
        d = part * need
        if d > 0.0:
            sediment[c] = sediment[c] + d
            raised.append(c)
    stats["marsh cells"] = len(raised)
    stats["marsh cells short of mud"] = len(raised) if part < 1.0 else 0
    stats["marsh cells under a lake"] = sum(water.lake_depth[c] > 0.0 for c in raised)
    stats["marsh cells up to the top"] = sum(needs[c] < -rises[c] for c in raised)
