"""Measures of the coast of a routed map: how crooked it is, its arms of the sea, and its
ponds and islands. M4f reports them beside a real coast (study_sea.py). The conventions of
landform.py hold here too: a map is what `cells_of` returns, the same code measures our maps
and real land, and only maps of equal cell size are compared, as all of these measures depend
on it. A grid is (ny, nx), its row 0 in the south.

  sea              sea_of of landform.py: what routing found from the map's edge. Ground
                   under the sea's height that land cuts off is a lake and does not count
  shore            sea cells with a cell that is not sea among their 8 neighbours, without
                   the map's outermost cells
  length at a      the number of boxes of that side that hold shore, times the side: the
  box size         mean of two grids of boxes, the second moved by half a box (whole cells)
                   in both directions
  crook            the length with boxes of FINE_M over that with boxes of COARSE_M. Close
                   to 1 for a straight coast (0.89 to 0.97, as the large boxes stick out
                   over the map's edge); it grows as cells get smaller. Read only where
                   FINE_M is a whole number of cells
  open water       the sea cells covered by a disc of radius OPEN_M (in whole cells) that
                   lies wholly in the sea. Beyond the map's edge the map goes on as at its
                   edge
  arm              a part, connected over 8 neighbours, of the sea that is not open water
  its length       that of the longest of the shortest D8 paths from its cells to open
                   water, through sea cells that are not open water; the step onto open
                   water counts. 0 for a part without open water beside it. True along a
                   row, a column or a diagonal, and up to 8 % too long between them
  coast            the cells that are not sea with a sea cell among their 8 neighbours; its
                   length is their number times the cell size. Ponds and islands are given
                   for every 100 km of it, and are NaN without coast
  small            a group of cells of at most SMALL_M2 in all
  pond             a small group, touching over 8 neighbours, of cells that are not sea and
                   lie at or below the sea's level or under more than DRAWN_DEPTH_M of water,
                   with a cell near the sea: within NEAR_M of it, as round(NEAR_M / cell
                   size) steps over 8 neighbours
  drawn pond       the same of cells that are not sea under DRAWN_DEPTH_M of water or more,
                   as the app draws them
  island           a small group, touching along the cells' sides, of cells that are not sea
"""

from __future__ import annotations

import heapq
import math

import numpy as np

from landform import DRAWN_DEPTH_M, sea_of

FINE_M, COARSE_M = 200.0, 6400.0
OPEN_M = 1500.0
ARM_LEAST_M = 5000.0
SMALL_M2 = 1e6
NEAR_M = 2000.0
SIDES = ((0, 1), (0, -1), (1, 0), (-1, 0))
AROUND = SIDES + ((1, 1), (1, -1), (-1, 1), (-1, -1))


def beside(mask) -> np.ndarray:
    """The cells with a cell of the mask among their 8 neighbours."""
    ny, nx = mask.shape
    padded, out = np.pad(mask, 1), np.zeros_like(mask)
    for dj, di in AROUND:
        out |= padded[1 + dj : 1 + dj + ny, 1 + di : 1 + di + nx]
    return out


def within(mask, radius: int) -> np.ndarray:
    """The cells whose distance to a cell of the mask is at most `radius` cells."""
    ny, nx = mask.shape
    # Along each row, how many cells of the mask are left of and at each place.
    count = np.cumsum(np.pad(mask, ((0, 0), (radius + 1, radius))), axis=1, dtype=np.int32)
    out = np.zeros_like(mask)
    for dj in range(-radius, radius + 1):
        half = math.isqrt(radius * radius - dj * dj)
        right, left = radius + 1 + half, radius - half
        row = count[:, right : right + nx] > count[:, left : left + nx]
        out[max(dj, 0) : ny + min(dj, 0)] |= row[max(-dj, 0) : ny + min(-dj, 0)]
    return out


def shore_of(sea) -> np.ndarray:
    shore = sea & beside(~sea)
    shore[[0, -1]] = False
    shore[:, [0, -1]] = False
    return shore


def shore_length_m(shore, dx_m: float, side_m: float) -> float:
    k = round(side_m / dx_m)
    j, i = np.nonzero(shore)
    across = shore.shape[1] + k  # more than the boxes of a row
    boxes = [np.unique((j + by) // k * across + (i + by) // k).size for by in (0, k // 2)]
    return sum(boxes) / 2.0 * side_m


def open_water(sea, dx_m: float) -> np.ndarray:
    radius = round(OPEN_M / dx_m)
    # A disc that covers a cell of the map has its middle in this frame, and what it covers
    # outside the frame goes on as in it.
    framed = np.pad(sea, radius, mode="edge")
    middles = ~within(~framed, radius)
    return within(middles, radius)[radius:-radius, radius:-radius]


def touching(index: np.ndarray, nx: int, corners: bool = True) -> list[np.ndarray]:
    """The cells of `index` in groups that touch, at corners too or only along a side."""
    around = AROUND if corners else SIDES
    left = set(index.tolist())
    groups = []
    while left:
        group = [left.pop()]
        for c in group:  # grows while it is read
            i, j = c % nx, c // nx
            for nb in ((j + dj) * nx + i + di for dj, di in around if 0 <= i + di < nx):
                if nb in left:
                    left.remove(nb)
                    group.append(nb)
        groups.append(np.array(group))
    return groups


def arm_lengths_m(sea, dx_m: float) -> list[float]:
    """The length of every arm, the longest first; empty without."""
    is_open = open_water(sea, dx_m)
    narrow = sea & ~is_open
    # With a border, so that nothing goes on at the opposite edge.
    across = sea.shape[1] + 2
    links = [(dj * across + di, math.hypot(dj, di)) for dj, di in AROUND]
    index = np.flatnonzero(np.pad(narrow, 1))
    arms = set(index.tolist())
    # The shortest path from open water to each cell, in cells.
    far = dict.fromkeys(np.flatnonzero(np.pad(is_open & beside(narrow), 1)).tolist(), 0.0)
    heap = [(0.0, c) for c in far]
    while heap:
        length, c = heapq.heappop(heap)
        if length > far[c]:
            continue
        for by, step in links:
            if c + by in arms and length + step < far.get(c + by, math.inf):
                far[c + by] = length + step
                heapq.heappush(heap, (length + step, c + by))
    return sorted((dx_m * max(far.get(c, 0.0) for c in part.tolist())
                   for part in touching(index, across)), reverse=True)  # fmt: skip


def sea_share(cells) -> float:
    """The sea's share of the map in %."""
    snapshot, _, z, _, base, _ = cells
    return 100.0 * float(sea_of(z, base, snapshot.sea_level_m).mean())


def coast_measures(cells) -> dict[str, float]:
    """The sea's share of the map in %, the crook (NaN without shore or where cells do not
    fill FINE_M), the arms of ARM_LEAST_M or longer, and the longest arm (0 without)."""
    snapshot, _, z, _, base, _ = cells
    dx = snapshot.dx_m
    sea = sea_of(z, base, snapshot.sea_level_m).reshape(snapshot.ny, snapshot.nx)
    shore = shore_of(sea)
    crook = math.nan
    if shore.any() and (FINE_M / dx).is_integer():
        crook = shore_length_m(shore, dx, FINE_M) / shore_length_m(shore, dx, COARSE_M)
    lengths = arm_lengths_m(sea, dx)
    return {
        "sea_pct": sea_share(cells),
        "crook": crook,
        "arms": sum(length >= ARM_LEAST_M for length in lengths),
        "longest_arm_km": lengths[0] / 1000.0 if lengths else 0.0,
    }


def pond_measures(cells) -> dict[str, float]:
    """The ponds, the drawn ponds and the islands for every 100 km of coast."""
    snapshot, f, z, _, base, _ = cells
    dx, shape = snapshot.dx_m, (snapshot.ny, snapshot.nx)
    is_sea = sea_of(z, base, snapshot.sea_level_m)
    sea = is_sea.reshape(shape)
    near = sea
    for _ in range(round(NEAR_M / dx)):
        near = near | beside(near)
    near = near.reshape(-1)
    depth = f["lake_depth_m"]

    def small(mask, corners: bool) -> list[np.ndarray]:
        groups = touching(np.flatnonzero(mask), snapshot.nx, corners)
        return [group for group in groups if group.size * dx * dx <= SMALL_M2]

    def ponds(low) -> int:
        return sum(bool(near[group].any()) for group in small(~is_sea & low, True))

    coast_km = int((~sea & beside(sea)).sum()) * dx / 1000.0
    counts = {
        "ponds": ponds((z <= snapshot.sea_level_m) | (depth > DRAWN_DEPTH_M)),
        "drawn_ponds": ponds(depth >= DRAWN_DEPTH_M),
        "islands": len(small(~is_sea, False)),
    }
    return {name: 100.0 * count / coast_km if coast_km > 0.0 else math.nan
            for name, count in counts.items()}  # fmt: skip
