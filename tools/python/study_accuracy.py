"""Accuracy review: runs of the default config that change one thing at a time.

Usage: tools/.venv/bin/python tools/python/study_accuracy.py
           [--lmcli build/release/bin/lmcli] [--config configs/default.toml]
           [--out out/accuracy] [--jobs 3] [--largest 2048] [--only NAME...]

A case is the config with the keys of one VARIANT replaced, at a number of cells
(the map keeps its width, so the cell size changes), a time step and a length. It
is run as the other studies' cases are (study_runs.py, run_segments): in ten
segments, and a segment already there is not run again; after a change to lmcli
or the simulation, delete OUT. If OUT holds a case that was run with another config
(the default config has changed since), nothing is run: give another OUT. A case that lmcli refuses is left where it
stopped, with the message in OUT/<case>/refused.txt.

--largest leaves out the cases with more cells a side, --only all but the named
ones. Nothing is analysed before all chosen cases have run.

Writes OUT/<case>/measures.json for each case: the measures of
study_sediment.py (`analyse`) at every checkpoint, and those of the comparison
with real land (landform.py, `landform`) at the end. Prints tables of the end
values, and writes them to OUT/tables.md.

The review ran on the default config from before AF2 (`git show 94551e7:configs/default.toml`),
with rivers and hillsides on the same cells. Since AF2 the default has the channel area
of the `channels` variant and more creep, so `default` is another case now: give that
file as --config to repeat the review, with `kept_share = 1.0` added under [delta]
since AF3 (and shut-in fans still end lower than they did) and `lake_topset_slope = 0.0`
since S54, `gravel_scale_m = 0.0` under [erosion] since S55, the [valley_floors] of
configs/check-64.toml since S56 and its [sea], which stays at 0, since S62.

  rate out         what left the map in the last segment (study_runs.py,
                   `exported`), as a thickness over the dry land of its end, in
                   mm a year. The default uplift is 1 mm a year where its map is 1
"""

from __future__ import annotations

import argparse
import json
import math
import tomllib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np

from landform import cells_of, landform
from study_runs import SEGMENTS, cell, exported, refuse_other_case, replace_key, run_segments, table
from study_sediment import analyse, printed_volumes

MYR = 1_000_000


def variants(config: dict) -> dict[str, dict[str, str]]:
    """name: the keys it replaces, as config text."""
    k = config["erosion"]["k"]
    softer = config["erosion"]["k_sediment"] / k
    # n = 2 with m = 1 keeps the concavity m / n. This k gives the steady slopes
    # of n = 1 where the uplift map is 1: (U / k2)^(1/2) = U / k.
    k2 = k * k / config["uplift"]["rate_m_per_yr"]
    bare = {"diffusivity_m2_per_yr": "0.0", "sediment_slope": "0.0",
            "hard_fraction": "0.0", "k_sediment": f"{k!r}"}  # fmt: skip
    return {
        "default": {},
        "no-creep": {"diffusivity_m2_per_yr": "0.0"},
        "soil-creep": {"diffusivity_m2_per_yr": "0.01"},
        "slides-off": {"sediment_slope": "0.0"},
        "one-rock": {"hard_fraction": "0.0"},
        "one-material": {"k_sediment": f"{k!r}"},
        # Uplift, stream power, lakes and deltas alone.
        "bare": bare,
        "smooth-deltas": {"roughness": "0.0"},
        "no-fade": {"fade_inland_m": "0.0", "fade_offshore_m": "0.0"},
        # Rivers and hillsides on separate cells (AF1).
        "channels": {"channel_area_m2": "50000.0"},
        "g1": {"g": "1.0", "g_sediment": "1.0"},
        "n2": {"n": "2.0", "m": "1.0", "k": f"{k2!r}", "k_sediment": f"{softer * k2!r}"},
        "seed2": {"seed": "2"},
        "seed3": {"seed": "3"},
    }


def cases() -> list[tuple[str, int, int, int]]:
    """variant, cells a side, time step in years, length in years."""
    runs = [("default", cells, 1000, MYR) for cells in (128, 256, 512, 1024, 2048)]
    runs += [("default", cells, dt, MYR) for cells in (256, 512) for dt in (250, 500, 2000, 5000)]
    runs += [("default", 1024, dt, MYR) for dt in (250, 500)]
    runs += [(name, cells, 1000, MYR) for name in ("no-creep", "soil-creep", "bare")
             for cells in (256, 512, 1024, 2048)]  # fmt: skip
    runs += [(name, cells, dt, MYR) for name in ("no-creep", "bare")
             for cells in (256, 512) for dt in (500, 5000)]  # fmt: skip
    runs += [(name, cells, 1000, MYR) for name in ("one-rock", "one-material", "g1", "seed2", "seed3")
             for cells in (256, 512, 1024)]  # fmt: skip
    runs += [(name, cells, 1000, MYR) for name in ("slides-off", "smooth-deltas", "no-fade", "n2")
             for cells in (256, 512)]  # fmt: skip
    # Long enough to see whether a difference at 1 Myr lasts.
    runs += [(name, cells, 1000, 5 * MYR) for name in ("default", "no-creep")
             for cells in (256, 512, 1024)]  # fmt: skip
    # Whether the time step's effect lasts once the land is steady.
    runs += [("default", cells, dt, 5 * MYR) for cells in (256, 512) for dt in (250, 5000)]
    # The ladder of AF1.
    runs += [("channels", cells, 1000, 5 * MYR) for cells in (256, 512, 1024)]
    runs += [("channels", 512, 250, 5 * MYR)]
    return runs


def case_name(variant: str, cells: int, dt_yr: int, years: int) -> str:
    name = f"{variant}-n{cells}-dt{dt_yr}"
    return name if years == MYR else f"{name}-{years // MYR}Myr"


def case_config(text: str, changes: dict[str, str], cells: int, dt_yr: int) -> str:
    for key, value in {"nx": f"{cells}", "ny": f"{cells}", "dt_yr": f"{dt_yr}.0"}.items():
        text = replace_key(text, key, value)
    for key, value in changes.items():
        text = replace_key(text, key, value)
    tomllib.loads(text)
    return text


def simulate(program: Path, folder: Path, text: str, years: int) -> None:
    refused = folder / "refused.txt"
    refused.unlink(missing_ok=True)
    try:
        run_segments(program, folder, text, years // SEGMENTS, SEGMENTS)
    except SystemExit as error:
        folder.mkdir(parents=True, exist_ok=True)
        refused.write_text(f"{error}\n")
        print(f"{folder.name}: stopped\n{error}", flush=True)


def simulate_all(program: Path, runs: list[tuple[Path, str, int]], jobs: int) -> None:
    """Each run is its folder, config text and length. None starts if a folder holds
    another case."""
    for folder, text, years in runs:
        refuse_other_case(folder, text, years // SEGMENTS)
    with ThreadPoolExecutor(jobs) as pool:
        list(pool.map(lambda run: simulate(program, *run), runs))


def measure(folder: Path, years: int) -> dict | None:
    """The case's measures, from measures.json if it is there; None if the run
    did not reach its end."""
    saved = folder / "measures.json"
    if saved.exists():
        return json.loads(saved.read_text())
    last = folder / f"t{SEGMENTS}.lmsnap"
    if not last.exists():
        return None
    print(f"analysing {folder.name}", flush=True)
    try:
        end = landform(last)[0]
    except (ValueError, TypeError, np.linalg.LinAlgError) as error:  # too few cells for a fit
        end = {"failed": str(error)}
    snapshot, _, _, _, base, lake = cells_of(last)
    dry_m2 = float((~base & ~lake).sum()) * snapshot.dx_m**2
    out_m3 = exported(printed_volumes(folder, SEGMENTS))
    end["rate_out_mm_yr"] = 1000.0 * out_m3 / (dry_m2 * (years / SEGMENTS))
    result = {"years": years, "dx_m": snapshot.dx_m, "over_time": analyse(folder), "end": end}
    saved.write_text(json.dumps(result, indent=1))
    return result


# Key in `end` (or the last row of `over_time`), heading, number format.
END = (
    ("mean", "mean m", ".1f"),
    ("relief", "relief m", ".0f"),
    ("hypsometric", "hypsometric", ".3f"),
    ("slope_p50", "slope p50", ".3f"),
    ("hill_p50", "hillslope p50", ".3f"),
    ("hill_p95", "hillslope p95", ".3f"),
    ("ksn", "ksn", ".1f"),
    ("s_root_a", "S*sqrt(A) m", ".1f"),
    ("theta_mid", "theta 1-30 km2", ".3f"),
    ("density", "density 1/km", ".3f"),
    ("hack_h", "Hack h", ".3f"),
    ("lake_km2", "lake km2", ".2f"),
    ("sea_km2", "sea km2", ".1f"),
    ("slides_cut", "slides cut 1e9 m3", ".2f"),
    ("exported", "exported 1e9 m3", ".0f"),
    ("balance", "balance", ".2f"),
    ("rate_out_mm_yr", "rate out mm/yr", ".2f"),
)


def report(results: dict[str, dict]) -> str:
    rows = []
    for name, result in results.items():
        values = {**result["over_time"][-1], **result["end"]}
        rows.append([name] + [cell(values.get(key, math.nan), form) for key, _, form in END])
    return table(["case"] + [heading for _, heading, _ in END], rows)


def main() -> None:
    root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--lmcli", type=Path, default=root / "build/release/bin/lmcli")
    parser.add_argument("--config", type=Path, default=root / "configs/default.toml")
    parser.add_argument("--out", type=Path, default=root / "out/accuracy")
    parser.add_argument("--jobs", type=int, default=3, help="cases run side by side")
    parser.add_argument("--largest", type=int, default=2048, help="most cells a side")
    parser.add_argument("--only", nargs="+", help="run only these variants")
    args = parser.parse_args()

    base_text = args.config.read_text()
    changes = variants(tomllib.loads(base_text))
    chosen = [c for c in cases()
              if c[1] <= args.largest and (args.only is None or c[0] in args.only)]  # fmt: skip
    # The cheapest first, so that a mistake shows early.
    chosen.sort(key=lambda c: c[1] ** 2 * c[3] / c[2])
    runs = [(args.out / case_name(*c), case_config(base_text, changes[c[0]], c[1], c[2]), c[3])
            for c in chosen]  # fmt: skip
    simulate_all(args.lmcli, runs, args.jobs)
    results = {}
    text = ""
    for folder, _, years in runs:
        result = measure(folder, years)
        if result is not None:
            results[folder.name] = result
        refused = folder / "refused.txt"
        if refused.exists():
            text += f"\n{folder.name} stopped:\n\n    {refused.read_text()}"
    text = report(results) + text
    (args.out / "tables.md").write_text(text)
    print(text)


if __name__ == "__main__":
    main()
