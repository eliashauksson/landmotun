"""Checks that the study scripts still make the configs they should from today's
configs/default.toml, that run_segments leaves a config that is there alone, and that a
printed ledger is read right, with and without the lines that older ones lack. Prints a
line for each check. Exits 1 and names each that is off.

usage: check_studies.py

A step that adds a config key or changes a default value can break a script that no
other test starts (S54, S56 and S57 did). This makes the configs only: that they can be
made does not show that the study runs. Not in it are study_deposition.py, which wants an
older default, and study_plains.py and study_valleys.py: these three make their configs
inside the functions that run them. No program is run.
"""

from __future__ import annotations

import os
import tempfile
import tomllib
from collections.abc import Callable, Iterator
from pathlib import Path
from unittest import mock

import speed_compare
import study_accuracy
import study_coast
import study_hillslopes
import study_runs
import study_sediment
import study_stream_power
import study_values

DEFAULT = Path(__file__).resolve().parents[2] / "configs" / "default.toml"
# The keys of configs/default.toml at commit 10b8b2c, whose lmcli study_coast.py runs as
# BEFORE.
KEYS_BEFORE_AF3 = {
    "map": {"width_m", "nx", "ny"},
    "terrain": {"seed", "base_wavelength_m", "relief_m", "octaves", "lacunarity", "gain"},
    "boundary": {"west", "east", "south", "north"},
    "climate": {"rain_m_per_yr"},
    "time": {"dt_yr"},
    "uplift": {"rate_m_per_yr", "fade_inland_m", "fade_offshore_m"},
    "erosion": {"k", "m", "n", "g", "k_sediment", "g_sediment", "channel_area_m2"},
    "hillslope": {"diffusivity_m2_per_yr"},
    "delta": {"topset_slope", "foreset_slope", "roughness"},
    "landslides": {"sediment_slope", "soft_rock_slope", "hard_rock_slope"},
    "geology": {"layer_thickness_m", "hard_fraction", "hard_k_factor", "dip_deg",
                "dip_direction_deg", "fold_amplitude_m", "fold_wavelength_m"},
}  # fmt: skip


def keys_of(text: str) -> dict[str, set[str]]:
    return {table: set(values) for table, values in tomllib.loads(text).items()}


def expect_keys(name: str, text: str, want: dict[str, set[str]]) -> None:
    got = keys_of(text)
    for table in got.keys() | want.keys():
        differ = got.get(table, set()) ^ want.get(table, set())
        if differ or (table in got) != (table in want):
            raise ValueError(f"{name}: [{table}] differs in {sorted(differ)}")


def study_configs(text: str) -> Iterator[tuple[str, str]]:
    """The script and the text of each config that it makes from the default's TEXT."""
    changes = study_accuracy.variants(tomllib.loads(text))
    for variant, cells, dt, _ in study_accuracy.cases():
        yield "study_accuracy", study_accuracy.case_config(text, changes[variant], cells, dt)
    for stage in study_values.STAGES.values():
        for values in stage:
            yield "study_values", study_values.Run(values).config(text)
    yield "study_stream_power", study_stream_power.case_config(text, 256, 1000)
    for case in study_sediment.CASES:
        yield "study_sediment", study_sediment.case_config(text, *case)
    for changed in study_sediment.VARIANTS.values():
        for dt in study_sediment.VARIANT_STEPS:
            yield "study_sediment", study_sediment.variant_config(text, changed, dt)
    for variant in study_hillslopes.VARIANTS.values():
        yield "study_hillslopes", study_hillslopes.case_text(DEFAULT, 256, variant)
    for share in study_coast.SHARES:
        yield "study_coast", study_coast.Build(Path("lmcli"), share).config(text, 1, 256)


def check_study_configs() -> str:
    text = DEFAULT.read_text()
    want = keys_of(text)
    made = 0
    for name, config in study_configs(text):
        expect_keys(name, config, want)
        made += 1
    return f"{made} configs have the default's keys"


def check_as_before() -> str:
    text = DEFAULT.read_text()
    header = "[valley_floors]\n"
    if text.count(header) != 1:
        raise ValueError(f"the default needs exactly one line {header!r}")
    spaced = text.replace(header, header + "\n# A comment.\n\n")
    for name, config in (("the default", text), ("with a blank line and a comment", spaced)):
        expect_keys(name, study_coast.as_before(config), KEYS_BEFORE_AF3)
    # What stands before the next header stays, as in the configs of the runs already made.
    stays = "\n# Stays.\n[next]\n"
    added = "".join(f"{key} = 1\n" for key in study_coast.ADDED_SINCE)
    dropped = "[sea]\nb = 1\n" + header + "# A comment.\na = 1\n"
    left = study_coast.as_before(dropped + stays + added)
    if left != stays:
        raise ValueError(f"{left!r} is left, not {stays!r}")
    return f"the {sum(map(len, KEYS_BEFORE_AF3.values()))} keys that the older program knew are left"


def bit_configs() -> dict[str, dict]:
    """speed_compare.py's cases and the values of their configs, without making a world."""
    with mock.patch.object(speed_compare, "make_world", lambda *args: None):
        cases = speed_compare.bit_cases(Path("lmcli"), Path("shared"))
    return {case.name: tomllib.loads(case.text) for case in cases}


def check_cases_differ() -> str:
    default = tomllib.loads(DEFAULT.read_text())
    same = {name for name, values in bit_configs().items() if values == default}
    want = {"default", "command", "from-file"}  # the last two differ in their commands
    if same != want:
        raise ValueError(f"the cases with the default's values are {sorted(same)}, not {sorted(want)}")
    return "only the cases that should have the default's values do"


def check_no_deposition() -> str:
    found = [name for name, values in bit_configs().items()
             if values["erosion"]["g"] == 0.0 and values["erosion"]["g_sediment"] == 0.0
             and values["erosion"]["k"] > 0.0]  # fmt: skip
    if not found:
        raise ValueError("no case solves the erosion without deposition")
    return f"without deposition: {', '.join(found)}"


def check_fixed_sea() -> str:
    """The default has a sea that moves and ground that sinks (S64). Worlds saved before run
    the code without either, with the valley floors and without."""
    found = {name: values["valley_floors"]["soft_rate_per_yr"] > 0.0
             for name, values in bit_configs().items()
             if values["sea"]["fall_m"] == 0.0 and values["uplift"]["sinking_share"] == 0.0}  # fmt: skip
    if set(found.values()) != {True, False}:
        raise ValueError(f"a fixed sea with nothing sinking: {found} (floors), not both kinds")
    return f"with a fixed sea and nothing sinking: {', '.join(found)}"


def route_only(program: Path, *args: object) -> str:
    """In place of lmcli: leaves an empty file where `route` saves its snapshot."""
    Path(str(args[args.index("--save") + 1])).touch()
    return ""


def check_run_segments() -> str:
    with (tempfile.TemporaryDirectory() as made,
          mock.patch.object(study_runs, "lmcli", route_only)):  # fmt: skip
        # A stop of the computer while the config was written leaves the part of it.
        stopped = Path(made) / "stopped"
        stopped.mkdir()
        (stopped / "config.toml.part").write_text("hal")
        for folder in (stopped, Path(made) / "new"):
            study_runs.run_segments(Path("lmcli"), folder, "a = 1\n", segments=0)
            config = folder / "config.toml"
            if not config.exists() or not config.read_text().endswith("a = 1\n"):
                raise ValueError(f"{folder.name}: config.toml is not made whole")
            if (folder / "config.toml.part").exists():
                raise ValueError(f"{folder.name}: config.toml.part is left")

        # The last folder now has its config and t0.lmsnap.
        os.utime(config, ns=(10**18, 10**18))
        study_runs.run_segments(Path("lmcli"), folder, "a = 1\n", segments=0)
        if config.stat().st_mtime_ns != 10**18:
            raise ValueError("config.toml was written again")
        try:
            study_runs.run_segments(Path("lmcli"), folder, "a = 2\n", segments=0)
        except FileExistsError:
            pass
        else:
            raise ValueError("a folder with another config was not refused")
    return "config.toml is made whole, and left alone once it is there"


# A ledger as `lmcli run` prints it, with small volumes.
LEDGER_TEXT = """rock ledger (m3)
  storage at the start     1000
  in:  uplift              90
  in:  diffusion           10
  out: rivers              40
  out: diffusion           5
  out: landslides          3
  out: handed to rivers    2
  out: sinking             30
  less: kept by deltas     8
  less: kept by marshes    2
"""


def check_ledger() -> str:
    sinking = "  out: sinking             30\n"
    marshes = "  less: kept by marshes    2\n"
    for line in (sinking, marshes):
        if LEDGER_TEXT.count(line) != 1:
            raise ValueError(f"the ledger needs exactly one line {line!r}")
    # By hand: 40 + 5 + 3 + 2 - 8 - 2 = 40 left over the edges, of 90 + 10 = 100 that came in.
    for name, text, sank, left, balance in (
        ("with all lines", LEDGER_TEXT, 30.0, 40.0, 0.70),
        ("without what sank", LEDGER_TEXT.replace(sinking, ""), 0.0, 40.0, 0.40),
        ("without the marshes", LEDGER_TEXT.replace(marshes, ""), 30.0, 42.0, 0.72),
    ):
        with tempfile.TemporaryDirectory() as made:
            log = Path(made) / "t1.txt"
            log.write_text(text)
            volumes = study_runs.segment_ledger(log)
        got = (volumes["sinking_out"], study_runs.exported(volumes), study_runs.balance(volumes))
        if got != (sank, left, balance):
            raise ValueError(f"{name}: sank, left and balance are {got}, not "
                             f"{(sank, left, balance)}")
    return "what sank and what marshes kept are read, 0 in an older log, and count"


def check_other_sums() -> str:
    old = ("rock ledger (m3)\n  storage at the end       195824483561.97\n"
           "  residual                 4.77e-07\n  |residual| / limit       0.000462\n"
           "  relative residual        0  (OK, limit 1e-12)\n"
           "time per stage (s), all steps; fill first\n  fill      1.0\nerosion passes 12 of 64\n")
    for name, new, strict, loose in (
        ("the same", old, True, True),
        ("other times", old.replace("1.0\n", "2.0\n").replace("; fill first", ""), True, True),
        ("another residual", old.replace("4.77e-07", "-2.1e-05"), False, True),
        ("another part of the limit", old.replace("0.000462", "0.2"), False, True),
        ("another relative residual", old.replace("  0  (OK", "  1.7e-16  (OK"), False, True),
        ("another verdict", old.replace("(OK, limit 1e-12)", "(FAILED, limit 1e-6)"), False, False),
        ("another last digit", old.replace("561.97", "561.969"), False, True),
        ("another sum", old.replace("561.97", "560.97"), False, False),
        ("another count", old.replace("12 of", "13 of"), False, False),
        ("a line less", old.replace("erosion passes 12 of 64\n", ""), False, False),
        ("another word", old.replace("of 64", "in 64"), False, False),
    ):
        got = tuple(speed_compare.same_output(old, new, other) for other in (False, True))
        if got != (strict, loose):
            raise ValueError(f"{name}: same is {got}, not {(strict, loose)}")
    return "only the residuals and the last digits may differ with --other-sums"


CHECKS: dict[str, Callable[[], str]] = {
    "study configs": check_study_configs,
    "study_coast.as_before": check_as_before,
    "speed_compare: cases differ": check_cases_differ,
    "speed_compare: no deposition": check_no_deposition,
    "speed_compare: fixed sea": check_fixed_sea,
    "speed_compare: other sums": check_other_sums,
    "run_segments": check_run_segments,
    "segment_ledger": check_ledger,
}


def main() -> None:
    off = []
    for name, check in CHECKS.items():
        try:
            print(f"{name}: {check()}")
        except (Exception, SystemExit) as error:  # the scripts leave with SystemExit
            print(f"{name}: OFF: {type(error).__name__}: {error}")
            off.append(name)
    if off:
        raise SystemExit("off: " + "; ".join(off))


if __name__ == "__main__":
    main()
