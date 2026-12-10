"""Drives a world without the app, through lmcli and its snapshot files: makes it,
steps it, changes the uplift rate and the rain part-way, reads the fields and the
rock ledger after each segment, and checks that the result is, byte for byte, the
snapshot of one lmcli run with the same changes. It also checks what lmcli refuses
of such changes.

usage: drive_world.py [--lmcli build/release/bin/lmcli]
           [--config configs/default.toml] [--out out/drive]
"""

from __future__ import annotations

import argparse
import subprocess
from pathlib import Path

import numpy as np

import lmio
from check_routing import SECONDS_PER_YEAR
from study_runs import exported, lmcli, printed_number, segment_ledger

SEGMENTS = 3
SEGMENT_STEPS = 5


def describe(path: Path) -> str:
    """The time, forcing and rock of a snapshot, on one line."""
    s = lmio.read_snapshot(path)
    bedrock, sediment = s.fields["bedrock"], s.fields["sediment"]
    return (
        f"{s.time_s / SECONDS_PER_YEAR:g} yr: uplift {s.scalars['uplift_m_per_yr']:g} m/yr, "
        f"rain {s.scalars['rain_m_per_yr']:g} m/yr, "
        f"mean ground {np.mean(bedrock + sediment):.3f} m, "
        f"sediment {np.sum(sediment) * s.dx_m**2:.4g} m3"
    )


def drive(program: Path, config: Path, out: Path, years: float) -> tuple[Path, list[object]]:
    """The segments, each from the file before. Returns the last snapshot and the
    --command arguments given on the way."""
    lmcli(program, "generate", config, "--out", out / "t0", "--save")
    state = out / "t0" / "world.lmsnap"
    print(f"made     {describe(state)}")
    forcing = dict(lmio.read_snapshot(state).scalars)
    # What changes at the start of each segment.
    changes = {1: ("uplift_m_per_yr", 2.0), 2: ("rain_m_per_yr", 0.5)}
    given: list[object] = []
    for i in range(SEGMENTS):
        command: list[object] = []
        if i in changes:
            name, factor = changes[i]
            forcing[name] *= factor
            command = ["--command", i * years, name, forcing[name]]
        after, log = out / f"t{i + 1}.lmsnap", out / f"t{i + 1}.txt"
        log.write_text(lmcli(
            program, "run", config, "--from", state, "--years", years, "--save", after, *command
        ))  # fmt: skip
        ledger = segment_ledger(log)
        print(f"stepped  {describe(after)}")
        print(f"         uplift in {ledger['uplift_in']:.4g} m3, left the map "
              f"{exported(ledger):.4g} m3")  # fmt: skip
        read = lmio.read_snapshot(after).scalars
        for name, value in forcing.items():
            if read[name] != value:
                raise SystemExit(f"{after}: {name} is {read[name]}, not the {value} given")
        state, given = after, given + command
    return state, given


def differences(a: Path, b: Path) -> list[str]:
    """The names of what differs between two snapshots."""
    x, y = lmio.read_snapshot(a), lmio.read_snapshot(b)
    names = [n for n in ("nx", "ny", "dx_m", "time_s", "rng_state", "config_text", "scalars")
             if getattr(x, n) != getattr(y, n)]  # fmt: skip
    for n in sorted(x.fields.keys() | y.fields.keys()):
        if n not in x.fields or n not in y.fields or x.fields[n].tobytes() != y.fields[n].tobytes():
            names.append(n)
    return names


def check_refusals(program: Path, config: Path, out: Path, years: float) -> None:
    """What `lmcli run --command` refuses: it fails, says why and saves nothing."""
    cases = (
        ((0, "snow_m_per_yr", 1), "unknown name 'snow_m_per_yr'"),
        ((0, "rain_m_per_yr", -1), "value must be finite and at least 0"),
        ((years, "rain_m_per_yr", 1), "after the run's last step: 1; nothing saved"),
    )
    target = out / "refused.lmsnap"
    for command, message in cases:
        target.unlink(missing_ok=True)
        done = subprocess.run(
            [program, "run", config, "--years", str(years), "--save", target,
             "--command", *map(str, command)],
            capture_output=True, text=True,
        )  # fmt: skip
        if done.returncode == 0 or message not in done.stderr or target.exists():
            raise SystemExit(f"--command {command} was not refused:\n{done.stderr}")


def main() -> None:
    root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--lmcli", type=Path, default=root / "build/release/bin/lmcli")
    parser.add_argument("--config", type=Path, default=root / "configs/default.toml")
    parser.add_argument("--out", type=Path, default=root / "out/drive")
    args = parser.parse_args()

    dt_yr = printed_number(args.config.read_text(), r"^dt_yr = ([^\s#]+)", args.config)
    years = SEGMENT_STEPS * dt_yr
    args.out.mkdir(parents=True, exist_ok=True)
    last, commands = drive(args.lmcli, args.config, args.out, years)

    whole = args.out / "whole.lmsnap"
    lmcli(args.lmcli, "run", args.config, "--years", SEGMENTS * years, "--save", whole, *commands)
    if last.read_bytes() != whole.read_bytes():
        raise SystemExit(f"{last} differs from {whole} in: {differences(last, whole)}")
    check_refusals(args.lmcli, args.config, args.out, years)
    print(f"{last.name} matches one lmcli run of {SEGMENTS * years:g} yr bit for bit")


if __name__ == "__main__":
    main()
