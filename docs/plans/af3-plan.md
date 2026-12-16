# AF3 plan: the sea loses a share

Planned by: Fable, effort high, 2026-12-16
Approved by user: 2026-12-16

The branch `step/af3-sea-loses-share` starts from `step/af2-values-set-again`, not from `main`: AF2 merges only together with AF3.

## Goal

Context: of what reaches a river mouth the fans keep 99.5 %, so the default map's sea is full after 0.4 to 0.8 Myr, and since AF2 a fan with no sea left to spread to makes towers (one step in seven) and rows of sand mounds beside the map's edge. AF3 (`IMPLEMENTATION.md`, M4d, AF3) ends both:

1. A fan that has no sea left to spread to stops, and the rest of its volume leaves the map. This ends the towers and the mounds.
2. A new key, `[delta] kept_share`, is the share of a mouth's volume that the sea keeps. The rest leaves the map in that step. Default 0.5.
3. The sea's area over time, the towers and the mounds are measured before and after, and the README's pictures are retaken (they still show the default from before AF2).

## Decided at the start (user, 2026-12-16)

- **The limit of a shut-in fan:** no height in metres. Once the fan has filled all the sea it can reach and only outlet cells lie ahead, it ends there and the rest leaves the map. It holds at every share, also 1, so results change wherever such a fan occurs.
- **The default share is 0.5** (the top of the range for fast ranges of weak rock, the bottom of the range for other coasts; `docs/studies/accuracy-review.md`, Results 11).
- **The share applies to everything that reaches a mouth cell,** creep and debris from the shore beside it included. One sum per mouth, as today.

## What the plan session found

- **The hole** is FILL's last sentence (`src/sim/deltas.hpp`; `Fan::grow` in `deltas.cpp`, the line after the loop): "Should no event remain ..., the fan ends at R* = R_now + (V - V_now) / rate". With every reachable sea cell covered and switched to the topset rate, all of V that is left raises the whole fan evenly, without limit. While any event remains, R never passes the next event, so the surface stays within `topset_slope` times the bay's size of the sea: only this branch can build high.
- **The mounds of the user's picture are this branch.** In AF2's own run of the default (`out/af2/a100-k1.25-d0.4-h0.5-s0.3-seed1-n512-dt1000-2Myr/t1.lmsnap`, 200 kyr) cells of 22 to 34 m stand on the three rows beside the west edge (i = 1 to 3, j = 357 to 361), speckled among cells at 0.0 to 0.2 m, with the outlet cells at -65 m outside them. A second group is at i = 164 to 167, j = 1 to 4. The speckle is the roughness: near the shoreline a fan leaves cells at P + o, some below the sea and some above, so a nearly full bay beside the edge is a scatter of sea cells, and a shut-in fan raises only those.
- **None away from the edge at 100 m:** a scan of the nine default runs in `out/af2/` (two snapshots each) for sediment standing 15 m above its neighbours beside sea-level ground found such cells at 100 m only on rows 1 to 4 from the edge, apart from ordinary delta fronts beside deep water. Snapshots there are 200 or 500 kyr apart, so the step-by-step count below is still needed.
- **A test pins the old rule** and is rewritten: "a sea with nowhere left but its edge sends the rest there" (`tests/test_deltas.cpp`).

## Conventions touched

- **Frozen definition:** `src/sim/deltas.hpp` (SOURCES, FILL's end, DEPOSITS, ROUNDING), with `docs/conventions.md`, "Deltas are built by the rules of ...".
- **Python second definition:** `tools/python/step_fills.py` (`fill_fan`, `fill_deltas`), `step_case.py` (the key), `check_step.py` (stats and `--expect-...` flags), and the cases in `tests/CMakeLists.txt`.
- **Rock ledger:** its form is unchanged (what the fans keep is taken off the outputs); two report terms are new. ROUNDING of `deltas.hpp` gains terms.
- **Config key:** `[delta] kept_share`, through every place the "Config keys" convention lists. It belongs to the run's config, not to the world.
- **Snapshots:** version 2 stays. An older stored config text without the key means 1.
- **Rules that exist twice (colour ramp, normals, river coverage, mesh, haze):** not affected.

## Approach

### THE SHARE

With `s = kept_share`, for each source (a mouth with V > 0, as today):

```
K = s * V        // what the fan is built with
B = V - K        // leaves the map at once
```

FILL and DEPOSITS use K wherever they say V. A source whose K is not above 0 builds no fan. ORDER stays by V. With `s = 1`, K is V and B is 0 exactly; the code then adds no rounding term, so a share of 1 keeps every bit where no fan is shut in.

### SHUT IN

FILL's last sentence becomes: should no event remain, the fan is SHUT IN. It has covered all the sea it can reach, every covered cell is at the topset rate, and every way on ends at an outlet cell. It ends at `R* = R_now`.

In DEPOSITS, for a shut-in fan: `dep` and `sum` as today (there is no LAST CELL), `rest = K - sum`. If `rest > 0`, no cell takes it: it leaves the map, added to `export` after the outlet cells' `dep`. If `rest <= 0` (rounding only) it goes to the cell with the largest `dep`, as today. `largest_rest` leaves shut-in fans out.

Why this and not a height in metres: it needs no number, it does not depend on the cell size (the old rule built four times higher at half the cell size), and the ground ends at the fan's own flat top, `topset_slope` times the bay's size above the sea, plus the roughness offset. A sea cell lies in a component that reaches an outlet cell through sea cells, and the fan follows the same 8 neighbours, so a shut-in fan always has an outlet cell to leave through.

Dropped: a limit only at shares below 1 (worlds run with 1 would keep their towers); the share for the rivers' load alone (two sums per mouth, in C++ and Python, for one kind of sediment).

### Reports

`DeltaFill` gains `bypass_m3` (the sum of B) and `shut_in` (fans that ended shut in). `export_m3` now also holds what shut-in fans could not place. `StepReport` and `RunResult` carry both on; `lmcli run` prints them under the ledger's delta lines. The counter is what the checks below use to say "no shut-in fan in this run".

## Changes

- `src/core/config.hpp`: `DeltaConfig::kept_share` (0 to 1), with its comment.
- `src/io/config.cpp`: schema, `parse_config` (`between("kept_share", 0.0, 1.0)`), `format_config`, the finite check, and `parse_stored_config`: `with_keys(..., "\n[delta]\n", "kept_share = 1.0\n")` and the same key in the text spliced in when `[delta]` is missing.
- `src/io/settings_help.cpp`, `apps/landmotun/settings_controls.cpp`: the help entry and the panel's row. The help text of `topset_slope` says what leaves the map; bring it up to date.
- `src/sim/deltas.hpp`, `deltas.cpp`: THE SHARE, SHUT IN, DEPOSITS and ROUNDING in the header; `fill_deltas` applies the share per source; `Fan::grow` sets a shut-in flag where it now computes `r_end_` from empty events; `Fan::deposit` sends a shut-in fan's `rest > 0` to the export; `FanTotals` and `DeltaFill` get the two new terms. `fill_deltas` refuses a share that is not finite or outside 0 to 1, like the slopes.
- `src/sim/evolution.hpp`, `evolution.cpp` (`apply_deltas`), `run.cpp` (`add_step`): `delta_bypass_m3` and `shut_in_fans` in `StepReport` and `RunResult`.
- `apps/lmcli/run_command.cpp`: the share in the "delta:" line; two lines under "fans off the map edge".
- `tools/python/step_case.py`: `kept_share` in `Case`. `step_fills.py`: K in `fill_deltas`, the shut-in branch in `fill_fan`, the stat "delta fans shut in". `check_step.py`: the stat's name, `--expect-delta-shut-in`, the share in the case line.
- `tests/CMakeLists.txt`: the new cases (Tests).
- `configs/default.toml`: `kept_share = 0.5` with a comment. `configs/check-64.toml`: `kept_share = 1.0` (the tests' config keeps its values, as at S42 and AF2).
- `tools/python/study_coast.py` (new): the measurements below, into `out/af3/`. Reuse `study_accuracy.py`'s `case_config` and `simulate`, and `study_values.py`'s test for a tower.
- Documents at the end (checks 7 and 8): `docs/conventions.md` (the deltas bullet, the config-text bullet: a text with `[delta]` but without `kept_share` reads as 1), `docs/models/stream-power.md` and `sediment.md`, `docs/engine-api.md` if it names the report's terms, `README.md` (config table, the two limits on deltas and the sea, the older-config sentence, Roadmap), `PLAN.md` decision log (the share, the shut-in rule, S32's choice reversed for the default), `IMPLEMENTATION.md` AF3 ("Decided" and "Result"), `docs/studies/af3-coast.md` (new: the tables), `STATUS.md` (Known limits on the mouth cell with no height limit and on what leaves the map; the two AF3 entries of Open questions).

## Numerics

- **Units:** K, B and `rest` are metres of height over one cell, as V. The report's terms are m³ (`dx2` times compensated sums).
- **Conservation:** for every source `placed + export + bypass = V` up to ROUNDING. The ledger still takes only `placed` off its outputs, so it closes without a new term.
- **Rounding:** with `s != 1`, half the spacing at K and at B for each source. For a shut-in fan, at `rest` (and not at a target cell's `dep`). Derive the exact terms in the header; the ledger tests judge them.
- **Bit for bit:** with `kept_share = 1`, any step in which `shut_in` is 0 gives the fields, scalars and ledger terms of the build before AF3. The config text in a snapshot differs by the new key, so files are compared field by field and scalar by scalar (`lmio.read_snapshot`), not with `cmp`.
- **Python must reach:** a step with a share below 1, and a step with a shut-in fan whose `rest > 0`.

## Tests

New, in `tests/test_deltas.cpp`:

1. A fan's volume is the share of what arrived: open sea, share 0.5 and 0.25, at 100 and 50 m cells; `placed = s V`, `bypass = (1 - s) V`, and the sediment equals that of a fan of volume `s V` at share 1, bit for bit.
2. Share 1: `bypass` is 0 and the result equals a call without the key's effect (the existing tests, which all run at 1, are that check; they must not change).
3. Shut in on one cell: a mouth cell whose only sea neighbours are outlet cells, with a river's load of a step (thousands of metres over the cell), at 100 and 50 m. The cell ends at most `topset_slope * 2 dx` plus the roughness amplitude above the sea; `shut_in == 1`; `placed + export = K`.
4. Shut in in a bay: the same for a bay of many cells behind land, open only to outlet cells, at two cell sizes for the same bay in metres. Every cell ends at most `topset_slope` times the bay's largest distance from the mouth, plus the amplitude, above the sea, and the two cell sizes agree within `topset_slope * dx`.
5. A scattered bay (sea cells among land cells, as the roughness leaves them): no cell ends higher than in 4's bound.
6. Rewritten: "a sea with nowhere left but its edge sends the rest there" now expects the 3 x 3 cells filled to the fan's top, `export > placed`, `shut_in == 1` and the ground at the mouth under 1 m.
7. Two shut-in fans into one bay in one step: the bound of 4 once per fan.
8. The rock ledger closes with a share of 0.5 and with shut-in fans, at two cell sizes ("the rock ledger closes with deltas" gains both).
9. `advance` refuses a share out of range before anything changes; a split run equals a run in one piece at share 0.5.

Config: `tests/test_config.cpp` (the key parsed, formatted, ranges, missing key, the stored text without it reads as 1); the help table's two tests cover the new entry by themselves.

`ctest`, Python: `add_step_check(kept_share 0.5 --expect-delta)`, and one case with `--expect-delta-shut-in`. Look for a shut-in fan first in the existing cases' steps with the new stat (the step at n = 1, roughness 3, seed 3, the run with deposition); if none has one, make the start snapshot by a longer run of `check-64` until one does.

Must not change: every other test of `test_deltas.cpp`, `test_channels.cpp`, the pinned hash at n = 1, and all existing `check_step.py` cases (if one of them holds a shut-in fan, C++ and Python change together and it still passes; say which).

## Measurements (`tools/python/study_coast.py`, into `out/af3/`, tables in `docs/studies/af3-coast.md`)

Before any change: confirm that `build/release/bin/lmcli` is built from the branch's start and copy it to `out/af3/lmcli-before`.

1. **Bit for bit.** `check-64` and the default with `kept_share = 1`, step by step from saved starts: every step with `shut_in == 0` equals `lmcli-before`'s step from the same start, in all fields, scalars and ledger lines. Say how many steps were compared and how many had a shut-in fan.
2. **The mounds made again.** Seed 6 of the default to 16 kyr with `lmcli-before`, and the same step with the new build: the bay of 39 cells is counted as shut in and stays at the fan's top. This is the step's first task; if the mounds there come from a fan that is not shut in, stop (Risks).
3. **Fans that end a step more than 20 m above the sea** (former sea of the step's start): seeds 1 to 6, the first 120 steps, 512 cells, before and after. Before: 10 (STATUS). After: none expected.
4. **Towers,** counted step by step as in AF2 (seed 1, 512 cells: the first 300 steps, 150 after 500 kyr, 150 after 2 Myr), before and after. After: none expected.
5. **The sea's area over time:** shares 1 and 0.5 with the new build, 256 and 512 cells (200 and 100 m), seeds 1 to 3, every 50 kyr to 1 Myr; sea is ground at or below 0 m that is no lake. With it, per run: the shares of all V that were placed, exported and bypassed, and the number of shut-in fans.
6. **The default's mean height** once steady, 200 and 100 m, seed 1, against AF2's (`docs/studies/af2-values.md`): the coast is base level, so say whether D3's figures moved.

All runs are release builds, in `out/af3/` (not the scratchpad: it is in memory). About one to two hours of machine time.

## Done when

- `echo '{}' | .claude/hooks/test-on-stop.sh` passes, with the end of `build/debug/claude-stop-hook.log` shown.
- `ctest --preset debug -R "delta|python"` passes, with the two new Python cases in the list.
- `tools/.venv/bin/python -I tools/python/study_coast.py --out out/af3` has written its tables: measurements 1 to 6, with no tower and no fan above 20 m after the change.
- The pictures in `docs/images/` are retaken from the new default at 500 kyr (`docs/images/README.md`; window runs through `tools/python/run_beside.py`), after checking that this world holds no tower.
- The user has played a default run through its first 100 kyr in the app, step by step, and accepts the coast.
- Checks 1 to 8 of `CLAUDE.md`; the review is `/code-review high` (numerics change).
- Then AF2 and AF3 merge together.

## Risks

- **Mounds from another rule.** If measurement 2 or 3 shows a fan that builds high without being shut in, or mounds away from the edge, stop, write it under Execute notes with the cell maps, and tell the user. Do not add a second limit.
- **A ragged strip beside the edge.** Sea cells that the roughness leaves below the sea in a shut-in bay now stay sea until the uplift map raises them, where before they were buried under a mound. The user judges it by eye; if it looks wrong, that is a finding for the user, not a reason to change the rule.
- **More leaves the map late in a run** than the share says, since most fans are shut in once the sea is nearly full. Measurement 5 reports it; the model card says it.
- **`check-64` may have a shut-in fan in every step.** Then measurement 1 rests on the steps without one from other starts and on test 2; say so.
- **The pictures' world changes:** with half the load kept, the default at 500 kyr may still have sea. The README's figures for the sea (17 % and under 1 %) are measured again.
- **Old worlds keep their mounds:** a snapshot saved before AF3 holds the heaps it has; only slides and creep lower them. Known limits says so.

## Out of scope

- Sinking coasts, sea-level change, waves, mud and sand as two sediments, lakes (they keep what they keep today).
- A warning when the channel area is at most one cell (STATUS, Open questions; the user's to decide).
- Rivers on plains, the flat-bed flicker, any speed-up of the delta stage (speed step 2).
- Any other change to FILL: the order of events, the floors of outlet cells and the roughness stay as they are.

## Execute notes

Built 2026-12-16 (Opus 5.5). The gate (measurements 2 and 3) was run first, at a share of 1, and passed.

- **The plan was wrong about one test.** It lists the pinned hash at n = 1 among what must not change. The test "erosion steps at n = 1 on random terrain with lakes" has 2 and 7 shut-in fans in its first two steps, so the new rule changes it. Checked by giving the code from before AF3 the new code's state before each of the six steps: bedrock and sediment are the same bit for bit after steps 3 to 6, and only the sediment differs after steps 1 and 2. The hash was set again, and the test now also requires the nine fans. The other pinned hash (the same terrain without lakes or sea) did not move.
- **Rounding:** no term for K and B, against Numerics above. The ledger takes `K - export` off its outputs and the same K is laid down, so rounding K costs it nothing, and B is only reported. The header says so.
- **Python's existing cases:** `check_step.py` at n = 0.5 has three shut-in fans, so it now asks for them; C++ and Python changed together. The new case for a share with shut-in fans is at 0.75 and not 0.5, where that step has none.
- **Test 5's bound** (scattered bay) is one roughness offset higher than test 4's: a cell that its offset lifts above the sea is entered up to one offset later.
- **Mounds away from the edge, from another rule** (the risk above; found by the user at review). The 3D view still shows rows of mounds on delta fronts. The cells are flat there; the curved pieces of `detail/ground.hpp` draw them (S46). Cells from a front of seed 1 at 75 kyr, west to east, sea as minus depth: 1.7, 1.8, 1.4, -52, -54 m, and -56 m south of them; such cells are drawn up to 27 m high. Measured in `docs/studies/af3-coast.md`. The plan traced the user's picture to shut-in fans from high cells in an AF2 run, and this session counted heaps in cells only and never looked at a delta front close up in 3D, so neither saw it. No code changed for it: stopped and told the user.
- **Heaps before:** 11, where the plan and `STATUS.md` had 10 from a throwaway script; not looked into.
- **Measured with** the `lmcli` of the first build. Of `src/` only the reading of old config text changed after it.
- **Reviews:** `/code-review high`, 2 findings, both in the study scripts and fixed (the config from before AF2 now lacks a key; `study_coast.py` could show tables of another config). `/simplify` (four reviewers): shared helpers in the tests and scripts, one place for what an old `[delta]` lacks. Left: one enum for how a fan ended; two ledger cases and a split-run test that cost an estimated 15 s in debug (the plan asks for them); time the study script could save.
