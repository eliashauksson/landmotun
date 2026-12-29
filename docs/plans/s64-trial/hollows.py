"""How often a new map has an inland hollow that sinks: ground below the level of the sea
that no sea reaches at the start. Largest one, km2, and all of them in % of the map.
Usage (from the top folder): tools/.venv/bin/python -I docs/plans/s64-trial/hollows.py CONFIG WIDTH_M CELLS FIRST LAST CORE"""
import re, subprocess, sys
from pathlib import Path
import numpy as np
sys.path.insert(0, "tools/python")
from landform import cells_of


def pieces(mask):
    """Sizes in cells of the connected pieces (8 neighbours) of a mask, and a cell list each."""
    left, found = set(zip(*np.nonzero(mask))), []
    while left:
        stack = [left.pop()]; piece = list(stack)
        while stack:
            j, i = stack.pop()
            for near in ((j + dj, i + di) for dj in (-1, 0, 1) for di in (-1, 0, 1)):
                if near in left:
                    left.remove(near); stack.append(near); piece.append(near)
        found.append(piece)
    return found


config, width, cells, first, last, core = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), int(sys.argv[5]), sys.argv[6]
text = Path(config).read_text()
for seed in range(first, last + 1):
    t = text
    for key, value in (("width_m", f"{width}.0"), ("nx", cells), ("ny", cells), ("seed", seed)):
        t, n = re.subn(rf"(?m)^{key} = [^ #\n]+", f"{key} = {value}", t); assert n == 1, key
    base = Path(f"out/s64/hollows/{width}-{seed}"); base.with_suffix(".toml").write_text(t)
    subprocess.run(["taskset", "-c", core, "build/release/bin/lmcli", "route", f"{base}.toml", "--save", f"{base}.lmsnap", "--routing"], check=True, capture_output=True)
    c = cells_of(Path(f"{base}.lmsnap"))
    factor, filled, z = c[1]["uplift_factor"].reshape(cells, cells), c[1]["filled_m"].reshape(cells, cells), c[2].reshape(cells, cells)
    inland = (z < 0) & (filled > 0)
    found = pieces(inland); n = len(found)
    largest = max(map(len, found), default=0) * (float(width) / cells / 1000) ** 2
    deepest = z[inland].min() if n else 0
    print(f"{width} seed {seed:3}: sea {100 * (filled <= 0).mean():5.1f} %, below the sea inland {100 * inland.mean():5.2f} % of the map, largest {largest:7.1f} km2, lowest {deepest:6.0f} m, fastest sinking {-factor[inland].min() if n else 0:.2f} mm/yr x share", flush=True)
    base.with_suffix(".lmsnap").unlink()
