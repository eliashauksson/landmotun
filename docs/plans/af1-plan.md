# AF1 plan: rivers and hillsides on separate cells

Planned by: Fable, effort high, 2026-12-15
Approved by user: 2026-12-15

## Goal

The accuracy review (`docs/studies/accuracy-review.md`, ranks 1 and 2) found the model's largest error: creep and slides treat a river's cell like any other, so hillside rock is laid on the bed, a cell wide, and the river must cut it again; and the river law acts on every dry cell. Once steady, channels cut 1.3, 1.8 and 2.9 times their uplift at 200, 100 and 50 m and the mean height grows by 39 and 56 % with each halving of the cells. The user chose the remedy by hand-over (TTLEM's rule) on 2026-12-15.

AF1 (`IMPLEMENTATION.md`, M4d, AF1) builds that rule behind a config key that is off by default: a dry cell that drains at least a channel area is a river cell, where only the river law acts; every other dry cell is a hillside cell, where only creep and slides act; what creep and slides bring to a river cell joins the river's load and goes down the river within the step. With the key off every step is as today, bit for bit. The step ends with the ladder (200, 100 and 50 m to 5 Myr, and 250 yr steps at 100 m) held against D3's target for the whole model. AF2 sets the values and switches the key on.

Up to two execute sessions: (1) the rule, its tests, the Python second version and the key everywhere, ending with `ctest` green and a commit; (2) the ladder, its write-up, the documents and checks 1 to 8.

## Decided by the user, 2026-12-15 (plan session)

1. **Key:** `[erosion] channel_area_m2`, m², finite and >= 0; 0 is off. The ladder runs with 50 000 m² (0.05 km², TTLEM's value) only; AF2 searches others.
2. **A river cell above a hillside cell:** no creep leaves a river cell (the contact's flux is 0), so no rock is made or lost.
3. **A river cell never fails as a slide.** A reach steeper than a slide limit stays until the river cuts it: a known limit. (At the default values the steepest steady river cells, at the channel head, have slopes of 0.36 on soft and 0.72 on hard rock, under the rock limits of 0.8 and 1.5; the planner's arithmetic from `U / (k sqrt(A))`.)
4. **With deposition (`g > 0`):** the handed-over rock passes down the river in the same step without being put down on land; written down as a shortcut.
5. **A channel area below a cell's own area is allowed:** every dry cell is then a river cell and creep and slides act nowhere. The card and the help text say that the channel area should be several cells, and `lmcli run` prints the share of dry cells that are river cells.
6. **A lake on the river's way** takes the handed-over rock as river load: up to the room it has left, and the rest goes on down the river. Creep and debris that enter a lake directly keep today's rule (what does not fit leaves the map).
7. **The ladder's tables** go into a new section, "AF1: the ladder", of `docs/studies/accuracy-review.md`.

The planner's, not asked: **without erosion (both `k` 0)** no drainage is found, so there are no river cells and the key does nothing.

## Conventions touched

`docs/conventions.md`, group "Stepping, erosion, sediment and the ledger", and "Config, snapshots and files":

- **The step rules** (`sim/evolution.hpp`): a new stage between landslides and lakes, and one more output term in the rock ledger and its limit.
- **The river rules** (`sim/erosion.hpp`, ONE PASS, FLUX, PASSES), **the diffusion rules** (`sim/diffusion.hpp`, FIXED AND FREE CELLS), **the landslide rules** (`sim/landslides.hpp`, FIXED AND FREE CELLS, WHAT REACHES A FIXED CELL), **the lakes' rules** (`sim/lakes.hpp`, RIVER CAPTURE) and **the deltas' sources** (`sim/deltas.hpp`, SOURCES) each gain a sentence. `sim/fixed_cells.hpp` stays the one function for what creep and debris do at a cell they cannot change.
- **`n = 1` must stay bit for bit**, and the 8 symmetries of the landslide stage (GATHERING's brackets).
- **Config keys:** one new key, in every place the convention lists; `parse_stored_config` reads a text without it as 0.
- **The processes' values belong to the run's config**, not the world: the channel area too. No world state, so the snapshot version, `world_difference` and `drive_world.py`'s rule are not touched.
- **Python second definitions:** `check_step.py` and its four files follow, from the headers. `check_routing.py` is not touched: fill, routing and drainage are only read.
- **Parallel code:** `landslides.cpp` calls `parallel_for`, and code beside it changes, so the tsan preset is run.
- **The app:** a panel row and a help entry; `--smoke` is run (debug and release) because the panel changes.
- **Not touched:** frozen definitions (noise, fBm, drainage, routing), the colour ramp and the other rules that exist twice or three times, shaders, `lm_detail`, `lm_session`, the snapshot format, every default value.

## Approach

### The rule

New header `src/sim/channels.hpp` holds the written rule (RIVER CELLS, THE HAND-OVER, PASSING DOWN, ROUNDING); the other headers point to it.

**RIVER CELLS.** In a step where erosion runs and `channel_area_m2 > 0`, a cell is a river cell if it is not base level, not a lake cell, and `area_m2[c] >= channel_area_m2`, with the drainage area of the step's start. Every other cell that is neither base level nor lake is a hillside cell. They are found once a step, as one byte a cell (`find_river_cells`), in `prepare_step`. In any other step there are no river cells and the byte field is empty: every stage then does exactly what it does today.

Drainage area grows downstream, so a river cell's receiver is a river cell, a lake cell or base level, never a hillside cell, and all that drains into a hillside cell is hillside or lake. A test holds this.

**The river law** (ONE PASS): a hillside cell is treated as a lake cell is: `h = h_up`, before the first pass and in every pass, and it passes on what arrives (which is 0). So `layer_erosion` skips it. With `g > 0` it takes no deposit.

**Creep** (ONE DIFFUSION): a river cell never changes. Its value is its ground at the diffusion's start. For a free (hillside) cell `c` and a river neighbour `nb`: `f = r * (value(nb) - value(c))`; if `f < 0`, `-f` is handed to `nb`; if `f > 0`, `f = 0.0` (decision 2). Handed rock is not counted in `out_m3`.

**Slides:** a river cell is fixed: it never fails, and its value is its ground (`bedrock + sediment`). What the runout or a sweep brings to it (WHAT REACHES A FIXED CELL, gathered as for the others) is handed to it.

**THE HAND-OVER.** `handed[c]`, metres over one cell, 0 at the step's start: creep adds each `-f` in the order the contacts are met, then slides add what reaches the cell, each a plain sum, as the mouths' V is built today.

**PASSING DOWN**, once, after the landslides and before the lakes fill: FLUX (`sim/erosion.hpp`) again, with `handed[c]` in place of `h_up[c] - h[c]`. At a lake's exit the group takes `min(max(pending, 0.0), capacity - river)` and its `river` becomes `min(capacity, river + taken)`; the rest goes on (decision 6). What arrives at a root leaves the land: at a mouth cell it is added to the mouth's V (SOURCES gets a fourth line), at an outlet cell it leaves the map. The sum over the roots is the step's new ledger output.

With `g > 0` the handed rock is not part of `Q` in the passes: it arrives after them (decision 4).

### Why this shape

- **A walk, not a destination per river cell.** Handing each river cell's rock straight to the first lake or mouth downstream would be simpler, but a lake's excess leaves the map under today's creep rule. With the key on nearly all hillside rock goes this way, and the pits that come and go in filled lake beds (Known limits) would take it off the map before the sea. The walk treats it as the river's load.
- **One FLUX walk in code.** `accumulate_flux` in `erosion.cpp` becomes a function both uses call, with the source, the lake's room and what to do with the taken amount as arguments. The erosion's arithmetic and order are unchanged, so its bits are.
- **No new field of doubles.** `handed` uses `PreparedStep::after_uplift`, which is free once `layer_erosion` is done (it exists whenever river cells do); the walk's `q` uses `PreparedStep::space`, free after diffusion. New memory: the byte field.
- **Dropped:** Hergarten's factor on `K` (leaves a steepness of 1.6 to 2.0; the user chose hand-over); creep and slides before the rivers in a step, so that the load is felt with `g > 0` (a second order of stages, and every result with the key off would have to keep the first); feeding the load into the next step (new world state in the snapshot).

## Changes

### `lm_core`, `lm_io`, the app, `lmcli`

- `core/config.hpp`: `ErosionConfig::channel_area_m2`, starting at -1 as `k_sediment` does.
- `io/config.cpp`: schema, `parse_config` (finite, >= 0), `format_config`, `check_config`'s finite check, `parse_stored_config` (`with_keys(..., "\n[erosion]\n", "channel_area_m2 = 0.0\n")`).
- `io/settings_help.cpp`: the entry (unit m², what a river and a hillside cell are, 0 is off, that the default values were set with it off).
- `apps/landmotun/settings_controls.cpp`: `number_row("erosion", "channel_area_m2", ...)`.
- `configs/default.toml`, `configs/check-64.toml`: `channel_area_m2 = 0.0` with a comment.
- `apps/lmcli/run_command.cpp`: the erosion line names the key; with it on, one line with the share of dry cell-steps that were river cells, what creep and slides handed over, what lakes kept of it and what reached base level; the ledger prints `out: handed to rivers` (always, 0 when off).

### `lm_sim`

- `sim/channels.hpp`, `sim/channels.cpp` (new): the rule's text; `find_river_cells(fill, area_m2, channel_area_m2) -> std::vector<std::uint8_t>`; `pass_down(...)` (PASSING DOWN: fills the lakes' `river`, the mouths' V, returns what reached base level, what lakes took and the rounding).
- `sim/erosion.hpp/.cpp`: `erode_and_deposit` takes the river cells (`std::span<const std::uint8_t>`, empty for none); hillside cells as written above; the FLUX walk moved to where `pass_down` can call it.
- `sim/diffusion.hpp/.cpp`: `diffuse_hillslope` takes the river cells and `handed`; `DiffusionReport::handed_m3`.
- `sim/landslides.hpp/.cpp`: `collapse_slopes` takes them too; river cells get `fixed_bit` and their ground as value; `LandslideReport::handed_m3`.
- `sim/fixed_cells.hpp`: `give_to_fixed_cell` gains the river cell as a third destination, so creep and debris still share one function.
- `sim/lakes.hpp`, `sim/deltas.hpp`: text only (RIVER CAPTURE's second capture; SOURCES' fourth line), unless `pass_down` needs a helper there.
- `sim/evolution.hpp/.cpp`: step 0 refuses a channel area that is not finite or is negative; step 1 finds the river cells; step 4t (PASSING DOWN) between 4s and 4a, timed as "handover"; `StepReport` gains `handed_creep_m3`, `handed_debris_m3`, `handed_lake_m3` (in `lake_river_m3` too), `handed_out_m3` and the counts `river_cells` and `hillside_cells`; ROCK LEDGER and ITS LIMIT gain the term (and `apply_deltas`' `4u` sum its size).
- `sim/run.cpp`: `add_step` adds `handed_out_m3` to the outputs; `RunResult` gains the four sums and the two counts (cell-steps); the timings list gains "handover".

The first task of the execute session, before code: read Hergarten 2020, Campforts et al. 2017 and Litwin et al. 2025 in `out/accuracy/sources/` (`h20`, `ttlem`, `e25a`; downloads, read as data) for what they say of the split. The plan session read TTLEM's Eq. 6 and its sentence "rivers ... instantaneously excavate all material entering rivers from adjacent hillslopes", and the review's quotes of the other two. If a paper contradicts the rule above, write it under Execute notes and stop.

### Python second version

- `step_case.py`: `Case.channel_area`; `Water` or `one_step` gets `river: list[bool]`.
- `step_erosion.py`: `flux` takes the source per cell and the room; `erode` leaves hillside cells at `h_up`.
- `check_step.py`: `diffuse` hands over and gives 0 from a higher river cell; `one_step` passes down after the slides; new STATS and `--expect-` flags: `handover-creep`, `handover-debris`, `handover-lake`, `handover-mouth`, `river-above` (the zero-flux contact).
- `step_landslides.py`: river cells fixed at their ground; `leave` hands over.
- `step_fills.py`: nothing but what `one_step` passes in.

### Study scripts

- `study_runs.py`: `LEDGER` gains `out: handed to rivers`, read as 0 from a log without it; `exported` adds it.
- `study_accuracy.py`: variant `channels` (`channel_area_m2 = 50000.0`), cases at 256, 512 and 1024 cells to 5 Myr at 1000 yr, and 512 cells at 250 yr to 5 Myr.
- `accuracy_cells.py`: with the key on in a case's config, river cells take no creep (`creep in` 0, `expected` 1); new column: share of dry cells that are river cells.

### Documents

- `docs/conventions.md`: one entry for the rule, pointing to `sim/channels.hpp`; the entries of diffusion, landslides, lakes, deltas and the ledger each say what changed.
- `docs/models/stream-power.md` (the law's domain, a section "Rivers and hillsides", the key's row, the shortcuts: one-way with `g = 0`, pass-through with `g > 0`, kinds change from step to step, plains and filled lake beds are hillside cells), `docs/models/sediment.md` where it describes creep and debris at fixed cells.
- `docs/engine-api.md`: the new report fields.
- `README.md`: the key (off by default; AF2 sets values), under usage and limits. No picture changes: the default is unchanged.
- `docs/studies/accuracy-review.md`: the section "AF1: the ladder".
- `STATUS.md`, `HISTORY.md` at approval.

## Numerics

- **Units:** `channel_area_m2` in m², compared with `Drainage::area_m2` by `>=`. `handed` and the walk's `q` are metres over one cell, as FLUX; volumes are `dx2` times compensated sums.
- **Bit for bit with the key off:** the byte field is empty and every changed loop takes its old branch; `accumulate_flux`'s operations and order do not change. `n = 1`'s pinned hash, M3's bits at `g = 0` without creep, and every existing `check_step.py` case must pass unchanged.
- **Bit for bit with the key on, `g = 0`, no creep, no slides:** a river cell's new height depends only on cells downstream of it, which are river or fixed, so it equals the key-off height; hillside cells end at `h_up`. A test holds both.
- **Conservation:** per step, `handed_creep + handed_debris = handed_lake + handed_out` up to rounding; the ledger's outputs gain `handed_out_m3`, and the deltas' term takes off what the fans keep of it.
- **Rounding, for the limit:** half the spacing at each sum into `handed[c]`; the walk's sums as FLUX counts them; at a lake `capacity - river`, `pending - taken` and `river + taken`; at a mouth the sum into V. Written in `channels.hpp`, ROUNDING.
- **Symmetry:** the landslide stage with a symmetric set of river cells stays symmetric under the 8 grid symmetries bit for bit.
- **Stability:** creep's weights stay >= 0 (a contact that gives 0 only removes a term), so heights stay within their neighbours' range.
- **Python must reach:** hillside and river cells; a contact handed over; a contact with a higher river cell; debris at a river cell; a lake and a mouth that take handed rock; with `n = 1` and 2, rock layers and two materials, `g = 1`, several substeps.

## Tests

New `tests/test_channels.cpp` unless a case sits better beside its stage's tests:

1. River cells are the dry cells at or above the area; no river cell's receiver is a hillside cell; the two counts add up to the dry cells (random terrain, two areas, and an area below one cell's, where every dry cell is a river cell).
2. Key on, `g = 0`, creep and slides off: river cells equal the key-off step bit for bit, hillside cells are at `h_up`.
3. Key on with both `k` 0: the step equals the key-off step bit for bit.
4. A channel between hillsides under uplift with creep on, run to a steady state at two cell sizes: every river cell has `K A^m S^n = U` (the steady-slope test's tolerance); with the key off the same world does not.
5. `diffuse_hillslope` with river cells given by the test, a strip between two rows of river cells at one height, raised by the test each step: the steady parabola, and what is handed over per step is the uplift of the hillside cells; at two cell sizes.
6. A hillside cell below a river cell gets nothing from it, and the volume is kept.
7. Slides: debris that reaches a river cell is handed over and the cell does not change; a river cell over its limit does not fail; the 8 symmetries with river cells.
8. A river through a lake to the sea, creep and slides on: the report's four sums balance, the lake gains its part, the rest goes on, the mouth's fan grows by what arrived, and a full lake passes everything on.
9. The rock ledger closes with every process and the key on, on random terrain across commands, at two cell sizes, with and without deposition.
10. A run split in two equals one in one piece, key on.
11. `advance` and `parse_config` refuse a negative or non-finite area and leave the world alone; a stored config without the key reads as 0.
12. The settings-help tests cover the key (they do so by themselves once the entry exists).

`tests/CMakeLists.txt`, `check_step.py` on `check-64` with `channel_area_m2` at 5 cells' area (`dx² * 5`, written as a number): at `n = 1` with `--expect-handover-creep --expect-handover-lake --expect-handover-mouth --expect-river-above`; at `n = 2`; on the rock layers' ground with two materials; with landslides and creep (`--expect-handover-debris`); at `g = 1`; with `diffusivity_m2_per_yr = 500` (substeps). A second `drive_world.py` test on the landslides-and-creep config with the key on.

Must not change: every existing test and Python case.

## Done when

1. Before any code changes, on the step branch: release build, then into `out/af1/ref/` the snapshots and printed output of `lmcli run` for 20 kyr of `configs/default.toml` at 256 cells, the same with `g = g_sediment = 1`, and with `n = 2, m = 1`. After the step, the same runs give the same fields, scalars and ledger figures (a short Python comparison with `lmio.read_snapshot`; the config text differs by the new key).
2. `echo '{}' | .claude/hooks/test-on-stop.sh` passes; the end of `build/debug/claude-stop-hook.log` is shown.
3. `cmake --preset tsan && cmake --build --preset tsan && setarch -R ctest --preset tsan` shows nothing new.
4. `landmotun --smoke` passes in debug and release.
5. The ladder: `tools/.venv/bin/python tools/python/study_accuracy.py --out out/af1 --only channels`, then `accuracy_cells.py --out out/af1 --only channels`. **Never with `--out out/accuracy`:** `run_segments` deletes a case folder whose config text differs, and `configs/default.toml` gains a key, so that would delete the review's 31 GB of runs, which are kept until AF2 is done.
6. `docs/studies/accuracy-review.md` has the ladder's tables beside the review's: cut over uplift by drainage area, mean height with its channel and hillside parts and the change with each halving (at 1 Myr and once steady), the balance over time, 250 against 1000 yr at 100 m, hillslope medians against the slide limits, `ksn`, and the share of what leaves that was handed over; each held against D3's target (channels within 5 % of their uplift; a halving changes the mean height by less than seeds differ, 9 to 21 %).
7. The user has seen a 100 m map with the key on (the 5 Myr case's snapshot, or a run in the app with the key set in the panel).
8. `/code-review high`; `/simplify` (the diff will be over 500 lines).

## Risks

- **The land with the key on may look worse than today's** (slopes at the slide limits, plains of hillside cells that only creep lowers). That is AF2's work; AF1 reports it and changes no default.
- **The ladder may not meet D3's target.** Then it is written down as measured, with what is left (D8's longer rivers, hillsides a cell or two long at 200 m); no second rule is built in this step.
- **A mistake in the shared FLUX walk changes every result.** Done-when 1 and the pinned hashes catch it; do that refactor first and alone, and run the tests before going on.
- **Passes with `g > 0`:** hillside cells no longer erode, so cases that converged may behave differently with the key on. If a `check-64` case at `g = 1` is refused, write it under Execute notes and stop; do not change PASSES.
- **A cell that changes kind from step to step** where its area crosses the channel area: a river cell that becomes a hillside cell keeps what the river left; nothing is done about it. If the ladder shows flicker at channel heads, report it.
- **Time:** the walk is one more pass over the stack and the byte field one more read per contact. Measure a default step at 1024 cells with the key off before and after; more than 2 % slower with the key off is a finding.

## Out of scope

- Any default value, `k`, `D`, the slide limits (AF2). The sea's share (AF3). Threading or speed (speed step 2).
- Showing river and hillside cells in the app, or tying the views' river threshold to the key.
- A height limit for mouths in pockets (F3), lake beds that flicker, D8's longer rivers.
- Feeding the handed load into `Q` with `g > 0`.
- The README's pictures: the default is unchanged.

## Execute notes

(Execute session, from 2026-12-15.)

- **The papers** (read in `out/accuracy/sources/`) do not contradict the rule. TTLEM's Eq. 6 is this split, and Litwin et al. name it as a known way to couple the two, right where one-way coupling is wanted and unable to let hillsides act on channels. Three differences for the model card: TTLEM multiplies the uplift of hillside cells by rock's over soil's density, which we do not; Hergarten notes that with the split his scaling of `k` is not needed, and calls the reach of such pure bedrock incision narrow; in his own example diffusion acts on every cell, rivers included.
- **Existing tests did change**, in values only: every `ErosionConfig` written out in `test_worlds.hpp`, `test_materials.cpp`, `test_geology.cpp` and `test_config.cpp` gets the new last value 0 (the struct starts it at -1, which `advance` refuses), and `test_config.cpp`'s line numbers move by one. The ledger test in `test_evolution.cpp` asks that every stage was timed; it now asks that "handover" was not, with the key off.
- **The case with landslides and creep** uses `sediment_slope = 0.02`, not the 0.05 of the case without river cells: at 0.05 so much debris goes straight to rivers that no settling sweep runs, and sweeps hand rock over too.
- **The valley test** (test 4) has no steady state with the key off at steps of 10 000 years: creep fills the channel, and the next step cuts it free. It compares with the key-off valley after 400 steps.
- **Breaking the rule on purpose** in 13 places: the C++ tests caught 12 and `check_step.py`'s cases 11. Not caught: leaving the walk's rounding out of the ledger's limit, since a residual is far below it (0.001 of it in a 100 kyr run at 200 m).
- **Found by the code review:** with `g > 0` and river cells, a steady slope is `(1 + g R / N)^(1/n)` times the one without deposition (`R` river cells among the `N` upstream), not `(1 + g)^(1/n)`, so `g` does less on finer cells. It follows from decision 4 (handed rock is no part of `Q`) and was not foreseen. Kept, stated where `(1 + g)` was promised, and tested.
- **Not in the plan:** every study script now stops where it would have deleted a case run with another config (`study_runs.py`, `refuse_other_case`), since the new key made every old run such a case. `find_river_cells` also returns the counts of the two kinds. The settings panel's new row made `landmotun --smoke` fail: the path list opened above its field for want of room, which the check took for a fault; it now accepts that.
- **The ladder** meets D3's target from 200 to 50 m with the key on: `docs/studies/accuracy-review.md`, "AF1: the ladder".
- **Time, key off:** 20 steps at 1024 cells, `main` and the final code by turns, six runs each, idle machine: 4.96 and 5.01 s (median, all stages), 1.0 % more. The runs' ranges overlap (4.88 to 5.03 and 4.95 to 5.07 s).
- **Done when 1:** holds for the flux walk alone and for the whole rule with the key off (fields, scalars and ledger of the three runs and of 20 steps at 1024 cells).
