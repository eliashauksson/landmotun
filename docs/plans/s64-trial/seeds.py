"""Pictures of the trial's worlds side by side: rivers from 10 km2, lakes, the sea.
Usage: tools/.venv/bin/python -I docs/plans/s64-trial/seeds.py OUT.png FILE.lmsnap=TITLE..."""
import sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont
sys.path.insert(0, str(next(p for p in Path(__file__).resolve().parents if (p / "STATUS.md").exists()) / "tools/python"))
from landform import cells_of

SIZE = 1024
font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 30)
files = [a.split("=") for a in sys.argv[2:]]
out = Image.new("RGB", (len(files) * (SIZE + 24) - 24, SIZE + 64), "white")
draw = ImageDraw.Draw(out)
for i, (file, title) in enumerate(files):
    c = cells_of(Path(file))
    n = int(len(c[2]) ** 0.5)
    z, area, filled, lake = (x.reshape(n, n) for x in (c[2], c[1]["drainage_area_m2"], c[1]["filled_m"], c[1]["lake_depth_m"]))
    high = np.sqrt(np.clip(z / 900, 0, 1))[..., None]
    picture = np.array([70, 120, 70]) * (1 - high) + np.array([235, 215, 185]) * high
    south, east = np.gradient(z)
    picture *= np.clip(0.8 + 0.012 * (east - south), 0.35, 1.25)[..., None]
    picture[area >= 10e6] = (40, 90, 200)
    picture[lake > 0.5] = (90, 190, 230)
    picture[filled <= 0] = (45, 85, 130)
    out.paste(Image.fromarray(np.clip(picture, 0, 255).astype("uint8")[::-1]).resize((SIZE, SIZE), Image.LANCZOS), (i * (SIZE + 24), 64))
    draw.text((i * (SIZE + 24), 14), title, fill="black", font=font)
out.save(sys.argv[1])
