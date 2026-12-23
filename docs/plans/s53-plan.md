# S53 plan: Rivers carry the hillsides' rock

Planned by: Opus 5.6, 2026-12-22
Approved by user: 2026-12-22

## Goal
With deposition on (`g` or `g_sediment` above 0) and river cells, what creep and landslides bring to a river is part of the load `Q` that the river can lay down. Today it is sent down the rivers after the river law has run, so 77 % of their rock takes no part in deposition. With `g = 0`, the default, nothing changes, bit for bit. The step: `IMPLEMENTATION.md`, "S53: Rivers carry the hillsides' rock".

## Decided at the start
- **The load alone (user, 2026-12-22).** Spreading deposits, the bumps and the rule for shallow lakes were tried and are not built.
- **Part 2 of M4e's check is judged after S54 (user, 2026-12-22).** The straight rivers that are left lie on lakes and dried lakes, which are S54's. S53 is judged on low ground that was never a lake, at most 5 % on each seed. The user accepted 5.4 % on seed 2, from the trial's first form.
- **Level ground counts as a filled lake (user, 2026-12-22).** The history reads one snapshot every 10 kyr and misses lakes that come and go in between. Seed 1 showed it at 400 kyr: 11.1 % "never a lake" was straight, nearly all of it on exactly level ground. Run again with every step saved, all 907 of those river cells had been lake in those 10 kyr. So a river cell whose link falls by 1e-6 m or less is counted with the lakes. A river that carries the load leaves a slope, so it makes no level ground itself.
- **The hillsides go first in such a step.** This is the step's open question, when the handed rock enters the load. Creep and slides never change a river cell, and the river law never changes a hillside cell, so the order is free. No new world state.
- **No config key.** `g` is the switch: at 0 the load changes nothing in the river law, and the step keeps today's order and bits. `g` and `g_sediment` are 0 by default until S57.
- **Judged with `k` doubled:** `g = g_sediment = 1`, `k = 2.5e-5`, `k_sediment = 5e-5`. A steady slope is `((1 + g) U / K)^(1/n) A^(-m/n)`, so at `n = 1` this keeps today's steepness. With the old `k` the land stood 30 % higher (320 against 246 m).

## Conventions touched
- **The river rules** (`sim/erosion.hpp`: FLUX, ONE PASS, ROUNDING, A DEPARTURE FROM THE PAPER) and **rivers and hillsides on separate cells** (`sim/channels.hpp`: THE HAND-OVER, PASSING DOWN). Also the order in ONE STEP and the ledger (`sim/evolution.hpp`), SOURCES (`sim/deltas.hpp`), RIVER CAPTURE and FILLING (`sim/lakes.hpp`).
- **Python second definitions:** `check_step.py`, `step_erosion.py`.
- **What `ctest` must reach.** Two cases with river cells run at `g > 0` today and one of them is the only one with debris handed to a river. They move to the new order, so today's order needs its own copies at `g = 0`.
- **The rock ledger and its limit;** the world is changed whole or not at all.
- **Walks along the stack run a piece per task:** FLUX stays the one walk (`sim/flux_walk.hpp`); `WalkTerms`.
- K and g belong to the run's config. Measures of a map are defined once (`landform.py`, `study_plains.py`'s classes).
- Not touched: frozen definitions, config keys, snapshot version, world state (`drive_world.py` holds a split run to a single one).

## What was tried first
A throwaway copy of the program (`out/s53/src`, `LM_LOAD=1`), with scripts in `out/s53/scripts`. Not committed. Its step has the form of this plan, expression by expression.

**1. The check's worlds** (1024², 100 m, 1000 yr steps, 500 kyr), today → with the load:

| At 500 kyr, % straight | Seed 1 | Seed 2 | Seed 3 |
|---|---|---|---|
| **Never a lake, level ground apart (S53's measure)** | 3.5 → **3.6** | 8.0 → **2.8** | 6.1 → **3.2** |
| ... the highest at any 50 kyr from 200 | 8.5 → 3.6 | 8.0 → 3.3 | 6.3 → 3.2 |
| Never a lake, level ground too | 8.5 → 5.2 | 9.9 → 4.3 | 8.9 → 3.5 |
| Lakes and dried lakes | 19.4 → 16.1 | 28.8 → 29.1 | 48.8 → 54.6 |
| All low ground (part 2) | 10.8 → 8.3 | 13.5 → 11.9 | 15.7 → 19.1 |
| Dried lakes, mean over times (part 3) | 15.2 → 10.9 | 10.1 → 6.1 | 54.8 → 16.0 |
| Crossings per 10 km (not judged; real land 1.0 to 1.9) | 3.47 → 4.25 | 3.33 → 3.88 | 3.03 → 3.53 |
| Mean height of the land, m | 246 → 237 | 225 → 221 | 227 → 220 |

Part 3 over all pairs: 17.4 → 9.7 %. The ledger closes in every segment; 11 passes a step at most. Under today's rules some level ground may be cut by rivers and not be lake fill, so the first row can make today look better than it is; with level ground counted, all three seeds improve.

**2. Other steps and cells, seed 1,** today → with the load. The columns for 500 and 5000 yr are from the trial's first form, which read the rock after uplift instead of at the step's start:

| At 500 kyr, % straight | 500 yr | 1000 yr | 5000 yr | 200 m cells |
|---|---|---|---|---|
| Never a lake, level ground apart | 3.3 → 4.2 | 3.5 → 3.6 | 9.9 → 2.3 | 16.7 → 20.4 |
| Never a lake, level ground too | 6.5 → 4.2 | 8.5 → 5.2 | 22.3 → 2.2 | 20.7 → 20.4 |
| All low ground (part 2) | 8.7 → 13.4 | 10.8 → 8.3 | 21.6 → 16.2 | 25.1 → 25.3 |

So the figure hardly depends on the step any more (2.3 to 4.2 %). **At 200 m cells the load does not help;** a reach of 1 km is 5 cells there, and part 2 holds at 100 m only. 50 m cells were not run.

**3. Dropped:**

| Seed 1, share on low ground | |
|---|---|
| Today | 10.8 % |
| `g` = 1, old `k` | 10.2 % |
| `g` = 2, old `k` | 15.0 % |
| `g` = 1 and 2, deposits spread as a cone | 12.1, 13.6 % |
| `g` = 2, spread, with bumps | 17.9 % |

Lakes under 0.5 m taken as ground gave 7.4, 5.1 and 45.6 % on the three seeds, but built dead straight dams in seed 3's lake.

**4. Steady slopes** on one line of river cells (`steady_line.py`), at 200 and 100 m cells and `n` = 1 and 2, worst cell:
- Under uplift, with each hillside cell handing over all it gains: `K A^m S^n = (1 + g) U` to 6e-10 (Yuan et al. 2019, Eq. 24).
- No uplift, flat at the start, rock handed in at the upper end only: `K A^m S^n = g Q / N` to 1e-9, with `Q` the rock handed in per year in metres over one cell.

**5. Cost at 4096²,** 5 steps from an evolved world, on battery, twice in turn: 31.7 → 35.9 s in all, so about 0.85 s more on a step of about 5.1 s, **some 17 %**, over the tenth that M4e puts to the user. Most of it is the passes (8.4 a step). Today's own `g = 1` took 37.6 s (one run). **Peak memory 3.2 → 3.7 GiB.** Only worlds with `g > 0` pay this.

**6. Refusal:** `g = 10` with steps of 100 000 yr is refused with and without the load, at 20 000 yr neither is (85 passes at most with it, 92 without).

## Approach
A step **carries the load** if it has river cells and `g > 0` or `g_sediment > 0`. Its order is then: uplift, creep, landslides, rivers with `handed` in their load, lakes, deltas. There is no PASSING DOWN: FLUX takes the handed rock along, and each lake takes its share once, in that walk. Every other step stays as it is.

**The world whole or not at all.** The passes can fail, and now the hillsides have changed the world by then. Such a step keeps a copy of the start's bedrock, sediment and rock layers. The river law reads the copy, which is what its header asks for ("at the start of the step"), and if anything throws, the copy is moved back. This costs the 0.5 GiB above.

Dropped:
- *The river takes what the last step handed over:* new world state in every snapshot, and the load is a step late.
- *No copy, and a refused step leaves a half-made world:* `lmcli` and the app rely on a refused step changing nothing.
- *Creep and slides on working arrays:* the slides would need a second set of books.
- *The new order at `g = 0` too:* one order less in the code, but it changes the default world before S57.

**A hillside now sees its river one step late:** as it stood after uplift, before the step's cut. Faces beside rivers can therefore end a step above the landslide limits by up to the river's cut in that step.

## Steps

### 1. `src/sim/erosion.hpp`, `erosion.cpp`
- `ErosionLaw` gets `std::span<const double> handed = {}`: metres over one cell that the hillsides gave each river cell in this step; empty for none. `erode_and_deposit` refuses one of another size, or one without `river_cells`, before `surface` changes.
- FLUX, with `handed`: `out = q_in[c] + ((h_up[c] - h[c]) + handed[c])`.
- ONE PASS, with `handed`: `h_dep = h_up[c] + (a * (q_in[c] + handed[c])) / (1.0 + a)`.
- `account`: for each cell with `handed[c] != 0`, half the spacing of `(h_up[c] - h[c]) + handed[c]` is added to `rounding_m`.
- With `handed` empty, every expression and every sum stays today's.
- Header: the rules above. The last paragraph of A DEPARTURE FROM THE PAPER ("Not in a step with river cells ...") goes; a steady slope is `(1 + g)^(1/n)` times as steep in every step. NEGATIVE FLUX still holds, as `handed >= 0`. ROUNDING gets the new term.

### 2. `src/sim/channels.hpp`
- New section THE LOAD: when a step carries it, the order, and that PASSING DOWN is not run then. The paragraph "So the hand-over is one-way ..." keeps its first half for `g = 0`; the shortcut in its second half goes.
- `HandOver` and `pass_down` do not change.

### 3. `src/sim/evolution.hpp`, `evolution.cpp`
- `PreparedStep` gets `bool carries_load`, set in `prepare_step`.
- `solve_erosion` takes the bedrock, sediment and geology to read, and `handed`, instead of the world. With `handed`, what arrives at a mouth is **added** with `RiverMouths::add` where it is not 0, since creep and slides are there already; without it, it is assigned as today.
- `apply_step` splits: one function for today's order, one for the new, and a shared one for creep and slides. Lakes and deltas follow both.
- The new order, on the world in place:
  1. Copy bedrock, sediment and geology; make `handed`, all 0. Timed as "handover".
  2. `apply_uplift`, `apply_diffusion`, `apply_landslides`, with a `HandOver` on `handed`. `step.after_uplift` can't hold it as today: the erosion needs that field.
  3. Set `step.surface` to the copy's bedrock + sediment again (diffusion used it), then `solve_erosion` from the copy. `HandOver::rounding_m` joins the step's rounding, times `dx * dx`.
  4. `layer_erosion`.
- If 2 or 3 throws, the copy is moved back and the exception goes on.
- **Report:** `delivered_m3` and `lake_river_m3` hold the handed rock too; `handed_lake_m3` and `handed_out_m3` are 0, as one flux cannot be told apart. `handed_creep_m3` and `handed_debris_m3` stay. The ledger's terms do not change.
- Header: ONE STEP's order, "One refusal comes later", the comments of the report's fields, the list of stages. `sim/lakes.hpp` (RIVER CAPTURE, FILLING) and `sim/deltas.hpp` (SOURCES: creep, slides, then the rivers) say what a step with the load does.

### 4. `apps/lmcli/run_command.cpp`
`print_hand_over`: in a run that carries the load, "... by slides; carried in the rivers' load" in place of what lakes kept and what reached the sea.

### 5. The second version: `tools/python/step_erosion.py`, `check_step.py`
- Written from the headers, not from the C++. `erode`, `river_flux` and `cell_height` take `handed`, or None.
- `one_step`: the order by the rule of THE LOAD; what reaches a mouth is added to `arrival`; no `pass_down` in such a step.
- New count "river cells with handed rock in their load" and flag `--expect-load`. The docstring names THE LOAD.

### 6. `tests/CMakeLists.txt`
| Case | Today | Then |
|---|---|---|
| river cells, `g` = 1 | `--expect-handover-lake` | `--expect-load --expect-lake-river` instead |
| river cells, rock layers | `g` = 1 and 0.25 | plus `--expect-load` |
| river cells, landslides and creep | `g` = 1 and 0.25; the only one with debris handed over | plus `--expect-load`, without `-handover-lake` and `-mouth` |
| the last two again at `g = g_sediment = 0` | - | new, with today's flags |
| river cells, `g` = 1, `n` = 2 | - | new, `--expect-load` |
| `drive_world.py` with river cells | `g > 0` | stays, and again at `g = 0` |

If a case at `g = 0` no longer reaches what its flag asks for, change its ground or slopes, not the flag.

### 7. `tools/python/study_valleys.py`, `check_valleys.py`
- `RULES`, one dict: M4e's new rules as edits of the config (`g`, `g_sediment`, `k`, `k_sediment` as above), used with `--rules`. S54 to S56 add to it. No second copy of `default.toml`.
- `dried_lakes` becomes `straight_on(cells, classes, kinds)`, for any of `CLASSES`. A new table beside the check, at each of `TIMES_KYR`: straight share and number of river cells on low ground **never a lake** (delta; former sea, bare; rest; without river cells whose link falls by `LEVEL_M` = 1e-6 m or less) and on **lakes and dried lakes** (all others). `classify` stays as it is, or part 3's baseline would move.
- `check_valleys.py`: the straight cases also with every cell never a lake, same count and share; and a straight valley with a level floor, whose river cells all count with the lakes.

### 8. Runs and documents (main session)
- `docs/studies/s53-load.md`: the tables above from the built program; cells of 50, 100 and 200 m; steps of 500, 1000 and 5000 yr; parts 1 and 4; M4b's measures (hillslopes, `ksn`, mean height), reported and not tuned; time and memory at 4096² on mains. The 50 m world takes about a quarter of an hour (from the times at 4096²), alone, and 17 GB.
- A world with the rules on, for the user to look at in the app.
- The trial's worlds take 70 GB (`out/s53/runs`). Those of the dropped ideas are deleted if the user agrees.
- `docs/conventions.md` (river rules, separate cells, what `ctest` requires), `docs/models/stream-power.md` ("One way", the `(1 + g R / N)` texts, steady state, limits, tests), `docs/models/sediment.md`, the texts on `g` in `src/io/settings_help.cpp`, `src/core/config.hpp` and `configs/*.toml`, `README.md`, `STATUS.md` (Known limits), `HISTORY.md`, and S53 and S54 in `IMPLEMENTATION.md`.

## Numerics
- All heights and `handed` in metres over one cell; IEEE double, no fused multiply-add.
- **Same bits as today:** every step with `g = g_sediment = 0`, or without river cells. All pinned hashes stay.
- **Other results than today:** steps with river cells and `g > 0`. That is the step.
- **Conservation:** the ledger closes within its limit, which stays rounding only.
- Passes stop by today's rule. In the trial at most 11 a step at `g` = 1, of 100 allowed.
- `check_step.py` must reach: handed creep and debris in the load, a lake that takes river flux, a mouth, layers and cover, `n` = 1 and 2.

## Tests
In `tests/test_channels.cpp` unless said otherwise.
- **Changed:** "with deposition, only the rivers' own rock steepens a channel between hillsides" expected `1 + g R / N`. It becomes the test of Eq. 24: `K A^m S^n = (1 + g) U`, `g` = 1, cells of 200 and 100 m, `n` = 1 and 2, within 1e-3.
- **New, a plain below a mountain front:** `erode_and_deposit` on one line of river cells, 3200 m long, 12 (100 m) or 6 (200 m) further cells counted into `N` and the area per river cell, base at 0 m, flat, no uplift, `g` = 1, `K` = 1e-4 (`n` = 1) or 3e-3 (`n` = 2), steps of 1000 yr. The cells of the upper 800 m are handed 0.01 m a year at 100 m cells and 0.005 at 200 m. Once steady, below the front `K A^m S^n = g Q / N` within 1e-3, and the plain's upper end stands at 5.72 and 4.85 m (`n` = 1), 20.5 and 19.0 m (`n` = 2), at 100 and 200 m cells. With `g = 0` it stays flat.
- **New, a refused step changes nothing:** river cells, creep, slides, layers, `g` = 10, 100 000 yr. The world is the same bit for bit.
- **New, symmetry:** a whole step with the load on ground without lakes, turned and mirrored 8 ways, agrees within 1e-9 m. Not bit for bit: FLUX adds donors by index.
- **At `g` = 1 too:** the ledger at two cell sizes (`handed_lake_m3` and `handed_out_m3` are 0; the limit stays under 1e-9 of what was handed over), a saved and continued run, the report adding up.
- `erode_and_deposit` refuses a `handed` of the wrong size or without river cells.
- `tests/test_parallel.cpp`: handed rock in lakes only at `g = 0`; the large map runs `g` = 0 as well as 0.5, so that both walks are cut into pieces.
- **Must not change:** all others, every pinned hash among them.

## Done when
1. The debug build and all of `ctest` pass.
2. `speed_compare.py bits --old <main's lmcli> --new <the step's>`: only "deposition" differs. "refused-passes" is still refused.
3. The built program gives the trial's worlds bit for bit: `study_valleys.py --rules`'s seed 1 against `out/s53/runs/plan-n1024-s1` at 50 kyr, every field. If so, the trial's worlds serve as the study's.
4. `study_valleys.py --rules --out out/s53/check` prints, never a lake: 3.6, 2.8 and 3.2 % on seeds 1, 2 and 3; parts 2 and 3 as in table 1.
5. The same share at 500 and 5000 yr, and at 50 and 200 m cells, is in the study.
6. Time and peak memory of a 4096² step with and without the load, on mains, are given to the user.
7. The user has looked at a world with the rules on.

Reviews: `reviewer`, and `/code-review high`, as numerics change.

## Risks
- **The figures don't come out again.** Differing bits alone move them: with level ground counted, the trial's first form gave 3.1, 5.4 and 4.2 % on seeds 1, 2 and 3, and this one 5.2, 4.3 and 3.5 %. If the worlds are not the trial's bit for bit, find the expression that differs first. If a seed is then above 5 % by S53's measure, stop and tell the user.
- **Lakes look worse until S54.** Part 2 rises on seed 3 (15.7 → 19.1 %) and at 500 yr steps (8.7 → 13.4 %), and it swings with single lakes: in the trial's first form deltas closed off a lake of 998 km² on seed 3 and part 2 was 46.5 %. Off by default until S57.
- **More rivers run side by side** (crossings, table 1). Nothing in S53 to S56 is meant to mend that; reported in the study.
- **Passes fail** at a large `g` and a long step, as today. The step is refused and the world stays.
- **Memory:** if the 0.5 GiB matters later, the copy could go by keeping uplift, creep and slides apart until the passes are done. Not now.

## Out of scope
Lakes (S54); deposits that spread; bumps; shallow lakes as ground; any change to defaults or `k` in `configs/`; a config key; routing; `pass_down` and the `g = 0` order; speeding up the passes; thinning snapshots.

## Execute notes

**2026-12-22, steps 1 to 6 built; one planned test does not fit.**
- **As planned:** `ctest` passes but for the test below (667 tests; the new `check_step.py` cases match bit for bit). `speed_compare.py bits`: only "deposition" differs from `main`, 15 cases are the same, and "refused-passes" is still refused. Seed 1 at 50 kyr is the trial's world bit for bit, in all ten fields.
- **The test of Eq. 24 misses its limit of 1e-3** in the 2D valley of `tests/test_channels.cpp`: 2.4 to 4.3e-2 in the worst cell, at both cell sizes and both `n`. The river law is not the cause. Eq. 24 needs `Q = U N`, so every hillside cell must give all its uplift to the river cell it drains to. In that valley creep also runs along the valley and into the outlet, and 0.97 to 0.985 of it arrives. With the rock that is really handed over, `K A^m S^n = U + g Q / N` holds to 7e-11 in every cell (`out/s53/check/diagnose/valley.cpp`, run again by the main session). `steady_line.py`, which the plan's figure is from, is one line of cells and has no creep.
- **Instead, two tests** (approved by the user, 2026-12-22):
  1. Eq. 24 as planned, `K A^m S^n = (1 + g) U` within 1e-3, on one line of river cells through `erode_and_deposit`, each handed `U` times its cells beside it.
  2. The 2D valley with whole steps: `K A^m S^n = U + g Q / N` within 1e-6, with `Q` added up from what creep hands to each river cell.
- **Differences from the plan:** the case "river cells, `g` = 1" also has `--expect-delta`, for the mouth that Numerics asks for. The refused step uses `k` = 1e-5; at 1e-4 its passes settle.
- `evolution.cpp` has 618 lines, over the 600 that `CLAUDE.md` asks to name.

**2026-12-22, step 7 and the user's look.**
- **The two tests hold:** Eq. 24 on one line to 5.7e-10, the 2D valley to 6.9e-11. All of `ctest` passes (668 tests, 1 skipped: huge pages). S52's tables come out the same, line for line.
- **The built program gives the trial's worlds** on all three seeds: the last 10 kyr to 500, run again, equal them in every field. So table 1's figures stand.
- **Not in the plan: dams on level ground.** Rivers lay their rock on their own cells only, and on the level bed of a filled lake they run dead straight. So they build straight dams there, one cell wide, mostly under half a metre high, some over 10 km long, with about 0.2 m of water between them on seed 3. Ground under shallow water grows at 500 kyr from 22 to 90, 107 to 221 and 27 to 323 km² on seeds 1, 2 and 3. The trial dropped the shallow-lake idea for this fault, but its tables did not show that the load alone has it too; the pictures of the finished worlds did.
- **Decided** (the user, 2026-12-22, after being told and pointed to the four worlds): finish S53, with the dams left to S54.
- **`configs/default.toml` is not changed.** The study compares whole config texts, so a new comment would make it refuse all worlds of S52 and S53 (about 80 GB). Its "about 1 and above makes a step several times slower" is out of date (18 % at 4096²); S57 sets the defaults anew and can correct it.

**2026-12-23, what was left: the other steps and cells, the `reviewer`, the timing, the study.** The session of 2026-12-22 ended before these, though `STATUS.md` already called the step ready.
- **Other steps and cells, from the built program** (seed 1, 500 kyr, never a lake, level ground apart), today → with the load: 3.3 → 5.2 % at 500 yr, 9.9 → 1.7 % at 5000 yr, 8.6 → 0.7 % at 50 m cells, 16.7 → 20.4 % at 200 m. The trial's first form gave 4.2 and 2.3 % at 500 and 5000 yr. So with the load the share is 1.7 to 5.2 % over the three steps, and at 500 yr it is higher than without.
- **The copy is used the other way round:** the hillsides move in a copy of the layers, the river law reads the world, and the copy takes the world's place once nothing can throw any more. Nothing has to be moved back, and `solve_erosion` still takes the world.
- **The `reviewer`** (plan and diff only) found no bug in the C++ or the Python. Its findings were in the documents: the missing study, the figures above, the model card's "One step", the README's rounding and a placeholder in `STATUS.md`.
- **Time and memory at 4096², on mains:** a step takes about 11 % longer with the load (5 and 17 % in two rounds; the plan's trial gave 17 % on battery), and the peak is 3.41 GiB against 3.16. This replaces the 18 % named above.
