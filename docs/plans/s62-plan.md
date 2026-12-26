# S62 plan: the sea level in the simulation

Planned by: Claude Opus 5.6, 2026-12-26
Estimated time: building about 45 minutes; checks about 1 hour 15 minutes (S61: 40 and about 90 minutes, with the app, two shaders and the user's look, which this step does not have)
Approved by user: 2026-12-26
Checked before approval: a fresh reader with only the plan and the code, 2026-12-26. Changed because of it:
- **The app and a config whose sea moves:** a world with a fixed sea can hold one, and the New map page would then have been stuck. `load_map` now takes the fall out.
- **Tests that missed their broken rule:** 5 has absolute counts by hand, 7 a limit that its own trial keeps (0.1 m, not 0.016), 8 no longer claims to see the sea's share. New: a negative time (11), `valley_widths` at another level (16).
- **Places that were not named:** `check_step_amounts`, the header's text on handed-in water, two study scripts, "Upgrading a config".
- **Files with a fixed sea** are not the same byte for byte: the config text in them gets the new table.

## Goal

The height of the sea becomes part of a world and follows a curve: it falls, rises again, stays high for a while, and starts over. A run fills, routes, erodes and builds deltas at that height. It is off by default (S64 turns it on), and with it off every world stays the same bit for bit, and a saved file changes only in the config text that it stores, which gets the new table. The step: `IMPLEMENTATION.md`, "S62: The sea level in the simulation"; what the milestone decided stands above it, under "Decided for the draft".

**It is built on `main` at 0df775e,** which has S61. Line numbers below are from there; look for the quoted text if a line has moved.

## Conventions touched

- **Frozen definitions, not changed:** SEA, the filled surface (`sim/depressions.hpp`), the routing surface (`sim/flow.hpp`) and SHAPE (`sim/fan.hpp`) are written with "sea level". That was the constant 0 and is now the level of the moment. At level 0 every bit is the same.
- **World state:** `World` gets the curve. It is saved and loaded, and `world_difference` compares it.
- **Snapshot version: 3 for a world whose sea moves, 2 for all others** (the user, 2026-12-26). The layout is that of version 2. Older programs refuse a version 3 file; a world with a fixed sea is saved as before (version 2, the same scalars and fields).
- **Config keys:** a new table `[sea]` with `fall_m`, `fall_yr`, `rise_yr`, `high_yr`. All keys are required, so it goes into both files of `configs/`.
- **Second definitions:** the curve gets its second version in `tools/python/lmio.py`. `check_routing.py` and `check_step.py` (`step_case.py`, `step_fills.py`) read the level from it. The constant `SEA_LEVEL_M` in `check_routing.py` goes.
- **Measures of a map** (`landform.py`): `sea_of` takes the level.
- **The view's rules that exist twice** (colour ramp, mesh vertices, haze): not touched. The views go on drawing the sea at 0, so until S63 the app and `lmcli tile` and `detail` refuse a world whose sea moves.
- **Not touched:** the forcing and its two commands, the rock ledger's lines, the pinned hashes, the shaders.

## Approach

**The level moves, the ground does not** (the user, 2026-12-26). Saved heights keep their meaning: 0 m is the sea at its highest, which is where a run begins.

**THE CURVE** (new, `src/core/sea_level.hpp`), from the four numbers and the world's time:

```
years = time_s / seconds_per_year
t     = fmod(years, fall_yr + rise_yr + high_yr)
level = 0.0 - fall_m * (t / fall_yr)                          if t <= fall_yr
        0.0 - fall_m * ((fall_yr + rise_yr - t) / rise_yr)    else if t < fall_yr + rise_yr
        0.0                                                   else
```

in metres, with the operations in this order. `fall_yr + rise_yr` is added first wherever it occurs. `0.0 - x` gives 0 and not -0 at the start. A fall of 0 is a fixed sea at 0, whatever the other three are. The level is never above 0. It is a pure function of the time, so neither the level nor the place in the cycle is saved: the time already says both.

**THE LEVEL OF A STEP** is the curve's value at the step's end, `level(time_s + dt_s)` (the user, 2026-12-26), and it counts for the whole step: SEA, the filled surface, the routing, the lakes, the rivers' base and the deltas. Two things follow. A saved world's water is found at `level(time_s)`, which is the level its last step was shaped by, so coast and deltas fit each other in every file. And a step that ends on a corner of the curve meets it exactly. Rivers, too, are solved with the base they have at the step's end (`sim/erosion.hpp`).

**What a step does not need.** The overflow checks stay: a cell is sea only if its ground is at or below the level, and the level is at most 0, so `|level|` is at most the size of a height that is already counted (`largest_height_after_uplift`). The ledger needs no new line: a moving sea moves no rock. Rock that sinks below the water or comes out of it is stored where it was.

**The uplift map** is made at time 0, when the level is 0, so `make_uplift_factor` keeps the constant.

**Dry cells on the map's edge** are base level at their own height, as today. So once the sea has left the edge, rivers end at the height of the edge and no longer follow the sea down. The trials of the milestone had the same rule.

### What was tried

Scripts, logs and the patch (`level.patch`, with the Python versions) are in `out/s62/` (not committed). The trial's program is S61 with the level threaded through the simulation, read from an environment variable.

1. **The milestone's worlds come out again** (`scripts/trial.py`). Seed 1, 200 m cells, steps of 1000 yr, sinking 0.5, a fall of 120 m in 80 kyr, 10 kyr of rise and 10 of high sea. Sea in % of the map; the earlier trial moved the ground with a Python script and had a throwaway pattern of the sinking:

   | kyr | 80 (low) | 97 | 180 (low) | 197 | 297 | 397 | 480 (low) | 497 |
   |---|---|---|---|---|---|---|---|---|
   | this trial | 21.9 | 43.4 | 21.6 | 42.2 | 41.6 | 41.3 | 19.9 | **41.1** |
   | earlier trial | 21.8 | 43.3 | 21.6 | 42.3 | 41.7 | 41.3 | 19.7 | 41.2 |
   | a fixed sea | 40.0 | 39.3 | 36.8 | 36.5 | 34.9 | 33.5 | 31.6 | 30.9 |

   Seeds 2 and 3 at 100 m: 49.6 and 55.5 % at 497 kyr (49.6 and 55.4 in the earlier trial). Every ledger closes, at 0.10 of its limit or less.
2. **With a fixed sea** the same program gives S61's world (`out/s61/t500.lmsnap`) bit for bit in all 12 fields.
3. **The two choices for a step's level** (`scripts/trial.py`, `front2.py`): under "Alternatives dropped".
4. **The second versions** (`scripts/steps.py`): 10 of 10 cases match bit for bit, routing and step, on 64² maps with every process and sinking ground, at levels from -22.5 to -120 m, falling and rising, steps of 500, 1000 and 5000 yr, n = 1 and 2, two seeds. The same hand wrote both sides, so this shows that they agree, not that the rule is right.
5. **Level and ground moved together** (`scripts/shift2.py`): after one step 12 of 12 worlds agree to 2e-13 m, with steps of 500 and of 5000 yr. After a few more steps single rivers take another way and heights differ by metres. A control shows that this is not the level: the same world with a fixed sea, on ground that is off by a rounding (`(z - 60) + 60`), parts in the same way and as soon. Lakes filled level and new delta land hold ties. So the test compares one step.
6. **Deltas stand at the level of their step** (`scripts/front2.py`): with a topset as flat as the config allows (1e-6), the highest ground that a step's deltas build lies 0.000 to 0.004 m above that step's level, once 0.039 m (5000 yr, when the sea has almost left the map and a few cells get all the rock), in steps of 500 and 5000 yr, at 100 and 200 m cells, while the sea falls and while it rises. With the level of the step's start it is off by the step's change, 0.75 and 7.5 m.

7. **The cost at 4096²** (`scripts/time4096.py`, `stages4096.py`, steps of 1000 yr from an evolved world of 248 kyr, on mains):

   | | all stages, s a step | fill, routing, order, drainage | erosion |
   |---|---|---|---|
   | S61's program | 9.66 | 3.53 | 4.03 |
   | the trial's, sea fixed | 9.58 | 3.50 | 4.00 |
   | the trial's, sea falls from 0 to -72 m at once | 10.69 | 3.50 | 5.13 |
   | and goes on falling | 11.25 | 3.52 | 5.65 |

   So the change itself costs nothing. A sea that has just dropped makes the erosion slower, here by up to 40 %, which makes the step 11 to 17 % longer. This world had a fixed sea for 248 kyr, so it is the worst case: over 500 kyr with a moving sea all along, seed 1 took 119 s against 116 (512²). S64, which turns the sea on, measures the default step again.

### Alternatives dropped

- **The ground moves the other way** and the sea stays at 0, as in the milestone's trial. Saved heights would depend on the moment, and every cell would be rounded in every step.
- **The level at the start of the step.** The app could then reuse a picture's water for the next step. But the coast in every file and picture would lag one step behind: while the sea rises, the newest delta land lies 12 m under water with steps of 1000 yr and 60 m with 5000. The result also depends more on the step: at the last high sea 41.5 % with 1000 yr and 42.8 % with 5000 (497 and 495 kyr), against 41.1 % with both at the step's end. The user chose the end, 2026-12-26.
- **The level and the place in the cycle saved as numbers of their own.** They follow from the time, and a file could then contradict itself.
- **Version 3 for all new files,** and **no new version** (the user, 2026-12-26). The first shuts older programs out of worlds that they run correctly; the second lets them run a moving sea as a fixed one without a word.
- **The curve as forcing,** changed by a command during a run: not asked for.

## Steps

The `executor` does steps 1 to 6, the main session step 7.

### 1. The curve: `src/core/sea_level.hpp`, new `src/core/sea_level.cpp`

```cpp
// The curve of the sea, [sea] of a config and part of a world (THE CURVE below).
struct SeaCurve {
    double fall_m = 0.0;   // how far it falls, m, >= 0; 0: the sea stays at 0
    double fall_yr = 0.0;  // the length of the fall, > 0 if the sea moves
    double rise_yr = 0.0;  // of the rise, > 0 if the sea moves
    double high_yr = 0.0;  // how long it then stays at 0, >= 0
    bool moves() const { return fall_m > 0.0; }
    bool operator==(const SeaCurve&) const = default;
};
double sea_level_at(const SeaCurve& curve, double time_s);  // metres
void check_sea_curve(const SeaCurve& curve);                // std::invalid_argument
```

- The header has THE CURVE as written above and says where its second version is.
- `check_sea_curve` refuses a number that is negative or not finite, and, for a curve that moves, a fall or rise of length 0. `SeaCurve{}` passes.
- `sea_level_m` stays as the constant 0. Its comment says what still uses it: the starting ground (`uplift.cpp`) and, until S63, everything that draws.
- `static_assert(sea_level_m == 0.0, ...)` in `core/view3d.hpp:112` stays.

### 2. The simulation: `src/sim`

- `depressions.hpp/.cpp`: `DepressionFill` gets `double sea_level_m = 0.0;  // the level SEA was found with`, as its last member. `detail::mark_base_level(z, boundary, level_m)` sets it and gives it to `mark_sea`; `flood_filled` reads it. `fill_depressions(z, boundary, double level_m = 0.0)`: the default is for the tests' grounds, the program always gives the level. The header's SEA, BASE LEVEL and FILLED SURFACE say "the level" in place of `sea_level_m`, and that the level comes from the caller.
- `neighbours.hpp`: `seed_flood` and `flood` take `double sea_m` after `base` in place of the constant; the include of `core/sea_level.hpp` goes.
- `flow.hpp/.cpp`: `fill_and_route(z, boundary, level_m, timings)`; `flood_with_epsilon` takes the level; `route_flow` reads `fill.sea_level_m`. The header's formula says "the fill's sea level".
- `drainage.hpp/.cpp`: `ground_water(ground, boundary, level_m, rain_m_per_yr, timings)`.
- `fan.hpp/.cpp`: the constructor for deltas sets `level_m_ = fill.sea_level_m`; the member starts at 0.0.
- `uplift.cpp:101`: `mark_base_level(ground, boundary, sea_level_m)`.
- `world.hpp/.cpp`: `World` gets `SeaCurve sea;` after `geology`. `world_on_ground` sets it from `config.sea` if that moves, else `SeaCurve{}`, so that worlds with a fixed sea are equal whatever the other three keys say. `world_difference` returns "sea" after "geology". `to_snapshot` calls `check_sea_curve`, refuses a moving sea with `time_s < 0`, adds the scalars `sea_fall_m`, `sea_fall_yr`, `sea_rise_yr`, `sea_high_yr` after the others and sets `snapshot.least_version = 3`, all only if the sea moves. `world_from_snapshot` reads all four or none (none: `SeaCurve{}`; some: `std::invalid_argument`, "snapshot has only part of the sea's curve (sea_*)"), checks them, and refuses a fall of 0 in a file that has them and a negative time.
- `evolution.hpp/.cpp`: a line THE LEVEL OF A STEP in the header, used in step 1 of ONE STEP; step 0's list gets the curve and "a time that is not negative if the sea moves". The check stands in `check_step_amounts` (`step_checks.cpp:100`): `check_sea_curve(world.sea)`, then the time. The text on `water` (`evolution.hpp:289`) says that its level is checked too, beside its edges and grid. `prepare_step` takes `sea_level_at(world.sea, world.time_s + dt_s)`, the same sum as step 5, and `find_water` gives it to all three ways to make the water. `water_fits` also asks for `water.fill.sea_level_m == level_m`, so water handed in at another level is not used. The texts "a cell that erosion brought down to sea level" and "Land that sinks to sea level" get the moving sea: ground that the sea leaves becomes land from that step on, and ground it covers becomes sea.
- `world.hpp` gets `void refuse_moving_sea(const World& world);`, which throws `std::runtime_error("this world's sea level changes over time, and the program cannot draw that yet; lmcli run, route and info can use it")`. S63 removes it.

### 3. Files: `src/core/snapshot.hpp`, `src/io/snapshot.hpp/.cpp`

- `Snapshot` gets `std::uint32_t least_version = 2;  // the version write_snapshot writes: 2, or 3 for a world that older programs would run wrongly`. `read_snapshot` sets it to `max(2, version)`, so that a file read and written again keeps its version.
- `write_snapshot` writes it and throws `SnapshotError` for a value other than 2 or 3. `snapshot_format_version` becomes 3, "the newest that is read and written".
- The specification: "VERSION 3 has the layout of version 2. It says that a reader has to know the sea's curve (the scalars `sea_*`, `sim/world.hpp`): one that ignored it would run the world with a sea that stays at 0. It is written only for such worlds." The sentence on adding a scalar gets this exception.

### 4. Config and `lmcli`

- `core/config.hpp`: `Config` gets `SeaCurve sea;` after `uplift`. `io/config.cpp`: `sea_keys`, the schema's 13th table, `parse_config` (`non_negative("fall_m")`, `positive("fall_yr")`, `positive("rise_yr")`, `non_negative("high_yr")`), `format_config`; the table stands after `[uplift]`.
- `io/stored_config.cpp`: a text without `[sea]` gets the table with `fall_m = 0.0` and any valid others, which are then taken from `fallback`, as `[geology]` does it. The comment in `io/config.hpp` that lists such tables gets a sentence.
- `configs/default.toml`: `fall_m = 0.0`, `fall_yr = 80000.0`, `rise_yr = 10000.0`, `high_yr = 10000.0`, with a comment that says what the curve does, that 120 m is the fall of an ice age and that only new worlds take it. `configs/check-64.toml`: `fall_m = 0.0`, `fall_yr = 16000.0`, `rise_yr = 8000.0`, `high_yr = 4000.0`: a cycle short enough for `ctest`.
- `lmcli run` (`save_run`) gives `sea_level_at(world.sea, world.time_s)` to `ground_water`. After the line "uplift map:" it prints, only if the world's sea or the config's moves:
  - the world's moves: `sea level: X m at the start, Y m at the end; falls F m in A yr, rises in B yr, stays high for C yr`;
  - only the config's moves: `sea level: fixed at 0 m, as the snapshot has it; the config's [sea] is for new worlds`.
- The usage text of `run`: `[terrain], [geology] and [sea] are not used: they make a new world`.
- `lmcli route` gives `sea_level_at(world.sea, world.time_s)`, which is 0. `lmcli tile` and `detail` (`DetailWorld`) call `refuse_moving_sea` and then use level 0. `lmcli info` needs nothing: it prints the scalars.

### 5. The app and the help

- `session/map_data.cpp`: `load_map` and `generate_map` call `refuse_moving_sea`; the loaded file's path goes before the message. A world with a fixed sea can hold a config whose sea moves (`lmcli run` with such a config writes one). `load_map` takes over that config's settings, and the New map page could then make no map and has no row to correct it. So `load_map` also sets `result.settings.sea.fall_m = 0.0`; S63 removes that line with `refuse_moving_sea`. `hydrology_map` and `sim_thread.cpp:223` give `sea_level_at(map.world.sea, map.world.time_s)`, which is 0 until S63.
- `sim_thread.hpp:18-22` and `:220`: the water of a picture is the next step's only while the sea stands still.
- `session/new_map_settings.cpp`: `with_new_map` takes `sea` over as well. No rows on the page: they come with S63.
- `io/settings_help.cpp`: four entries of the topic `new_map`, at the end of the topic, whose text says that the setting is for `lmcli` until the app can draw it. Simple wording, at most 150 characters; Codex writes the final one.

### 6. Second versions, tools and tests

- `lmio.py`: `_SNAPSHOT_VERSION = 3`. `Snapshot` gets `def sea_level_at(self, time_s: float) -> float`: THE CURVE from the scalars, written from the header with `math.fmod`; 0.0 without them, `ValueError` for some of them; and the property `sea_level_m` for `self.time_s`.
- `check_routing.py`: `SEA_LEVEL_M` goes; `find_sea(z, outlet, neighbours, level)`; `main` uses `snapshot.sea_level_m` and prints "sea level, m" with the coverage. New flag `--expect-moved-sea`: fails if the level is 0 or no cell is sea.
- `step_case.py`: `Water` gets `level`; `water_at_start` uses `before.sea_level_at(before.time_s + dt_s)`, for which `Case` keeps the level. `step_fills.py` uses `water.level` in its three places. `check_step.py`: the same flag. All three name THE LEVEL OF A STEP.
- `landform.py`: `sea_of(z, base, level)`, `base & (z <= level)`, with no default. Its callers give `snapshot.sea_level_m` (`landform.py:176`, `landform_coast.py:134` and `:142`, `landform_valleys.py:118`, `study_coast.py:136` and `:311`, `study_deposition.py:240`, `study_plains.py:170` and `:223`, `study_sea.py:143`, `study_sediment.py:134`, `compare_real_land.py:327`, `check_coast.py:42`). `landform_valleys.py:182` has `z > 0.0` for "above the sea": it becomes `z > snapshot.sea_level_m`. `study_sediment.py:137` and `accuracy_cells.py:113` compare two times and stay, with a comment that they are for a fixed sea.
- `study_coast.py`: `as_before` drops the table `[sea]` as it drops `[valley_floors]`. The keys that `check_studies.py` expects (`KEYS_BEFORE_AF3`) stay.
- The checks that make up a snapshot from a `SimpleNamespace` give it `sea_level_m=0.0` where the measure asks for it: `check_coast.py:141` and `check_valleys.py:142`.
- `study_accuracy.py:28` and `study_values.py:17` say what an old config needs: `[sea]` since S62.
- `tests/CMakeLists.txt`: the cases of tests 14 and 15 below.

### 7. Documents (main session)

- `docs/conventions.md`: "Snapshot compatibility", the seven tables of a new map under "Config keys", a new entry on the sea level (where the curve is written, THE LEVEL OF A STEP, what still uses the constant), "Measures of a map".
- `docs/models/sea-level.md` (new): what the curve is, why 120 m and 80, 10 and 10 kyr (`docs/research/sinking-ground.md`), what it does to rivers, coasts and deltas, how it depends on the step, what it leaves out (a measured curve, tides, waves, the weight of the water), its tests. `flow-routing.md:48` and `:183` ("fixed at 0 m") point to it, and so does `stream-power.md` where it names base level.
- `README.md` with `write-docs`: the table of config keys, `[sea]` under "Upgrading a config", `lmcli run`'s usage if it is shown there, and the limit that the app refuses such a world until S63.
- `docs/engine-api.md`: the row on state, and the format's versions.
- **No picture changes:** nothing drawn is different.
- `STATUS.md`, `HISTORY.md`, `IMPLEMENTATION.md` (S62 done; S63 gets: remove `refuse_moving_sea`, add the rows on the New map page, use `sea_level_at` in the views).

## Numerics

- **Units:** `fall_m` in metres, the three lengths in years, `time_s` in seconds, the level in metres.
- **Exact times:** a whole number of years times 31557600 s is a whole number below 2^53 up to 285 million years, so sums of such steps and their division by the seconds of a year are exact, and `fmod` is always exact. The curve then has no error from the time.
- **The corners:** with steps of 500, 1000, 2000 and 5000 yr and the default curve every corner is the end of a step. With a step that does not fit (3000 yr), the sea turns up to one step late and does not quite reach its lowest level: it stays at most `fall_m * dt / (fall_yr + rise_yr)` above it, 4 m with 3000 yr.
- **Conserved:** the rock ledger as it is. The water ledger too: rain on sea cells still counts as reaching the sea.
- **Stability:** a level that falls by 1.5 m or rises by 12 m in 1000 yr is a change of the base that the implicit river solver takes like uplift, with no limit on the step.
- **Bit for bit the same with `fall_m = 0`:** every world, every scalar and field of a snapshot, and the pinned hashes. The level is then exactly 0.0.
- **Second versions must reach:** a level below 0 while it falls and while it rises, with sea, lakes and a delta whose land lies above the level.
- **Dependence on step and cells:** seed 1 at 200 m has 41.1 % sea at 497 kyr with steps of 1000 yr and 41.1 % at 495 kyr with steps of 5000 yr, and 41.0 % at 497 kyr with 500 yr.

## Tests

Each test is seen to fail once with the broken rule named in the last column. "By hand" values follow from THE CURVE.

| # | Test, where | Input | Expected, and where from | Broken on purpose |
|---|---|---|---|---|
| 1 | The curve, new `test_sea_level.cpp` | 120 m, 80, 10 and 10 kyr, at 0, 1, 40, 80, 81, 85, 90, 95, 100, 180 and 497 kyr | by hand: 0, -1.5, -60, -120, -108, -60, 0, 0, 0, -120, 0 m, to 1e-12; `signbit` false at 0 | the rise counted from the wrong corner; the high part left out of the cycle; `- fall_m * ...` in place of `0.0 - ...` |
| 2 | A fixed sea and refusals, same file | `SeaCurve{}` at any time; fall 0 with odd lengths; fall -1, NaN, infinite; lengths 0 and -1; high -1 | 0.0; refused, `SeaCurve{}` and high 0 not | one check left out |
| 3 | SEA, fill, routing and lakes at -60 m, `test_depressions.cpp`, `test_flow.cpp` | one row of cells, west outlet, ground -130, -110, -50, 20, -100, -40, 30 m | by hand: two sea cells with `filled` -60; -50 is land; the pit at -100 is a lake up to 20 m (120 m deep), its neighbour at -40 m too (60 m deep); the routing surface is -60 on sea, and no receiver points away from the sea | the constant 0 in `mark_sea`; in `seed_flood` |
| 4 | Level and ground moved together, `test_sea_level.cpp` | `terrain_config()` without its uplift map and with uniform rock (both are made from heights over 0), all processes with THE LOAD and floors, one step of 500 and one of 5000 yr, 200 and 400 m cells: a world at a time whose step ends at -60 m, its ground 60 m lower, and the same with a fixed sea and the ground as it is | the same layers after moving back, to 1e-9 m. Only heights over the sea count. Tried: 2e-13 m on 12 worlds. One step only, see "What was tried", 5 | the fan's level left at 0; the level taken at the start of the step |
| 5 | The sea goes and comes back, `test_sea_level.cpp` | no steps: a ramp of 240 columns, 1 m a column from -200 m, open to the west, 100 and 400 m cells, `ground_water` at `sea_level_at` of the default lengths and 120 m, at 0, 40, 80, 90 and 100 kyr | by hand: 201, 141, 81, 201 and 201 columns of sea | the constant 0 in `mark_sea`; `<` for `<=` there (one column less each time); the rise as long as the fall |
| 6 | A delta follows the sea, `test_deltas.cpp` | `Sea` with floor and land 60 m lower, `fill_depressions(..., -60.0)`, the volumes of the existing test "a fan on a flat sea floor" | the fan at level 0 with the ground as it was, moved by -60 m, to 1e-9 m; the shore cells at most `topset_slope * R` above -60 | the fan's level left at 0 |
| 7 | A delta's front follows the sea in a run, `test_sea_level.cpp` | the valley of `front2.py`: 16 x 6.4 km, 100 and 200 m cells, sea floor falling 1 in 100 to the west, all processes, `topset_slope = 1e-6`; the sea falls 60 m in 40 kyr, rises in 10 and stays high for 10; the first 12 steps of 500 yr, and 10 steps of 5000 yr (8 falling, 2 rising) | over the cells that were sea at the step's level and that rose, the highest new ground lies 0 to 0.1 m above the level: a topset of 1e-6 rises 0.1 m in 100 km (tried: at most 0.039 m; a fan's reach is not limited by the map). A step that builds nothing is left out, and at most one may be | the fan's level left at 0; the level of the step's start (0.75 and 7.5 m off) |
| 8 | The ledger over a cycle, `test_sea_level.cpp` | `terrain_config()` with sinking 0.5 and the default's `smoothing_m`, `full_rise_height_m` and `full_sinking_depth_m`, and the curve of 120 m, 80, 10 and 10 kyr, all processes, g 0 and 0.5, 100 kyr in steps of 1000 and 5000 yr | `rock_balances()` in every step: conservation. The world at 80 kyr is not that of a fixed sea, so the balance was tried with a sea that moves | `delta_m3` not taken from the outputs; `prepare_step` with level 0 (the second) |
| 9 | Stopped and continued, `test_sea_level.cpp` | the same world, once in one run and once saved while the sea falls and once while it rises | the same world bit for bit (`check_same`), the curve too | the curve not saved; the level counted from the run's start |
| 10 | Water of another level is not used, `test_evolution.cpp` | `advance` with the water of `level(time_s)` handed in, and without water | the same world bit for bit | the comparison in `water_fits` left out |
| 11 | The file, `test_snapshot.cpp` | a world with a fixed sea, one with a moving sea; bytes 12 to 15; a file with three of the four scalars; one with a fall of 0; `least_version` 1 and 4; version 4 in the header; a time of -1 yr with a fixed and with a moving sea, in `to_snapshot`, `world_from_snapshot` and `advance` | 2 and 3; the fixed world's scalars as before; refused each with its message, the negative time only with a moving sea; "format version 4 is newer than this program supports (3)" | 3 always; 2 always; the check for a part left out; each of the three checks of the time left out |
| 12 | Config, `test_config.cpp`, `test_settings_help.cpp`, `test_new_map_settings.cpp` | the four keys; a text without `[sea]`; a config whose sea moves through `with_new_map` | read, written, each range refused; an older text gives fall 0 and the fallback's three others; taken over. The list of tables in "the settings of a new map are those of the help table" stays without `sea` until S63 adds the rows | the fallback's fall taken as well; `sea` left out in `with_new_map` |
| 13 | The app and the finer ground refuse, `test_world_files.cpp` | `load_map` of a saved world whose sea moves; `generate_map` of such a config; `load_map` of a world with a fixed sea whose config text has `fall_m = 120` | throws with the message of `refuse_moving_sea`; the last opens, and `generate_map` accepts its settings | the call left out in each; the line that sets `fall_m` left out |
| 14 | `ctest`: routing at another level | `check_routing.py --expect-moved-sea` on `check-64` with `fall_m = 120`, after 10 kyr (-75 m, falling) and 20 kyr (-60 m, rising) | the second version bit for bit | in C++: the constant 0 in `seed_flood`; `rise_yr` and `high_yr` swapped |
| 15 | `ctest`: a step at another level | `check_step.py --expect-moved-sea` from both of these worlds, with g = 1 and river cells, `--expect-delta --expect-delta-land` | the second version bit for bit | in C++: the level of the step's start; the fan's level at 0 |
| 16 | `check_coast.py`, `check_valleys.py` | one of its coasts, its cells changed in memory: heights and `filled_m` 60 m lower, and a snapshot with the four scalars at 40 kyr (level -60 m); and `valley_widths` on one of the valleys of `check_valleys.py`, 60 m lower in the same way, its lowest river below 0 | the measures of the same coast and valley at level 0 | `sea_of` with 0; `z > 0.0` in `valley_widths` |
| 17 | `test_python_copies.cpp` | `_SNAPSHOT_VERSION`; the line for `SEA_LEVEL_M` goes, since tests 14 and 15 compare the whole curve | equal | one of the two changed |

**Existing tests that must not change:** the pinned hashes in `test_evolution.cpp`, every existing `check_step.py` and `check_routing.py` case, and "route --heights gives the snapshot of the generated map". **Tests that change on purpose:** `test_snapshot.cpp:257` and `:460` (version 4 is now the newer one), `test_python_copies.cpp:49`, the calls of `ground_water` and `fill_and_route` (a level of 0.0 more), and "only the six tables of a new map" (seven).

## Done when

1. `echo '{}' | .claude/hooks/test-on-stop.sh` passes, and so do the presets `release` and `tsan`, one after the other.
2. **The trial's worlds come out again.** `out/s61/world.toml` with `[sea]` at 120, 80000, 10000 and 10000 gives, by `route` and `run` over 500 kyr in the pieces of `scripts/trial.py`, every field of `out/s62/runs/end/k480.lmsnap` and `k497.lmsnap` bit for bit, and with steps of 5000 yr those of `runs/end-5000/k480.lmsnap` and `k495.lmsnap`.
3. With `fall_m = 0.0` the config of S61 (`out/s61/world.toml` with the new table) gives `out/s61/t500.lmsnap` bit for bit in all fields, and `lmcli route configs/default.toml` with `--save` gives the same file as S61's program but for the program's version and the config text.
4. `out/s62/scripts/steps.py`, pointed at the built program, its config keys and `tools/python`: 10 of 10 match (without the last case, which has the level of the step's start: 9 of 9).
5. An older program (`out/s62/lmcli-trial`, which is S61's reader) refuses a file whose sea moves with "format version 3 is newer than this program supports (2)", and opens one with a fixed sea.
6. The time of a step at 4096² with a fixed sea is that of S61 within a tenth: `out/s62/lmcli-s61` (S61's program) with `out/s62/n4096.toml` against the built program with the same file plus `[sea]` of `configs/default.toml`, two steps each from `out/s56/quick/n4096-settled.lmsnap`, three pairs in turn, all stages added up. The same with `fall_m = 120.0` is reported, not judged (What was tried, 7). More than a tenth longer with a fixed sea goes to the user.
7. `python3 tools/python/run_hidden.py build/release/bin/landmotun --smoke` and `--check-shading` pass.

The review is `/code-review high`, then Codex at `high` (numerics), then the `reviewer`.

## Risks

- **One place still reads 0.** Then the sea is right and, say, the deltas are not, and the ledger closes all the same. Tests 4, 6 and 15 are there for this; besides, `grep -rn sea_level_m src/sim` must show only the starting ground and `DepressionFill`'s member.
- **Test 4 meets a tie** that rounding decides differently in the moved world. Then the two differ by a river's way, not by a rounding. The test's seed is chosen without one, and the report says so; the rule is not bent.
- **Thin terraces, drowned flats and walls of 20 to 40 m under water** are what a moving sea leaves (`IMPLEMENTATION.md`). They are not faults.
- **The app gets slower while the sea moves** (from S63 on), since a picture's water no longer fits the next step. At 4096² that is about 2.3 s more for each picture, which took about 12 s at S59: a fifth. In proportion it is much the same on smaller maps. Nothing changes with a fixed sea, in the 10 kyr of high sea, or in `lmcli run`, which makes no pictures.

## Out of scope

- Everything drawn: the app's sea, shores, pages and time line (S63). The coast of plains that sink (S63a). Values for the default (S64).
- A level or a curve that is changed during a run, a measured curve, tides and waves.
- An upper limit for `fall_m`, and a warning for a step that misses the corners.

## Execute notes

**Before the build, 2026-12-26.** A separate tester (on trial, `development-workflow.md`, section 5; the user's choice) wrote tests 1 to 11 from this plan and the headers alone. They lie in `out/s62/tests/`, with their arithmetic in `NOTES.md`. They go into `tests/` first; names, places, includes and calls may be adapted, but not what they expect, their limits or their grids. The one exception is test 4's seed, if it meets a tie. What the tester settled where the plan was open or wrong:

- **Test 8** uses a smoothing of 1000 m. With the default's 6000 m nothing sinks on `terrain_config()`, whose smoothed ground is 14 to 74 m high. Its steps of 1000 yr run on 32 x 24 cells, for time.
- **Test 1** has a second curve (120 m, 16, 8 and 4 kyr). In the default the rise and the high part are equally long, so a program that swaps them would pass.
- **Test 7** takes the processes of `configs/default.toml`, with the topset 1e-6 and no roughness. Its limit of 0.1 m is not a bound by hand after all: fans that are shut in can stack. If only that limit is missed, by centimetres, stop and report it.
- **Messages** that the plan did not give: for a bad curve "sea: the fall and the three lengths must be finite and at least 0" and "sea: a sea that moves needs a fall and a rise of more than 0 years"; for the time "a world whose sea moves needs a time of at least 0", with the function's name in front where its other messages have it.

**The build, 2026-12-26** (`executor`, 39 minutes). Steps 1 to 6 as planned. The tester's tests passed at the first run, with no expected value, limit or grid changed; test 4 met no tie. Every broken rule of the table was caught. Differences and additions:

- **Test 16:** none of the valleys of `check_valleys.py` has a river below 0 when it is lowered by 60 m. So the valley first goes to where its lowest river stands at 10 m, and then 60 m down with the sea. In its first form it missed `z > 0.0`; it now uses the gentle valley, with all rivers below 0, and catches it.
- **`lmcli tile` and `detail`** refuse a moving sea by hand; no automatic test starts them. With the refusal left out, both drew the world.
- **Existing tests that changed but were not in the list:** `test_config.cpp` (the required `[sea]` moves the line numbers in messages by 6) and the header text in `check_studies.py`. `test_python_copies.cpp` also compares the seconds of a year, which `lmio.py` now has.
- **`--expect-moved-sea`** of `check_step.py` asks for sea cells of a sea below 0 m, by a new count that the script prints.
- **Done when 2 to 5 hold** (`out/s62/scripts/donewhen.py`, `steps_built.py`): the trial's four worlds and S61's come out bit for bit; 9 of 9 second versions match; the older program refuses version 3. `route configs/default.toml` gives a file with the same version, scalars and fields, compared by content, since the longer config text moves the data.

**After the four clean-up reviews, 2026-12-26.** No result changes.

- One `check_sea(const World&)` in `world.hpp` holds both rules for a world's sea (the curve, and a time of at least 0 if it moves). `advance`, `to_snapshot` and `world_from_snapshot` call it, so its messages no longer name the function.
- `show_water` is gone: `hydrology_map` was its only other caller, and the app's pictures now use that.
- `SECONDS_PER_YEAR` is defined once for the Python tools, in `lmio.py`.
- `lmcli detail` and `tile` find their water at the world's level, which is 0 while `refuse_moving_sea` stands.
- The check runs with a moving sea start from the config, without a snapshot in between.
- The units of the three `[sea]` times in the help are "years", like `dt_yr`'s.

**After the three reviews, 2026-12-26.** No result changes.

- **`refuse_moving_sea`** names only `lmcli run` and `info`. The plan's text also named `route`, which opens no saved world.
- **The wording of the messages** is Codex's, as for all interface text. The two lines of `lmcli run` therefore start with "Sea level starts at" and "The snapshot fixes sea level at 0 m", and not with the plan's `sea level:`. No script reads them.
- **Tests made stricter:** 8 compares with a fixed sea at both step lengths, 11 checks every message, and 15 requires lakes that take river sediment (both worlds have 3). New: a test in `ctest` that `lmcli tile` refuses a moving sea; `detail` makes its world with the same code.
- **Documents beyond the plan's list:** `docs/models/uplift.md`, and two more places in `stream-power.md`, still said that the sea stays at 0 m.
- **`study_coast.py`'s heaps** compare two moments, so they hold only for a sea that stays at 0; a comment says so, as for the two other measures of that kind.
- **Not changed,** since the program writes none of these: a stored config whose first line is `[sea]`; a time near 1e308 s; a damaged curve that the Python reader is given (it stops with an error, or takes a time below 0).

**Done when, on the finished code, 2026-12-26.** All seven hold. The tests pass in `debug`, `release` and `tsan` (920 each); the trial's four worlds and S61's come out bit for bit; 9 of 9 steps match the second versions; S61's reader refuses version 3; `--smoke` (101 checks) and `--check-shading` pass. A step at 4096² takes 9.69 s with a fixed sea against S61's 10.04 (three runs each, S61's first one slower than its others), and 10.85 s with a sea that moves (12 % more).
