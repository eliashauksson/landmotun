"""The slope collapse of check_step.py, written from src/sim/landslides.hpp (LIMITS, THE STAGE, CUT, RUNOUT, SWEEPS, GATHERING)."""

from __future__ import annotations

import math

from step_case import (
    Case,
    CompensatedSum,
    Water,
    split_into_layers,
)


MAX_LANDSLIDE_SWEEPS = 10_000  # max_landslide_sweeps in landslides.hpp
LANDSLIDE_TOLERANCE_M = 1e-3  # landslide_tolerance_m in landslides.hpp
LANDSLIDE_TRACE_M = 1e-6  # landslide_trace_m in landslides.hpp
# The neighbours in the order of GATHERING: w, e, s, n, sw, ne, se, nw.
SIDES = ((-1, 0), (1, 0), (0, -1), (0, 1), (-1, -1), (1, 1), (1, -1), (-1, 1))


def gathered(v: list[float]) -> float:
    return ((v[0] + v[1]) + (v[2] + v[3])) + ((v[4] + v[5]) + (v[6] + v[7]))


class Slopes:
    """LANDSLIDES of landslides.hpp, on bedrock and sediment in place."""

    def __init__(
        self,
        case: Case,
        water: Water,
        bedrock: list[float],
        sediment: list[float],
        lake_exit: dict[int, int],
        creep: dict[int, CompensatedSum],
        arrival: dict[int, float],
        rivers: list[bool] | None,
        handed: list[float],
        stats,
    ) -> None:
        nx, ny, dx = case.nx, case.ny, case.dx
        self.case, self.water, self.stats = case, water, stats
        self.bedrock, self.sediment = bedrock, sediment
        self.lake_exit, self.creep, self.arrival = lake_exit, creep, arrival
        self.rivers, self.handed = rivers, handed
        self.ls, self.soft, self.hard = case.slide_slopes
        self.count = nx * ny
        self.sides: list[list[tuple[int, int, float]]] = []  # per cell: side, neighbour, distance
        for c in range(self.count):
            i, j = c % nx, c // nx
            self.sides.append(
                [
                    (s, (j + dj) * nx + i + di, dx if s < 4 else dx * math.sqrt(2.0))
                    for s, (di, dj) in enumerate(SIDES)
                    if 0 <= i + di < nx and 0 <= j + dj < ny
                ]
            )
        self.fixed = [
            water.wet[c] or (rivers is not None and rivers[c]) for c in range(self.count)
        ]
        self.free = [c for c in range(self.count) if not self.fixed[c]]
        self.value = [
            water.filled[c] if water.wet[c] else bedrock[c] + sediment[c]
            for c in range(self.count)
        ]
        self.out: dict[int, float] = {}  # what a cell passes on
        self.total: dict[int, float] = {}  # and the sum of its weights

    def stable(self, c: int, v: list[float]) -> float:
        """F of THE STAGE."""
        rock = self.hard if self.case.rock[c] < 1.0 else self.soft
        ts = tr = math.inf
        for _, nb, d in self.sides[c]:
            ts = min(ts, v[nb] + self.ls * d)
            tr = min(tr, v[nb] + rock * d)
        return max(ts, min(self.bedrock[c], tr))

    def failing(self) -> list[tuple[int, float]]:
        found = [(c, self.stable(c, self.value)) for c in self.free]
        return [(c, s) for c, s in found if self.value[c] - s > LANDSLIDE_TOLERANCE_M]

    def slope(self, c: int, nb: int, d: float) -> float:
        drop = self.value[c] - self.value[nb]
        return drop / d if drop > 0.0 else 0.0

    def surplus(self, c: int, nb: int, d: float) -> float:
        over = (self.value[c] - self.value[nb]) - self.ls * d
        return over if over > 0.0 else 0.0

    def weights(self, c: int, weight) -> list[float]:
        w = [0.0] * 8
        for s, nb, d in self.sides[c]:
            w[s] = weight(c, nb, d)
        return w

    def inflow(self, c: int, weight) -> float:
        parts = [0.0] * 8
        for s, nb, d in self.sides[c]:
            if nb in self.out and (towards := weight(nb, c, d)) > 0.0:
                parts[s] = self.out[nb] * (towards / self.total[nb])
        return gathered(parts)

    def leave(self, received: list[tuple[int, float]]) -> None:
        """WHAT REACHES A FIXED CELL, given in increasing index."""
        for c, got in received:
            if c in self.lake_exit:
                self.creep.setdefault(self.lake_exit[c], CompensatedSum()).add(got)
                self.stats["lake cells that debris reached"] += 1
            elif self.rivers is not None and self.rivers[c]:
                self.handed[c] = self.handed[c] + got
                self.stats["river cells that debris reached"] += 1
            elif self.water.sea[c]:
                self.stats["sea cells that debris reached"] += 1
                if c in self.arrival:
                    self.arrival[c] += got

    def change(self, c: int, after: float) -> None:
        """Lowers c to `after`, by TWO LAYERS."""
        split_into_layers(self.bedrock, self.sediment, c, self.value[c], after)
        self.value[c] = self.bedrock[c] + self.sediment[c]

    def add(self, c: int, amount: float) -> None:
        self.sediment[c] = self.sediment[c] + amount
        self.value[c] = self.bedrock[c] + self.sediment[c]

    def cut(self) -> dict[int, float]:
        """CUT. Returns what each lowered cell lost."""
        t = list(self.value)
        while True:
            lower = {c: s for c in self.free if (s := self.stable(c, t)) < t[c]}
            if not lower:
                break
            for c, s in lower.items():
                t[c] = s
        lost: dict[int, float] = {}
        for c in self.free:
            if t[c] != self.value[c]:
                lost[c] = self.value[c] - t[c]
                self.stats["hard rock cells lowered by slides"] += self.case.rock[c] < 1.0
                self.change(c, t[c])
        self.stats["cells lowered by slides"] += len(lost)
        return lost

    def runout(self, cut: dict[int, float]) -> None:
        deposits: dict[int, float] = {}
        for c in sorted(self.free, key=lambda c: -self.value[c]):
            got = self.inflow(c, self.slope)
            own = cut.get(c, 0.0)
            if got == 0.0 and own == 0.0:
                continue
            slopes = self.weights(c, self.slope)
            steepest = max(slopes)
            passed = 0.0
            if steepest == 0.0:
                dep = got + own
            else:
                dep, rest = 0.0, got
                if steepest < self.ls:
                    ratio = steepest / self.ls
                    dep = got * (1.0 - ratio * ratio)
                    rest = got - dep
                if rest <= LANDSLIDE_TRACE_M:
                    dep, rest = got, 0.0
                passed = rest + own
            if dep > 0.0:
                deposits[c] = dep
            if passed > 0.0:
                self.out[c] = passed
                self.total[c] = gathered(slopes)
        reached = [(c, self.inflow(c, self.slope)) for c in range(self.count) if self.fixed[c]]
        self.leave([(c, got) for c, got in reached if got != 0.0])
        for c, dep in deposits.items():
            self.add(c, dep)
        self.stats["cells that kept debris"] += len(deposits)

    def sweep(self, found: list[tuple[int, float]]) -> None:
        """One sweep of SWEEPS, of the failing cells and their F."""
        self.out.clear()
        self.total.clear()
        for c, s in found:
            self.out[c] = self.value[c] - (self.value[c] - 0.5 * (self.value[c] - s))
            self.total[c] = gathered(self.weights(c, self.surplus))
        got = [(c, self.inflow(c, self.surplus)) for c in range(self.count)]
        got = [(c, v) for c, v in got if v != 0.0]
        self.leave([(c, v) for c, v in got if self.fixed[c]])
        for c, m in self.out.items():
            self.change(c, self.value[c] - m)
        for c, v in got:
            if not self.fixed[c]:
                self.add(c, v)

    def collapse(self) -> None:
        """THE STAGE."""
        if not self.failing():
            return
        self.runout(self.cut())
        for _ in range(MAX_LANDSLIDE_SWEEPS):
            found = self.failing()
            if not found:
                return
            self.stats["landslide sweeps"] += 1
            self.sweep(found)
