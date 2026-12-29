"""The default map at 500 kyr with today's values and new ones, the sea and lakes in blue."""
import sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont
sys.path.insert(0, str(next(p for p in Path(__file__).resolve().parents if (p / "STATUS.md").exists()) / "tools/python"))
from landform import cells_of
names = sys.argv[2:]  # name=Title
W = 1023
font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 30)
out = Image.new("RGB", (len(names) * (W + 24) - 24, W + 64), "white")
draw = ImageDraw.Draw(out)
for i, item in enumerate(names):
    name, title = item.split("=")
    picture = np.asarray(Image.open(f"{name}/colour.png").convert("RGB")).astype(float)
    c = cells_of(Path(f"{name}.lmsnap"))
    water = ((c[1]["lake_depth_m"] > 0.5) | (c[1]["filled_m"] <= 0.0)).reshape(512, 512)
    big = np.asarray(Image.fromarray((water[::-1] * 255).astype("uint8")).resize((W, W), Image.BILINEAR)) / 255.0
    a = np.clip((big - 0.35) / 0.3, 0, 1)[..., None] * 0.85
    picture = picture * (1 - a) + np.array([52, 104, 158]) * a
    out.paste(Image.fromarray(picture.astype("uint8")), (i * (W + 24), 64))
    draw.text((i * (W + 24), 14), title, fill="black", font=font)
out.save(sys.argv[1])
