# S63a plan: marshes on the coast of plains that sink

Planned by: Claude Opus 5.6, 2026-12-26
Estimated time: building about 35 minutes; checks about 1 hour 15 minutes (S62: 39 and about 75 minutes, with more code)
Approved by user: 2026-12-26
Checked before approval: a fresh reader with only the plan and the code, 2026-12-26. 14 points, 14 changed the plan. The ones that matter:
- **A wrong claim:** the plan said that marshes close the ponds which a rising sea leaves. They don't: rivers and deltas do, with marshes or without. Marshes prevent new ones (What was tried, 1).
- **Tests that missed their broken rule or had nothing to compare:** the threads test had no marshes (7), two breaks could not be caught or built (2, 4), two runs had no reference (4), two changed values were missing (11). Trying them again also showed that no marsh forms in test 5's world at a `kept_share` of 0.
- **Texts that would have become false:** THE SHARE and three documents say that the rest leaves the map.
- **What `fill_marshes` can check:** a `CellRise` doesn't know its grid.

## Goal

A sand plain that sinks no longer falls apart into ponds. In each step the mud that the sea carries away from the river mouths builds up the low ground that sank in that step, as salt marshes do, by at most what it sank and to at most half a metre above the sea. The step: `IMPLEMENTATION.md`, "S63a: The coast of plains that sink". Its first idea, sand spilling sideways out of the rivers, was tried and dropped, and the user chose this rule in its place (2026-12-26).

**It is asked:** at most 15 ponds for every 100 km of coast at 497 kyr on seeds 1, 2 and 3 (100 m cells). As built there are 37, 36 and 30; the trial's rule gives 12.5, 12.3 and 10.5. The draft suggested at most 5, which no rule that was tried reached; the real coast at hand, the Marlborough Sounds, has 11 at the same cell size.

**Off by default, like the sinking itself:** where nothing sinks no bit changes. The step is built on `main` at 0391fb9, whose program code is that of 2fe9548. Line numbers are from there; look for the quoted text if a line has moved.

## Conventions touched

- **Frozen definitions:** none changes. RISE (`sim/uplift.hpp`), SEA and `base_level` (`sim/depressions.hpp`) are used as they are. THE SHARE (`sim/deltas.hpp`) keeps its formula, but its B no longer always leaves the map.
- **The step** (`sim/evolution.hpp`): a new step 4c after the deltas, in both orders of a step.
- **The rock ledger:** the outputs get one more negative term, and its limit one more part. `lmcli run` prints one more line.
- **Second definition:** `check_step.py` gets the rule in `step_fills.py`. Two constants are compared by `tests/test_python_copies.cpp`.
- **Snapshot version:** not changed (2, or 3 where the sea moves). The rule keeps nothing between steps, so no world state, no field and no scalar.
- **Config keys:** none. The comment on `kept_share` in both files of `configs/` gets a sentence.
- **Measures of a map:** `landform_coast.py` gets three.
- **Not touched:** the views and their rules that exist twice, the forcing, the pinned hashes.

## Approach

**What is wrong.** At 497 kyr about half of the plain that sinks (48 % in the trial) drains only itself: no river passes, so nothing is laid down there. It lies within decimetres of the sea and sinks by up to 0.5 m in a step of 1000 yr. Each cell that goes under is a pond.

**The rule, MARSHES** (new, `src/sim/marshes.hpp`), after the deltas of a step:

```
mud  = the B of THE SHARE (sim/deltas.hpp) of all the step's sources, added up in their ORDER
       with a compensated sum, in metres of height over one cell
top  = fill.sea_level_m + marsh_height_m                              marsh_height_m = 0.5
need = 0                                    if base_level is not 0, or not (sediment >= marsh_least_sediment_m)
       std::max(std::min(-RISE, top - (bedrock + sediment)), 0.0)     else;  marsh_least_sediment_m = 1.0
N    = the compensated sum of every need above 0, in increasing cell index
part = std::min(1.0, mud / N)
d    = part * need;  where d > 0:  sediment = sediment + d
```

Without mud (`mud` not above 0) or without a need (`N` not above 0) nothing happens. `fill` is the step's, so `base_level` and the level of the sea are those of step 1. `bedrock` and `sediment` are as the deltas left them. RISE is that of `sim/uplift.hpp`, below 0 where the ground sank, so ground that rises or stays has no need.

- **A marsh only makes up for the sinking.** It raises a cell by at most what it sank in that step, and never above the top. So a pond that is already deep stays as deep as it is.
- **The rock comes from the ledger's outputs.** Half of what reaches a mouth leaves the map today (`kept_share` 0.5). The marshes take their mud from that half, and the ledger takes it off the outputs, like what the deltas keep.
- **If there is too little mud** every cell gets the same part of its need. That keeps the rule free of any order of the cells.
- **At least 1 m of sediment** makes it a rule for plains: bare rock at the shore sinks as before.
- **The level of the sea counts,** so the marshes follow a sea that falls and rises.

**No settings.** The two constants stand in the header, as `floor_mean_yr` and others do. The switch is there already: nothing sinks at `sinking_share` 0, and there is no mud at `kept_share` 1. A slider for the height would have little to do, since 1 m gives nearly the same coast as 0.5 m. If the user wants one, it is a config key more (schema, help text, the app's row), about 15 minutes.

### What was tried

`out/s63a/trial-final.patch` holds all trials as switches in one patch, with the rule in the wording above, `lmcli-*` the programs, `runs/` the worlds, `table.py` and `ponds.py` the counts, `look.html` the pictures that the user chose from. All worlds have 1024² cells of 100 m, `sinking_share` 0.5, a sea that falls by 120 m (80, 10 and 10 kyr) and valley floors that widen twice as fast (S64's start), unless it says otherwise.

**1. The count.** Ponds of at most 1 km² within 2 km of the sea, those of them that the app draws (water of 0.5 m or more), and islands of at most 1 km², for every 100 km of coast at 497 kyr:

| Seeds 1, 2, 3 | Ponds | Drawn ponds | Islands |
|---|---|---|---|
| No sinking (S57's worlds) | 3.3, 4.5, 1.8 | 0.3, 0.6, 0.1 | 5.3, 10.1, 4.8 |
| As built | 36.8, 36.2, 30.0 | 2.0, 4.6, 4.3 | 18.6, 19.9, 20.7 |
| **Marshes** | **12.5, 12.3, 10.5** | 1.3, 2.9, 2.8 | 13.6, 11.0, 8.7 |
| Marlborough Sounds, 100 m cells | 11.0 | 10.0 | 2.3 |

Marlborough is a coast of drowned hills, not a plain, so it says what is ordinary and not what is right. At the earlier high seas (97 to 397 kyr) the marsh worlds have 3 to 11 ponds. At 490 kyr, when the sea has just risen, they have 17, 23 and 12.

**Marshes prevent ponds, they don't close them.** Of the 211, 193 and 127 ponds that the rise leaves at 490 kyr, 0, 0 and 2 are left at 497 kyr, and without marshes it is the same (seed 1: 2 of 237). The rivers and deltas fill them; most of their cells don't even sink. All others counted at 497 kyr are new, on land that the deltas have built since the rise: in the median their cells lay 16 to 19 m under the sea at 490 kyr. There the marshes keep the count at 142 instead of 468 on seed 1 (`fate.py`).

**2. A sea that stays** (seed 1, 200 m cells, 500 kyr): 38.9 ponds become 2.7. The plain grows from 1072 to 1429 km² and the sea shrinks from 30.5 to 27.0 % of the map.

**3. The rest of the world.** The sea with marshes is 43.2, 42.2, 41.6, 41.1 and 40.7 % of the map at 97 to 497 kyr on seed 1, 48.4 to 49.6 on seed 2 and 54.3 to 55.5 on seed 3: M4f's part 1 (80 to 120 % of the first) holds. M4e's part 2, asked at most 5 % of straight reaches, is 3.87, 5.15 and 4.18 against 3.72, 5.80 and 4.77 as built: seed 2 misses it either way, which S64 has to deal with. Part 1 (30 to 60 % asked) is 24.5, 46.1 and 43.6 against 18.7, 41.1 and 43.6, so seed 1 still misses it by less; part 4 (15 % asked) is 19.2, 23.9 and 20.8 against 19.3, 24.5 and 20.8.

**4. The mud suffices.** The marshes take 0.8 to 1.1 % of what the sea lets go over a run and 2.45 % in the hungriest step, so `part` was 1 in every step of the whole runs.

**5. Where it acts.** 91 to 100 % of the cells it can raise lie within 2 km of the sea and 99 to 100 % within 5 km; at most 3 % lie under more than 0.5 m of water. So the rule does not ask how far the sea is (Risks). It leaves no more lakes a rounding deep than there are without it (0 to 4 cells on a map).

**6. Step length** (seed 1, 200 m cells, 495 kyr; as built and with marshes): 9.9 and 5.6 ponds at 500 yr, 11.7 and 8.1 at 1000, 20.1 and 17.8 at 5000. With 5000 yr that moment is one step after the rise, so the marshes had one step to act.

**7. The second version.** A Python version written from the wording above agrees with the program bit for bit in 28 steps on 64² maps, 24 of them with marshes: both step orders, n of 1 and 2, steps of 1000 and 5000 yr, a sea that falls, rises and stands high, and mud that runs short (`steps.py`, `cases.py`; the Python files in `py/`). `mutate.py` broke the rule in eleven ways. Ten were caught by the check runs of test 8. The eleventh, needs on rising ground, changes nothing, as `-RISE` is below 0 there.

**8. The least sediment.** It hardly matters. Over the last cycle (400 to 497 kyr, from the worlds as built) seeds 2 and 3 end with 14.1 and 11.0 ponds if any sediment will do, 14.8 and 10.8 from 1 m on, 15.4 and 11.2 from 10 m on, with the same sea and as many drawn ponds. So it stays at 1 m.

**9. Time.** At 4096² (25 m cells, two runs each of 2 steps) the stage "deltas" takes 0.15 s a step with marshes and 0.09 without: 0.06 s more in a step of about 5.5 s, 1 %.

### Alternatives dropped

- **Sand that spills to the cells beside a river** (the draft's first idea): 13.2 ponds became 12.5 on seed 1 at 200 m cells, 10.4 with lakes included. Its widest form left 20.3 and 15.3 on seeds 2 and 3 and more drawn ponds than as built (9.3 and 7.6). It can't reach the half of the plain where no river passes.
- **Smoother fans** (`roughness` 1 instead of 3): the fewest islands (4.2, 3.2, 5.1), but 27.9, 29.2 and 18.5 ponds. Fading the roughness out on land, and a roughness of 2, did not help either.
- **Marshes that grow faster than the ground sinks** (0.2, 1 and 5 m a step more): 5 to 9 counted ponds instead of 14.8 and 10.8 on seeds 2 and 3 over the last cycle, but no fewer drawn ones, and one more number without a source.
- **A top of 1 m:** the same coast.
- **Mud that is carried** from each mouth along the coast: a transport model, for a need of 1 % of the mud.

## Steps

1. **`src/sim/deltas.hpp`, `.cpp`:** `DeltaFill` gets `double bypass_m = 0.0;` ("the B of THE SHARE of all sources, metres of height over one cell"), set from `totals.bypass_m.value()`. `bypass_m3` stays. In the header, B leaves the map but for what MARSHES (`sim/marshes.hpp`) take of it: that changes the first lines, THE SHARE, the comment on `bypass_m3`, and ROUNDING, where "B is reported only" becomes: what the marshes lay down is counted itself, so B's rounding costs the ledger nothing.
2. **`src/sim/marshes.hpp`, `.cpp`** (new, in `src/sim/CMakeLists.txt`): the rule as above under the heading MARSHES, with what it is after, where the two constants come from (both chosen; salt marshes keep up with several mm a year if the water carries enough mud, Kirwan et al. 2010, known from its summary only), and ROUNDING: half the spacing of the new sediment for each cell raised.

   ```cpp
   inline constexpr double marsh_height_m = 0.5;
   inline constexpr double marsh_least_sediment_m = 1.0;

   struct MarshFill {
       double placed_m3 = 0.0;    // what the marshes keep: the compensated sum of d, times dx2
       double rounding_m3 = 0.0;  // ROUNDING, m^3
   };

   // MARSHES on the ground as the deltas left it. rise and fill are the step's, mud_m is
   // DeltaFill::bypass_m. Throws std::invalid_argument if fill, bedrock and sediment are on
   // different grids, and for a mud_m that is not finite or below 0. A CellRise doesn't know its
   // grid, so that rise is on the same one is not checked.
   MarshFill fill_marshes(const CellRise& rise, const DepressionFill& fill, double mud_m,
                          const Field2D<double>& bedrock, Field2D<double>& sediment);
   ```

   One thread, two walks over the cells (needs, then deposits); a cell's need depends on that cell alone, so the second walk works it out again and nothing is allocated.
3. **`src/sim/evolution.hpp`, `.cpp`, `run.cpp`:**
   - `apply_deltas` returns the mud, and `apply_step` calls a new `apply_marshes(World&, const PreparedStep&, const CellRise&, double mud_m, StepReport&)` right after it, in the same block and under the same timer "deltas" (no new stage name).
   - `StepReport` and `RunResult` get `marsh_m3` ("what marshes kept, m^3 (taken off the outputs)") after `delta_bypass_m3`. `delta_bypass_m3` stays the whole share that the sea lets go; its comment, "(an output)", gets "but for marsh_m3". `add_step` adds `-step.marsh_m3` to the outputs, after the deltas' term.
   - The rounding term `4.0 * unit_roundoff * (...)` moves out of `apply_deltas` to after the marshes. It is added if `delta_m3` or `marsh_m3` is not 0, over six sizes: the five of today in today's order, then `marsh_m3`. With a `kept_share` of 0 the deltas keep nothing and the marshes may, so today's condition alone is not enough. Without marshes the sum has the same terms in the same order.
   - Header: step 4c in ONE STEP; "2, 4, 4s, 3, 4a, 4b, 4c" for THE LOAD; TWO LAYERS and the paragraph "Within a step" (marshes raise cells that are not base level); ROCK LEDGER ("MINUS what the deltas and the marshes keep"); ITS LIMIT (a line for marshes, six terms); the comment on `advance`'s stages.
4. **`apps/lmcli/run_command.cpp`:** the line `  less: kept by marshes    ` with `marsh_m3`, between "less: kept by deltas" and "(fans off the map edge". The wording is fixed, since `study_runs.py` reads it.
5. **`tools/python/step_fills.py`, `check_step.py`:** `fill_deltas` returns the mud (a `CompensatedSum` over the sources in ORDER of `arrival - kept`), and `fill_marshes(water, rises, mud, bedrock, sediment, stats)` follows it, with `MARSH_HEIGHT_M` and `MARSH_LEAST_SEDIMENT_M`. `check_step.py` prints four new counts and has a flag for each: "marsh cells" (`--expect-marsh`), "marsh cells short of mud" (`--expect-marsh-short`), "marsh cells under a lake" (`--expect-marsh-lake`), "marsh cells up to the top" (`--expect-marsh-top`: the need was less than what the cell sank). The trial's version is in `out/s63a/py/`; write it from the header and compare afterwards.
6. **`tools/python/landform_coast.py`, `study_sea.py`, `study_runs.py`:**
   - `pond_measures(cells) -> dict[str, float]` with `ponds`, `drawn_ponds` and `islands`, each for every 100 km of coast, NaN without coast; defined in the module's header. Coast: the cells that are not sea and have a sea cell among their 8 neighbours, their number times dx. A pond: a group of cells that touch (`touching`, corners too), are not sea, and lie at or below the sea's level or under more than 0.5 m of water; at most 1 km², with a cell within 2 km of the sea, measured as `round(2000 / dx)` times `beside`. A drawn pond: the same with 0.5 m of water or more as the only condition. An island: a group of at most 1 km² of cells that are not sea and touch along a side, so `touching` gets a parameter `corners: bool = True`.
   - `beside_measures` adds them, and `BESIDE` three rows ("ponds of at most 1 km2 near the sea for every 100 km of coast", "those with 0.5 m of water or more", "islands of at most 1 km2 for every 100 km of coast"), format `.1f`. They stand beside the check and are no part of it.
   - `study_runs.py`: `("marshes_kept", r"less: kept by marshes")` in `LEDGER` and in `ADDED_LATER`; `exported` takes it off too. The docstrings of `study_sediment.py` and `study_stream_power.py` that spell the sum out follow.
7. **Tests** (below), with `tests/test_marshes.cpp` in `tests/CMakeLists.txt`.
8. **The user looks** in the app (Done when 6).
9. **Documents** (Claude, but for the README and the interface text, which Codex writes):
   - `docs/models/stream-power.md`: "Marshes" after "Deltas", with limits; "the rest leaves the map in the same step" in "Deltas"; the ledger's row; the tests' table; step 8 in the list of a step.
   - `docs/models/uplift.md`: the limit on the ragged coast, with the new figures. `docs/models/sediment.md`: where sediment stays. `docs/research/sinking-ground.md`, 5.10: one sentence that points to the model card.
   - `docs/conventions.md`: an entry after the deltas', whose own "the rest leaves the map in the step" gets the exception. `docs/engine-api.md`: the newest field of `StepReport`.
   - `IMPLEMENTATION.md`: S63a as built. `PLAN.md`: the decision of 2026-12-26 in the log. `STATUS.md`: Known limits, Next action (S64). `HISTORY.md`.
   - `configs/default.toml`, `configs/check-64.toml`, `src/core/config.hpp:196`: the comment on `kept_share`.
   - `src/io/settings_help.cpp`: the longer help of `kept_share` says that on sinking ground some of the mud builds marshes. README: the passages on deltas (line 350) and on ragged coasts (line 364).
   - No picture in `docs/images/` changes, since nothing sinks in them.

## Numerics

- **Units:** `mud`, `need`, `N` and `d` are metres of height over one cell, as all volumes in `sim/deltas.hpp`; times `dx * dx` they are m³.
- **Conserved:** what the marshes lay down is taken off the outputs, so storage rises by it and the residual stays rounding. The sum of `d` is at most `mud`, up to rounding.
- **Stability:** a cell is raised by at most what it sank in the same step, for any step length and cell size. Nothing is carried from cell to cell, so no condition on `dt` or `dx`.
- **The same bits as before** wherever no cell sinks or `kept_share` is 1: every world with the default config, every pinned hash, every existing `check_step.py` case. Worlds with sinking ground and a `kept_share` below 1 change; that is S61's and S62's worlds, which no test pins.
- **Symmetry:** mirrored and turned maps give mirrored and turned marshes bit for bit while `part` is 1. With too little mud the order of the sum turns too, so `part` can differ in its last bits.
- **Threads:** none are used, so the number of threads cannot matter.
- **What the second version must reach:** a need cut off at the top, a lake cell, mud that runs short, a sea below 0 m, sediment under 1 m, and both orders of a step.

## Tests

`year` is `seconds_per_year`. In every hand case the numbers are sums of powers of 2, so equality is exact.

| | Test, file | Input | Expected, and from where | Broken on purpose |
|---|---|---|---|---|
| 1 | The rule on single cells, `test_marshes.cpp` | 12 x 3 cells of 100 m, all edges outlets, `rise_m` 1; the ground around has sediment 4, factor -0.5 and lies 0.25 m above the level. Inner row from the west (ground over the level, sediment, factor): (0.25, 4, -0.5), (-0.25, 4, -0.5), (0.5, 4, -0.5), (1, 4, -0.5), (-0.25, 0.5, -0.5), (-0.25, 1, -0.5), (-0.25, 4, 1), (-3, 4, -0.25), then a cell at 8 m and a sea cell at -9 m whose edge cell to the east is at -9 m too. Level 0 and -64 m; mud 8, 1.5 and 0.75 m | needs by hand 0.25, 0.5, 0, 0, 0, 0.5, 0, 0.25, 0, 0, sum 1.5: raised by just that with mud 8 and 1.5, by half with 0.75; `placed_m3` 15000 and 7500. Dry outlet cells and sea cells stay. Tried: `hand_test.cpp` | top at 0 instead of the level; the least sediment 0; `> 1.0` for `>= 1.0`; `base_level` not asked; `part` always 1; the need not held to `-RISE` |
| 2 | A plain that sinks stays above the sea, `test_marshes.cpp` | 24 x 16 cells of 100 and 200 m, west edge an outlet: columns 0 to 3 sea floor at -20 m (factor 0); 4 to 15 a plain at 0.25, 0.5, ... 3 m, with 20 m of sediment, factor -0.5; 16 to 23 bare rock at 50, 100, ... 400 m, factor 1. Uplift 1 mm a year, `k` 1e-4 (m 0.5, n 1, g 0), `k_sediment` 0, no creep, no slides, `kept_share` 0; 10 kyr in steps of 500, 1000 and 5000 yr | every plain cell ends at the smaller of its start and 0.5 m, by hand: it sinks 5 m, and each step makes up for it below the top. `marsh_m3` is 740 m times dx², the sum of 5 m less what each column lost, over 16 rows. Heights to 1e-9 m, volume to 1e-9 of itself, ledger closed. Tried: `plain_test.cpp`, exact in all six | the call left out (the plain then ends between -4.75 and -2 m) |
| 3 | Turned and mirrored, `test_marshes.cpp` | 40 x 40 cells of 100 m, all edges outlets, level 0, `rise_m` 1, random ground from -2 to 2 m, sediment 0 to 3 m, factors -1 to 0.2 (seed 61), all eight turns, mud 1e6 m and mud 10 m (`part` is then about 0.48; require it below 1) | the turned result: bit for bit with enough mud, to 1e-12 m with too little. Symmetry of the rule | the need of a cell also taken from its west neighbour |
| 4 | Nothing without mud or sinking, `test_marshes.cpp` | (a) `fill_marshes` on test 1's cells with mud 0; (b) 10 steps of 1000 yr of test 5's world with `kept_share` 1, and with 0.5 and an uplift of 0; (c) mud of -1, NaN and infinity, `sediment` and `fill` on another grid | (a) sediment bit for bit as before, `placed_m3` 0; (b) `marsh_m3` 0 over the run; (c) refused with `std::invalid_argument` | (b) V taken for B; (c) each check left out. (a) has none: with mud 0 `part` is 0 anyway |
| 5 | The ledger, `test_marshes.cpp` | `sinking_config()` and `with_every_process` of `test_uplift.cpp` (they move to `test_worlds.hpp`, with `broad`), `kept_share` 0.5 and 0.99, g 0 and 0.5, 10 steps of 500 and 5000 yr; 40 steps of 1000 yr at 0.99; 30 steps of 1000 yr with a sea of 60 m, 16, 8 and 4 kyr | the ledger closes after every step: conservation. Over each run `marsh_m3` is above 0 (tried: marshes in 9 of 10 steps, and in 22 of the 30 with a moving sea), and in no step above `delta_bypass_m3` by more than 1e-12 of it. In the run of 40 steps some step has all its mud taken: `marsh_m3` is `delta_bypass_m3` to 1e-12 of it (tried: 13 steps at g 0, 17 at 0.5) | `marsh_m3` not taken off the outputs; taken off twice |
| 6 | Saved and continued, `test_marshes.cpp` | the same world, `kept_share` 0.5, g 0.5, 10 steps in one run and as 4 and 6 | the same world bit for bit (`check_same`) | mud kept from the step before |
| 7 | Threads, `test_parallel.cpp` | `marsh_m3` in the list of `check_same_report`, and one more run at the end of "threads do not change results", from a second start world with `sinking_share` 0.5 and with `kept_share` 0.5 | `marsh_m3` above 0 (tried with `lmcli`: 6 to 10 cells in 2 of the 3 steps), and the same world and report on 1, 2, 3 and 8 threads | `marsh_m3` not added up in `add_step` |
| 8 | `ctest`: one step against the second version | on `check-64` with `sinking_share` 0.5: (a) g and `g_sediment` 1, `kept_share` 0.5, a run of 20 kyr, then a step with `kept_share` 0.999: `--expect-marsh-short --expect-marsh-lake --expect-marsh-top`; (b) from the same run, a step with river cells, `--expect-load --expect-marsh-top`; (c) as (b), with `fall_m` 120, from its own run of 20 kyr: `--expect-moved-sea --expect-marsh`; (d) from the existing run "sinking" (`lm_py_sinking`), a step with `kept_share` 0.5: `--expect-marsh` | the second version bit for bit. Tried: `cases.py` | in Python, as `mutate.py` does: least sediment 0 (caught by d) and 2 (a, b), top 1 m (a, b, c), top at level 0 (c), need not held to the sinking (all), not cut at the top (a, b), `part` always 1 (a), V for B (a), no lake cells (all), sea cells too (all) |
| 9 | `test_python_copies.cpp` | the two constants | equal | one changed |
| 10 | The count, `check_coast.py` | its coast at 100 and 200 m cells, plus squares of ground, side 400 m unless said. On land, distance from the shore: at 1000 m one at -1 m, one 0.3 m below the land around it, one at 9 m, a pair at -1 m that touch at a corner; at 400 m one of 1200 m at -1 m; at 3000 m one at -1 m; and in a strip at 0.2 m, 2 km wide and 2 km long from the shore, one at -0.1 m. In the sea at 5 m: one alone, a pair touching at a corner, one of 1200 m. `coast_test.py` has the places | by hand: 4 ponds (alone, at 9 m, the pair as one, in the strip), 3 drawn (not the strip's, 0.3 m deep), 3 islands (the pair as two), on 33.6 and 57.6 km of coast (256 cells and the rims of the islands: 80 and 32). Tried | corners for islands; no corners for ponds; 1 km² or 2 km left out; 0.5 m left out |
| 11 | `check_studies.py` | `LEDGER_TEXT` with "less: kept by marshes     2", and without that line | by hand: exported 40 + 5 + 3 + 2 - 8 - 2 = 40, and 42 without the line; the balance over the 100 that came in is 0.70, 0.40 without the line of what sank, and 0.72 without the marshes' | the term left out of `exported`; the line missing in `ADDED_LATER` |

**Existing tests that must not change:** the pinned hashes, every existing `check_step.py` and `check_routing.py` case, and all of `test_deltas.cpp` and `test_uplift.cpp` but for the helpers that move. **Changed on purpose:** `check_ledger` in `check_studies.py` (42, 0.72 and 0.42 become 40, 0.70 and 0.40).

**What no test sees:** the condition for the limit's rounding term when the deltas keep nothing and the marshes do. It is too small to show in a residual, so it is for the reviews to read.

A separate tester writes tests 1 to 6 first, from this plan and the headers, into `out/s63a/tests/` (second trial of two or three, `development-workflow.md`, section 5; the first one, in S62, found gaps in the plan before the build). It does not see `out/s63a/`'s trial code.

## Done when

1. `echo '{}' | .claude/hooks/test-on-stop.sh` passes, and so do the presets `release` and `tsan`.
2. **The trial's worlds come out again,** bit for bit in all fields: `lmcli run out/s63a/runs/n1024-s1-marsh/config.toml` over 97 kyr gives `k97.lmsnap` there, and for seeds 1, 2 and 3 a run from `k400.lmsnap` over 97 kyr gives `k497.lmsnap` (all with `--routing`; the trial's program is `lmcli-marsh2`). About 1.5 minutes each.
3. `study_sea.py --snapshots` on the three `k497.lmsnap` gives 12.5, 12.3 and 10.5 ponds: at most 15.
4. `lmcli run configs/default.toml --years 20000 --save` gives the same fields and scalars as `out/s63a/lmcli-main`, and the same printed ledger but for the new line, which says 0. (The limit is printed with 3 digits, so this can't see its last bits; nothing pins them.)
5. A step at 4096² with marshes takes at most 3 % longer than the same step with `out/s63a/lmcli-main` (`~/.claude/tools/heavy.sh --timing out/s63a/pairs4096.sh out/s63a/lmcli-main build/release/bin/lmcli`: three pairs in turn from `big/w.lmsnap`, stages added up). More goes to the user.
6. **The user has looked** at a coast in the app: `out/worlds/marshes-seed2-450kyr.lmsnap` (the main session copies it from `runs/n1024-s2-marsh/k450.lmsnap` before the look), played from 450 to 500 kyr. What to look for: the plain that the deltas build from 490 kyr on should stay in one piece.

The review is `/code-review high`, then Codex at `high` (the ledger, a new process), then the `reviewer`.

## Risks

- **The difference is small to the eye.** Most ponds are shallower than 0.5 m and not drawn. Drawn ponds fall from 2.0, 4.6 and 4.3 to 1.3, 2.9 and 2.8, islands from about 20 to 9 to 14. The user has seen both on the look page and chose the rule knowing it. If the look in the app disappoints, that is a decision for the user, not a reason to tune the constants.
- **The mud goes anywhere.** It is shared over the whole map, so low ground far from the sea, or a lake below the level of the sea, gets mud that no tide would bring. On the 100 m worlds that is under 1 % of the cells beyond 5 km; on the 64² check maps it is most of them. It goes into the model card as a limit.
- **A plain at 0.5 m is flat.** On ground capped at the top D8 decides the way by rounding and ties. The trials' worlds have that and M4e's part 2 did not get worse by more than 0.15 points; test 5 runs over such ground.
- **Right after a rise there are more ponds** (17, 23 and 12 at 490 kyr). They come from the sea and go within 7 kyr, with marshes or without. They are not a fault of the build.

## Out of scope

- Switching the sinking on, and M4e's part 2 on seed 2 (S64). Fans with less roughness.
- Marshes where nothing sinks, or that grow faster than the ground sinks. Waves, tides, mud that is carried, peat, compaction.
- Settings for the height or the least sediment; a colour or a count for marshes in the app.

## Execute notes

**2026-12-26, tests 1 to 6 by the separate tester** (before the build, from the plan and the headers; `out/s63a/tests/test_marshes.cpp`, arithmetic in `NOTES.md` there). Worked out by hand, all of the plan's numbers for these tests came out the same. Settled by them, and part of the plan from here on:
- `StepReport::marsh_m3` is a `double`, `RunResult::marsh_m3` a `CompensatedSum`, as with `delta_bypass_m3`.
- `rounding_m3` is exactly half the spacing of the new sediment for each cell raised, times dx², and nothing more.
- Test 1: the 8 m cell and the sea cells have 4 m of sediment and factor -0.5, or they couldn't show that `base_level` is not asked.
- Test 4: (b) also runs the same world with mud and sinking, where marshes must form; (c) also refuses `bedrock` on another grid.
- Test 5: the runs of 40 and 30 steps at g 0 and 0.5, the moving sea with `kept_share` 0.5.
- **Test 6 was too weak:** mud left over and added to the next step's would not show while mud suffices. A second part has 40 steps at `kept_share` 0.99 in one run against 40 single steps, each saved and loaded.
- `broad`, `sinking_config` and `with_every_process` move into `tests/test_worlds.hpp` as `inline`, outside any namespace.

**2026-12-26, the build** (22:09 to 23:08, about 20 minutes of it waiting for another session's timing). Steps 1 to 7 and tests 1 to 11 as planned; 949 tests pass in `debug`, `release` and `tsan`. The tester's file went in unchanged and passed at the first build. Every rule broken on purpose was caught (logs in `out/s63a-break/`). Compared afterwards, the trial's rule is the same. Deviations and additions:
- `check_coast.py` also checks the same coast 60 m lower with the sea at -60 m, and NaN on a map without coast.
- TWO LAYERS in `evolution.hpp` says "erosion, creep or landslides" where it said "a process", since fans and marshes add to the sediment directly.
- The logs of one run of the breaks show two false "MISSED" lines for test 6: Catch2 read the comma in the test's name as "or". Run again with the comma escaped (`cpp6.log`).

Open for the reviews:
- `fill_marshes` refuses mud that isn't finite, but it runs after the step has changed the world, and `advance` promises an unchanged world only for what step 0 lists. It would need heights near the largest doubles.
- `study_coast.py` (`ledger_lines`) compares the printed ledger with an older program's and drops only AF3's lines. S61's line on sinking already breaks that, and the marshes' line is a second one. The part that uses it can't run anyway (`STATUS.md`, Open questions), so it is left alone.

**2026-12-26, "Done when" 1 to 5 hold.** (1) All three presets pass, and so do the app's 102 own checks. (2) The four worlds come out bit for bit in all 12 fields. (3) 12.5, 12.3 and 10.5 ponds. (4) The default world has the same fields and scalars as with the program without marshes; the printed ledger has one line more, with 0. (5) At 4096², three pairs in turn, alone: "deltas" 0.143 s a step against 0.087, so 0.056 s more in a step of about 5.4 s, 1 %. The sums of all stages vary by more than that from run to run (10.6 to 11.5 s without marshes, 10.7 to 11.1 with, for two steps).

**2026-12-26, after the build.** The user looked at the coast in the app and said that it looks right (that run stopped before the sea was high again; the picture with both places was beside it, `out/s63a/look-where.png`). `/simplify` ran, as the change has over 500 lines. No result changed. What it did to the plan's steps:
- The rounding term of the ledger's outputs is a function of its own, `add_output_rounding`, called after the marshes. In `apply_marshes` it would have been easy to miss that the deltas need it too.
- `apply_step` calls `apply_marshes` only if something sank in the step, so worlds where nothing sinks don't walk over the cells for it. They can then not meet its refusal of mud that isn't finite either.
- Test 7 has no run more: the last one, with valley floors, is now the one on sinking ground with a `kept_share` of 0.5. It was the longest test of all.
- Left as they are: `moving_config` and `every_process` of `test_sea_level.cpp`, nearly the same as the helpers that moved to `test_worlds.hpp` (for the buffer step S65); the tester's own `Ground` in `test_marshes.cpp`.

**2026-12-27, the reviews.** `/code-review high` found nothing important. The `reviewer` found no bug in the rule, the ledger, the order of a step or the second version, and Codex none in the program. Fixed, none of it in `src/sim`:
- Codex: `step_fills.py` counted a marsh whose deposit rounds to 0, and read sediment that is NaN differently from the header. `largest_difference` of the tests passed over NaN, so the symmetry test did too. A new test sees ROUNDING taken from the old sediment, and `check_coast.py` has a pond of exactly 0.5 m. The accounts of rock in the texts of `study_sediment.py` and `study_stream_power.py` lacked handed rock and what sank.
- The `reviewer`: the short help of `kept_share` now says that marshes need ground that sinks (step 8 named only the longer help, but the old short text said that all the rest leaves the map); `docs/models/sediment.md`, on debris that reaches the sea.
- Each strengthened test was seen to fail with its rule broken (`out/s63a-break/reviews.log`, `reviews-nan.log`).
- Beyond step 9: `docs/models/sea-level.md` and the README's paragraph on the sea were measured again, as marshes change the fixed sea's share (30.9 to 27.1 %).
- `STATUS.md`'s older statements are changed here; its record of this step, its Next action and `HISTORY.md` follow with the merge, as the skill `step` has it.
