"""Writes a heights file (`lmcli route --heights`) for a ctest case of check_step.py: on
the 64 x 64 cells of configs/check-64.toml, low land at the east edge of a deep sea, with
a pool that spills onto a dry cell of that edge. With [uplift] sinking_share above 0 all
of it sinks, the exit too.

usage: sinking_edge.py OUT.f64
"""

from __future__ import annotations

import sys

import numpy as np

N = 64
EXIT_J, LEVEL_M = 31, 6.0  # the exit is on the east edge


def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    j, i = np.mgrid[0:N, 0:N].astype(float)
    # The land rises inland from the edge, with a shallow trough along its middle.
    land = 12.0 + 3.0 * (N - 1 - i) + 0.5 * np.abs(j - 31.5)
    z = np.where((j >= 20) & (j < 44) & (i >= 48), land, -1000.0)
    z[30:34, N - 4 : N - 1] = LEVEL_M - 2.0  # the pool
    z[EXIT_J, N - 1] = LEVEL_M
    z.astype("<f8").tofile(sys.argv[1])  # the south row first


if __name__ == "__main__":
    main()
