"""The look page from the worlds and pictures that look.sh makes.
Usage: look.sh calls it with the folder of the pictures and the page to write."""
import html
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "STATUS.md").exists())
sys.path.insert(0, str(ROOT / "tools/python"))
import study_valleys as valleys  # noqa: E402
from landform import cells_of  # noqa: E402

PLACES = {"map": (0, 0, 511, 511), "valley": (112, 432, 176, 496), "coast": (200, 20, 264, 84)}
SETS = (("s7-ks42", "New default", range(1, 8)), ("m5-ks39", "The other set", (1, 2, 3, 6, 7)))


def water_on(folder: Path, world: str, place: str) -> None:
    """lmcli's picture with the sea and the lakes in blue, and on the map the two places' frames."""
    picture = np.asarray(Image.open(folder / f"{world}-{place}/colour.png").convert("RGB")).astype(float)
    snapshot, fields, z, *_ = cells_of(folder / f"{world}.lmsnap")
    n = int(len(z) ** 0.5)
    water = ((fields["lake_depth_m"] > 0.5) | (fields["filled_m"] <= snapshot.sea_level_m)).reshape(n, n)
    i0, j0, i1, j1 = PLACES[place]
    cut = Image.fromarray((water[j0:j1 + 1, i0:i1 + 1][::-1] * 255).astype("uint8"))
    share = np.asarray(cut.resize(picture.shape[1::-1], Image.BILINEAR)) / 255.0
    blue = (np.clip((share - 0.35) / 0.3, 0, 1) * 0.85)[..., None]
    image = Image.fromarray((picture * (1 - blue) + np.array([52, 104, 158]) * blue).astype("uint8"))
    if place == "map":
        draw, scale = ImageDraw.Draw(image), image.width / 512
        for a0, b0, a1, b1 in (PLACES["valley"], PLACES["coast"]):
            draw.rectangle((a0 * scale, (511 - b1) * scale, a1 * scale, (511 - b0) * scale), outline="white", width=4)
    image.save(folder / f"{world}-{place}.jpg", quality=90)


def measures() -> dict[str, dict[int, tuple[float, ...]]]:
    out: dict[str, dict[int, tuple[float, ...]]] = {}
    for key, _, seeds in SETS:
        for seed in seeds:
            v = json.loads((HERE / f"results/{key}-n1024-s{seed}.json").read_text())["valleys"]
            out.setdefault(key, {})[seed] = (valleys.checked_floors(v)[0], valleys.mean_straight(v), v["braiding"]["gravel"])
    return out


def chart(figures, part: int, title: str, asked: str, limits: tuple[float, ...], top: float, step: float) -> str:
    """One small panel: a dot a seed for each set, the limits as dashed lines."""
    left, right, low, high = 34, 330, 176, 14
    x = lambda seed: left + (seed - 0.5) * (right - left) / 7
    y = lambda value: low - min(value, top) / top * (low - high)
    svg = [f'<figure class="panel"><figcaption><b>{title}</b><span>{asked}</span></figcaption>',
           f'<svg viewBox="0 0 340 200" role="img" aria-label="{title}, {asked}">']
    tick = 0.0
    while tick <= top:
        svg.append(f'<line class="grid" x1="{left}" x2="{right}" y1="{y(tick):.1f}" y2="{y(tick):.1f}"/>'
                   f'<text x="{left - 6}" y="{y(tick) + 4:.1f}" text-anchor="end">{tick:g}</text>')
        tick += step
    svg += [f'<line class="limit" x1="{left}" x2="{right}" y1="{y(v):.1f}" y2="{y(v):.1f}"/>' for v in limits]
    svg += [f'<text x="{x(s):.1f}" y="194" text-anchor="middle">{s}</text>' for s in range(1, 8)]
    for number, (key, name, _) in enumerate(SETS):
        for seed, row in figures[key].items():
            shift = 7 * (number * 2 - 1) if seed in figures[SETS[1][0]] else 0
            told = html.escape(f"{name}, seed {seed}: {row[part]:.1f} %")
            svg.append(f'<g class="dot" tabindex="0" data-told="{told}"><circle class="hit" cx="{x(seed) + shift:.1f}" cy="{y(row[part]):.1f}" r="11"/>'
                       f'<circle class="set{number}" cx="{x(seed) + shift:.1f}" cy="{y(row[part]):.1f}" r="5"/></g>')
    return "".join(svg) + "</svg></figure>"


def table(figures) -> str:
    rows = []
    for key, name, seeds in SETS:
        for seed in seeds:
            floors, straight, braid = figures[key][seed]
            marks = (30 <= floors <= 60, straight <= 5, braid >= 15)
            cells = "".join(f"<td>{v:.1f}{'' if ok else ' <b>misses</b>'}</td>" for v, ok in zip((floors, straight, braid), marks))
            rows.append(f"<tr><td>{name}</td><td>{seed}</td>{cells}</tr>")
    return ("<details><summary>All figures as a table</summary><table><tr><th>Values</th><th>Seed</th><th>Wide floors, %</th>"
            "<th>Straight rivers, %</th><th>Could braid, %</th></tr>" + "".join(rows) + "</table></details>")


def main() -> None:
    folder, page = Path(sys.argv[1]), Path(sys.argv[2])
    for world in ("old-500", "new-500", "new-480"):
        for place in PLACES:
            water_on(folder, world, place)
    figures = measures()
    src = lambda world, place: f"{folder.name}/{world}-{place}.jpg"
    shown = lambda world, place, text: f'<figure><img src="{src(world, place)}" alt="{text}"><figcaption>{text}</figcaption></figure>'
    page.write_text((HERE / "look-page.html").read_text()
                    .replace("<!--MAPS-->", shown("old-500", "map", "Before: old default, 500,000 years")
                             + shown("new-500", "map", "New default, 500,000 years, high sea")
                             + shown("new-480", "map", "New default, 480,000 years, lowest sea"))
                    .replace("<!--SEA-->", shown("new-500", "coast", "High sea, 500,000 years") + shown("new-480", "coast", "Lowest sea, 480,000 years"))
                    .replace("<!--VALLEY-->", shown("old-500", "valley", "Before: old default") + shown("new-500", "valley", "New default"))
                    .replace("<!--CHARTS-->", chart(figures, 0, "Wide valley floors", "30 to 60 % asked", (30, 60), 100, 20)
                             + chart(figures, 1, "Straight rivers", "at most 5 % asked", (5,), 12, 2)
                             + chart(figures, 2, "Rivers that could braid", "at least 15 % asked", (15,), 30, 5))
                    .replace("<!--TABLE-->", table(figures)))
    print(f"look page: {page}")


main()
