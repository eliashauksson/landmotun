"""The check's figures of the trial's worlds, a row each. Usage: show.py [PREFIX...]"""
import json, sys, math
from pathlib import Path
sys.path.insert(0, str(next(p for p in Path(__file__).resolve().parents if (p / "STATUS.md").exists()) / "tools/python"))
import study_sea as s, study_valleys as v
print(f"{'world':34}{'1 sea %':>14}{'M1':>6}{'M2':>6}{'M3':>6}{'M4':>6}  ledger ponds sea497  M2 at 200..500 | M3 pairs")
for f in sorted((Path(__file__).parent / "results").glob("*.json")):
    if len(sys.argv) > 1 and not any(f.stem.startswith(p) for p in sys.argv[1:]): continue
    r = json.loads(f.read_text()); val = r["valleys"]
    later = s.later_shares([r["sea"][str(k)] for k in s.HIGH_KYR])
    m3 = v.counted_shares(val)
    m1 = v.checked_floors(val)[0]
    print(f"{f.stem:34}{min(later):6.0f} to{max(later):5.0f}{m1:6.1f}{v.mean_straight(val):6.2f}"
          f"{v.mean_or_nan(m3):6.1f}{val['braiding']['gravel']:6.1f}{r['ledger']:8.3f}{r['beside']['ponds']:6.1f}{r['sea']['497']:7.1f}   "
          + " ".join(f"{x[2]:.1f}" for x in val["straight"].values()) + " | " + " ".join(f"{x:.1f}" for x in m3))
print("\nPart 2 every 10 kyr: mean over 200..500; at high sea (200, 300, ..), falling (210..270), low (280, 290 and 380 ..)")
for f in sorted((Path(__file__).parent / "results").glob("*.json")):
    if len(sys.argv) > 1 and not any(f.stem.startswith(p) for p in sys.argv[1:]): continue
    r = json.loads(f.read_text())
    if "dense" not in r: continue
    d = {int(k): x["all"][2] for k, x in r["dense"].items()}
    m = lambda test: sum(x for k, x in d.items() if test(k % 100)) / sum(test(k % 100) for k in d)
    print(f"{f.stem:34} all {m(lambda p: True):5.2f}  high {m(lambda p: p == 0):5.2f}  falling 10-40 {m(lambda p: 0 < p < 50):5.2f}  50-80 {m(lambda p: 50 <= p <= 80):5.2f}  rise 90 {m(lambda p: p == 90):5.2f}")
