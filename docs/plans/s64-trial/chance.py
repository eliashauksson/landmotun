"""Table 2 of docs/plans/s64-plan.md: the new set with k changed by 0.1 or 0.2 %, from results/.
Usage: tools/.venv/bin/python -I docs/plans/s64-trial/chance.py"""
import json, sys
from pathlib import Path
sys.path.insert(0, str(next(p for p in Path(__file__).resolve().parents if (p / "STATUS.md").exists()) / "tools/python"))
import study_valleys as v

for seed in (1, 2, 3):
    row = [[], [], []]
    for name in ("", "-a", "-b", "-c"):
        file = Path(__file__).parent / f"results/s7-ks42{name}-n1024-s{seed}.json"
        if not file.exists():
            continue
        r = json.loads(file.read_text())["valleys"]
        floors, straight, gravel = v.checked_floors(r)[0], v.mean_straight(r), r["braiding"]["gravel"]
        for column, value, good, digits in ((0, floors, 30 <= floors <= 60, 1), (1, straight, straight <= 5, 2),
                                            (2, gravel, gravel >= 15, 1)):
            row[column].append(f"{value:.{digits}f}" if good else f"**{value:.{digits}f}**")
    print(f"| {seed} | " + " | ".join(" / ".join(c) for c in row) + " |")
