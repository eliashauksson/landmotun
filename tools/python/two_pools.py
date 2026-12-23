"""Writes a heights file (`lmcli route --heights`) for a ctest case of check_step.py: on
the 64 x 64 cells of configs/check-64.toml, two pools that do not touch and spill at one
exit cell. The river of the valley above enters the smaller, which is two cells.

usage: two_pools.py OUT.f64
"""

from __future__ import annotations

import sys

import numpy as np

N = 64
EXIT_I, EXIT_J, LEVEL_M = 30, 32, 430.0


def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    j, i = np.mgrid[0:N, 0:N].astype(float)
    # West of the exit a valley that falls east, above the pools' level; then a slope to
    # the outlet edge.
    valley = LEVEL_M + 10.0 + 10.0 * (EXIT_I - i) + 3.0 * np.abs(j - EXIT_J - 1)
    slope = LEVEL_M - 10.0 * (i - EXIT_I)
    z = np.where(i <= EXIT_I, valley, slope)
    z[EXIT_J, EXIT_I] = LEVEL_M
    z[EXIT_J + 1, EXIT_I - 1] = z[EXIT_J + 2, EXIT_I - 2] = LEVEL_M - 2.0
    z[EXIT_J - 8 : EXIT_J, EXIT_I - 8 : EXIT_I] = LEVEL_M - 5.0
    z.astype("<f8").tofile(sys.argv[1])  # the south row first


if __name__ == "__main__":
    main()
