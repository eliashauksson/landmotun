"""S42: how steep our hillslopes are, variant by variant, against real land.

Usage: tools/.venv/bin/python -I tools/python/study_hillslopes.py
           [--variants NAME ...] [--cells 512 256] [--jobs 3]
           [--lmcli build/release/bin/lmcli] [--config configs/default.toml]
           [--dem out/s36/dem] [--out out/s42]

A variant is the config with every key of VARIANTS replaced (and nx, ny), run for
1 Myr in segments (study_runs.py, run_segments: a segment already there is not run
again; after a change to lmcli or the simulation, delete OUT/runs). The real side
is the unglaciated squares of compare_real_land.py, from the tiles in DEM
(downloaded if missing).

The targets, set at the start of S42: the hillslopes' median at most 1.2 times the
top of the real range and their 95th percentile at most 1.3 times it, and the mean
height and the relief inside the real range, all at both cell sizes. The measures
are defined in landform.py (`landform`).

Writes OUT/tables.md (tables-subset.md if not every variant is asked for), and hillshades-<cells>.png if
they are 8 or fewer.
"""

from __future__ import annotations

import argparse
import re
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

# -I leaves the script's own folder off the path.
sys.path.insert(0, str(Path(__file__).resolve().parent))

from compare_real_land import (  # noqa: E402
    CELLS,
    REGIONS,
    copernicus_tile,
    plot_hillshades,
    route_region,
)
import numpy as np  # noqa: E402

from landform import (  # noqa: E402
    cells_of,
    hillslopes_by_surface,
    landform,
    low_ground,
    plain_measures,
)
from study_runs import (  # noqa: E402
    SEGMENTS,
    cell,
    printed_number,
    replace_key,
    run_segments,
    table,
)

P50_FACTOR = 1.2
P95_FACTOR = 1.3
MAPS_PER_FIGURE = 8  # what plot_hillshades has room for
STAGES = ("fill", "routing", "drainage", "uplift", "erosion", "layers", "diffusion",
          "landslides", "lakes", "deltas")  # fmt: skip


def variant(
    k_times: float = 1.0, hard_k: str = "0.2", hard_limit: str = "1.5", d: str = "0.01",
    seed: str = "1",
) -> dict[str, str]:  # fmt: skip
    """Every value S42 tried, whatever the config holds; the defaults here are the
    config before S42."""
    return {
        "k": f"{1.0e-5 * k_times:g}",
        "k_sediment": f"{2.0e-5 * k_times:g}",
        "hard_k_factor": hard_k,
        "hard_rock_slope": hard_limit,
        "diffusivity_m2_per_yr": d,
        "seed": seed,
    }


VARIANTS: dict[str, dict[str, str]] = {"before": variant()}
# Stage 1: K.
VARIANTS |= {f"k{times:g}": variant(times) for times in (1.5, 2.0, 2.5, 3.0)}
# Stage 2: softer hard rock, then a lower limit for it, at K x 2.5.
VARIANTS |= {
    f"hf{hard_k}" + (f"-hs{limit}" if limit != "1.5" else ""): variant(2.5, hard_k, limit)
    for hard_k in ("0.35", "0.5")
    for limit in ("1.5", "1.0", "0.8")
}
# Softer hard rock acts as more K, so lower K again.
VARIANTS |= {
    f"k{times:g}-hf{hard_k}-hs0.8": variant(times, hard_k, "0.8")
    for times in (1.25, 1.5, 2.0)
    for hard_k in ("0.35", "0.5")
}
# Stage 3: stronger linear creep (m2/yr). The candidates, on three terrains:
# "chosen" is what S42 put into the config.
VARIANTS |= {f"d{d}": variant(1.5, "0.5", "0.8", d) for d in ("0.3", "1.0")}
CANDIDATES = {
    "d0.1": (1.5, "0.5", "0.8", "0.1"),
    "k1.25-d0.2-hs0.8": (1.25, "0.5", "0.8", "0.2"),
    "chosen": (1.25, "0.5", "1.5", "0.2"),
}
VARIANTS |= {
    name + ("" if seed == "1" else f"-seed{seed}"): variant(*values, seed=seed)
    for name, values in (CANDIDATES | {"before": ()}).items()
    for seed in ("1", "2", "3")
}


def case_text(config: Path, cells: int, keys: dict[str, str]) -> str:
    text = config.read_text()
    for key, value in {"nx": f"{cells}", "ny": f"{cells}", **keys}.items():
        text = replace_key(text, key, value)
    return text


def seconds(folder: Path, stages: tuple[str, ...] = STAGES) -> float:
    """The sum of the stages' times over a run's segments (fill and routing overlap).
    "order" is a part of routing that logs since speed 2a give a line of its own."""
    total = 0.0
    for i in range(1, SEGMENTS + 1):
        log = folder / f"t{i}.txt"
        text = log.read_text()
        total += sum(printed_number(text, rf"^\s+{stage}\s*(\d\S*)$", log) for stage in stages)
        if order := re.search(r"^\s+order\s*(\d\S*)$", text, flags=re.MULTILINE):
            total += float(order[1])
    return total


def real_ranges(args, cells: int) -> dict[str, tuple[float, float]]:
    results = []
    for name, (_, latitude, longitude, glaciated) in REGIONS.items():
        if glaciated:
            continue
        real_args = argparse.Namespace(lmcli=args.lmcli, config=args.config, out=args.out)
        mean, _ = route_region(
            real_args, name, latitude, longitude, cells, [],
            lambda _, south, west: copernicus_tile(args.dem, south, west),
        )  # fmt: skip
        results.append(landform(mean)[0])
    return {
        key: (min(r[key] for r in results), max(r[key] for r in results))
        for key in ("hill_p50", "hill_p95", "ksn", "mean", "relief")
    }


def rivers_on_low_ground(path: Path) -> list[str]:
    """What S41b tuned, which K and D reach: straight reaches (1 km at 100 m cells,
    2 km at 200 m), crossings per 10 km and the largest river's share."""
    cells = cells_of(path)
    found = plain_measures(cells, np.where(low_ground(cells), 0, -1), [])["all"]
    straight = found["straight_1km" if cells[0].dx_m < 150.0 else "straight_2km"]
    return [cell(straight, ".1f"), cell(found["crossings"], ".2f"),
            cell(found["largest_share"], ".0f")]  # fmt: skip


def shares_and_medians(groups: dict[str, tuple[float, float, float]]) -> list[str]:
    """The table cells of landform.by_group's shares, and of its medians."""
    return [" / ".join(cell(share, ".0f") for share, _, _ in groups.values()),
            " / ".join(cell(median, ".2f") for _, median, _ in groups.values())]  # fmt: skip


def row(name: str, folder: Path, real: dict[str, tuple[float, float]]) -> list[str]:
    path = folder / f"t{SEGMENTS}.lmsnap"
    ours = landform(path)[0]
    missed = [
        label
        for label, met in (
            ("p50", ours["hill_p50"] <= P50_FACTOR * real["hill_p50"][1]),
            ("p95", ours["hill_p95"] <= P95_FACTOR * real["hill_p95"][1]),
            ("mean", real["mean"][0] <= ours["mean"] <= real["mean"][1]),
            ("relief", real["relief"][0] <= ours["relief"] <= real["relief"][1]),
        )
        if not met
    ]
    return [
        name,
        f"{ours['hill_p50']:.3f}",
        f"{ours['hill_p50'] / real['hill_p50'][1]:.2f}",
        f"{ours['hill_p95']:.3f}",
        f"{ours['hill_p95'] / real['hill_p95'][1]:.2f}",
        f"{ours['slope_p50']:.3f}",
        f"{ours['ksn']:.1f}",
        f"{ours['mean']:.0f}",
        f"{ours['relief']:.0f}",
        *shares_and_medians(hillslopes_by_surface(path)),
        *rivers_on_low_ground(path),
        f"{seconds(folder):.0f}",
        "met" if not missed else "missed: " + ", ".join(missed),
    ]


HEAD = ["variant", "hill median", "/ real top", "hill p95", "/ real top", "all slopes median",
        "ksn", "mean m", "relief m", "hill share % sed/soft/hard",
        "hill median sed/soft/hard", "straight %", "crossings /10 km", "largest river %",
        "stage time s", "targets"]  # fmt: skip


def main() -> None:
    root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--variants", nargs="+", choices=VARIANTS, default=list(VARIANTS))
    parser.add_argument("--cells", nargs="+", type=int, choices=CELLS, default=list(CELLS))
    parser.add_argument("--jobs", type=int, default=3)
    parser.add_argument("--lmcli", type=Path, default=root / "build/release/bin/lmcli")
    parser.add_argument("--config", type=Path, default=root / "configs/default.toml")
    parser.add_argument("--dem", type=Path, default=root / "out/s36/dem")
    parser.add_argument("--out", type=Path, default=root / "out/s42")
    args = parser.parse_args()

    folders = {
        (name, cells): args.out / "runs" / f"{name}-n{cells}"
        for name in args.variants
        for cells in args.cells
    }
    with ThreadPoolExecutor(args.jobs) as pool:
        done = pool.map(
            lambda case: run_segments(
                args.lmcli, folders[case],
                case_text(args.config, case[1], VARIANTS[case[0]]),
            ),
            folders,
        )  # fmt: skip
        list(done)

    text = []
    for cells in args.cells:
        real = real_ranges(args, cells)
        rows = [row(name, folders[name, cells], real) for name in args.variants]
        ranges = ", ".join(f"{key} {low:.3f} to {high:.3f}" for key, (low, high) in real.items())
        text.append(f"## {cells} cells\n\nReal: {ranges}.\n\n{table(HEAD, rows)}")
        if len(args.variants) <= MAPS_PER_FIGURE:
            plot_hillshades(
                {name: folders[name, cells] / f"t{SEGMENTS}.lmsnap" for name in args.variants},
                args.out / f"hillshades-{cells}.png",
            )
    report = "\n".join(text)
    every = len(args.variants) == len(VARIANTS)
    (args.out / ("tables.md" if every else "tables-subset.md")).write_text(report)
    print(report)


if __name__ == "__main__":
    main()
