"""The report's pictures. Usage: python3 -I docs/plans/rock-trials/pictures.py [NAME...]

Shaded maps are north-up, sun from the north-west, heights at true scale; hard rock is tinted.
Writes to docs/plans/rock-trials/pictures/.
"""

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path[:0] = [str(ROOT / "tools/python"), str(HERE)]
import matplotlib  # noqa: E402

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402
from matplotlib.colors import LightSource  # noqa: E402

from landform import cells_of, sea_of  # noqa: E402
from measure import hard_map  # noqa: E402
from step_case import Layers  # noqa: E402
from weak_zones import zone_cells  # noqa: E402

OUT, PICTURES = ROOT / "out/rock-trials", HERE / "pictures"
HARD, WATER, RIVER = (0.82, 0.42, 0.20), (0.55, 0.70, 0.82), (0.10, 0.35, 0.75)


def shaded(cells, tint=0.45, vert=1.0) -> np.ndarray:
    """The map as an RGB picture [j, i], row 0 in the south."""
    snapshot, f, z, _, base, lake = cells
    ground = z.reshape(snapshot.ny, snapshot.nx)
    shade = LightSource(azdeg=315, altdeg=45).hillshade(
        ground, vert_exag=vert, dx=snapshot.dx_m, dy=-snapshot.dx_m)  # fmt: skip
    rgb = np.repeat(shade[..., None], 3, axis=2)
    hard = hard_map(snapshot, f).reshape(shade.shape)
    if tint:
        rgb[hard] = rgb[hard] * ((1 - tint) + tint * np.array(HARD))
    water = (sea_of(z, base, snapshot.sea_level_m) | (lake & (f["lake_depth_m"] > 0.5))).reshape(shade.shape)
    rgb[water] = WATER
    return np.clip(rgb, 0, 1)


def show(axis, cells, title, box=None, **how) -> None:
    """box: west, south, side in km."""
    snapshot = cells[0]
    km = snapshot.nx * snapshot.dx_m / 1000
    axis.imshow(shaded(cells, **how), origin="lower", extent=(0, km, 0, km), interpolation="nearest")
    if box:
        axis.set_xlim(box[0], box[0] + box[2])
        axis.set_ylim(box[1], box[1] + box[2])
    axis.set_title(title, fontsize=11)
    axis.tick_params(labelsize=8)
    axis.set_xlabel("km", fontsize=8)


def world(name, kyr):
    return cells_of(OUT / name / f"{kyr}.lmsnap")


def save(figure, name) -> None:
    PICTURES.mkdir(exist_ok=True)
    figure.savefig(PICTURES / f"{name}.jpg", dpi=110, pil_kwargs={"quality": 85})
    plt.close(figure)


def section(axis, cells, row_km, box) -> None:
    """A west-east cut: the ground over its layers, heights drawn 4 times."""
    snapshot, f, z, *_ = cells
    dx = snapshot.dx_m
    j = int(row_km * 1000 / dx)
    i = np.arange(int(box[0] * 1000 / dx), int((box[0] + box[2]) * 1000 / dx))
    k = j * snapshot.nx + i
    s = snapshot.scalars
    rock = Layers([], int(s["geology_salt"]), s["geology_layer_thickness_m"],
                  s["geology_hard_fraction"], s["geology_hard_k_factor"])  # fmt: skip
    top = z[k].max() + 60
    heights = np.arange(-50, top, 5.0)
    kind = np.zeros((heights.size, i.size))
    for row, h in enumerate(heights):
        layer = np.floor((h + f["geology_offset_m"][k]) / rock.thickness).astype(int)
        kind[row] = [rock.factor(int(n)) != 1.0 for n in layer]
    kind[heights[:, None] > z[k][None, :]] = np.nan
    axis.imshow(np.where(np.isnan(kind), np.nan, kind), origin="lower", aspect="auto", cmap=matplotlib.colors.ListedColormap([(0.86, 0.84, 0.78), HARD]),
                vmin=0, vmax=1, extent=(box[0], box[0] + box[2], -50, top), interpolation="nearest")  # fmt: skip
    axis.plot((i + 0.5) * dx / 1000, z[k], "k", lw=0.9)
    axis.set_ylabel("m", fontsize=8)
    axis.set_xlabel("km, west to east along the dashed line", fontsize=8)
    axis.tick_params(labelsize=8)


def flat() -> None:
    box = (18, 18, 14)
    figure, axes = plt.subplots(2, 3, figsize=(14, 7.6), layout="constrained", height_ratios=[2.4, 1])
    for column, (name, title) in enumerate((("t5-main-today-s2", "Tilted 3°, creep 0.4 (today)"),
                                            ("t2-flat-d0.4-s2", "Level layers, creep 0.4"),
                                            ("t2-flat-d0.1-s2", "Level layers, creep 0.1"))):  # fmt: skip
        cells = world(name, 500)
        show(axes[0, column], cells, title, box)
        axes[0, column].axhline(box[1] + box[2] / 2, color="k", ls="--", lw=0.7)
        section(axes[1, column], cells, box[1] + box[2] / 2, box)
    save(figure, "test2-flat-layers")


def upright() -> None:
    figure, axes = plt.subplots(1, 3, figsize=(14, 5.2), layout="constrained")
    for axis, f in zip(axes, (0.5, 0.3, 0.2)):
        show(axis, world(f"t1-f{f}-s1", 4000), f"Hard rock cut {1 / f:.1f} times slower")
    save(figure, "test1-upright-bands")


def strong() -> None:
    figure, axes = plt.subplots(2, 3, figsize=(14, 9.8), layout="constrained")
    for axis, (name, kyr, title) in zip(axes.flat, (
        ("t5-main-today-s1", 500, "Today: 2 times slower, creep 0.4"),
        ("t5-main-strong-s1", 500, "5 times slower, creep 0.4"),
        ("t5-main-strong-d0.1-s1", 500, "5 times slower, creep 0.1"),
        ("long-f0.5-d0.4-s1", 2000, "The same after 2 million years"),
        ("long-f0.2-d0.4-s1", 2000, "The same after 2 million years"),
        ("long-f0.2-d0.1-s1", 2000, "The same after 2 million years"))):  # fmt: skip
        show(axis, world(name, kyr), title)
    save(figure, "test5-strong-contrast")


def zones() -> None:
    figure, axes = plt.subplots(2, 4, figsize=(16, 8.6), layout="constrained")
    for row, factor in enumerate((0.1, 0.3)):
        for column, angle in enumerate((None, 0, 20, 45)):
            cells = world(f"t4-f{factor}-a{angle}-s1", 500)
            axis, snapshot = axes[row, column], cells[0]
            times = f"{1 / factor:.0f}" if factor == 0.1 else "3.3"
            show(axis, cells, "No zones" if angle is None else f"{angle}°, {times} times weaker", tint=0)
            river = np.flatnonzero(~cells[4] & (cells[1]["drainage_area_m2"] >= 1e6))
            to = cells[3][river]
            x = lambda k: (k % snapshot.nx + 0.5) * snapshot.dx_m / 1000  # noqa: E731
            y = lambda k: (k // snapshot.nx + 0.5) * snapshot.dx_m / 1000  # noqa: E731
            on = zone_cells(snapshot.nx, snapshot.dx_m, -1 if angle is None else angle).reshape(-1)
            along = on[river] & on[to]
            for mine, colour, width in ((~along, RIVER, 0.6), (along, (0.85, 0.1, 0.1), 1.3)):
                nan = np.full(mine.sum(), np.nan)
                xs = np.column_stack([x(river[mine]), x(to[mine]), nan]).ravel()
                ys = np.column_stack([y(river[mine]), y(to[mine]), nan]).ravel()
                axis.plot(xs, ys, color=colour, lw=width)
            axis.set_xlim(0, 51.2)
            axis.set_ylim(0, 51.2)
    save(figure, "test4-weak-zones")


if __name__ == "__main__":
    every = {"flat": flat, "upright": upright, "strong": strong, "zones": zones}
    for name in sys.argv[1:] or every:
        every[name]()
