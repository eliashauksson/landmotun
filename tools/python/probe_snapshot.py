"""Print what a .lmsnap snapshot holds at one cell, to compare with the app's probe.

Usage: tools/.venv/bin/python tools/python/probe_snapshot.py FILE I J

I counts cells from the west edge and J from the south edge, as the probe does.
Numbers are printed with Python's repr, which the probe's numbers in brackets
match digit for digit. This reads the saved fields only: it checks that the
probe shows the right cell and units, not that the values are right.

The app's Save and `lmcli route --save` write the fields it needs. Flow
directions are not among them: only `--routing` (of `lmcli route` or `run`) saves
the receivers, for check_routing.py, and this script does not print them.
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

from lmio import read_snapshot

FIELDS = ("bedrock", "sediment", "lake_depth_m", "drainage_area_m2", "discharge_m3_s")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("file", type=Path)
    parser.add_argument("i", type=int, help="cell index from the west edge")
    parser.add_argument("j", type=int, help="cell index from the south edge")
    args = parser.parse_args()

    try:
        s = read_snapshot(args.file)
    except (OSError, ValueError) as e:
        print(f"FAIL: {e}", file=sys.stderr)
        return 1
    # Checked here: NumPy would count a negative index from the far edge.
    if not (0 <= args.i < s.nx and 0 <= args.j < s.ny):
        print(f"FAIL: cell ({args.i}, {args.j}) is outside the {s.nx} x {s.ny} grid", file=sys.stderr)
        return 1
    missing = [name for name in FIELDS if name not in s.fields]
    if missing:
        print(f"FAIL: the snapshot has no field {', '.join(missing)}", file=sys.stderr)
        return 1

    # Rows are j, south first (lmio.read_snapshot).
    at = {name: float(s.fields[name][args.j, args.i]) for name in FIELDS}
    x_km = (s.origin_x_m + (args.i + 0.5) * s.dx_m) / 1000
    y_km = (s.origin_y_m + (args.j + 0.5) * s.dx_m) / 1000
    area = at["drainage_area_m2"]
    print(f"cell ({args.i}, {args.j}), centre x {x_km:.3f} km, y {y_km:.3f} km")
    print(f"elevation   {at['bedrock'] + at['sediment']!r} m")
    print(f"lake depth  {at['lake_depth_m']!r} m   (0.0 on dry ground and on sea)")
    print(f"area        {area / 1e6:.6g} km2  ({area!r} m2)")
    print(f"discharge   {at['discharge_m3_s']!r} m3/s")
    return 0


if __name__ == "__main__":
    sys.exit(main())
