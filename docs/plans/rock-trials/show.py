"""Prints chosen measures of OUT/measures.json. Usage: show.py KEYS(comma-separated) [NAME-START...]"""
import json, sys
from pathlib import Path
kept = json.loads((Path(__file__).resolve().parents[3] / "out/rock-trials/measures.json").read_text())
keys, starts = sys.argv[1].split(","), tuple(sys.argv[2:]) or ("",)
print("| world | " + " | ".join(keys) + " |\n" + "| --- " * (len(keys) + 1) + "|")
for name, m in kept.items():
    if name.startswith(starts):
        print(f"| {name} | " + " | ".join(f"{m.get(k, float('nan')):.3g}" for k in keys) + " |")
