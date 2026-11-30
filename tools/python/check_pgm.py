"""Check the test pattern written by `lmcli test-image`.

Usage: tools/.venv/bin/python tools/python/check_pgm.py out/pattern.pgm

The expected pattern is built here from its definition, not read from C++:
    7 x 5 cells, code(i, j) = 0x0100 * i + 0x11 * j, except code(6, 4) = 0xFFFF
written north-up, so field cell (i, j) is image pixel [ny - 1 - j, i].

Prints OK and exits 0 on success; otherwise prints the first problem and
exits 1.
"""

from __future__ import annotations

import sys
import tomllib
from pathlib import Path

import numpy as np

from lmio import read_pgm16

NX = 7
NY = 5


def expected_image() -> np.ndarray:
    img = np.zeros((NY, NX), dtype=np.uint16)
    for j in range(NY):
        for i in range(NX):
            code = 0x0100 * i + 0x11 * j
            if (i, j) == (NX - 1, NY - 1):
                code = 0xFFFF
            img[NY - 1 - j, i] = code
    return img


def check(pgm_path: Path) -> str | None:
    """Return None if everything matches, else a description of the problem."""
    try:
        got = read_pgm16(pgm_path)
    except (OSError, ValueError) as e:
        return f"cannot read {pgm_path}: {e}"

    want = expected_image()
    if got.shape != want.shape:
        return f"shape is {got.shape}, expected {want.shape} (ny, nx)"
    mismatch = np.argwhere(got != want)
    if mismatch.size:
        r, c = mismatch[0]
        return (
            f"{len(mismatch)} pixel(s) differ; first at row {r}, column {c} "
            f"(cell i={c}, j={NY - 1 - r}): got 0x{int(got[r, c]):04X}, "
            f"expected 0x{int(want[r, c]):04X}"
        )

    sidecar = pgm_path.with_suffix(".toml")
    try:
        with open(sidecar, "rb") as f:
            meta = tomllib.load(f)["pgm16"]
    except (OSError, tomllib.TOMLDecodeError, KeyError) as e:
        return f"cannot read sidecar {sidecar}: {e!r}"

    expected_meta = {
        "file": pgm_path.name,
        "nx": NX,
        "ny": NY,
        "scale": 1.0,
        "offset": 0.0,
        "row_order": "north_up",
    }
    for key, value in expected_meta.items():
        if key not in meta:
            return f"sidecar is missing '{key}'"
        if meta[key] != value or type(meta[key]) is not type(value):
            return f"sidecar '{key}' is {meta[key]!r}, expected {value!r}"
    return None


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__.strip().splitlines()[2], file=sys.stderr)
        return 2
    problem = check(Path(sys.argv[1]))
    if problem:
        print(f"FAIL: {problem}")
        return 1
    print("OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
