"""The runs and the table of measure.sh, which says what they are for.

usage: measure.py CELLS OLD NEW FOLDER WORLD ...
"""

import os
import re
import statistics
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools" / "python"))
import lmio  # noqa: E402
from speed_compare import sized, stage_times  # noqa: E402
from study_runs import replace_key  # noqa: E402

TURNS, STEPS = 3, 2


def run(program: str, folder: Path, world: str, end: Path) -> dict[str, float]:
    """Milliseconds a step, by stage and in all, and the peak memory in MiB."""
    printed = folder / "printed.txt"
    with printed.open("w") as out:
        child = subprocess.Popen([program, "run", folder / "map.toml", "--from", world, "--years",
                                  str(STEPS * 1000), "--save", end], stdout=out)  # fmt: skip
        _, status, used = os.wait4(child.pid, 0)
    if status != 0:
        raise SystemExit(f"{program} failed from {world}")
    text = printed.read_text()
    times = {name: 1000.0 * s / STEPS for name, s in stage_times(text).items()}
    water = [times["fill"], times["routing"] + times["order"]]
    beside = re.search("fill runs beside", text) is not None  # before this step
    rest = sum(times.values()) - sum(water)
    return {**times, "step": rest + (max(water) if beside else sum(water)),
            "peak MiB": used.ru_maxrss / 1024}  # fmt: skip


def main() -> None:
    cells, programs, folder = int(sys.argv[1]), sys.argv[2:4], Path(sys.argv[4])
    text = (Path("configs") / "default.toml").read_text()
    for key, value in sized(cells).items():
        text = replace_key(text, key, str(value))
    (folder / "map.toml").write_text(text)
    print(time.strftime("%Y-%m-%d %H:%M"), f"{cells} x {cells} cells, ms a step")
    for world in sys.argv[5:]:
        ends = [folder / "old.lmsnap", folder / "new.lmsnap"]
        runs: tuple[list[dict[str, float]], ...] = ([], [])
        for _ in range(TURNS):
            for program, end, done in zip(programs, ends, runs):
                done.append(run(program, folder, world, end))
        print(f"\n{world}, medians of {TURNS} turns\n{'':12}{'before':>9}{'now':>9}{'share':>8}")
        for name in runs[1][0]:
            a, b = (statistics.median(r[name] for r in done) for done in runs)
            print(f"{name:12}{a:9.0f}{b:9.0f}{b / a if a else 0.0:8.2f}")
        for label, done in zip(("before", "now"), runs):
            print(f"steps {label}: " + ", ".join(f"{r['step']:.0f}" for r in done))
        found = lmio.snapshot_differences(*ends)
        print("land: " + ("DIFFERS: " + ", ".join(found) if found else "the same, bit for bit"), flush=True)
        for end in ends:  # made by this script
            end.unlink()


if __name__ == "__main__":
    main()
