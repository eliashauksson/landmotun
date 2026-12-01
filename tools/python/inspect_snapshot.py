"""List the contents of a .lmsnap snapshot and optionally plot its bedrock.

Usage: tools/.venv/bin/python tools/python/inspect_snapshot.py FILE [--plot OUT.png]

Reading verifies the header and field checksums.
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

from lmio import Snapshot, read_snapshot


def describe(s: Snapshot) -> None:
    print(f"format version  {s.format_version}")
    print(f"written by      {s.program_version}")
    print(
        f"grid            {s.nx} x {s.ny}, dx {s.dx_m:g} m, "
        f"map {s.nx * s.dx_m / 1000:g} x {s.ny * s.dx_m / 1000:g} km"
    )
    print(f"origin          ({s.origin_x_m:g}, {s.origin_y_m:g}) m")
    print(f"time            {s.time_s:g} s")
    print("rng state       " + " ".join(f"{word:016x}" for word in s.rng_state))
    print("checksums       OK")
    if s.scalars:
        print("scalars")
        for name, value in s.scalars.items():
            print(f"  {name}  {value!r}")
    print("fields")
    for name, a in s.fields.items():
        print(
            f"  {name}  {a.dtype} (ny, nx) = {a.shape}  "
            f"min {a.min():g}  max {a.max():g}  mean {a.mean():g}"
        )


def plot_bedrock(s: Snapshot, out: Path) -> None:
    import matplotlib

    matplotlib.use("Agg")  # write a file; no window needed
    import matplotlib.pyplot as plt

    west, south = s.origin_x_m / 1000, s.origin_y_m / 1000
    extent = (west, west + s.nx * s.dx_m / 1000, south, south + s.ny * s.dx_m / 1000)
    fig, ax = plt.subplots(figsize=(8, 7), layout="constrained")
    # origin="lower": row 0 of the array is the southern edge.
    image = ax.imshow(
        s.fields["bedrock"], origin="lower", extent=extent, cmap="viridis", interpolation="nearest"
    )
    ax.set_xlabel("x, east (km)")
    ax.set_ylabel("y, north (km)")
    ax.set_title("bedrock")
    fig.colorbar(image, ax=ax, label="elevation (m)")
    out.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out, dpi=150)
    plt.close(fig)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("file", type=Path)
    parser.add_argument("--plot", type=Path, metavar="OUT.png", help="save a plot of the bedrock")
    args = parser.parse_args()

    try:
        snapshot = read_snapshot(args.file)
    except (OSError, ValueError) as e:
        print(f"FAIL: {e}", file=sys.stderr)
        return 1
    describe(snapshot)
    if args.plot:
        if "bedrock" not in snapshot.fields:
            print("FAIL: no field 'bedrock' to plot", file=sys.stderr)
            return 1
        plot_bedrock(snapshot, args.plot)
        print(f"wrote {args.plot}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
