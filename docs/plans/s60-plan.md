# S60 plan: measures and baseline for M4f

Planned by: Claude Opus 5.6, 2026-12-25
Estimated time: building 35 minutes; checks 1 hour 15 minutes, with the baseline's runs (about 15 minutes, two at a time) beside them
Approved by user: 2026-12-25
Checked before approval: 14 points, 14 changed the plan (one contradiction, one wrong claim, five gaps in the tests, the rest unclear or missing)

## Goal

One command, `tools/python/study_sea.py`, gives M4f's check with pass or fail and the table beside the Marlborough Sounds, for the check's worlds or for saved ones. Today's figures are written down in `docs/studies/s60-sea.md`. Nothing in the simulation, the app or `lmcli` changes. The step: `IMPLEMENTATION.md`, "S60: Measures and baseline"; the check and its table stand above it, under "The check".

## Conventions touched

- **Measures of a map are defined once** (`docs/conventions.md`, Build, tests and tooling): `landform.py` has 549 lines, so the coast's measures go into a third module, `landform_coast.py`. The entry names it and its check script.
- **SEA** (`src/sim/depressions.hpp`), a frozen definition: read, not changed. The measures take the sea that routing found.
- **Real land is compared at equal cell size only.** Elevation tiles stay under `out/`, and scripts that read them run with `python -I`.
- Python arrays are south-up, flat index `j * nx + i`.
- Not touched: config keys, snapshot version (2), second definitions (`check_step.py`, `check_routing.py`), rules that exist twice, golden hashes.

## Approach

Move the trials' throwaway measures into the tools, on the tuple that `landform.cells_of` returns, and write one study script on top of `study_valleys.py`, which already makes the check's worlds and judges M4e's four parts. The baseline uses S57's worlds as they are.

**High sea at 97, 197, 297, 397 and 497 kyr.** The worlds have a snapshot every 10 kyr. The study adds the missing moments as side runs: from the snapshot at 90 kyr 7 kyr on, saved as `h97.lmsnap`, and so on. The run itself goes on from the snapshot at 90 kyr as before, so `study_valleys.py` reads the same files as always.

### What was tried

Scripts and logs in `out/s60/trial/` (not committed).

1. **S57's worlds are today's worlds.** Today's default config gives the text of all seven `config.toml` files in `out/s57/study/runs/` (`config_same.py`), so nothing is run again. From 90 kyr 7 and then 3 kyr on equals S57's snapshot at 100 kyr in all 12 fields, bit for bit, on three worlds (`side.sh`, `left.py`); the files differ only in the program's version text. A side run at 1024² took 20 s with other programs running.
2. **The trials' figures come out again,** but for two flaws of the trial's own script (`compare.py`, `joined.py`, `made.py`):
   - It joined sea cells over 4 neighbours, the simulation joins them over 8 (SEA). So the crook of our coasts reads 4 to 6 % higher than in the M4f draft, 1.48 and 1.45 in place of 1.39 and 1.36. Marlborough's stays 3.0. With 4 neighbours the trial's figures come out exactly.
   - Its labels merged arms with one or two rows of land between them. Marlborough has 7 arms at 200 m cells, not 6.
3. **Marlborough at 50 m cells** can be made (at least 2 samples a cell): sea 52.5 %, crook 3.19.
4. **Cost of the coast measures:** about 1 to 2 s a snapshot at 1024², 4 to 9 s at 2048².
5. **The made-up ground of the tests,** routed by `lmcli`, gives the expected values below with the draft measures, at both cell sizes (`routed_cases.py`, `new_cases.py`, `case13.py`).
6. **A preview of part 1 on S57's worlds** (`base.py`, at 500 against 100 kyr): 18, 25 and 12 % on seeds 1, 2 and 3. The baseline fails part 1, as it should.

### Alternatives dropped

- **Reading high sea at 100, 200, ... kyr,** which needs no side runs. With a sea that changes, 100 kyr is its last moment at the top, and the approved check says 7 kyr after the rise.
- **Marlborough in `compare_real_land.REGIONS`,** as the draft says. `compare_real_land.py`, `study_hillslopes.py` and `study_valleys.py --real` go through that table: the "real range" that earlier values were judged by would change, and those squares are 51.2 km, not 102.4 km. It gets a constant of its own in `study_sea.py` and uses `route_region` unchanged.
- **The trial's arm length** (alternately 4 and 8 neighbours, up to 11 % short). The length of the D8 path is what `landform.py` uses everywhere. The number of arms of Marlborough is the same with both.
- **scipy** for labels and distances: a new dependency for two short searches.

## Steps

The `executor` does steps 1 to 5, the main session step 6. Before the `executor` starts, the main session links `out/s60/runs` to `../s57/study/runs` and `out/s60/dem` to `../sinking/real`. The `executor` runs `study_sea.py` with `--snapshots` only; without the links the other form would make 45 GB of worlds from the start.

### 1. `tools/python/landform_coast.py` (new)

The header defines, in the style of `landform_valleys.py`:

- **sea:** `landform.sea_of`, as a grid `(ny, nx)`. Ground under the sea's height that land cuts off is a lake and does not count.
- **shore:** sea cells with a cell that is not sea among their 8 neighbours, without the map's outermost cells.
- **length at a box size:** the number of boxes of that side that hold shore, times the side; the mean of two grids of boxes, the second moved by half a box (`k // 2` cells) in both directions.
- **crook:** the length with boxes of 200 m over that with boxes of 6.4 km. It is close to 1 for a straight coast (0.89 to 0.97, as the large boxes stick out over the map's edge) and grows as cells get smaller.
- **open water:** the sea cells covered by a disc of radius 1500 m (`round(1500 / dx)` cells) that lies wholly in the sea; beyond the map's edge the map goes on as at its edge.
- **arm:** a part, connected over 8 neighbours, of the sea that is not open water. Its length is that of the longest of the shortest D8 paths from its cells to open water, through sea cells that are not open water (steps of 1 and √2 cells, the step onto open water counted). A part without open water beside it has length 0. Along a row, a column or a diagonal this is the true length, between them up to 8 % more.

```python
FINE_M, COARSE_M = 200.0, 6400.0
OPEN_M = 1500.0
ARM_LEAST_M = 5000.0

def shore_of(sea) -> np.ndarray
def shore_length_m(shore, dx_m: float, side_m: float) -> float
def arm_lengths_m(sea, dx_m: float) -> list[float]      # of every arm, the longest first; empty without
def coast_measures(cells) -> dict[str, float]
    # sea_pct, crook (NaN without shore), arms (ARM_LEAST_M or longer), longest_arm_km (0.0 without arms)
```

`out/s60/trial/coast.py` (`dilated`, `beside`, `boxes`) and `out/s60/trial/joined.py` (`arms_d8`) are drafts to start from. No loop in Python over all cells: the two searches go through the cells of arms only.

### 2. `tools/python/landform_valleys.py`: `valley_widths`

`out/sinking/scripts/valley_width.py`, moved with the same definition: the river cells that drain 20 to 300 km², are not base level, lie over 0 m and are not lake; the direction from the cell to the one 5 links down (cells that end before that go as far as the path goes, and one that has no direction is left out); at right angles to it, on both sides, the nearest cell at each whole number of cells; the first that is `up` metres or more above the river's ground; the two distances added. A side that does not get there within 5 km or the map leaves the river cell open.

```python
def valley_widths(cells) -> dict[int, tuple[float, float]]
    # for up = 20, 40 and 80 m: the median in metres of the cells that are not open (NaN under MIN_BIN_CELLS of them), and the share in % that is open (NaN without river cells)
```

The header gets an entry "valley width" that says the least it can read is two cells.

### 3. `tools/python/study_sea.py` (new)

```
tools/.venv/bin/python -I tools/python/study_sea.py [--lmcli build/release/bin/lmcli]
    [--config configs/default.toml] [--out out/s60] [--jobs 2] [--spread]
tools/.venv/bin/python -I tools/python/study_sea.py --snapshots FILE...
```

- **Worlds:** `study_valleys.CHECK`, and with `--spread` also `SPREAD`, made by `study_valleys.run_world` in `OUT/runs`.
- **`high_sea_run(program, folder, kyr, dt_yr)`:** from `t<i>.lmsnap`, the last one 7 kyr before `kyr` (`i = (kyr - 7) / 10`), as many whole steps as fit into 7 kyr (`7000 // dt_yr * dt_yr` years: 7000, and 5000 with steps of 5000 yr), with the folder's `config.toml` and `--routing`. It writes `part-h.lmsnap`, then `h<kyr>.txt` with what `lmcli` printed, then renames to `h<kyr>.lmsnap`. If both files are there it does nothing. `HIGH_KYR = (97, 197, 297, 397, 497)`.
- **Marlborough:** `MARLBOROUGH = ("Marlborough Sounds", -41.30, 174.00)`, through `route_region` with a config of 102.4 km (`study_accuracy.case_config`, written to `OUT/marlborough.toml`), at the cell counts of the worlds measured: 1024, and with `--spread` 512 and 2048 too. Tiles in `OUT/dem`, downloaded if missing.
- **`sea_verdict(shares)`** for part 1, from each world's sea share at `HIGH_KYR`: each later share in % of the one at 97 kyr, judged by `study_valleys.verdict` with 80 and 120. NaN if there is no sea at 97 kyr.
- **`ledger_ratio(folder)`** for part 3: the largest `|residual| / limit` that the logs `t*.txt` and `h*.txt` print; met up to 1.
- Measuring runs in a `ProcessPoolExecutor(jobs)`, one world a process. No other options.

It prints, and writes to `OUT/tables.md`:

1. **The check,** one column a world and the result: the sea's share at 197 to 497 kyr in % of that at 97 kyr (lowest and highest); the four rows of `study_valleys.check_rows` with their own verdicts; the ledger. Under it one line: `check_step.py` is run by `ctest`.
2. **Beside Marlborough,** at 497 kyr, neither pass nor fail: sea in %; crook; arms of 5 km or longer; the longest arm in km; river cells from 10 km² with slope and room to braid on the ground in % (`braiding_shares`, `ground_room`); crossings per 10 km of low ground (`plain_measures`, all low ground); valley width 20, 40 and 80 m above the river in m.
3. **Also reported:** sea in % at each high sea and at each low sea (80, 180, ... 480 kyr); at 480 and 497 kyr the lowest ground in m and the land that is not lake with more than 10 m of sediment, in % of the map; M4e's parts 1 and 4 at 480 kyr, and part 2 at that time alone (`straight_on` with `NOT_DRAWN`; the classes from `classify` with nothing ever a lake or sea, as part 2 needs no history).
4. **With `--spread`:** table 1 without verdicts and table 3 for `SPREAD`'s worlds, and table 2 once for each cell size with Marlborough at that size. A line says that with steps of 5000 yr high sea is read 2 kyr earlier.

`--snapshots` measures only the files given (saved with `--routing`), runs nothing, writes nothing, and prints table 2 without Marlborough, with the lowest ground, the sediment and M4e's parts 1, 2 at that time alone, and 4 below it. A column is named by the file's path without the folders that all of them share and without `.lmsnap` (a single file by its name), so that `n1024-s2/.../k497` and `n1024-s3/.../k497` stay apart. A real square is a file like any other.

### 4. `tools/python/check_coast.py` (new), `check_valleys.py`, `tests/CMakeLists.txt`

- `check_valleys.routed` takes the number of cells a side from the height grid instead of `N`. Its cases stay as they are.
- `check_coast.py` holds tests 1 to 11 and uses `expect`, `failures` and `routed` from there, with the same arguments and exit status. Tests 12 to 14 go into `check_valleys.py`.
- `tests/CMakeLists.txt`: `python: check_coast.py`, like the test of `check_valleys.py`, with the launcher in front (tsan).

### 5. Comments

The header of `study_valleys.py` says that `study_sea.py` uses its check.

### 6. The baseline and the documents (main session)

- The side runs add 5 snapshots a world, with their logs, to S57's folder, 4.6 GB in all; nothing there is changed.
- `study_sea.py --spread` with a fresh release build of the branch, two jobs, while no other session builds or tests.
- `docs/studies/s60-sea.md`, by Codex (`write-docs`): how to run it, the finding, the tables, what the measures mean, how they differ from the trial's, other cell sizes and steps. At most 100 lines.
- `IMPLEMENTATION.md`, M4f: the figures of the study in the check's table ("Before M4f") and Marlborough's table; crook and arms of the trials corrected here and in decision 6; Marlborough's place in the script.
- `docs/research/sinking-ground.md`: a sentence under its two tables that names the trial's two flaws and the figures as read now. The tables stay.
- `docs/conventions.md`: the entry on measures. `STATUS.md`, `HISTORY.md`.
- No picture and nothing in `README.md`: nothing that a user of the program sees changes.

## Numerics

- Lengths are metres in every definition; cells appear only through `dx`.
- The crook, the arms and the valley widths depend on the cell size. Tables put worlds beside Marlborough at the same cells only.
- Nothing is stepped but by `lmcli`, so no bit of any world changes. `h97` and `t10` both come from `t9`.

## Tests

`check_coast.py`. Made-up ground of 256 x 256 cells, routed by `lmcli route --heights`, at 100 m and at 200 m cells. Sea at -10 m up to x = 8 km, land from there rising from 10 m by 0.001.

| # | Ground | Expected | From |
|---|---|---|---|
| 1 | A straight coast | crook 0.8854 at 100 m, 0.9338 at 200 m (± 0.0001); `arm_lengths_m` is empty | By hand. Rows 1 to 254 are shore. At 100 m boxes of 2 cells: 128 and 127; of 64 cells: 4 and 5; 127.5 · 0.2 / (4.5 · 6.4). At 200 m 254 · 0.2 / (8.5 · 6.4) |
| 2 | Inlets of 800 by 800 m, every 1600 m | crook 1.9 to 2.05 times that of case 1 | By hand: two walls of 800 m for each 1600 m of coast double the fine length, and the large boxes stay the same |
| 3 | A round bay, half a disc of radius 5 km | sea 39.27 km² more than case 1 (± 1 %); length with 200 m boxes 10 km more (± 2 %); no arm of 5 km, longest under 1 km | Area π R² / 2. A curve crosses as many boxes as it is long along the rows and the columns together: 4 R for the half circle in place of 2 R |
| 4 | An inlet 10 km long, 4 km wide or 2.5 km wide | 4 km: no arm of 5 km, longest under 1 km. 2.5 km: 1 arm, 9.2 to 10 km | The disc is 3 km across. In the wide one only the corners are left, (√2 - 1) · 1500 m deep; into the mouth of the other it reaches 1500 - √(1500² - 1250²) = 671 m |
| 5 | An arm 1 km wide and 10, 5.5 or 4.5 km long, at 0, 22.5 and 45° to the row | longest from its length less 0.2 km and one cell, to 1.083 times its length; 1 arm at 10 and 5.5 km, 0 at 4.5 km | The D8 path's length at 22.5° is 1.082 times the true one. The mouth is 1 km wide at 0° and 1.41 km at 45°, so the disc reaches 86 to 177 m into it |
| 6 | Two arms of 10 km, 1 km wide, with 200 m of land between them | 2 arms | Case 5; the trial's flaw |
| 7 | A basin of 3 by 3 km at -50 m, 2 km inland | sea and crook exactly those of case 1 | SEA |
| 8 | The same basin, joined from its south-west cell to the sea by single cells, each touching the next at a corner only | sea more than case 1 by exactly the basin's and those cells' area; exactly one part, 6.93 km long at 100 m and 6.71 km at 200 m (± 0.01) | SEA, 8 neighbours. The path to the basin's far corner: 49 diagonal steps of 100 m cells; 23 and one straight step of 200 m cells |

M4f's check in `study_sea.py`, without a program (`lmcli` replaced by a function, as in `check_studies.py`):

- **9. Part 1:** shares 50, 40, 60, 50, 50 pass; 50, 39.9, 50, 50, 50 and 50, 60.1, 50, 50, 50 fail; no sea at 97 kyr gives "no verdict".
- **10. The ledger:** made-up logs with ratios of 0.2 and 0.9 give 0.9 and pass; one of 1.1 in an `h` file fails.
- **11. High sea:** for 197 kyr the run starts from `t19.lmsnap` and lasts 7000, 7000 and 5000 years at steps of 500, 1000 and 5000 yr; with both files there nothing is run; with the snapshot alone it is run.

`check_valleys.py`, new cases for `valley_widths` on valleys without a floor, 100 m cells:

- **12.** Walls of slope 0.03, a fall of 0.01 along the valley, at 0 and 45°, at least 20 river cells of 20 to 300 km²: 20, 40 and 80 m up the median is 2 · up / 0.03 = 1333, 2667 and 5333 m, asked from 1 cell less to 3 cells more (whole cells, and a river cell's mean height is over the valley's lowest line).
- **13.** Walls of slope 0.01, a fall of 0.003, at 0°: 20 and 40 m up 4000 and 8000 m with the same limits; at 80 m every river cell is open (it would take 8 km), and the median is NaN.
- **14.** Which river cells count, on case 12's map at 0°: with every river cell's drainage area set to 19 or 301 km², or all river cells made lake, or their ground put at 0 m, none is left, and median and open share are NaN; with 21 and 299 km² the figures are those of case 12.

Each is seen to fail once: (1) only one grid of boxes; (2) the coarse size for both lengths; (3) a disc of 6 km radius; (4) one of 2 km and one of 1 km; no sea beyond the map's edge (caught by 1); (5) steps of 1 along diagonals, and the limit at 4 km; (6) the trial's labels; (7) every cell at or below 0 m as sea; (8) the trial's `flood` over 4 neighbours in place of `sea_of`, and parts labelled over 4; (9) shares of the map in place of shares of the first; (10) `t*.txt` only; (11) 7000 years always; (12) one side only; (13) open cells counted as 10 km; (14) each limit left out.

Must not change: every test there is now, `check_valleys.py`'s cases included. No golden hash and no pinned value changes.

## Done when

1. `cmake --preset debug && cmake --build --preset debug && ctest --preset debug --output-on-failure` passes with one test more, then `release` and `tsan` too.
2. `study_sea.py --snapshots` on the trials' files (`out/sinking/marl/compare/maps/`, `out/sinking/runs/n1024-s2` and `n1024-s3`, folder `broad0.5-level120-pause10`) gives:

   | | Sea, % | Crook | Arms | Longest, km | Room, % | Crossings | Width 20 / 40 / 80 m up |
   |---|---|---|---|---|---|---|---|
   | `marl-n1024-mean` | 51.9 | 3.01 | 7 | 43.3 | 26.6 | 3.68 | 1000 / 1300 / 1600 |
   | `marl-n512-mean` | 51.0 | 2.74 | 7 | 43.7 | 27.9 | 3.93 | not measured in the trial |
   | seed 2, `k497` | 49.6 | 1.48 | 0 | 4.0 | 0.3 | 4.32 | not measured in the trial |
   | seed 3, `k497` | 55.4 | 1.45 | 1 | 5.4 | 0.5 | 2.96 | not measured in the trial |
   | seed 2, `k297` | not measured | | | | | | 200 / 400 / 700 |
   | seed 3, `k297` | not measured | | | | | | 200 / 400 / 700 |

3. `study_sea.py --spread` prints all tables. M4e's parts are those of `docs/studies/s57-values.md`: 48.8 / 57.6 / 46.7, 3.2 / 4.0 / 3.7, 3.6 / 2.6 / 2.4 (3.1 over all pairs) and 21.4 / 25.3 / 19.1 %. Part 1 fails on all three seeds; the ledger is met.
4. A second start of the same command runs `lmcli` for Marlborough only.
5. The study is written, and `python3 tools/python/check_docs.py` passes.

## Risks

- **The UI session works on the same laptop** (load 20 while this was planned). At most two heavy jobs together, so the study waits until it is quiet. Its branch changes `STATUS.md`, `IMPLEMENTATION.md`, `docs/conventions.md` and `tests/CMakeLists.txt` too; whichever merges second settles the conflicts.
- **The study takes long,** as each world's 51 snapshots are read for M4e's part 3 (about 80 s a world in S52, four times that at 2048²). That is accepted; what S60 adds should stay under 30 s a world at 1024².
- **An arm hangs on a single cell** where water joins at a corner only (seed 3's arm of 5.4 km). The count of arms is reported, not judged, and the longest arm stands beside it.
- **A figure in "Done when" 2 differs.** Stop and report which; don't bend the definition to fit.

## Out of scope

- Any change to `src/`, `apps/`, `shaders/`, a config or `lmcli`.
- A sea level other than 0 in the measures: S62 moves it, and changes `sea_of` with it.
- Reading worlds of the trials as a whole run (other names, no snapshot every 10 kyr): `--snapshots` reads their files.
- Other real coasts, a picture of the coast, the trial's other measures (arms per 100 km, steep coast, smooth ground).
- Why our valleys are narrow (an open question of its own), and any judgement on the baseline beyond pass and fail.

## Execute notes

**The `executor`'s deviations** (2026-12-25)
1. It ran `study_sea.main()` as a whole on four tiny worlds of its own (64 and 128 cells a side) in a scratch folder, deleted since, to see all tables once. Nothing in `out/s57` or `out/sinking` was written.
2. The rows on valley width also give the open share, in brackets.
3. Two tests were made stronger: the 5 km limit is written out in the test, and the area in cases 7 and 8 comes from `coast_measures`.

**After `/simplify`** (no figure changed: every measure compared on seven maps, the tables of "Done when" 2 word for word)
1. The step that runs on from a snapshot is one function, `study_runs.run_on`, for `run_segments` and `high_sea_run`. It writes `part-<name>.lmsnap` first, so `part-h97.lmsnap` and the like in place of one `part-h.lmsnap`.
2. `study_coast.touching` moved to `landform_coast.py`, for the arms and for `study_coast.py`.
3. `study_valleys.py` has `checked_floors` and `judged_table`, which `study_sea.py` uses too, and `run_world` returns its folder. `study_plains.classify` can be called without a history.
4. Marlborough's config is the default with its width changed (`replace_key`), not `case_config`, whose cells and step did not count.
5. `valley_widths` has no case for a cell without a direction: a river cell that is not base level always has one (`direction_down`, shared with `floor_widths`).

**After Codex's review** (nine findings, six held up)
1. The crook is not read (NaN, "-" in the tables) where 200 m is not a whole number of cells. A new test, `check_cells`.
2. The valley widths look at most 5 km far at every cell size; before, 5040 m at 120 m cells. At 50, 100 and 200 m nothing changes. A new case in test 13.
3. With `--spread` the tables beside Marlborough hold all worlds of a cell size, the check's too.
4. Tests 6, 9 and 10 are sharper: one row of land between the arms at 200 m cells, a sea that is lost only at 497 kyr, and a `t` log over the limit beside `h` logs under it.

**After the `reviewer`** (four findings, all held up)
1. Part 3 cannot print "fail": `lmcli` refuses a run whose ledger does not close, so the command stops there without tables. That stays, as no such world should be measured; the header and the study say so.
2. The test of the ledger did not have the case that note 4 above names; now it has.
3. The study said that rivers lie as close together as in the Sounds in all three worlds; seed 1's lie closer. Its side runs take 4.7 GB, not 4.4.
4. `STATUS.md` and `HISTORY.md` are written once the user has approved the step.
