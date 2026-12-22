# S52 plan: measures and baseline for M4e

Planned by: Opus 5.6, 2026-12-21
Approved by user: 2026-12-21

## Goal
One command, `tools/python/study_valleys.py`, gives the four parts of M4e's check for the check's worlds with pass or fail, and what is reported beside them. Today's figures are written down in `docs/studies/s52-valleys.md`. No change to the simulation. The step: `IMPLEMENTATION.md`, "S52: Measures and baseline".

## Decided at the start
- **Part 1 (user, 2026-12-21): the stored width decides from S56 on**, and the width read from the ground is printed beside it. Until S56 there is no stored width, so the ground's figure stands in. S52 builds no reading of a stored width: S56 adds it with the field.
- **Part 4's floor follows from that:** from S56 on, the stored width is four water widths or more, as in the trial that the 15 % was judged by. Until then it is S47a's room: the ground stays within 1 m of the bed for two water widths on the narrower side.
- **Gravel (user, 2026-12-21): the sediment thickness as the cell stores it**, 0.3 m or more. Not gathered on the floor, which would double the figure when the cells get twice as large.
- **Snapshots: all are kept**, one every 10 kyr (84 MB each at 1024², 336 MB at 2048²), and no thinning code is written. 522 GB are free. Old trial runs are deleted by hand, with the user's agreement.
- **A width law only.** The step's draft also names the depth law. No part of the check uses it, so it is left to S56.

## Conventions touched
- **Measures of a map are defined once, in `landform.py`** (Build, tests and tooling). `landform.py` has 535 lines, so the valley measures go into a second module, `landform_valleys.py`, and the convention names both.
- **Rules that exist twice:** the WIDTH LAW (`core/view3d.hpp`) gets a Python copy; `tests/test_python_copies.cpp` holds its two constants.
- Real land is compared at equal cell size. Downloads stay under `out/`. Scripts that read them run with `python -I`.
- Python arrays are south-up. Index `j * nx + i`.
- Not touched: frozen definitions, config keys, snapshot version, `check_step.py`'s second definitions.

## What was tried first
Scripts in `out/s52/trial/` (not committed).

**1. The trials' figures come out again** on the saved worlds (`check.py`, 500 kyr, 100 m cells):

| | Seed 1 | Seed 2 | Seed 3 |
|---|---|---|---|
| Floors of 100 m or more, 100 to 300 km² | 1.8 % | 1.9 % | 2.0 % |
| Straight, low ground | 10.8 % | 13.5 % | 15.7 % |
| Over the line at 5 Q | 52.9 % | 46.9 % | 46.2 % |
| ... with room | 0.76 % | 0.40 % | 0.69 % |
| ... and 0.3 m in the cell | 0.03 % | 0.00 % | 0.00 % |

Straight on dried lakes: mean 17.4 % over the 11 pairs of seed and time with 50 km² or more (9 to 55 %).

**2. What the floor measure reads on made-up valleys** (`made_valleys.py`: flat floor, straight walls, 8 x 8 samples a cell, routed by `lmcli route --heights`). Median reading in m, for walls of slope 0.15, 0.3 and 0.6, all directions together:

| True floor, m | 100 m cells | 50 m cells |
|---|---|---|
| 0 | 58, 33, 0 | 35, 29, 7 |
| 100 | 70, 42, 33 | 94, 79, 54 |
| 150 | 102, 70, 30 | 145, 127, 105 |
| 200 | 154, 107, 92 | 195, 174, 156 |
| 300 | 253, 209, 190 | 295, 276, 258 |

So at 100 m cells "100 m or more" needs a true floor of 150 to 200 m, and at 200 m cells the measure reads noise. The 50 m column is from the first run, which let a few hillside cells in.

**3. The real squares at 50 m cells** (`real50.py`), floors of 100 m or more at 100 to 300 km²: Oregon 62, San Gabriel 26, Appalachia 9, Betics 32, Ticino 35 % (at 100 m cells 51, 35, 8, 31, 31 %). So 30 to 60 % still fits real land when the floors are read better.

**4. The saved runs are today's program.** The last 10 kyr of seed 2 run again: every field and scalar is the same; the files differ only in the version text (`-dirty`). All seven `config.toml` in `out/valley/runs/` equal the texts the study will make, so `run_segments` takes them as they are.

## Approach
Move the throwaway measures into the tools on `landform.py`'s `cells_of` tuple instead of S47a's `World`, reuse `study_plains.py`'s classes and history, and write one study script. Dropped: adding to `landform.py` (it would pass 600 lines); a file of masks in place of old snapshots (code for disk space nobody lacks).

## Steps

### 1. `tools/python/landform.py`
- New `link_moves(snapshot, receiver)`: each cell's D8 move as `di + 3 * dj`, taken out of `plain_measures`, which calls it. No figure changes.

### 2. `tools/python/study_plains.py`
- `history(folder, segment_yr, times_kyr=TIMES_KYR)`: reads up to the last of `times_kyr` instead of `END_YR`. Its callers stay as they are.

### 3. `tools/python/landform_valleys.py` (new)
The header docstring defines each measure in words, as `landform.py` does, with the table of trial 2 in short (what a true floor reads as). Port from `out/valley/scripts/floor.py`, `out/s47a/world.py` (`room`, `piece`) and `out/valley/scripts/trial_rock.py` (`unevenness`), with the same rules and constants:
- `RIVER_WIDTH_COEFFICIENT_M = 7.2`, `RIVER_WIDTH_EXPONENT = 0.5`; `river_width_m(discharge)`.
- `valley_rivers(cells, area_m2)`: river cells with a channel piece: not a root, and neither the cell nor its receiver is sea or under `DRAWN_DEPTH_M` of lake or more.
- `floor_widths(cells, index)`: per cell whether it is in a valley (both sides rise `WALL_M` = 50 m within `FAR_M` = 1500 m) and the floor `F = max(0, 2 W(5 m) - W(10 m))`. The section is at right angles to the direction to the cell three steps down, sampled every half cell, bilinear. Water counts at its surface, the sea at 0.
- `room_beside(cells, index)`: metres on the narrower side within `ROOM_RISE_M` = 1 m of the bed, up to three link lengths.
- `over_braiding_line(slope, discharge)`: `slope > 0.0125 (5 Q)^-0.44` (Leopold & Wolman 1957, 5 times the mean flow; `docs/research/s47a-braiding.md`).
- `unevenness(cells, index, in_valley, width)`: 90th over 10th percentile along 5 km downstream from cells of 30 km² or more in a valley, and turns per 10 km; the rules of `trial_rock.py`, with every second start for all maps.
- `floor_table(cells)`: per bin of area (10, 30, 100, 300 km² and up) the cells in a valley, the median and the share from 100 m; by soft and hard rock at the bed where the map has layers (`read_layers`, `rock_factors`). A bin under 20 cells gives none.
- `braiding_shares(cells)`: of the river cells from 10 km² the shares over the line, also with room, and also with `GRAVEL_M` = 0.3 m of sediment.

### 4. `tools/python/study_valleys.py` (new)
- Options as the other studies: `--lmcli`, `--config`, `--out` (`out/s52`), `--jobs 3`; `--spread` adds the four worlds below; `--real` adds the real squares.
- Worlds in `OUT/runs/<name>`, 102.4 km, 500 kyr, `run_segments` every 10 kyr. The check: `n1024-s1`, `-s2`, `-s3`. The spread: `n512-s1`, `n2048-s1`, `n1024-s1-dt500`, `n1024-s1-dt5000`. Names and config edits as in `trial_runs.py`, so that finished runs are taken.
- Measuring runs in processes, one world each, `--jobs` at once.
- Writes `OUT/tables.md` and prints it:
  1. **The check:** a row per part with what is asked, each seed's figure and pass or fail. Parts 1, 2 and 4 must hold on every seed. Part 3 is the mean over all pairs of seed and time (every 50 kyr, 200 to 500) with 50 km² or more of dried lake bed; with no such pair it says so and gives no verdict.
  2. **Beside it:** crossings and the largest river's share; floors by area and by rock; unevenness; the steps of part 4 (line, room, gravel); dried lakes by time.
  3. **`--spread`:** the same figures without a verdict. Floors at 200 m cells are marked as not readable.
  4. **`--real`:** the five squares of `compare_real_land.py` at 100 and 50 m cells (floors, unevenness, line and room) and the three plains of `study_plains.py` at 100 m (straight share, crossings), through `route_region`. No gravel: elevation says nothing of it.

### 5. Tests: `tools/python/check_valleys.py` (new), run by `ctest`
As `drive_world.py` is: `--lmcli $<TARGET_FILE:lmcli> --out <test tmp>/valleys`, with the emulator in front. It exits 1 and names the case if one is off. Maps of 160 x 160 cells; only cells more than 20 from the edge count.

### 6. `tests/test_python_copies.cpp`
Two checks: the width law's coefficient and exponent.

### 7. Runs and documents (main session)
- `out/s52/runs` is a link to `out/valley/runs`. Only `n2048-s1` has to be run on, from 300 to 500 kyr (about 7 GB more).
- `docs/studies/s52-valleys.md`; the choices above under S52, and "Today" in M4e's table at 500 kyr on all seeds, in `IMPLEMENTATION.md`; part 1's and part 4's wording in `PLAN.md`; in `docs/research/valley-floors.md`, section 1.4, a dated note on what the measure reads; `docs/conventions.md`; the study's command in `README.md`; `STATUS.md` and `HISTORY.md`.

## Numerics
Nothing in the simulation changes, so all pinned hashes and results stay. The measures are float64 numpy. The discharge is the snapshot's `discharge_m3_s`.

## Tests
In `check_valleys.py`; the figures in brackets are the trial's (`tests_try.py`):
- **Floor, 50 m cells, walls 0.3, at 0, 30, 45 and 90 degrees:** no floor reads under 50 m (7 to 40); 200 m reads 160 to 185 (170 to 176); 300 m reads 260 to 285 (272 to 277). So a diagonal valley reads as one along a row.
- **Floor, 100 m cells:** a true 100 m floor reads under 100 m, a 300 m floor 190 to 265 (197 to 259). This pins the bias that the docs state.
- **Room, on cells made by hand without routing:** a link along a row and one along a diagonal, with a cross-section that reaches 1 m at a known distance: exact.
- **Straight reaches:** a valley along a row, a column and a diagonal is 100 % straight; one at 22.5 degrees and one that bends (amplitude 300 m, wavelength 1500 m) 0 %. With every cell once a lake, the same share comes out for "dried lake bed".
- **Part 4:** a wide floor on a slope over the line passes with 0.3 m of sediment and fails with 0.29 m; a V valley fails.
- **Unevenness:** near 1 for a constant floor, 1.5 or more where the floor changes between 200 and 400 m every 2 km (50 m cells). Not tried; if the figure is off, report it rather than fit the limit.
- All existing tests stay unchanged.

## Done when
1. `tools/.venv/bin/python -I tools/python/study_valleys.py --spread --real` prints the tables, and they give:
   - the table of trial 1 and the 17.4 % (11 pairs);
   - crossings of 3.47, 3.33 and 3.03 per 10 km;
   - the real squares' shares at 100 to 300 km²: 51, 35 to 36, 8, 31, 31 % at 100 m cells and those of trial 3 at 50 m;
   - unevenness of 15.4 (San Gabriel), 5.1 (Betics), 10.9 (Ticino) and about 1.1 on ours;
   - straight shares of 4, 0 and 14 % on the Texas, Kansas and Yazoo plains.
   The widths by Turowski's law (research document, 1.6 and 1.7) are not among them: they are S56's.
2. `study_plains.py`'s measures on `n1024-s1` at 500 kyr are the same before and after step 1.
3. The debug build and all of `ctest` pass, `check_valleys.py` among them.
4. The baseline is written in `docs/studies/s52-valleys.md`.

## Risks
- **A figure does not come out again.** S47a's `World` takes sea and bed slightly differently from `cells_of`. Find the cells that differ and report; don't tune a constant.
- **Memory at 2048²:** `plain_measures` builds Python lists of 4 million cells. If three processes at once are too much for 31 GB, measure that world alone.
- **Time:** one 1024² world took about 80 s to measure, most of it reading 51 snapshots, with other programs running. If the check's three worlds take over 3 minutes together, say where the time goes.

## Out of scope
Any change under `src/`, `apps/`, `shaders/` or `configs/`; the width law's move out of `core/view3d.hpp` (S56); a stored width; the depth law; Turowski's law; pictures of the maps; thinning of snapshots; a better floor measure for 100 or 200 m cells.

## Execute notes

Built 2026-12-21 and 2026-12-22. The laptop stopped without a shutdown near the end of the first evening, while the study ran; the sources were whole, test and study outputs of the last minute were empty and were made again.

- **As planned:** every figure of "Done when" 1 comes out again: trial 1's table, 17.4 % over 11 pairs, the crossings, the real squares at both cell sizes, the unevenness and the plains. `study_plains.py`'s measures on `n1024-s1` at 500 kyr are the same byte for byte before and after.
- **Five cases of `check_valleys.py` were off at first, all through the made valleys, not the measures.** (1) Unevenness, both cases: the rivers were picked before the drainage area was raised, so under 10 stretches counted. (2) The wide floor of part 4: at 300 m and 100 m cells the neighbour of one of the two rows of river cells reaches past the foot of the wall, so the floor is 500 m now. (3) Dried lakes, two valleys: river cells in pits that hold water today are lakes of today by `classify`, so the count asked is that of the river cells that are not.
- **Unevenness, not tried before the plan:** 1.00 for a constant floor and 2.16 for the changing one (at most 1.1 and at least 1.5 asked).
- **Memory and time:** the 2048² world takes 53 s alone and 1.5 GiB at the peak; the whole study with `--spread --real` one minute with three processes, once the worlds are there.
- **Changed by `/simplify`,** figures the same on 20 maps (the seven worlds and the 13 real maps): `floor_table` and `unevenness` take the floors that `floor_widths` gave, and `unevenness` raises them to the river's width itself; `hard_rock` in `landform.py` serves `hillslopes_by_surface` too; `study_plains.py` has `measure_rows`. Part 1's figure at 200 m cells is marked as not readable as well.
- **Changed after `/code-review`:** the room beside a river takes the surface of a lake as its height. S47a's rule, which the plan ported, took any water as level with the bed. No figure changes: at most 8 river cells a map read another room, and none changes its verdict.
- **Steps of 5000 yr give another world** (a third fewer river cells from 10 km², and 22 % of those on low ground on straight reaches, against 11 %): `docs/studies/s52-valleys.md`.
