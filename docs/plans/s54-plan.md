# S54 plan: Lakes fill from their inlets

Planned by: Opus 5.6, 2026-12-23
Estimated time: building about 40 minutes, checks about 1 hour, the user's look not counted (S53 was built within 35 minutes of its plan; one round of `ctest` takes 3 minutes)
Approved by user: 2026-12-23

## Goal
A river that enters a lake builds a sloping fan into it, shaped like a delta, instead of the lake filling dead level. Rivers on the filled bed then bend and join, and S53's straight dams go away. It is off by default until S57, and then every bit stays as it is. The step: `IMPLEMENTATION.md`, "S54: Lakes fill from their inlets".

## Decided at the start
- **Plain fans (user, 2026-12-23),** without the deltas' roughness. With it (version B) more small pools stay.
- **The small, shallow pools that stay are accepted (user, 2026-12-23),** after the comparison page (`out/s54/look.html`).
- **How much a lake keeps:** in one step never more than the room under its water, as today. Fans may stand above the water, so the last water takes more steps to fill. The river law does not change.
- **How high a fan gets:** no limit of its own. In the trial the highest inlet stood 2.3, 2.8 and 10.4 m above its lake (seeds 1, 2 and 3, 450 to 500 kyr).
- **The exit:** fans slope away from the inlet, not towards the exit, so pools can stay in far corners.
- **Spreading a river's deposit to level cells beside it** is not built: no dam of 1 km or more is left without it.
- **One config key, `[delta] lake_topset_slope`** (Claude's choice): the slope of a lake fan's top; 0 is today's level fill. The front takes `[delta] foreset_slope`. It is in `[delta]` because the fans are the deltas' fans, and a new section would need more code for one number.
- **Fans only in a step that carries THE LOAD** (river cells and `g` or `g_sediment` above 0; Claude's choice). In any other step a lake gets its rock in two walks, and what reached each cell is gone by the time it fills. S57 turns the load on for good. Until then such a step fills level at any slope, and `lmcli run` says so.
- **Accepted with this plan (user, 2026-12-23):** seed 3 has 5.6 % straight rivers on all low ground at 500 kyr, over the 5 % (next section, table 1). It is a strait that closed shortly before, not a dried lake bed.

## Conventions touched
- **Rules that exist twice:** lake filling (`sim/lakes.hpp`) and the fan (`sim/deltas.hpp`), with `step_fills.py`, `step_erosion.py` and `check_step.py`.
- "A lake never rises above its water surface" (`sim/lakes.hpp`): from now on only of the level fill.
- **The rock ledger and its limit** (ROUNDING of `sim/lakes.hpp`); the world is changed whole or not at all.
- **Config keys:** a new one goes into every file in `configs/`, and older snapshots get the value that keeps their rules (0). It belongs to the run, not to the world.
- **What `ctest` requires `check_step.py` to reach.**
- Not touched: frozen definitions, routing, the snapshot version, world state, the sea's deltas (same bits), the 2D and 3D views.

## What was tried first
Two throwaway copies of the program, not committed: `out/s54/src` (the trial the user judged, version A) and `out/s54/src-plan` (this plan's exact rules, `scripts/plan_patch.py`). Both run S53's rules on the check's worlds: 1024², 100 m cells, steps of 1000 yr.

The plan differs from the trial in two details:
- **Rock that a fan has no room for** (two pools that spill at one exit) left the map in the trial, some 0.3 to 1.2 million m³ in 50 steps. Here it stays in the lake and fills it level.
- **What enters each lake cell** was found by subtraction with a cutoff. Here it is summed directly.

**1. At 500 kyr,** S53 → the trial → this plan:

| | Goal | Seed 1 | Seed 2 | Seed 3 |
|---|---|---|---|---|
| Straight on dried lakes, mean over times | 5 % over all pairs | 10.9 → 1.8 → **1.8 %** | 6.1 → 1.6 → **0.7 %** | 16.0 → 4.9 → **1.9 %** |
| Straight on all low ground | 5 % on each seed | 8.3 → 2.1 → **2.4 %** | 11.9 → 2.0 → **2.4 %** | 19.1 → 3.2 → **5.6 %** |
| Dams of 1 km or more, together | none | 10 → 0 → **0 km** | 68 → 0 → **0 km** | 161 → 0 → **0 km** |
| Ground under water | | 90 → 45 → **34 km²** | 221 → 129 → **121 km²** | 323 → 99 → **168 km²** |
| Of it 0.5 m deep or more | | 2 → 0 → **6 km²** | 3 → 1 → **0 km²** | 0 → 5 → **38 km²** |
| Dry cells between water | 190, 504, 121 (missed) | 825 → 886 → **468** | 2494 → 2540 → **2435** | 2713 → 1390 → **1510** |
| Straight on ground that was never a lake | | 3.6 → 2.3 → **2.8 %** | 2.8 → 2.4 → **2.5 %** | 3.2 → 2.2 → **3.2 %** |
| Mean height of the land | | 237 → 239 → **241 m** | 221 → 223 → **223 m** | 220 → 222 → **222 m** |

- **Dried lakes (part 3): met.** Over all pairs of seed and time 9.7 → 2.5 → **1.7 %**. The plan's runs have 12 such pairs (7, 2 and 3), S53's 15.
- **All low ground (part 2): met on seeds 1 and 2, missed on seed 3** by 0.6 points at 500 kyr. A strait near (43, 24) km closes there at about 460 kyr and is still filling; rivers cross its water in straight lines. Without river cells under any water the share is 3.1 %, without those under 0.5 m or more 4.8 %. Its mean over 200 to 500 kyr is 2.6 % (S53: 11.2 %). The trial had the same strait at 450 kyr (8.4 %) and had filled it by 500.
- **After 500 kyr on seed 3** a bay of the sea of about 900 km², up to some 720 m deep, closes off near (73, 42) km in all three versions: by 505 kyr with S53 and with this plan, by 515 kyr in the trial. The share on all low ground is then 30 to 47 % in all three. With this plan 2.2 to 3.2 % is left without river cells under water. So the fans do not cause it, and the check at 500 kyr does not see it.

**2. Other steps and cells** (seed 1, from the trial, S53 → fans), straight reaches on dried lakes, mean over times: 13.0 → 5.6 % at 500 yr, 8.7 → 2.0 % at 5000 yr, 8.4 → 0.0 % at 50 m cells, 31.2 → 14.4 % at 200 m. No dam of 1 km or more in any. At 5000 yr 208 km² stay under water (222 with S53), more than half of it deeper than 0.5 m.

**3. Cost at 4096²** (three steps from an evolved world, on mains, one run each): the lakes' stage goes from 0.02 to 0.20 s a step, about 3 % of a step. Peak memory 3.37 → 3.39 GiB.

**4. Ledger and bits:** the ledger closes in every segment. With the slope at 0 the copy gives S53's world in every field.

## Approach
In a step with fans, FILLING of a lake group becomes:
1. **INFLOW:** what each lake cell gets from cells that are no lake, from the final FLUX.
2. **FANS:** what the group took of the rivers' flux is shared among those cells by their inflow. Each builds a fan with the sea's FILL and DEPOSITS, with the lake's surface in the place of sea level and the group's cells in the place of the sea.
3. **LEVEL FILL:** creep and debris, and what no fan had room for, fill what is still under water, as today: each cell by the same fraction of its room.

The fan's code moves out of `deltas.cpp` first, unchanged, so that the sea and the lakes use one fan.

Dropped:
- *Creep and debris as sources of fans too:* thousands of tiny fans along the shores. A short run with them (rough fans, seed 1, to 250 kyr) left more small pools than version B.
- *A bed that rises gently from the exit:* it sends all rivers straight to the exit. It was the fallback if pools were not accepted.
- *A limit on a fan's height:* one more number without a source.

## Steps

### 1. `src/sim/fan.hpp`, `src/sim/fan.cpp` (new): the move, nothing else
- `Fan`, `FanTotals`, `FanEvent` and `FanSpace` move here from `deltas.cpp` and `deltas.hpp`, with the texts of SHAPE, ROUGHNESS, FILL, DEPOSITS and a fan's ROUNDING. The texts now speak of a **basin**: a set of cells and a water level `L`. For the sea it is the sea cells and `sea_level_m`, with outlet cells.
- `sim/deltas.hpp` keeps SOURCES, THE SHARE and ORDER and points to `fan.hpp`. Pointers elsewhere ("SHAPE, `sim/deltas.hpp`") follow.
- `FanSpace` gets `void fit(std::size_t cells)`: room for a fan of that many cells, so that nothing is allocated once the world changes. `find_river_mouths` calls it with the sea's cells.
- **Build and run all of `ctest` before going on.** Every result keeps its bits.

### 2. `src/sim/fan.hpp`, `fan.cpp`: a lake as the basin
- `void Fan::into_lake(std::span<const std::int32_t> slot, std::int32_t group, double level_m)`: from then on the basin is the cells with that `slot`, without outlet cells (a lake cell is never one). `Fan` does not include `sim/lakes.hpp`.

### 3. `src/sim/lakes.hpp`, `lakes.cpp`
- `LakeGroups` gets `std::vector<double> inflow` (one value per entry of `cells`; empty in a step without fans) and `std::vector<std::uint32_t> order` (working space).
- `struct LakeFanLaw { double topset_slope; double foreset_slope; FanSpace& space; };`
- `LakeFill fill_lakes(LakeGroups& groups, const Field2D<double>& bedrock, Field2D<double>& sediment, const LakeFanLaw* fans = nullptr)`. Null: today's FILLING, every expression as it is. Else FANS, then LEVEL FILL (Numerics). `groups.room` then takes the room that the fans left.
- Header: INFLOW, FANS, LEVEL FILL and their ROUNDING; "a lake never rises above its water surface" holds for the level fill only; a group is full when its open water is filled to the top.

### 4. `src/sim/erosion.hpp`, `erosion.cpp`
- After `account`, if `lakes.inflow` is not empty, a new function `find_lake_inflow(const Problem&)` fills it (INFLOW). `erode_and_deposit`'s header says so. Nothing else changes.

### 5. `src/core/config.hpp`, `src/sim/evolution.hpp`, `evolution.cpp`
- `DeltaConfig::lake_topset_slope = 0.0`, last, with `bool lake_fans() const { return lake_topset_slope >= min_delta_slope; }`. Range 0 to `max_topset_slope`; below 1e-6 counts as 0, which the texts say.
- `check_step_amounts` refuses a value outside the range or not finite.
- `prepare_step`: in a step that carries THE LOAD with `lake_fans()`, size `lakes.inflow` and `lakes.order` and call `FanSpace::fit` with the larger of the sea and the largest group.
- `apply_lakes` takes the delta config and passes a `LakeFanLaw` when `lakes.inflow` is not empty.
- Header: ONE STEP 4a, the report's comments on lakes.

### 6. Config, `lmcli` and the app
- `src/io/config.cpp`: the key in `delta_keys`, `format_config`, `check_config`, the reader (0 to 1), and `parse_stored_config` ("before S54 lakes filled level": 0.0). `src/io/config.hpp`: the comment on older texts.
- `configs/default.toml` and `configs/check-64.toml`: `lake_topset_slope = 0.0`, with a comment. In the same edit, correct `default.toml`'s "makes a step several times slower" on `g` to about 1.1 times (`STATUS.md`, Open questions, S53).
- `src/io/settings_help.cpp` and `apps/landmotun/settings_controls.cpp`: the key's help and its row under the delta settings.
- `apps/lmcli/run_command.cpp`: only when `lake_fans()`, a line `lakes: rivers build fans of topset slope <S>`, with `; not in this run, which needs river cells and g above 0` where that is so. At 0 the output stays the same.

### 7. The second version: `tools/python/step_case.py`, `step_erosion.py`, `step_fills.py`, `check_step.py`
- Written from the headers, not from the C++. `Case` reads the key, 0 where the stored config has none.
- `step_erosion.py`: INFLOW. `step_fills.py`: `fill_fan` takes the basin (cells, level, outlets), the slopes and the roughness; `fill_lakes` does FANS and LEVEL FILL.
- New counts and flags: "lake fans" (`--expect-lake-fan`), "lake cells raised above their water" (`--expect-lake-fan-land`), "lakes level-filled after fans" (`--expect-lake-level`), "lakes with rock no fan had room for" (`--expect-lake-fan-rest`).

### 8. `tests/CMakeLists.txt`
- `write_check_variant`: a file name whose stem is longer than 200 characters becomes `check-64-<SHA1 of the stem>`. One name has 248 of the 255 characters allowed.
- New cases, all with `lake_topset_slope` = 0.001 and `--expect-load --expect-lake-fan`:

| Case | Start | Further flags |
|---|---|---|
| river cells, `g` = 1, lake fans | the deposition run | `--expect-lake-fan-land --expect-lake-level` |
| river cells, landslides and creep, lake fans | the rock layers' ground | `--expect-slide-lake --expect-lake-level` |
| two pools with one exit | a small heights file, by `route --heights` | `--expect-lake-fan-rest` |
| river cells, `g` = 0, lake fans | check-64's ground | none of the above: same bits as without the key |

- The first two reach fans in the trial copy (385 and 537 cells changed). If a case misses its flag, change its ground or slope, not the flag.
- `drive_world.py`'s case with THE LOAD gets the key too: a split run equals a single one.

### 9. `tools/python/study_valleys.py`, `landform_valleys.py`, `check_valleys.py`
- `RULES` gets `"lake_topset_slope": "0.001"`.
- **Dams and shallow water, beside the check.** S53 and the trial counted them with throwaway scripts, and S55 to S57 need the figures again. `water_measures(cells)` in `landform_valleys.py`: ground under lakes, that part under 0.5 m deep, and the **dams**: straight lines of 1 km or more, along a row, a column or a diagonal, of dry cells with water on both sides (number and total length). The definition is `out/s54/scripts/lines.py`'s.
- Part 2 is also printed without the river cells under water, since a lake that is still filling can decide it (seed 3).
- `check_valleys.py`: a made-up lake with one straight dam of known length, one with short specks only, and a dry map.

### 10. Runs and documents (main session)
- The runs of "Done when", one or two at a time.
- `docs/studies/s54-lakes.md`: the tables from the built program, with S53 beside them, other steps and cells, M4b's measures (reported, not tuned), time and memory.
- `docs/conventions.md` (lakes, deltas, what `ctest` requires), `docs/models/stream-power.md` (Lakes fill, the limits, dams), `docs/models/sediment.md`, `README.md` (Features, the config key, limits), `STATUS.md` (Known limits: dams, flat lake beds, pools; Open questions: part 2 counts rivers that cross deep water, seed 3 after 500 kyr), `HISTORY.md`, S54 to S57 in `IMPLEMENTATION.md`.
- Pictures in `docs/images/` are not affected: they show the default world.

## Numerics
All in metres over one cell; IEEE double, no fused multiply-add; `u` = 2^-53.

**INFLOW.** For each lake cell `c`, starting from 0.0, a plain sum over its neighbours `d`, in increasing cell index (the order of `detail::for_neighbours` and of `neighbour_lists`), that are not lake cells and have `c` as receiver:

    V[c] = V[c] + (q_in[d] + ((h_up[d] - h[d]) + handed[d]))

with `q_in` and `h` of the final heights: the `out` that FLUX passes on.

**FANS.** For each group with `river > 0`, its sources are the cells with `V > 0`, by decreasing `V`, then increasing cell index.
- `total` = the compensated sum of their `V` in that order, `share = river / total`.
- Each source in turn builds a fan of volume `K = V * share` with `kept_share` 1, roughness 0, `L` = the group's `top`, and the group's cells as the basin. Each sees the ground the earlier ones left.
- `placed` = the compensated sum of what each fan kept. A fan that is SHUT IN leaves its rest over.

**LEVEL FILL.** With `kept` the creep and debris that today's rule keeps (at most `capacity - river`; more leaves, as today):
- `rest = river - placed`, `level = kept + max(0, rest)`;
- `room[c] = max(0, top[c] - (bedrock[c] + sediment[c]))`, `open` = its compensated sum over the group in increasing cell index;
- if `level >= open` the group is full: its cells with room are raised to `top` by today's rule, the nudge to the exit included, and `level - open` leaves (rounding only). Else each takes `(level / open) * room[c]`.
- A group without a source, or with `river` 0, has `placed` = 0.

**ROUNDING,** added to today's for each group with fans: each fan's own, `4 u river`, half the spacing of `rest` and of `level`, `max(0, -rest)` and `5 u level`.

**Must stay bit-identical:** every step with `lake_topset_slope` = 0, and every step without THE LOAD at any slope. All pinned hashes stay. The sea's deltas keep their bits in every step but for the ground they start from.

**Stability:** nothing is iterated. A fan's slope is at least 1e-6.

## Tests
In `tests/test_lakes.cpp` unless said otherwise.
- **Shape:** one inlet into a flat-bedded lake: every cell is `max(bed, P(R, d))`, `R` read from the inlet's height, but for one cell that is partly covered; and the same under the 8 symmetries of the grid within 1e-9 m.
- **Two equal inlets facing each other,** their fans overlapping a little: every cell is the larger of the bed and the two cones, and the lowest line between them lies within one cell of halfway.
- **Volume:** the sediment gained is `river` plus the creep kept, within ROUNDING, at two cell sizes. The exit and all cells outside the lake keep their ground.
- **Two pools with one exit,** all inflow into the smaller: its fan ends SHUT IN, the rest fills the other pool level, and nothing leaves.
- **After fans, creep fills level:** each cell still under water rises by the same fraction of its room, and the dry fan cells do not change.
- **INFLOW:** its sum over a group equals what the group took, while there is room, within rounding. A lake that spills into another lake brings it its rest.
- **The ledger closes** with fans, at two cell sizes; a run in two parts gives the same world; a refused step with fans on changes nothing (`tests/test_channels.cpp`).
- **Off:** at slope 0, and at 0.001 with `g` = 0 or without river cells, the world has the same bits as without the key.
- `tests/test_parallel.cpp`: the large map with THE LOAD also with fans; threads do not change the result.
- `tests/test_config.cpp`: the key's range, its place, an older `[delta]` without it. Line numbers after the key move by one.
- `advance` refuses a slope that is negative, above 1 or not finite.
- **Must not change:** all others, every pinned hash among them.

## Done when
1. The debug build and all of `ctest` pass, in the debug, release and tsan presets.
2. **Old bits.** `speed_compare.py bits` of `main`'s program against the step's. The old one refuses the new key, so it is started through a small throwaway script in `out/s54/` that takes the line out of the config. Every case may then differ in `config_text` only.
3. **The trial's worlds.** The built program, `study_valleys.py --rules`'s config, gives `out/s54/runs/P-n1024-s1` at 50 kyr and, from its 490 kyr, at 500 kyr, every field bit for bit; the same last 10 kyr on seeds 2 and 3. If so, these worlds serve as the study's.
4. `study_valleys.py --rules --spread --out out/s54/study` prints this plan's figures of table 1: no dam of 1 km or more, part 3 at most 5 % on average, part 2 as accepted. (`out/s54/check` is the trial's: leave it.)
5. The ledger closes in every segment.
6. Time and peak memory of a 4096² step, with and without fans, two runs each in turn, on mains.
7. The user has looked at a dried lake in the app (M4e's rules on).

Reviews: `/simplify` only if over 500 changed lines; `reviewer`; `/code-review high`, as numerics change.

## Risks
- **The figures move.** Small differences change a world: the trial and this plan give seed 3 4.9 and 1.9 % on dried lakes, and 3.2 and 5.6 % on all low ground. Part 3 is judged on the average over all pairs. If the worlds are not the trial's bit for bit, find the first expression that differs before judging any figure.
- **The move in step 1 changes the deltas' bits.** That is why it is built and tested alone.
- **Small pools stay,** accepted. Seed 3 also has 38 km² of water 0.5 m deep or more at 500 kyr, left of the strait. Show it to the user in the app.
- **A high inlet dams the river above it** (10 m on seed 3 in the trial): the river ponds and fills up behind it in the next steps. The ledger covers it; the look in the app shows it.
- **Older studies.** The new line in `default.toml` makes `study_valleys.py` refuse the folders of S52 and S53, since it compares whole config texts. Their figures are in their studies, the worlds stay, and S55 to S57 compare with `out/s54/study`.
- **Disk:** the 50 m world takes 17 GB, the others 4 GB each; 353 GB are free.

If the plan doesn't fit, stop, write what was found under Execute notes, and tell the user.

## Out of scope
Roughness on lake fans; a bed that slopes to the exit; fans in steps without THE LOAD; deposits that spread beside a river; a limit on a fan's height; the pools; the bay that closes after 500 kyr; the 0.5 m drawing cutoff and the flat-bed flicker; two lakes with one pool; any default other than the new key at 0; running fans on several threads; making `study_valleys.py` accept older configs; deleting trial worlds (the user is asked at the end).

## Execute notes

**2026-12-23, steps 1 to 9 built,** in two sessions (the first was stopped by hand after step 1, as the laptop was turned off).
- **As planned:** 690 tests (668 before). The move of step 1 kept every bit. The built program gives this plan's worlds in every field, on all three seeds.
- **Different from the plan, same results:**
  - A `Fan` is made with its basin, by a second constructor, instead of `into_lake`.
  - `LakeGroups` has no `order`: the sources are sorted in `FanSpace::order`, which the deltas use after the lakes. `make_room_for_fans` (`sim/lakes.hpp`) sizes the space for all lake cells, not for the largest group.
  - Whether a step carries THE LOAD is `ErosionConfig::carries_load`, used by the step and by `lmcli run`.
  - `is_outlet_cell` has an overload by cell index, and `MIN_DELTA_SLOPE` is compared with its Python copy.
- **"Lake-steps ended full"** in the log counts more than in the trial, since a group whose fans leave no open water counts as full, as LEVEL FILL says.

**2026-12-23, the user's look** in the app: the lake that fills on seed 3 from 460 kyr, and the deeper water that stays there, are right.

**2026-12-23 and 24, the reviews.**
- **LEVEL FILL can leave a lake a rounding short of full** (`reviewer` and `/code-review`). `level` comes from the capacity and `open` from the layers after uplift, which are a rounding apart. On made-up lakes that creep alone over-fills, 63 of 2000 groups ended so. In 14 steps of the three worlds there were 0 to 2 such cells a step (level lakes: up to 214), none for two steps in a row. **Numerics are not changed,** as that would move the worlds that were judged; the header says it, a test with fans holds that no such lake stays, and it is a known limit.
- `study_coast.py` gave its older program the new key and could not start; repaired.
- INFLOW must not go by the routing's donors, as one cleanup proposed: the water the app hands to a step has none.
