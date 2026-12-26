"""S36: our maps beside real land, measured by the same code at the same cell size.

Usage: tools/.venv/bin/python -I tools/python/compare_real_land.py
           [--lmcli build/release/bin/lmcli] [--config configs/default.toml]
           [--ours out/s36/sediment] [--out out/s36]

Needs the sediment study's runs (study_sediment.py) for our side. For the real
side it downloads the 1 x 1 degree tiles of the Copernicus GLO-30 DEM that cover
each region into OUT/dem (kept; the data is never committed):

  produced using Copernicus WorldDEM-30 (c) DLR e.V. 2010-2014 and (c) Airbus
  Defence and Space GmbH 2014-2018 provided under COPERNICUS by the European
  Union and ESA; all rights reserved. The organisations in charge of the
  Copernicus programme by law or by delegation do not incur any liability for any
  use of the Copernicus WorldDEM-30.

Each region is a square as large as the config's map. Every sample is placed by a
sinusoidal projection about the square's centre (north: the meridian's radius at
the centre; east: the parallel's radius at the sample's latitude, WGS84) and a
cell's height is the mean of the samples whose centres fall in it (and, for the
table of sensitivity only, the lowest of them). The squares
are routed by `lmcli route --heights` with the config's four outlet edges, so sea
is ground at or below 0 m joined to an edge, as on our maps. The tiles hold 0 over
the ocean, and a degree of open ocean has no tile.

Writes OUT/compare/tables.md, curves-<cells>.png and hillshades.png. The
measures are defined in landform.py (`landform`).
"""

from __future__ import annotations

import argparse
import math
import subprocess
import sys
import tomllib
from pathlib import Path

# -I leaves the script's own folder off the path.
sys.path.insert(0, str(Path(__file__).resolve().parent))

import matplotlib  # noqa: E402

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402
import tifffile  # noqa: E402
from matplotlib.colors import LightSource  # noqa: E402

from landform import (  # noqa: E402
    DRAWN_DEPTH_M,
    binned_median,
    cells_of,
    hillslopes_by_surface,
    landform,
    sea_of,
)
from study_runs import SEGMENTS, cell, lmcli, replace_key, table  # noqa: E402
from study_sediment import DEPOSITION, case_name  # noqa: E402

BUCKET = "https://copernicus-dem-30m.s3.amazonaws.com"
SAMPLE_DEG = 1.0 / 3600.0  # GLO-30's spacing below 50 degrees of latitude
WGS84_A_M = 6378137.0
WGS84_E2 = 0.00669437999014
# name: (heading, latitude, longitude of the centre, glaciated)
REGIONS = {
    "oregon": ("Oregon Coast Range", 44.00, -123.85, False),
    "sangabriel": ("San Gabriel Mts", 34.30, -117.95, False),
    "appalachia": ("Appalachian Plateau", 38.40, -81.00, False),
    "betics": ("Betic hills", 37.10, -2.40, False),
    "ticino": ("Ticino Alps (glaciated)", 46.35, 8.75, True),
}
CELLS = (512, 256)
# Key of landform(), heading, number format.
MEASURES = (
    ("sea_km2", "sea km2", ".0f"),
    ("lake_km2", "filled depressions km2", ".1f"),
    ("level_share", "level dry land %", ".2f"),
    ("mean", "mean height m", ".0f"),
    ("relief", "relief m", ".0f"),
    ("hypsometric", "hypsometric integral", ".3f"),
    ("slope_p50", "slope, median", ".3f"),
    ("slope_p95", "slope, 95th percentile", ".3f"),
    ("hill_p50", "hillslope slope, median", ".3f"),
    ("hill_p95", "hillslope slope, 95th percentile", ".3f"),
    ("density", "drainage density 1/km", ".3f"),
    ("closed_share", "closed channel cells %", ".0f"),
    ("flat_share", "closed channel cells not downhill %", ".1f"),
    ("theta", "slope-area theta, all cells", ".3f"),
    ("theta_mid", "theta, 1-30 km2", ".3f"),
    ("theta_reach", "theta, 1-30 km2, 1 km reach", ".3f"),
    ("ksn", "steepness ksn (theta 0.45)", ".1f"),
    ("hack_h", "Hack exponent h", ".3f"),
    ("hack_length_10km2", "Hack length at 10 km2, km", ".2f"),
)
# Not shapes of the land, so not set against the real range.
NOT_COMPARED = ("sea_km2", "closed_share")


def radius_north_m(latitude: float) -> float:
    s = math.sin(math.radians(latitude))
    return WGS84_A_M * (1.0 - WGS84_E2) / (1.0 - WGS84_E2 * s * s) ** 1.5


def radius_parallel_m(latitude: np.ndarray) -> np.ndarray:
    phi = np.radians(latitude)
    return WGS84_A_M * np.cos(phi) / np.sqrt(1.0 - WGS84_E2 * np.sin(phi) ** 2)


def square_degrees(latitude: float, longitude: float, width_m: float):
    """South, north, west and east bounds that hold the whole projected square."""
    half_lat = math.degrees(0.5 * width_m / radius_north_m(latitude))
    widest = max(abs(latitude - half_lat), abs(latitude + half_lat))
    half_lon = math.degrees(0.5 * width_m / float(radius_parallel_m(np.array(widest))))
    return latitude - half_lat, latitude + half_lat, longitude - half_lon, longitude + half_lon


def tile_name(south: int, west: int) -> str:
    ns, ew = "N" if south >= 0 else "S", "E" if west >= 0 else "W"
    return f"Copernicus_DSM_COG_10_{ns}{abs(south):02d}_00_{ew}{abs(west):03d}_00_DEM"


def curl(*args: str) -> str:
    done = subprocess.run(["curl", "-sSf", *args], capture_output=True, text=True)
    if done.returncode != 0:
        raise SystemExit(f"curl {' '.join(args)} failed:\n{done.stderr}")
    return done.stdout


def download(url: str, path: Path) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    print(f"downloading {path.name}", flush=True)
    part = path.with_suffix(".part")
    curl("-o", str(part), url)
    part.rename(path)


def fetch_tile(folder: Path, name: str) -> Path | None:
    """The tile's file, downloaded if not there; None if the bucket has no such tile."""
    path = folder / name / f"{name}.tif"
    if path.exists():
        return path
    key = f"{name}/{name}.tif"
    listing = curl(f"{BUCKET}/?list-type=2&prefix={key}")
    if f"<Key>{key}</Key>" not in listing:
        if "<KeyCount>0</KeyCount>" not in listing:
            raise SystemExit(f"unexpected listing for {key}:\n{listing}")
        return None
    download(f"{BUCKET}/{key}", path)
    return path


def read_geotiff(path: Path):
    """A north-up GeoTIFF's samples, its pixel scale and its tie point."""
    with tifffile.TiffFile(path) as tif:
        page = tif.pages[0]
        scale = page.tags["ModelPixelScaleTag"].value
        tie = page.tags["ModelTiepointTag"].value
        samples = page.asarray()
    return samples, scale, tie


def copernicus_tile(folder: Path, south: int, west: int):
    """The latitudes, longitudes and samples of the GLO-30 tile of the degree whose
    south-west corner this is, and its name; None for the samples if there is none."""
    name = tile_name(south, west)
    path = fetch_tile(folder, name)
    lats = south + 1 - np.arange(3600) * SAMPLE_DEG
    lons = west + np.arange(3600) * SAMPLE_DEG
    if path is None:
        return lats, lons, None, name
    samples, scale, tie = read_geotiff(path)
    expected = (0.0, 0.0, 0.0, float(west), float(south + 1), 0.0)
    if not (np.allclose(scale[:2], SAMPLE_DEG) and np.allclose(tie, expected)
            and samples.shape == (3600, 3600)):  # fmt: skip
        raise SystemExit(f"{path}: not the grid expected: {scale}, {tie}, {samples.shape}")
    return lats, lons, samples, name


def region_heights(
    folder: Path, latitude: float, longitude: float, width_m: float, cells: int,
    tile=copernicus_tile,
):  # fmt: skip
    """The square's cell means and cell minima, row 0 south, with the fewest samples
    in a cell and the names of the tiles that do not exist."""
    south, north, west, east = square_degrees(latitude, longitude, width_m)
    dx = width_m / cells
    total = np.zeros(cells * cells)
    count = np.zeros(cells * cells)
    lowest = np.full(cells * cells, np.inf)
    ocean = []
    for lat0 in range(math.floor(south), math.floor(north) + 1):
        for lon0 in range(math.floor(west), math.floor(east) + 1):
            lats, lons, samples, name = tile(folder, lat0, lon0)
            rows = np.flatnonzero((lats >= south) & (lats <= north))
            cols = np.flatnonzero((lons >= west) & (lons <= east))
            if samples is None:
                ocean.append(name)
                values = np.zeros((rows.size, cols.size))
            else:
                values = samples[np.ix_(rows, cols)]
            y = np.radians(lats[rows] - latitude) * radius_north_m(latitude)
            x = radius_parallel_m(lats[rows])[:, None] * np.radians(lons[cols] - longitude)
            i = np.floor((x + 0.5 * width_m) / dx).astype(np.int64)
            j = np.broadcast_to(np.floor((y + 0.5 * width_m) / dx).astype(np.int64)[:, None], i.shape)
            inside = (i >= 0) & (i < cells) & (j >= 0) & (j < cells)
            k = (j * cells + i)[inside]
            total += np.bincount(k, weights=values[inside], minlength=cells * cells)
            count += np.bincount(k, minlength=cells * cells)
            np.minimum.at(lowest, k, values[inside])
    if count.min() == 0:
        raise SystemExit(f"{latitude}, {longitude}: cells without a sample")
    mean = (total / count).reshape(cells, cells)
    return mean, lowest.reshape(cells, cells), int(count.min()), ocean


def shear(latitude: float, longitude: float, width_m: float) -> float:
    """The largest angle by which the projection's meridians lean, radians."""
    south, north, west, east = square_degrees(latitude, longitude, width_m)
    return math.sin(math.radians(max(abs(south), abs(north)))) * math.radians((east - west) / 2)


def route_region(
    args, name: str, latitude: float, longitude: float, cells: int, notes: list[str],
    tile=copernicus_tile,
) -> tuple[Path, Path]:  # fmt: skip
    """The snapshots of the region's cell means and cell minima."""
    text = args.config.read_text()
    for key in ("nx", "ny"):
        text = replace_key(text, key, f"{cells}")
    width_m = tomllib.loads(text)["map"]["width_m"]
    mean, lowest, fewest, ocean = region_heights(
        args.out / "dem", latitude, longitude, width_m, cells, tile
    )
    folder = args.out / "compare" / "maps"
    folder.mkdir(parents=True, exist_ok=True)
    config = folder / f"{name}-n{cells}.toml"
    config.write_text(text)
    snapshots = []
    for kind, heights in (("mean", mean), ("min", lowest)):
        grid, snapshot = (folder / f"{name}-n{cells}-{kind}.{end}" for end in ("f64", "lmsnap"))
        heights.astype("<f8").tofile(grid)
        lmcli(args.lmcli, "route", config, "--heights", grid, "--save", snapshot, "--routing")
        snapshots.append(snapshot)
    notes.append(
        f"{name}, {cells} cells: at least {fewest} samples a cell; shear up to "
        f"{100 * shear(latitude, longitude, width_m):.2f} %; no tile (ocean): "
        f"{', '.join(ocean) or 'none'}"
    )
    return snapshots[0], snapshots[1]


def surface_table(maps: dict[str, Path]) -> str:
    """Our hillslope cells by what is at their surface (landform.py)."""
    head = ["surface", "map", "share of hillslopes %", "slope, median", "slope, 95th percentile"]
    rows = []
    for name, file in maps.items():
        for surface, values in hillslopes_by_surface(file).items():
            rows.append([surface, name, *(cell(v, f) for v, f in zip(values, (".0f", ".3f", ".3f")))])
    return table(head, rows)


# The measures that the choice of cell mean or minimum is shown for.
SENSITIVE = ("lake_km2", "slope_p50", "theta", "theta_mid", "theta_reach", "ksn")


def sensitivity_table(means: dict, minima: dict) -> str:
    headings = {key: (heading, form) for key, heading, form in MEASURES}
    head = ["measure (mean / lowest sample)", *minima]
    rows = []
    for key in SENSITIVE:
        heading, form = headings[key]
        rows.append([heading] + [f"{cell(means[n][key], form)} / {cell(minima[n][key], form)}"
                                 for n in minima])  # fmt: skip
    return table(head, rows)


def comparison_table(results: dict[str, dict[str, float]], real: list[str]) -> str:
    """One row per measure; the last two columns set our default beside the
    unglaciated real regions."""
    names = list(results)
    head = ["measure", *names, "real range (unglaciated)", "ours g=0 against the range"]
    rows = []
    for key, heading, form in MEASURES:
        row = [heading] + [cell(results[n][key], form) for n in names]
        low, high = (f(results[n][key] for n in real) for f in (min, max))
        ours = results["ours g=0"][key]
        if key in NOT_COMPARED or any(math.isnan(results[n][key]) for n in [*real, "ours g=0"]):
            row += ["-", "-"]
        else:
            where = "inside" if low <= ours <= high else "below" if ours < low else "above"
            row += [f"{format(low, form)} to {format(high, form)}", where]
        rows.append(row)
    return table(head, rows)


def plot_curves(arrays: dict[str, dict[str, np.ndarray]], cells: int, path: Path) -> None:
    figure, (slope, hack, hypsometry) = plt.subplots(1, 3, figsize=(17, 5), layout="constrained")
    for n, (name, a) in enumerate(arrays.items()):
        style = {"label": name, "color": f"C{n}", "linewidth": 2.5 if "ours" in name else 1.2}
        slope.loglog(*binned_median(a["area"], a["slope"], 1e6, 1e9, 15), **style)
        hack.loglog(*binned_median(a["hack_area"], a["hack_length"], 1e6, 1e9, 15), **style)
        h = np.sort(a["heights"])[::-1]
        relative = (h - h[-1]) / (h[0] - h[-1])
        hypsometry.plot(np.arange(h.size) / h.size, relative, **style)
    slope.set(title="Slope against area (median)", xlabel="area (m²)", ylabel="slope")
    hack.set(title="Longest flow path (median)", xlabel="area (m²)", ylabel="length (m)")
    hypsometry.set(title="Hypsometry", xlabel="share of dry land above",
                   ylabel="relative height")  # fmt: skip
    slope.legend()
    figure.suptitle(f"{cells} cells")
    figure.savefig(path, dpi=110)
    plt.close(figure)


def plot_hillshades(maps: dict[str, Path], path: Path) -> None:
    """North-up shaded maps with the sun of our views, heights at true scale."""
    sun = LightSource(azdeg=315, altdeg=45)
    figure, axes = plt.subplots(2, 4, figsize=(18, 9.5), layout="constrained")
    for axis, (name, file) in zip(axes.flat, maps.items()):
        snapshot, _, ground, _, base, _ = cells_of(file)
        z = ground.reshape(snapshot.ny, snapshot.nx)
        shade = sun.hillshade(z, vert_exag=1.0, dx=snapshot.dx_m, dy=-snapshot.dx_m)
        # Row 0 is south, which the negative dy tells LightSource.
        axis.imshow(shade, cmap="gray", vmin=0.0, vmax=1.0, origin="lower")
        deep = snapshot.fields["lake_depth_m"] > DRAWN_DEPTH_M
        water = sea_of(ground, base, snapshot.sea_level_m).reshape(z.shape) | deep
        axis.imshow(np.where(water, 1.0, np.nan), cmap="Blues", vmin=0.0, vmax=1.5, origin="lower")
        axis.set_title(f"{name}\n{z.min():.0f} to {z.max():.0f} m")
    for axis in axes.flat:
        axis.set_axis_off()
    figure.savefig(path, dpi=130)
    plt.close(figure)


def main() -> None:
    root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--lmcli", type=Path, default=root / "build/release/bin/lmcli")
    parser.add_argument("--config", type=Path, default=root / "configs/default.toml")
    parser.add_argument("--ours", type=Path, default=root / "out/s36/sediment")
    parser.add_argument("--out", type=Path, default=root / "out/s36")
    args = parser.parse_args()

    out = args.out / "compare"
    notes: list[str] = []
    text = []
    for cells in CELLS:
        maps = {f"ours g={g:g}": args.ours / case_name(g, cells, 1000) / f"t{SEGMENTS}.lmsnap"
                for g in DEPOSITION}  # fmt: skip
        ours = dict(maps)
        lowest = {}
        for name, (heading, latitude, longitude, _) in REGIONS.items():
            maps[heading], lowest[heading] = route_region(
                args, name, latitude, longitude, cells, notes
            )
        results, arrays = {}, {}
        for name, file in maps.items():
            print(f"measuring {name}, {cells} cells", flush=True)
            results[name], arrays[name] = landform(file)
        real = [heading for heading, _, _, glaciated in REGIONS.values() if not glaciated]
        minima = {name: landform(file)[0] for name, file in lowest.items()}
        text.append(f"## {cells} cells\n\n{comparison_table(results, real)}")
        text.append(f"### {cells} cells: our hillslopes by surface\n\n{surface_table(ours)}")
        text.append(f"### {cells} cells: real heights by cell mean or by lowest sample\n\n"
                    f"{sensitivity_table(results, minima)}")  # fmt: skip
        plot_curves(arrays, cells, out / f"curves-{cells}.png")
        if cells == CELLS[0]:
            plot_hillshades(maps, out / "hillshades.png")
    text.append("## How the squares were made\n\n" + "".join(f"- {n}\n" for n in notes))
    report = "\n".join(text)
    (out / "tables.md").write_text(report)
    print(report)


if __name__ == "__main__":
    main()
