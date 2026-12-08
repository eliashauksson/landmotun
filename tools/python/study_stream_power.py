"""S27: the same map at several time steps and cell sizes, compared.

Usage: tools/.venv/bin/python tools/python/study_stream_power.py
           [--lmcli build/release/bin/lmcli] [--config configs/default.toml] [--out out/s27]

Each case is the config with only nx, ny, dt_yr, k_sediment (set to k),
hard_fraction and sediment_slope (both set to 0) changed: the study is of one
material, without landslides. It is run by `lmcli` in
segments of SEGMENT_YR (a chain of segments is bit for bit one run). Prints
markdown tables and writes them to OUT/tables.md, with OUT/slope-area.png beside
them. A segment whose snapshot is already there is not run again, so a second
call only repeats the analysis (and the one-step probes). A case whose config
changed is run again from the start; after a change to lmcli or the simulation,
delete OUT.

The statistics are of DRY LAND: cells that are neither base level (sea and outlet
cells) nor lake.

  channel          dry cells with drainage area >= CHANNEL_AREA_M2, a fixed area,
                   so that the cell sizes can be compared
  slope            (z - b) / d, with b the receiver's filled height (its ground if
                   it is dry, its water surface if it is lake or sea: the base the
                   erosion step uses) and d the D8 distance
  slope-area fit   least squares of log S = log ks - theta * log A over channel
                   cells with z > b (the others are not eroded)
  S*sqrt(A)        median over the same cells; a steady map without diffusion has
                   U / K, 100 m, for the default config (it assumes m = 0.5, n = 1)
  drainage density D8 length of the channel cells / dry area
  balance          (rivers + diffusion + landslides out - kept by deltas) / (uplift +
                   diffusion in) over the segment that ends there; 1 means rock
                   volume has stopped changing
  receivers moved  share of the cells dry both there and one step later whose
                   receiver differs after that step
"""

from __future__ import annotations

import argparse
import math
import re
import shutil
import subprocess
import tomllib
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402

from lmio import read_snapshot  # noqa: E402

# (cells per side, dt in years)
CASES = [(n, dt) for n in (256, 512) for dt in (100, 250, 500, 1000, 2000, 5000, 10000)] + [
    (1024, 1000),
    (1024, 10000),
]
SEGMENT_YR = 100_000
SEGMENTS = 10
CHANNEL_AREA_M2 = 1e6
PERCENTILES = (5, 25, 50, 75, 95)
LEDGER_LINE = re.compile(r"^\s+(in|out):\s+(uplift|rivers|diffusion|landslides)\s+(\S+)$", re.MULTILINE)
KEPT_LINE = re.compile(r"^\s+less: kept by deltas\s+(\S+)$", re.MULTILINE)

# Over time: statistic, table title, number format.
OVER_TIME = (
    ("relief", "Relief of dry land (m)", ".0f"),
    ("mean", "Mean height of dry land (m)", ".1f"),
    ("p50", "Median height of dry land (m)", ".1f"),
    ("theta", "Slope-area fit: theta", ".3f"),
    ("s_root_a", "Median S*sqrt(A) of channels (m)", ".1f"),
    ("lake_km2", "Lake area (km2)", ".2f"),
    ("density", "Drainage density (1/km)", ".3f"),
    ("eroded", "Eroded volume since the start (1e9 m3)", ".1f"),
    ("balance", "Balance: rock out / rock in, last segment", ".3f"),
    ("moved", "Receivers moved in one step (%)", ".2f"),
    ("moved_kyr", "Receivers moved in one step, per kyr of the step (%)", ".3f"),
)
# At the end: statistic, column heading, number format.
AT_END = (
    ("relief", "relief m", ".0f"),
    ("mean", "mean m", ".1f"),
    ("std", "std m", ".1f"),
    *((f"p{p}", f"p{p} m", ".1f") for p in PERCENTILES),
    ("theta", "theta", ".3f"),
    ("ks", "ks", ".1f"),
    ("s_root_a", "S*sqrt(A) m", ".1f"),
    ("lake_km2", "lake km2", ".2f"),
    ("sea_km2", "sea km2", ".1f"),
    ("density", "density 1/km", ".3f"),
    ("eroded", "eroded 1e9 m3", ".1f"),
    ("uplifted", "uplift 1e9 m3", ".1f"),
    ("creep_net", "creep net 1e9 m3", ".3f"),
    ("balance", "balance", ".3f"),
    ("moved", "moved %", ".2f"),
)


def case_config(text: str, cells: int, dt_yr: int) -> str:
    """The config with the keys of the docstring replaced, checked by reading it back."""
    k = tomllib.loads(text)["erosion"]["k"]
    values = (
        ("nx", f"{cells}"),
        ("ny", f"{cells}"),
        ("dt_yr", f"{dt_yr}.0"),
        ("k_sediment", f"{k!r}"),
        ("hard_fraction", "0.0"),
        ("sediment_slope", "0.0"),
    )
    for key, value in values:
        text, found = re.subn(rf"^{key} = [^\s#]+", f"{key} = {value}", text, flags=re.MULTILINE)
        if found != 1:
            raise SystemExit(f"the config needs exactly one line starting '{key} = '")
    read = tomllib.loads(text)
    assert (read["map"]["nx"], read["map"]["ny"], read["time"]["dt_yr"]) == (cells, cells, dt_yr)
    assert read["erosion"]["k_sediment"] == k
    assert read["geology"]["hard_fraction"] == 0.0
    assert read["landslides"]["sediment_slope"] == 0.0
    return text


def lmcli(program: Path, *args: object) -> str:
    done = subprocess.run([program, *map(str, args)], capture_output=True, text=True)
    if done.returncode != 0:
        raise SystemExit(f"lmcli {' '.join(map(str, args))} failed:\n{done.stdout}{done.stderr}")
    return done.stdout


def simulate(program: Path, base_text: str, out: Path, cells: int, dt_yr: int) -> Path:
    """Runs the segments of one case that are not there yet; returns its folder."""
    folder = out / f"n{cells}-dt{dt_yr}"
    config = folder / "config.toml"
    # The segment length is part of the case: another one starts it again.
    text = f"# segments of {SEGMENT_YR} years\n" + case_config(base_text, cells, dt_yr)
    if config.exists() and config.read_text() != text:
        shutil.rmtree(folder)
    folder.mkdir(parents=True, exist_ok=True)
    config.write_text(text)
    start = folder / "t0.lmsnap"
    if not start.exists():
        lmcli(program, "route", config, "--save", folder / "part.lmsnap", "--routing")
        (folder / "part.lmsnap").rename(start)
    for i in range(1, SEGMENTS + 1):
        snapshot, log = folder / f"t{i}.lmsnap", folder / f"t{i}.txt"
        if snapshot.exists() and log.exists():
            continue
        print(f"{folder.name}: segment {i} of {SEGMENTS}", flush=True)
        printed = lmcli(
            program, "run", config, "--from", folder / f"t{i - 1}.lmsnap",
            "--years", SEGMENT_YR, "--save", folder / "part.lmsnap", "--routing",
        )  # fmt: skip
        log.write_text(printed)
        (folder / "part.lmsnap").rename(snapshot)
    return folder


def cells_of(path: Path):
    """A snapshot's fields as flat arrays (index j * nx + i), with the masks."""
    snapshot = read_snapshot(path)
    f = {name: field.reshape(-1) for name, field in snapshot.fields.items()}
    z = f["bedrock"] + f["sediment"]
    receiver = f["receiver_index"].astype(np.int64)
    base = receiver == np.arange(z.size)
    lake = f["lake_depth_m"] > 0.0
    return snapshot, f, z, receiver, base, lake


def channels(snapshot, f, z, receiver, dry):
    """Channel cells with their D8 distance, and their slope (<= 0: not eroded)."""
    nx, dx = snapshot.nx, snapshot.dx_m
    index = np.flatnonzero(dry & (f["drainage_area_m2"] >= CHANNEL_AREA_M2))
    to = receiver[index]
    diagonal = (to % nx != index % nx) & (to // nx != index // nx)
    d = np.where(diagonal, math.sqrt(2.0) * dx, dx)
    slope = (z[index] - f["filled_m"][to]) / d
    return index, d, slope


def statistics(path: Path) -> dict[str, float]:
    snapshot, f, z, receiver, base, lake = cells_of(path)
    cell_m2 = snapshot.dx_m**2
    dry = ~base & ~lake
    heights = z[dry]
    index, d, slope = channels(snapshot, f, z, receiver, dry)
    eroding = slope > 0.0
    area = f["drainage_area_m2"][index][eroding]
    fall, log_ks = np.polyfit(np.log(area), np.log(slope[eroding]), 1)
    result = {
        "relief": float(heights.max() - heights.min()),
        "mean": float(heights.mean()),
        "std": float(heights.std()),
        "theta": float(-fall),
        "ks": math.exp(log_ks),
        "s_root_a": float(np.median(slope[eroding] * np.sqrt(area))),
        "lake_km2": float(lake.sum()) * cell_m2 / 1e6,
        "sea_km2": float((base & (z <= 0.0)).sum()) * cell_m2 / 1e6,
        "density": float(d.sum() / (dry.sum() * cell_m2)) * 1000.0,
    }
    for p, value in zip(PERCENTILES, np.percentile(heights, PERCENTILES)):
        result[f"p{p}"] = float(value)
    return result


def receivers_moved(program: Path, folder: Path, i: int, dt_yr: int) -> float:
    """Percent of dry cells whose receiver differs one step after checkpoint i."""
    probe = folder / "probe.lmsnap"
    lmcli(
        program, "run", folder / "config.toml", "--from", folder / f"t{i}.lmsnap",
        "--years", dt_yr, "--save", probe, "--routing",
    )  # fmt: skip
    _, _, _, receiver, base, lake = cells_of(folder / f"t{i}.lmsnap")
    _, _, _, after, base_after, lake_after = cells_of(probe)
    probe.unlink()
    dry = ~(base | lake | base_after | lake_after)
    return 100.0 * float((receiver[dry] != after[dry]).mean())


def analyse(program: Path, folder: Path, dt_yr: int) -> list[dict[str, float]]:
    """One dict of statistics per checkpoint, the start first."""
    rows = []
    eroded = uplifted = creep_net = 0.0
    for i in range(SEGMENTS + 1):
        row = statistics(folder / f"t{i}.lmsnap")
        row["balance"] = math.nan
        if i > 0:
            printed = (folder / f"t{i}.txt").read_text()
            found = LEDGER_LINE.findall(printed)
            ledger = {(side, what): float(value) for side, what, value in found}
            if len(found) != 5 or len(ledger) != 5:
                raise SystemExit(f"{folder}/t{i}.txt: expected 5 ledger lines, got {found}")
            rock_in = ledger["in", "uplift"] + ledger["in", "diffusion"]
            kept = KEPT_LINE.search(printed)
            if kept is None:
                raise SystemExit(f"{folder}/t{i}.txt: no line of what the deltas kept")
            rock_out = (
                ledger["out", "rivers"]
                + ledger["out", "diffusion"]
                + ledger["out", "landslides"]
                - float(kept[1])
            )
            row["balance"] = rock_out / rock_in
            eroded += ledger["out", "rivers"]  # all that was eroded, since the study has g = 0
            uplifted += ledger["in", "uplift"]
            creep_net += ledger["in", "diffusion"] - ledger["out", "diffusion"]
        row.update(eroded=eroded / 1e9, uplifted=uplifted / 1e9, creep_net=creep_net / 1e9)
        row["moved"] = receivers_moved(program, folder, i, dt_yr)
        row["moved_kyr"] = row["moved"] / (dt_yr / 1000.0)
        rows.append(row)
    return rows


def table(head: list[str], rows: list[list[str]]) -> str:
    lines = [head, ["---"] * len(head), *rows]
    return "".join("| " + " | ".join(line) + " |\n" for line in lines)


def cell(value: float, form: str) -> str:
    return "-" if math.isnan(value) else format(value, form)


def report(results: dict[tuple[int, int], list[dict[str, float]]]) -> str:
    names = {case: [f"{case[0]}", f"{case[1]}"] for case in results}
    times = [f"{i * SEGMENT_YR // 1000}" for i in range(SEGMENTS + 1)]
    end_yr = SEGMENTS * SEGMENT_YR
    text = [f"## At {end_yr // 1000} kyr\n"]
    text.append(
        table(
            ["cells", "dt yr"] + [heading for _, heading, _ in AT_END],
            [names[c] + [cell(r[-1][key], form) for key, _, form in AT_END]
             for c, r in results.items()],
        )  # fmt: skip
    )
    text.append(f"## Spread over dt at {end_yr // 1000} kyr: (largest - smallest) / mean, %\n")
    sizes = sorted({n for n, _ in results})
    spread_rows = []
    for key, heading, _ in AT_END:
        row = [heading]
        for n in sizes:
            values = np.array([r[-1][key] for c, r in results.items() if c[0] == n])
            mean = abs(values.mean())
            row.append(f"{100.0 * np.ptp(values) / mean:.2f}" if mean > 0.0 else "-")
        spread_rows.append(row)
    steps = {n: ", ".join(str(dt) for m, dt in results if m == n) for n in sizes}
    text.append(table(["statistic"] + [f"{n} (dt {steps[n]})" for n in sizes], spread_rows))
    for key, title, form in OVER_TIME:
        text.append(f"## {title}\n")
        rows = [names[c] + [cell(row[key], form) for row in r] for c, r in results.items()]
        text.append(table(["cells", "dt yr"] + [f"{t} kyr" for t in times], rows))
    return "\n".join(text)


def plot_slope_area(config: dict, folders: dict[tuple[int, int], Path], path: Path) -> None:
    """Median slope in bins of area at the end, for each cell size at dt = 1000 yr."""
    figure, axes = plt.subplots(figsize=(7, 5))
    edges = np.logspace(math.log10(CHANNEL_AREA_M2), 9.0, 19)
    for (cells, dt_yr), folder in folders.items():
        if dt_yr != 1000:
            continue
        snapshot, f, z, receiver, base, lake = cells_of(folder / f"t{SEGMENTS}.lmsnap")
        index, _, slope = channels(snapshot, f, z, receiver, ~base & ~lake)
        area, slope = f["drainage_area_m2"][index][slope > 0.0], slope[slope > 0.0]
        bins = np.digitize(area, edges)
        middle = [math.sqrt(edges[b - 1] * edges[b]) for b in range(1, edges.size)]
        median = [np.median(slope[bins == b]) if (bins == b).any() else math.nan
                  for b in range(1, edges.size)]  # fmt: skip
        axes.loglog(middle, median, marker="o", label=f"{cells} cells, dx {snapshot.dx_m:g} m")
    k, m, n = (config["erosion"][key] for key in ("k", "m", "n"))
    steady = (config["uplift"]["rate_m_per_yr"] / k) ** (1.0 / n) * edges ** (-m / n)
    axes.loglog(edges, steady, "k--", label="(U/K)^(1/n) A^(-m/n) (steady, no creep)")
    axes.set(xlabel="drainage area (m²)", ylabel="median slope", title="dt = 1000 yr, at the end")
    axes.legend()
    figure.savefig(path, dpi=130)
    plt.close(figure)


def main() -> None:
    root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--lmcli", type=Path, default=root / "build/release/bin/lmcli")
    parser.add_argument("--config", type=Path, default=root / "configs/default.toml")
    parser.add_argument("--out", type=Path, default=root / "out/s27")
    args = parser.parse_args()

    base_text = args.config.read_text()
    erosion = tomllib.loads(base_text)["erosion"]
    if erosion["g"] != 0.0 or erosion["g_sediment"] != 0.0:
        raise SystemExit("the study's eroded volume and steady slope assume no deposition")
    folders, results = {}, {}
    # Smallest first, so that a mistake shows early.
    for case in sorted(CASES, key=lambda c: c[0] ** 2 / c[1]):
        folders[case] = simulate(args.lmcli, base_text, args.out, *case)
    for case in sorted(CASES):
        print(f"analysing {folders[case].name}", flush=True)
        results[case] = analyse(args.lmcli, folders[case], case[1])
    text = report(results)
    (args.out / "tables.md").write_text(text)
    plot_slope_area(tomllib.loads(base_text), folders, args.out / "slope-area.png")
    print(text)


if __name__ == "__main__":
    main()
