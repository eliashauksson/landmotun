"""Table 1 of docs/plans/s64-plan.md from results/. Usage: tools/.venv/bin/python -I docs/plans/s64-trial/table.py"""
import json, sys
from pathlib import Path
sys.path.insert(0, str(next(p for p in Path(__file__).resolve().parents if (p / "STATUS.md").exists()) / "tools/python"))
import study_sea as s, study_valleys as v

SETS = {"top": "3.4 / 3.4, 4.2", "m5-ks39": "5.0 / 3.4, 3.9", "m55-ks40": "5.5 / 3.4, 4.0",
        "f2": "6.0 / 2.4, 3.75", "s7-ks42": "**7.0 / 2.8, 4.2: new**", "f2.5-ks41": "7.5 / 3.0, 4.1",
        "f3": "9.0 / 3.6, 3.75", "f3-ks45": "9.0 / 3.6, 4.5"}


def told(x, good, digits):
    return f"{x:.{digits}f}" if good else f"**{x:.{digits}f}**"


for name, label in SETS.items():
    sea, m1, m2, m3, m4, rock = [], [], [], [], [], []
    for seed in (1, 2, 3):
        file = Path(__file__).parent / f"results/{name}-n1024-s{seed}.json"
        if not file.exists():
            [column.append("not run") for column in (sea, m1, m2, m4, rock)]
            continue
        r = json.loads(file.read_text())
        later = s.later_shares([r["sea"][str(k)] for k in s.HIGH_KYR])
        sea.append(f"{min(later):.0f} to {max(later):.0f}")
        floors, _ = v.checked_floors(r["valleys"])[:2]
        straight, gravel = v.mean_straight(r["valleys"]), r["valleys"]["braiding"]["gravel"]
        m1.append(told(floors, 30 <= floors <= 60, 1))
        m2.append(told(straight, straight <= 5, 2))
        m4.append(told(gravel, gravel >= 15, 1))
        m3 += v.counted_shares(r["valleys"])
        stored = r["valleys"]["stored_floors"]
        rock.append(" and ".join(f"{stored[kind][v.CHECKED_BIN][1]:.0f}" for kind in ("soft rock", "hard rock")))
    dried = sum(m3) / len(m3)
    print(f"| {label} | {', '.join(sea)} | {' / '.join(m1)} | {' / '.join(m2)} "
          f"| {told(dried, dried <= 5, 1)} ({len(m3)}) | {' / '.join(m4)} | {' / '.join(rock)} |")
