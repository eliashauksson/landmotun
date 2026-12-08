"""Write a snapshot's ground as a heights file for `lmcli route --heights`.

Usage: tools/.venv/bin/python tools/python/snapshot_heights.py SNAPSHOT OUT

The format is described in src/io/heights.hpp. `ctest` uses it to give check-64
back its own ground.
"""

from __future__ import annotations

import argparse
from pathlib import Path

from lmio import read_snapshot


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("snapshot", type=Path)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()

    fields = read_snapshot(args.snapshot).fields
    (fields["bedrock"] + fields["sediment"]).astype("<f8").tofile(args.out)


if __name__ == "__main__":
    main()
