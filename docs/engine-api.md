# Engine interface

How the clients of the library create, step, edit, save and read a world, as reviewed in E1a and extended in E1b (2026-12-09). The definitions are in the header comments; this page says who calls what, where clients repeat each other, and what to expect to change.

**Clients:** `lmcli` (`apps/lmcli/`), the app's worker (`lm_session`: `sim_thread.cpp`, `map_data.cpp`, used by `apps/landmotun/`), the C++ tests, and Python, which reads snapshot files (`tools/python/lmio.py`) and starts `lmcli` (the study scripts and `drive_world.py`). No Python code calls the library: files and `lmcli` were enough (decided in E1b, `PLAN.md`).

## What a run is made of

| Part | Type | Where it lives |
|---|---|---|
| State, with the seed the world was made from (`World::seed`) | `World` (`sim/world.hpp`) | the snapshot |
| Forcing: uplift rate, rain | `World::forcing` | the snapshot; changed by commands |
| The sea's curve | `World::sea` (`core/sea_level.hpp`) | the snapshot; the level follows from the time |
| Edges | `BoundaryConfig` | the run's config |
| Processes: erosion, creep, deltas, landslides | `Processes` (`core/config.hpp`, `Config::processes()`) | the run's config |
| Step length | seconds | the run's config |

The processes and the edges are not part of the saved state (decided in E1a): a run is always given a config, which also holds `dt`, and saved worlds can be run on under other rules without a new snapshot version. A snapshot does keep the config it was written with, as the text `config_text`. The app's Load takes its panel settings from it, so Play after Load uses its processes, edges and `dt`; `lmcli run --from` reads it only to warn about other edges.

## Create

| Client | Calls |
|---|---|
| `lmcli generate`, `run` | `load_config`, `generate_world` |
| `lmcli route` | the same, or `read_heights` and `world_on_ground` |
| App, Generate | `check_config`, `SimThread::generate` → `generate_map` (`generate_world`, `ground_water`), then `adopt` |
| App, at start | `generate_map` directly, on the UI thread, then `adopt` |
| Tests | `generate_world`, or a hand-built `World` (`tests/test_worlds.hpp`) |
| Python | `lmcli generate --save`, `route` or `run`; `route --heights` for its own ground |

## Step

`run(world, commands, boundary, processes, dt_s, steps, water)` and, for one step without commands, `advance` (`sim/evolution.hpp`).

| Client | Calls |
|---|---|
| `lmcli run` | `whole_steps`, one `run` of all the steps, `config.processes()` |
| App | `run_config` and `run_settings` give a `RunSettings`; the worker calls `run` with 1 step each time, with the last picture's water |
| Tests | `run`; `advance` where a test needs one step's report |
| Python | `lmcli run --from`, in segments (`study_runs.py`, `drive_world.py`) |

- `dt_s` is made from `[time] dt_yr` in two places (`run_command.cpp`, `run_settings`).
- A refused step leaves the world at the last whole step, and `run` returns no report for the steps before it. `lmcli run` then saves nothing and does not name the step. The app, which runs one step at a time, loses nothing.
- After a refused step the caller restores the forcing itself (`run`'s comment). Only the app goes on with such a world: `lmcli` gives up.

## Edit

A running world takes two commands, uplift rate and rain (`sim/commands.hpp`). The app queues them with `SimThread::set_forcing_now`, for the next step. `lmcli run --command <time_yr> <name> <value>` queues them for a time of the world's, and refuses before stepping if the run would not reach one. Otherwise `lmcli`'s forcing is the snapshot's, or the config's for a new world, and a config that differs from the snapshot is reported and not used. The processes, edges and `dt` are changed by calling with other values. The ground cannot be edited through any interface (brushes are M5).

## Save

| Client | Calls | Water fields written |
|---|---|---|
| `lmcli generate --save` | `to_snapshot`, `write_snapshot` | none |
| `lmcli route --save` | the same, `add_water_fields` | drainage and lake depth; with `--routing` the routing too |
| `lmcli run --save` | the same | none; with `--routing` as `route` |
| App, Save | the same, `add_drainage_fields`, `add_lake_depth_field` | drainage and lake depth |
| Tests | the same; `save_and_load` (`tests/same_world.hpp`) for a round trip | what the test adds |

`format_config(config, resolved_config_header())`, the record stored with a world, is written out at five places. The commands still queued are not saved (`sim/commands.hpp`, SAVING).

## Read

| Client | Calls |
|---|---|
| `lmcli run --from` | `read_snapshot`, its own grid check against the config, `world_from_snapshot`, `parse_stored_config` for the edges |
| App, Load | `load_map`: `read_snapshot`, `settings_from_snapshot`, `world_from_snapshot`, `ground_water` |
| Tests | `read_snapshot`, `world_from_snapshot` |
| Python | `lmio.read_snapshot` |

The two C++ readers differ on purpose: `lmcli` has a config that must fit the file, the app takes its settings from the file. A run's totals and rock ledger exist only in the `RunResult` in memory and in what `lmcli run` prints; a script gets them from that text (`study_runs.segment_ledger`), at 15 significant digits: enough to read, not to compare bit for bit.

## What is stable

- **Stable:** the frozen definitions (`docs/conventions.md`), the snapshot format (versioned, old versions read), config keys (every one required, old records read by `parse_stored_config`).
- **Settled in shape:** `generate_world`, `run`, `advance`, the commands, `to_snapshot` and `world_from_snapshot`. A new process adds a member to `Processes`.
- **Expect change:** `StepReport` and `RunResult` (a field per new thing counted; the last were AF3's `delta_bypass_m3` and `shut_in_fans`), `GroundWater` and what a snapshot's water fields hold, everything in `lm_session` (written for one app), and everything in `lm_detail` (the ground finer than a cell; not frozen during M4d).
- **Printed text of `lmcli`:** the rock ledger's lines are read by the study scripts and by `drive_world.py`, which `ctest` runs, so a change there goes into `study_runs.LEDGER`. The rest has no promise.

## A script's world (E1b)

`tools/python/drive_world.py` makes, steps, edits (the forcing) and reads a world without the app. `ctest` runs it to hold that segments run through files, with commands, give the bytes of one run in memory. What it has no way to do: edit the ground, or read a step's report other than as printed totals.

## Reviewed and left

| Item | Why it stays |
|---|---|
| `StepReport` and `RunResult` copy `ErosionReport` and `LandslideReport` field by field | inside `lm_sim`; no client does the copying |
| `check_erosion_overflow` repeats erosion's F and G | inside `lm_sim` |
| `parse_stored_config` splices missing keys into old config text | one function with one rule per added key; clients see only its result |
| The stored record and `dt_s` written out in several places | one line each |
| A refused step saves nothing and is not named | a change of behaviour, which E1a does not make; stays in `STATUS.md` |
