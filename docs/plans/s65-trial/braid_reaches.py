#!/usr/bin/env python3
"""S47a's start condition on finished worlds: which rivers could braid, and in how long reaches.

Usage: tools/.venv/bin/python docs/plans/s65-trial/braid_reaches.py SNAPSHOT...

The snapshots need their routing (`lmcli run --routing`). A river cell counts as in
landform_valleys.py (braiding_shares): it drains 10 km2, is over the braiding line, has
gravel, and room for a bed, by the floor the simulation stores or by the ground. A REACH is a
line of such cells, each the receiver of the one before; where two meet, the longer one goes
on. Its length is that of its links. Written in place of S59's scripts, which are on the
laptop only; the plan's Execute notes compare the two.
"""
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools" / "python"))
from landform import cells_of, slopes, steps_to_receiver  # noqa: E402
from landform_valleys import (  # noqa: E402
    GRAVEL_M, RIVER_AREA_M2, ROOM_WIDTHS, braiding_shares, over_braiding_line, river_width_m,
    room_beside, stored_floors, valley_rivers)  # fmt: skip


def reach_lengths_km(good: np.ndarray, receiver: np.ndarray, link_m: np.ndarray,
                     area: np.ndarray) -> np.ndarray:  # fmt: skip
    """The length of every reach. `good` holds cell indices, `link_m` their links' lengths."""
    order = np.argsort(area[good], kind="stable")  # downstream cells drain more
    is_good = np.zeros(area.size, bool)
    is_good[good] = True
    above = np.zeros(area.size)  # the longest reach that ends in a cell
    lengths = []
    for n in order:
        c, to = int(good[n]), int(receiver[good[n]])
        length = above[c] + link_m[n]
        if not is_good[to]:
            lengths.append(length)
        elif length > above[to]:
            if above[to] > 0.0:
                lengths.append(above[to])
            above[to] = length
        else:
            lengths.append(length)
    return np.array(lengths) / 1000.0


def main() -> None:
    print("world | river cells | could braid, stored / ground % | reaches from 1 km, from 3 km, "
          "longest km: stored | the same: ground")
    for name in sys.argv[1:]:
        cells = cells_of(Path(name))
        snapshot, f, _, receiver, _, _ = cells
        index = valley_rivers(cells, RIVER_AREA_M2)
        q = f["discharge_m3_s"][index]
        line = over_braiding_line(slopes(snapshot, f, f["filled_m"], receiver, index)[1], q)
        water = river_width_m(q)
        fit = line & (f["sediment"][index] >= GRAVEL_M)
        stored = stored_floors(cells, index)
        rooms = {"ground": room_beside(cells, index) >= ROOM_WIDTHS * water}
        if stored is not None:
            rooms["stored"] = stored >= 2.0 * ROOM_WIDTHS * water
        shares = braiding_shares(cells)
        out = []
        for kind in ("stored", "ground"):
            if kind not in rooms:
                out.append("-")
                continue
            good = index[fit & rooms[kind]]
            km = reach_lengths_km(good, receiver, steps_to_receiver(snapshot, receiver, good),
                                  f["drainage_area_m2"])  # fmt: skip
            out.append(f"{(km >= 1).sum()}, {(km >= 3).sum()}, {km.max(initial=0.0):.1f}")
        print(f"{name} | {index.size} | {shares['gravel']:.1f} / {shares['ground_gravel']:.2f} | "
              + " | ".join(out), flush=True)


if __name__ == "__main__":
    # A made-up river first: 5 cells in a line, a side stream of 2 that joins the 4th.
    #   0 -> 1 -> 2 -> 3 -> 4 -> 7 (not good), 5 -> 6 -> 3; links of 1 km: 5 and 2 km.
    to = np.array([1, 2, 3, 4, 7, 6, 3, 7])
    area = np.array([1.0, 2, 3, 7, 8, 1, 2, 9])
    made = reach_lengths_km(np.arange(7), to, np.full(7, 1000.0), area)
    if sorted(made.tolist()) != [2.0, 5.0]:
        sys.exit(f"the made-up river gives {made}")
    main()
