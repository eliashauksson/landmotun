"""What the study scripts share: running lmcli in segments and reading its ledger,
editing a config's lines, and markdown tables.
"""

from __future__ import annotations

import math
import os
import re
import subprocess
from pathlib import Path

SEGMENT_YR = 100_000
SEGMENTS = 10

# The ledger lines every `lmcli run` prints: name, the words before the number.
LEDGER = (
    ("uplift_in", r"in:\s+uplift"),
    ("diffusion_in", r"in:\s+diffusion"),
    ("rivers_out", r"out:\s+rivers"),
    ("diffusion_out", r"out:\s+diffusion"),
    ("slides_out", r"out:\s+landslides"),
    ("handed_out", r"out:\s+handed to rivers"),
    ("sinking_out", r"out:\s+sinking"),
    ("deltas_kept", r"less: kept by deltas"),
    ("marshes_kept", r"less: kept by marshes"),
)
# Lines that older logs lack: 0 there. handed_out came with AF1, sinking_out with S61,
# marshes_kept with S63a.
ADDED_LATER = ("handed_out", "sinking_out", "marshes_kept")


def lmcli(program: Path, *args: object) -> str:
    done = subprocess.run([program, *map(str, args)], capture_output=True, text=True)
    if done.returncode != 0:
        raise SystemExit(f"lmcli {' '.join(map(str, args))} failed:\n{done.stdout}{done.stderr}")
    return done.stdout


def replace_key(text: str, key: str, value: str) -> str:
    """The config text with the value of its one line of `key` replaced."""
    text, found = re.subn(rf"^{key} = [^\s#]+", f"{key} = {value}", text, flags=re.MULTILINE)
    if found != 1:
        raise SystemExit(f"the config needs exactly one line starting '{key} = '")
    return text


def refuse_other_case(folder: Path, config_text: str, segment_yr: int) -> str:
    """The text of a case's config.toml, of which the segment length is part. Raises
    if FOLDER holds a case with another one, so that no run is lost."""
    text = f"# segments of {segment_yr} years\n" + config_text
    config = folder / "config.toml"
    if config.exists() and config.read_text() != text:
        raise FileExistsError(f"{folder} was run with another config: delete it or give another --out")
    return text


def run_on(program: Path, folder: Path, start: str, years: int, name: str, said: str) -> None:
    """Leaves FOLDER with NAME.lmsnap, YEARS after START.lmsnap there, and with what the run
    printed in NAME.txt. If both are there it does nothing, else it prints SAID."""
    snapshot, log = folder / f"{name}.lmsnap", folder / f"{name}.txt"
    if snapshot.exists() and log.exists():
        return
    print(f"{folder.name}: {said}", flush=True)
    part = folder / f"part-{name}.lmsnap"
    printed = lmcli(program, "run", folder / "config.toml", "--from", folder / f"{start}.lmsnap",
                    "--years", years, "--save", part, "--routing")  # fmt: skip
    log.write_text(printed)
    part.rename(snapshot)


def run_segments(program: Path, folder: Path, config_text: str,
                 segment_yr: int = SEGMENT_YR, segments: int = SEGMENTS) -> None:  # fmt: skip
    """Leaves FOLDER with t0 to t<segments> of this config, and each segment's output.
    Refuses a FOLDER that holds another config's."""
    config = folder / "config.toml"
    text = refuse_other_case(folder, config_text, segment_yr)
    folder.mkdir(parents=True, exist_ok=True)
    if not config.exists():
        # Renamed when it is whole and on the disk, so that a stop of the computer leaves
        # no empty file.
        part = folder / "config.toml.part"
        with part.open("w") as file:
            file.write(text)
            file.flush()
            os.fsync(file.fileno())
        part.rename(config)
    start = folder / "t0.lmsnap"
    if not start.exists():
        lmcli(program, "route", config, "--save", folder / "part.lmsnap", "--routing")
        (folder / "part.lmsnap").rename(start)
    for i in range(1, segments + 1):
        run_on(program, folder, f"t{i - 1}", segment_yr, f"t{i}", f"segment {i} of {segments}")


def printed_number(text: str, pattern: str, where: Path) -> float:
    """The number in the one group of `pattern`, which a line of `text` must match."""
    found = re.search(pattern, text, flags=re.MULTILINE)
    if found is None:
        raise SystemExit(f"{where}: no line matching {pattern}")
    return float(found[1])


def segment_ledger(path: Path) -> dict[str, float]:
    """The rock volumes of a segment's printed ledger, m3, by the names of LEDGER."""
    text = path.read_text()
    volumes = {}
    for name, words in LEDGER:
        line = rf"^\s+{words}\s+(\S+)$"
        missing = name in ADDED_LATER and re.search(line, text, flags=re.MULTILINE) is None
        volumes[name] = 0.0 if missing else printed_number(text, line, path)
    return volumes


def exported(volumes: dict[str, float]) -> float:
    """What left the map: all that is out, less what the deltas and the marshes kept. What
    sank is not in it: it leaves the rock volume downwards, not over the map's edge."""
    return (volumes["rivers_out"] + volumes["diffusion_out"] + volumes["slides_out"]
            + volumes["handed_out"] - volumes["deltas_kept"] - volumes["marshes_kept"])  # fmt: skip


def balance(volumes: dict[str, float]) -> float:
    """Rock out, by sinking too, over rock in; 1 means the rock volume has stopped changing."""
    out = exported(volumes) + volumes["sinking_out"]
    return out / (volumes["uplift_in"] + volumes["diffusion_in"])


def table(head: list[str], rows: list[list[str]]) -> str:
    lines = [head, ["---"] * len(head), *rows]
    return "".join("| " + " | ".join(line) + " |\n" for line in lines)


def cell(value: float, form: str) -> str:
    return "-" if math.isnan(value) else format(value, form)
