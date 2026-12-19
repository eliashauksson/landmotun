# S46f plan: shores without straight sills

Planned by: Fable, 2026-12-19 (the effort was not read in the session, `model-workflow.md` sets high; the advisor tool was on and was called)
Approved by user: 2026-12-19
Second round planned by: Fable, 2026-12-19 (the effort was not read in the session; no advisor)
Second round approved by user: 2026-12-19

Two execute sessions. The first stopped (Execute notes). **The second reads "Second round" at the end first:** it replaces the first round's rule for the water depth, says what of the built work stays (all of it) and what is left to do.

## Goal

Why: on a new map the user saw a lake whose shore had two dead straight pieces that met at a right angle, with a dark bank outside, like a dam (`STATUS.md`, Open questions, 2026-12-16). It is S46b's rule (SHORES, `src/detail/ground.hpp`): water is drawn only up to the lines between the shore cells' centres, and the ground is raised to the lake's level on them. Those lines are straight and follow the grid. Step: `IMPLEMENTATION.md`, M4d, S46f. It changes only `lm_detail`, not the simulation.

Where a shore is held, the line it is held on leaves the grid: it is moved towards the lake by noise, so the shore there wanders like the free shores beside it, and the bank behind it falls gently. The straight shores are counted before and after with `lmcli detail`.

Decided by the user, 2026-12-19:

1. **The held line moves towards the lake only, by noise** (below, THE MOVED LINE), by up to a third of a cell: `shore_shift = 0.5`. Not outwards: water would pass a lake's spill cell and stand on the slope below it (dropped at S46b), and where water may be drawn at all, the tiles' bounds and level 0's rule would all change.
2. **The bank on the dry side of the line falls at 0.2,** a constant of its own, `shore_bank_slope`. The floor under water and the cap keep `shore_slope = 1`: a gentler cap would press down steep free shores.
3. **Both limits stay:** water at most half a cell from a wet cell, dry ground at most half a cell from a dry one. A lake too shallow to be drawn stays dry ground.

Found in the plan session (throwaway probes and a prototype copy of `ground.cpp`, outside git; pictures and lists in `out/s46f/`). New default map, level -5, unless said:

- **The rule makes the straight shores.** Of 21 382 lines between two neighbouring shore cells' centres, 5727 are held somewhere, and water stands within one point of the line along 1585 cell lengths (7 %). On 927 lines it does so along more than half: 814 single, 52 runs of 2 cells, 3 of 3, and 102 right-angled corners. Examples: cells 229..242 x 294..307 (a 3-cell straight south shore) and 164..177 x 178..191 (a small lake with a square end).
- **Why the water reaches the line is not a dip in the ground:** the lake wants to be larger. Of the lines with water along 75 % or more, 45 % have an end cell that is a lake cell too shallow to be drawn, and 49 % one under 0.5 m above the lake. With floor and cap left out the shore is just as straight, since water is drawn only in a square with a wet corner.
- **The bank is low.** An eighth of a cell outside the line the ground is over 1 m below it at 10 % of the held points with water at them, over 3 m at 6 points and nowhere over 6 m (also seed 1 after 100 and 990 kyr and seed 2 after 25 kyr, and the same with the ground from before S46g).
- **The user's lake was not found:** its seed and map size are not known. By the bends of the river beside it its straight pieces are about 2 cells long, which fits.
- **The prototype of the rule below** (`out/s46f/r-sheet.png`, `c-sheet.png`: today, shift 0.5, shift 1.0; `c-slopes-zoom.png`: bank 1, 0.2, 0.05):
  - Along 199 held stretches of one cell length, the shoreline's distance from the centre line changes by 0.017 cells at least, 0.067 at the median and 0.31 at most; with today's rule it is 0 on half of them. The probe looked for water up to half a cell along the normal and left out a stretch where any point had none, so these are the stretches away from a lake's corners (199 of the 330 it followed with today's rule). At a corner the shore turns away from the line altogether (Approach, Corners).
  - A dry point behind the first water, seen from the centre line: at 0.4 % of those stretches' points, 3.9 % today. So away from corners the moved line makes no pools of its own; corners were not counted.
  - Dry cells within a cell of a shore cell that are raised by over 1 m somewhere (level -3), today's rule, then the moved line with a bank of 1, 0.2 and 0.05: new map 83, 372, 1122 and 1895 of 43 829; seed 1 after 100 kyr 3, 10, 33 and 58 of 5454; seed 2 after 25 kyr 1, 14, 57 and 106 of 5758. None over 5 m but one at 0.05; at 0.2 the most is 4.5 m.
  - The drawn water shrinks by 0.6 % of its area on the new map and 0.1 % on the other two, sea included.

## Conventions touched

`docs/conventions.md`, Rendering:

- **Detail is the ground finer than a cell:** the entry stays true as worded (HELD, SHORES); add that a shore is held on a line moved by noise of the place (THE MOVED LINE), not on the grid.
- **Five 3D rules exist twice:** not changed. SHORES exists once, in `lm_detail`; the shaders read tiles.
- **What `--check-shading` covers:** not changed in wording; the shore scenes' pixel counts may move.
- **Parallel code** (Stepping): tiles are made on threads, so the tsan preset is run.
- **Not touched:** frozen definitions (the noise definition is used, not changed), config keys, the snapshot, Python second definitions, `shaders/`, `src/core`, `src/render`, `src/sim`, `src/session`, the panel.

## Approach

All in `src/detail/ground.*`. A point's ground, depth and drawn level stay a pure function of the place.

Header text for `ground.hpp`, in SHORES (reword freely, keep the content):

```
THE MOVED LINE. A shore that is held would follow the lines between the shore cells' centres,
straight and along the grid. So the line it is held on is moved towards the water by noise:
  n1, n2, n4   gradient noise of sim/noise.hpp on 1, 2 and 4 lattice cells along a cell, at
               p = (u + 0.5) M, q = (v + 0.5) M, with the gradients as they are: not TIED and
               not scaled. Each is within sqrt(2) / 2.
               shore seed  = splitmix64_mix(seed ^ 0x73686f72655f5f5f)             ("shore___")
               octave seed = splitmix64_mix(shore seed + n SplitMix64::increment), n = 1, 2, 3
  m    = 0.5 + 0.4 n1 + 0.2 n2 + 0.1 n4          between 0.005 and 0.995
  s'   = s - shore_shift m (1 - |s|)
s' rises with s, is 1 where s is 1 and -1 where s is -1, and is 0 where
s = shore_shift m / (1 + shore_shift m): up to a third of the way from the shore cells'
centres to the wet ones, a sixth on average. m is of the place alone, the same on every level.

  floor  = L - k dx |s'| / (1 - |s'|)      k = shore_bank_slope where s' < 0, shore_slope
                                           where s' > 0; none where |s'| = 1
  cap    = L - shore_least_depth_m + shore_slope dx (1 - s') / s'       none where s' <= 0
  ground = min(max(S, floor), cap)
  water depth = W - ground, at most 0 where s' <= 0      (replaced: Second round, Approach)
```

What follows, and is tested:

- **Held back.** On the moved line the ground is at least L, and no water is drawn beyond it. So where water ends, the ground is at its level or above.
- **Limits.** `s' <= s`, so water still ends at or before the lines between shore cells' centres. `s' = 1` exactly where `s = 1`, so the lines between two wet centres are under water as today. Water is still drawn only in a square with a wet corner (W is unchanged).
- **No step.** Floor and cap are L and none at `s' = 0` as they were at `s = 0`, and gone at `|s'| = 1`. `m` has no step (the noise has none), and `s` is as before.
- **Corners.** In the square at a lake's corner three centres are shore cells and one is wet, so `s = fx fy`, counted from the corner opposite the wet one, and the moved line is the curve `fx fy = c` with `c = shore_shift m / (1 + shore_shift m)`. It cuts the corner off: from a point of a centre line with `fx < c` the normal meets no water in that square, and just past it the water is `c / fx` away. So beside a corner the shore leaves the line by up to a cell, and the right angle becomes a curve.
- **Behind the line** the ground is no longer raised to L on the centre lines: it may lie below the lake by up to `shore_bank_slope dx shore_shift / (1 - shore_shift)` there (20 m on 100 m cells; in fact the free ground there is mostly within 0.5 m of L). In a square of four shore cells (`s = 0` all over) the ground was a flat at L where it was lower; now it is the free ground above that floor.
- **Levels.** Holding still depends on the place and on S alone, so a vertex has the same ground, depth and level on every level below 0. (True of the vertices' values; that the shore drawn between them follows the line on every level was not, and is the Second round's subject.)
- **Bounds.** The floor stays at or below L and the cap at or above `L - shore_least_depth_m`, so `surface_bound` (`src/detail/tile.cpp`) holds as it is.

L and its division by the share of the weight keep using `s`, not `s'`.

### Alternatives dropped

- **A line moved to both sides, or a limit further out:** decision 1.
- **Shallow lake cells drawn as water below level 0:** it would mend the 45 % of straight pieces that end in one, not the 49 % beside cells just above the lake, and it undoes S46b's decision 3 (the same rule on every level; the cut-off hides lakes that come and go on filled beds).
- **Noise added to the floor's height in place of the line's place:** the shore then lies where the raised floor meets L, which is the same moved line, plus a rim that stands above the lake.
- **The ground's own octaves as the noise:** they are TIED, scaled by the roughness (0 on wet cells) and go down to the level asked for, so the line would differ between levels.
- **One slope of 0.2 for floor, cap and bank:** not tried; by reading, the cap would cut steep free shores lower.

## Changes

Order matters: step 1 is committed and built before step 2, so that "before" comes from the same tool.

1. **`apps/lmcli/detail_command.cpp`** (a measuring line; no change to the ground yet). For every pair of neighbouring shore cells along x and along y inside the box (`side` is 0 at both centres), at the level's points on the line between their centres: the point counts if water is drawn at the level's next point on either side of the line (`at().water_depth_m > 0`). One more line of output: `shore lines: water stands at N of M cell lengths between shore cells' centres; L lines over half, the longest straight run R cells`, where a line is "over half" if more than half its points count and a run is such lines end to end in one row or column. Keep `add_cell` as it is; this is a function of its own beside it, summed per row like `shore_figures`. Update the `detail` help text in `main.cpp`.
2. **`src/detail/ground.hpp`:** the header as above, in SHORES, THE SURFACE (`s'` for the depth's limit) and the sentence under SHORES that says the ground on a line between two shore cells' centres is at least L (it is so on the moved line). Constants, each "no source": `inline constexpr double shore_shift = 0.5;` and `inline constexpr double shore_bank_slope = 0.2;` beside `shore_slope`, whose comment becomes "of the floor under water and of the cap". `DetailGround` gains:
   - `double moved_side(double u, double v) const;  // s'`
   - private: `std::vector<Octave> shore_octaves_;  // n1, n2, n4, where the box has a shore cell`
3. **`src/detail/ground.cpp`:**
   - `add_octave`'s lattice loop becomes a function that makes an `Octave` for a number of lattice cells along a cell, a seed and a box, given what a lattice point's gradient is; the ground's octaves (TIED, scaled) and the three shore octaves (the gradient times 0.4, 0.2 or 0.1) both use it. `octave_at` reads both kinds.
   - The shore octaves are made only if a cell of the box has `side` 0; `moved_side` returns `s` where `|s| = 1`, and reads them otherwise.
   - `at()`: `s'` in place of `s` in the floor, the cap and the depth's limit, with the bank's slope where `s' < 0`. The floor, cap and depth move into a function of their own so that `at()` stays under 60 lines.
4. **`src/detail/tile.cpp`:** no change. Say in the summary that the bound cases pass unchanged.
5. **Tests** (below): `tests/detail_maps.hpp` for the new map; the two new cases in a file of their own, `tests/test_detail_shores.cpp`, added to `tests/CMakeLists.txt`, with the helpers they share with `test_detail.cpp` (`shore_maps`, `over_map`, `held_level`, `Corners`, `is_wet`) moved to a header beside `detail_maps.hpp`. `test_detail.cpp` is 989 lines already.
6. **Documents:**
   - `docs/conventions.md`: the entry above.
   - `IMPLEMENTATION.md`, S46f: "Decide at the start" becomes "Decided (2026-12-19)" with the three choices, and its first paragraph says why the water reaches the line (shallow margins, not a dip). S47, "Watch out for": a lake's water ends up to a third of a cell short of its spill cell's centre, so the outlet channel cuts through the moved line.
   - `README.md`, the limit at line 295 (the ground between the cells): where a shore is held, it runs on a line moved by noise, and lakes are drawn slightly smaller there. Roadmap if it names S46f.
   - `src/io/settings_help.cpp`, the ("view", "detail") entry, only if it says where a held shore runs.
   - `STATUS.md`, at approval: Current step, Done, Next action (S47); Known limits, the first entry under "The ground finer than a cell": no straight sill, the new held-cell figures, `shore_shift` and `shore_bank_slope` without a source, dry ground behind the line below the lake, lakes drawn smaller; the Open question on the user's picture goes; Not yet checked gets the by-eye item.
   - `HISTORY.md` with the model lines.
   - No picture of `docs/images/` shows a shore close up; if `hero-3d` or `app-3d` changes, retake it (`docs/images/README.md`), else say they are the same.
- **Not changed:** `shaders/`, `src/render`, `src/core`, `src/sim`, `src/session`, the app, smoke checks, configs.

## Numerics

- No simulation code changes: ledger, snapshots and both Python checks are not affected.
- **Bit for bit as before:** levels 0 and up, and detail switched off; below level 0, every point with `s = -1` or `s = 1` (no shore cell among the corners of its square, or four wet ones), and the free ground everywhere.
- `m` uses only +, -, *, / and `std::floor`, as the ground's noise does. With `|n| <= sqrt(2) / 2` the sum is within 0.495 of 0.5, so `m` is never 0 or 1 and needs no clamp.
- `1 - |s|` is exactly 0 where `s` is 1 or -1, so `s'` is exactly `s` there and the limits hold exactly, not to a tolerance.
- Units: `shore_shift` has none (a share of the way between centres); `shore_bank_slope` is metres of height per metre on the ground.
- **The mean:** exact to rounding on every dry cell that is not held, as now. More cells are held (the strip between the centre line and the moved line is raised to the floor); measured, not bounded.
- **Budgets:** a tile at most 1 ms on one thread (0.15 to 0.39 ms now); frame times as S46c's; tile memory unchanged (say so).

## Tests

`tests/test_detail.cpp`, the new map in `tests/detail_maps.hpp`:

- `low_bench_map()`: 100 m cells; a lake at 30 m, 2 m deep, 8 x 6 cells, with a ring of dry cells 0.1 to 0.4 m above it (set by hand, not flat) and ground 6 to 9 m higher behind. Its shores are straight for 6 and 8 cells and meet at four right-angled corners. Added to `shore_maps()`.

Cases:

- **A held shore leaves the grid** (new): on `low_bench_map` and `shallow_margin_map`, for every line between two neighbouring shore cells' centres where the free ground is below L at 12 or more of 16 points (required: at least 20 such lines a map, corners among them; if `low_bench_map` gives fewer, change its heights, not the count), the shoreline's distance from the line, found at each of the 16 points by halving along the normal towards the water down to 1e-9 cells, is above 0 at every point, and on a line where at least 8 points have a distance it changes by at least 0.01 cells along the line. The search goes one cell along the normal, in steps of 1/64 cell before the halving; a point with no water within it has left the line (Approach, Corners): it counts as above 0 and stays out of the change along the line. Required: at least 10 lines a map with 8 points or more, and at least 4 points a map with no water on their normal. (The approved draft said 0.02 on every stretch; the prototype's least on the real map was 0.017, so 0.02 would have failed on the first unlucky line. 0.01 cells is 1 m on 100 m cells, which the eye reads as straight: this case proves only that the shore is off the grid line, and the user's look carries "not straight".) Written first and seen to fail before step 2 (break 1).
- **Water is held back at its edge** (new): on every map of `shore_maps()` at levels -3 and -6, between every water point and every dry point beside it on the level's grid, the edge found by halving to 1e-9 cells has ground at or above the water's level less 1e-6 m. Required counts of edges on each map, and of edges where the ground there differs from the free ground.
- **"a shore is at most half a cell from a wet and from a dry cell":** as it is, but between shore cells the ground is at least the lowest L less `shore_bank_slope dx shore_shift / (1 - shore_shift)`, not L itself. The count of such points stays required.
- **"the ground is held towards the water only, and only near it", "the ground has no step beside water", "water is level", the two-levels cases, "a lake too shallow to be drawn is dry ground":** pass as they are; where one asks for the ground at L on a centre line, it asks for the floor above. Name each such change in Execute notes.
- **The same line on every level** (new): `moved_side` at 200 points of `wet_map` is the same bits from levels -1, -4 and -7 and from boxes that start at 0, 3.2 and 3.6 cells; and "a vertex has the same ground on every level below 0", the box and the thread cases pass unchanged on the wet maps.
- **The mean:** "a shore keeps the mean of every cell that is not held" passes; its required counts may fall, since more cells are held. Change a count only with its reason in Execute notes.
- **Kept unchanged:** every other case of `test_detail.cpp`, all of `test_detail_tile.cpp` (borders, next levels, tiles missing, both bound cases) and `test_detail_cache.cpp`.

Shown to fail once each, output kept in `out/s46f/breaks.txt`:

1. `shore_shift = 0`: A held shore leaves the grid.
2. The noise's octaves taken down to the level asked for: The same line on every level.
3. The shift without `(1 - |s|)`: the Limits case (no water on a line between two wet centres).
4. The floor on `s`, the depth's limit on `s'`: Water is held back at its edge.
5. The depth's limit on `s`, the floor on `s'`: Water is held back at its edge.

## Done when

```
mkdir -p out/s46f
# after Changes 1, before 2:
cmake --build --preset release && cp build/release/bin/lmcli out/s46f/lmcli-before
# after 2 to 5:
echo '{}' | .claude/hooks/test-on-stop.sh; tail -5 build/debug/claude-stop-hook.log
cmake --preset tsan && cmake --build --preset tsan && setarch -R ctest --preset tsan
cmake --build --preset release
build/release/bin/lmcli detail configs/default.toml --level -5 --cells 229 294 242 307 --out out/s46f/lake-after
out/s46f/lmcli-before detail configs/default.toml --level -5 --cells 229 294 242 307 --out out/s46f/lake-before
python3 tools/python/run_beside.py build/debug/bin/landmotun --check-shading
python3 tools/python/run_beside.py build/release/bin/landmotun --check-shading
python3 tools/python/run_beside.py build/release/bin/landmotun --smoke
python3 tools/python/run_beside.py build/release/bin/landmotun --config <1024 cells> --frame-times
python3 tools/python/run_beside.py build/release/bin/landmotun --config <4096 cells> --frame-times
```

The frame-time configs are `configs/default.toml` at 1024 and 4096 cells, as S46g made them (`out/s46g/1024.toml`, `4096.toml`). The maps are S46g's (`out/s46g/*.lmsnap`; if gone, `out/s46g/make_maps.sh` makes them again, and a new map is `lmcli route configs/default.toml --save`).

Report, each before (`lmcli-before`) and after, from the same snapshots (S46g's `out/s46g/measure.sh` is the pattern):

- **Straight shores:** the new line of step 1 on the default map new, after 100 kyr and after 990 kyr, level -5, in 16 boxes of 128 cells. Expected before, on the new map: about 1585 cell lengths, about 927 lines over half, the longest run 3. After: next to none, by construction: the line counts water within one point (1/32 cell) of a centre line, and the moved line is that near only where `m` is under about 0.065. So the after figure shows that the water has left the centre lines, not that the shore is no longer straight; the new test case, the pictures of the two lakes and the user's look show that.
- **The two lakes:** the hillshades of cells 229..242 x 294..307 and 164..177 x 178..191 before and after, side by side for the user.
- **Held cells as in S46g,** same maps and boxes: shore cells, wet cells beside land, other wet cells, with rms and most. These go into Known limits.
- **Mounds:** S46g's six seeds at 25, 50 and 100 kyr, level -3, whole map: shore cells drawn over 5 m above the dry cells around them, and the highest. Any over 5 m: stop and tell the user (Risks).
- **Time per tile** at levels -1 to -7 on the new map, the two builds in turn, twice. Over 1 ms, or a settled camera more than 1 ms slower: stop and tell the user. A `--frame-times` run at 4096 cells falls into one of two speeds (`STATUS.md`, Open questions, S46g), so run each build three times.
- **Shading scenes:** pass in debug and release; the pixel counts of "finer ground" and "tiles missing", and that `fine_water_beyond` and `fine_land_beyond` are still reached.

The user looks, release, 3D with detail on, at 512²: lake shores close up on a new map and after a run (the two lakes above among them), zooming in on one from afar, and a lake's outlet.

Checks of `CLAUDE.md`: 2 not affected; 3 none changed (say so: SHORES exists once); 4 `/code-review medium`; 5 `/simplify` only if over 500 changed lines; 6 name `at()`, `DetailGround`'s constructor, the octave function and the new function of `detail_command.cpp`, and the sizes of `ground.cpp`, `detail_command.cpp` and the test files (with what moved out of `tests/test_detail.cpp`, Changes 5); 7 and 8 as under Documents.

## Risks

- **The shore looks made** (too smooth, or too busy, beside the free shores). The three sizes 0.4, 0.2 and 0.1 and `shore_shift` are constants; the user decides at the review. Do not add octaves or a second rule.
- **A bank still shows as a rim.** `shore_bank_slope` is one constant; the user decides at the review.
- **Mounds on steep rims** from the gentler bank: none over 5 m on three maps in the plan session. Over 5 m on any of the 18: stop, report, the user chooses between 0.2 and a steeper bank.
- **More cells lose their mean,** wet cells beside land most. Over a quarter of the shore cells held on the new map or after 100 kyr: finish, report, let the user decide.
- **A stretch of the test maps wanders less than 0.01 cells.** Report it with the figure; do not lower the threshold or change the noise to pass.
- **Existing shore cases fail for another reason than the centre line** (a step, water past a limit, a level's bits): the rule is built wrong. Stop and write it under Execute notes; do not patch by eye.
- **The shading scene's shore branches are no longer reached:** move a view or change the ground beside the scene's water, and say so.
- **The time per tile.** The noise is read only where `|s| < 1`; if a tile beside water takes over 1 ms, stop and tell the user.
- **Session order:** (1) the `lmcli` line and the before figures; (2) the map and the two new cases, failing; (3) the rule, the cases and the breaks; (4) measurements, pictures, documents. If the session ends inside (3), commit, write Execute notes and tell the user.

## Out of scope

- Moving the line outwards, a wider limit for water, shallow lake cells drawn as water, any change to `drawn_water` or `min_drawn_depth_m`.
- `shore_slope`, `shore_least_depth_m`, `shore_drop`, DEEP WATER, the curved pieces, the ground's noise and roughness.
- Outlets and river mouths as channels (S47); the plaid look of the ground between cells (S47b); level 0 and up, the 2D map, the shaders, see-through water.
- Making up the volume that holding adds; a config key or a view setting for the shift or the bank.
- A committed study script: the counts come from `lmcli detail`; sums over boxes are throwaway, in `out/s46f/`. The plan session's prototype and probes are kept there too (`out/s46f/proto/`, not in git): `ground_proto.cpp` is `ground.cpp` with the rule behind `PROTO_MODE=2`, for comparing, not for copying.

## Execute notes

Execute session of 2026-12-19, Opus. **Stopped: the plan's rule for the water depth is wrong for the drawn mesh.** Found by `/code-review medium`, then measured.

### What is wrong

The plan says "water depth = W - ground, at most 0 where s' <= 0". The shader (`terrain.frag`) draws water wherever the depth *interpolated between vertices* is above 0. Behind the moved line the ground may lie below the water, so the depth of a dry vertex there is clamped to exactly 0, and the drawn water runs on to that vertex, not to the line. Before S46f such a vertex was on a centre line with its ground at L or above, so its depth was 0 or less by itself. The drawn level of such a vertex is its ground, below W, so the water's surface also tilts down over the last triangle.

`lmcli detail`, the pictures it makes and the new test cases all look at points (`at()`), so none of them sees this. Measured with a throwaway probe on the vertices (`out/s46f/probe/mesh.cpp`, output in `mesh-old-new.txt`), new default map, 21 410 lines between shore cells' centres:

| Level | Drawn water reaches the centre line, cell lengths: old rule | new rule | Lines over half: old | new | Wet-dry vertex pairs with the shore drawn at the dry vertex though its ground is below the water: new (old: none) |
|---|---|---|---|---|---|
| -1 | 1496 | 1508 | 369 | 372 | 10.3 % |
| -2 | 1457 | 959 | 598 | 260 | 13.4 % |
| -3 | 1455 | 17 | 688 | 0 | 17.1 % |
| -4 | 1492 | 0 | 772 | 0 | 18.4 % |
| -5 | 1526 | 0 | 843 | 0 | 18.8 % |

So at level -1 the straight shores are all still there, at level -2 most of them, and from level -3 on the shore follows the vertices in steps where it is held. The steps are one vertex wide, which the choice of levels keeps at a few pixels; not looked at in the window.

### To decide in a plan session

- What depth a dry vertex behind the line carries, so that the interpolated 0 comes near s' = 0. By reading only, not tried: a fixed fall such as `dx s'` is far larger than the depth of the wet vertex beside it (often under 1 m), so the 0 would jump to the wet vertices and the shore be straight along those. The two sides have to be of like size.
- What level it carries, so that the water does not tilt, with `level = ground on dry points` ("water is level") and the tiles' bounds in mind.
- It must still be the same on every level, bit for bit. At level -1, with vertices half a cell apart, a shore may have to be allowed to look coarser.
- A test on the interpolated tile, not only on `at()`; and the `shore lines` line of `lmcli detail` should count on the vertices' mesh too.

### What is built, on `step/s46f-shore-sills` and then `step/s46f-shore-sills-rest`

Changes 1 to 5 as planned, and of 6 the conventions entry and `IMPLEMENTATION.md`. All five breaks fail the cases named (`out/s46f/breaks.txt`). Debug: all 630 tests pass, 36 of them (the Python checks) in a second run, since the worktree first lacked `tools/.venv`. The line, the noise and the bank can stay whatever is decided about the depth.

At points, level -5, 16 boxes of 128 cells (`out/s46f/figures-*.txt`):

| Map | Water at the centre lines, cell lengths: before | after | Shore cells held: before | after | Their means off, rms / most: after |
|---|---|---|---|---|---|
| new | 1808.5 of 21 374 (1027 lines over half, longest run 4) | 0 | 19.7 % | 28.9 % | 0.030 / 0.26 m |
| 100 kyr | 170.2 of 2947 | 0 | 10.2 % | 12.7 % | 0.030 / 0.23 m |
| 990 kyr | 21.4 of 404 | 0 | 25.2 % | 55.9 % | 0.012 / 0.12 m |

- The plan expected about 1585 cell lengths, 927 lines and a run of 3 before: the tool counts the points a little differently from the probe.
- **Over a quarter of the shore cells are held on the new map** (Risks: the user decides).
- No mound over 5 m on any of the 18 maps; the highest rises are as before (3.17 m at most).

Changes to existing cases: "a shore is at most half a cell...", "waters of two levels..." and "a lake too shallow..." ask for the bank's floor (`check_bank`) where they asked for L on a centre line. The last one counted raised points on the ring; none is raised there now, so it counts points whose free ground is below the lake. `low_bench_map` is a third map without free shore cells, so the count of 7 stays. "Water is held back at its edge" looks at a sample of the squares on large maps and at level -6, for time (29 s in debug), and asks for its count of held edges over all maps, since on the coasts of deep water the free ground makes every edge.

Not done: tsan, `--check-shading`, `--smoke`, frame times, time per tile, `/simplify`, README, the user's look.

# Second round: the depth a vertex carries at a held shore

Plan session of 2026-12-19, after the stop above. Its probes are in `out/s46f/probe/` (not in git): `mesh.cpp` (the mesh of each level under several rules for the depth; the first round's probe is kept as `mesh-first.cpp`), `pic.cpp` (the mesh's water from above), `held.sh` and `lmcli-var*` (held cells with another shift or bank), results in `cand*.txt`, pictures in `pics/`.

## Goal

The shore that is drawn, between a level's vertices, follows the moved line on every level below 0, and a test looks at that mesh. Only the size of the water depth changes: the line, its noise, the bank, the ground and the drawn level stay as built, bit for bit.

Decided, 2026-12-19:

1. **Depth:** `min(W - ground, shore_edge_slope dx s')` where `s' < 1`, with `shore_edge_slope = 0.03` (Approach). Chosen from the probe.
2. **Level:** as built, W where the depth is above 0, else the ground (Approach, The level).
3. **Level -1 may look coarser** (user): one line and one rule for every level. Level -1 has two vertices a cell, so there a held shore is drawn in straight pieces half a cell long, off the grid but angular, and its shape changes a little on the way to levels -2 and -3 (`out/s46f/probe/pics/lakeA-sheet.png`, `lakeB-sheet.png`: before S46f, as built, and this rule at levels -1, -2, -3).
4. **28.9 % of the shore cells held on a new map is accepted** (user; 19.7 % before S46f; after 100 kyr 12.7 %, 10.2 % before). Their means are off by 0.030 m rms and 0.26 m at most (before: 0.028 m and 0.56 m). `shore_shift` stays 0.5 and `shore_bank_slope` 0.2. Measured instead on the new map, level -5, 16 boxes: `shore_shift` 0.35 gives 26.2 % (11.4 % after 100 kyr), 0.25 gives 24.0 % (10.6 %), a bank of 1.0 gives 25.9 % (11.1 %, means off by 0.012 m rms). None comes back to 20 %: most of the rise is the moved line itself.

## What the probe found

For every edge of a level's mesh (east, north and each quad's diagonal) with water at one end only: where the straight line between the two vertices' depths is 0, which is where `terrain.frag` ends the water, against where the water of `at()` ends on that edge. In vertex spacings, mean over the edges. "Held" edges have the dry end's ground below the water (6144 at level -1, 215 757 at level -5), "free" are the rest (56 838 and 911 199). New default map (`out/s46g/new.lmsnap`), cells 1 to 510:

| Rule for the depth (f = W - ground) | Held, level -1 | -2 | -3 | -4 | -5 | Free, level -1 | -3 | -5 |
|---|---|---|---|---|---|---|---|---|
| As built: 0 behind the line | 0.447 | 0.537 | 0.496 | 0.484 | 0.490 | 0.076 | 0.058 | 0.051 |
| 0.2 dx s' behind, f ahead | 0.318 | 0.151 | 0.144 | 0.149 | 0.179 | 0.116 | 0.054 | 0.049 |
| 1.0 dx s' behind, f ahead | 0.491 | 0.289 | 0.294 | 0.229 | 0.152 | 0.160 | 0.066 | 0.052 |
| 0.03 dx s' behind, f ahead | 0.138 | 0.280 | 0.308 | 0.342 | 0.375 | 0.065 | 0.054 | 0.050 |
| -\|f\| behind, f ahead | 0.205 | 0.310 | 0.219 | 0.194 | 0.204 | 0.076 | 0.058 | 0.051 |
| f s' where f > 0 | 0.212 | 0.158 | 0.123 | 0.120 | 0.138 | 0.134 | 0.168 | 0.193 |
| f clamp(4 s', -1, 1) where f > 0 | 0.187 | 0.161 | 0.124 | 0.120 | 0.138 | 0.074 | 0.066 | 0.076 |
| min(f, 0.01 dx s') | 0.059 | 0.042 | 0.027 | 0.016 | 0.008 | 0.129 | 0.098 | 0.062 |
| min(f, 0.02 dx s') | 0.061 | 0.043 | 0.028 | 0.016 | 0.009 | 0.086 | 0.061 | 0.053 |
| **min(f, 0.03 dx s')** | **0.065** | **0.045** | **0.030** | **0.017** | **0.009** | **0.070** | **0.053** | **0.050** |
| min(f, 0.05 dx s') | 0.090 | 0.050 | 0.034 | 0.020 | 0.011 | 0.065 | 0.048 | 0.048 |
| min(f, 0.03 dx s' / (1 - \|s'\|)) | 0.084 | 0.053 | 0.032 | 0.018 | 0.010 | 0.064 | 0.051 | 0.050 |
| Two values, f and s', each interpolated | 0.059 | 0.042 | 0.027 | 0.015 | 0.008 | 0.060 | 0.045 | 0.046 |

- **Why the limit is on both sides.** The 0 between two vertices falls on the line only if the depth changes evenly across it. With a fall behind the line alone, the wet vertex keeps f, which has another size (under 1 m beside a fall of several metres at level -1, and the reverse at level -5), and the 0 falls beside a vertex again. With the limit on both sides the depth is `shore_edge_slope dx s'` on both, wherever the ground is further below W than that.
- **Why 0.03.** A smaller slope takes the size from f on more wet vertices beside free shores, whose dry ends keep f, and those shores move towards the wet vertices (0.01: free 0.129 at level -1). A larger one leaves f in force beside held lines (0.05: held 0.090). 0.03 leaves the free shores as good as they are and comes within a tenth of two separate values, which would need a third texture and a shader change.
- **Other maps,** 0.03, held at levels -1 to -5: seed 1 after 100 kyr 0.131, 0.051, 0.032, 0.019, 0.010; seed 2 after 25 kyr 0.078, 0.041, 0.027, 0.015, 0.008; seed 5 after 50 kyr 0.086, 0.045, 0.031, 0.017, 0.009; free edges as good as built or better on all. On seed 1 after 990 kyr the probe found no wet-dry edge in cells 1 to 510. 0.02 does better on their held edges at level -1 (0.094, 0.060, 0.072) and worse on the free ones.
- **Along the grid.** Drawn water within 1/64 cell of a line between two shore cells' centres, in cell lengths of 21 410, levels -1 to -5: before S46f 1562, 1533, 1554, 1614, 1665 (lines over half: 398, 640, 754, 857, 939); as built 1572, 1008, 18, 0, 0 (400, 279, 0, 0, 0); this rule 0 at every level.
- **The water's edge and its level.** With this rule the drawn water's edge lies below W on 6204 edges at level -1: by over 0.5 m on 1792, over 1 m on 405, 2.70 m at most. Level -2: 1.99 m at most; -3: 1.72 m; -4: 0.95 m; -5: 0.47 m. On free shores it is drawn above W, as S46b accepted: at level -1 on 56 778 edges, over 1 m on 7438, 3.83 m at most. After 100 kyr: below by 2.26 m at most, above by 7.08 m.

## Conventions touched

`docs/conventions.md`, Rendering:

- **Detail is the ground finer than a cell:** where it says the tiles carry the water depth and the shader only reads them, add that the depth's size is made for the shader's interpolation and is not the water's depth near a shore (THE DRAWN SHORE).
- **Five 3D rules exist twice:** not changed. `shaders/terrain.frag` changes in a comment only.
- **What `--check-shading` covers:** not changed in wording.
- **Parallel code:** the tsan preset is still to be run.
- **Not touched:** frozen definitions, config keys, the snapshot, Python second definitions, `src/core`, `src/render`, `src/sim`, `src/session`.

## Approach

Header text for `ground.hpp` (reword freely, keep the content). THE SURFACE becomes:

```
THE SURFACE of level K < 0 is the ground above, with the sand of the cells' mesh and
  water depth = min(W - ground, shore_edge_slope dx s') where s' < 1, W - ground where
                s' = 1; 0 where no touching square has a wet corner
  drawn level = W where the water depth is above 0, else the ground.

THE DRAWN SHORE. A tile carries the depth at its vertices, and water is drawn where the depth,
interpolated straight between them, is above 0 (shaders/terrain.frag). The depth is above 0
exactly where s' > 0 and the ground is below W. Its size is made for that interpolation, and
within a cell of a shore cell it is not the water's depth: across the moved line it is
shore_edge_slope dx s', which changes evenly from behind the line to ahead of it, so the 0
between a dry vertex and a wet one falls on the line, on every level, as near as its vertices
allow. Behind the line the ground may lie below W: were the depth 0 there, the drawn water
would run on to the dry vertex and the shore go in steps along the vertices. With the limit
on one side only, the two sides differ in size and the 0 falls beside a vertex again. Where
the ground itself comes up through W ahead of the line, the depth is W - ground on both
sides, as on a free shore. A dry vertex is drawn at its ground, so behind a held line the
water's edge may be drawn below W, as on a free shore it is drawn above it.
```

What follows, and is tested:

- **The sign is as built** at every point: above 0 exactly where `s' > 0` and `W - ground > 0`. So every case that asks where water is, and `lmcli detail`'s other lines, see no change.
- **Nothing else changes:** `ground_m` and `level_m` have the bits of the built rule everywhere, so held cells, means, mounds and the tiles' bounds are as measured in Execute notes.
- **Levels.** The depth is still of the place alone, so a vertex has the same depth on every level below 0.
- **`s' = 1`** is only between wet centres. The depth jumps there from at most `shore_edge_slope dx` to `W - ground`; both are above 0, and only the sign is read. `s' / (1 - s')` would have no jump and is worse at level -1 (table).
- **Where no touching square has a wet corner** the depth stays 0. A wet vertex's neighbours all have a W, so a 0 is never beside water.

**The level.** A dry vertex keeps its ground as its drawn level, also where that is below W. Raising it to W would draw land at the lake's level out to the edge of the squares with a wet corner and leave a step there (the ground on those edges may be below W by the bank's fall), or need a second bank for the drawn level alone. What it costs is in the figures above, and it is less than free shores already show the other way. Water is lit flat, so the tilt does not show in the shading.

### Alternatives dropped

- **Two values in the tile** (`W - ground` and `s'`), the shader taking the smaller: exact, but a third texture, a shader change, a second copy for `--check-shading`, and one value does nearly as well.
- **A fall behind the line only, the mirror, the products:** table.
- **The level raised to W behind the line:** above.
- **A smaller shift or a steeper bank** to hold fewer cells: decision 4.

## Changes

Order matters: step 1 is committed and built before step 2, so that "as built" and "after" come from one tool.

1. **`apps/lmcli/detail_command.cpp`** (`points_beside_water`, `ShoreLines`' comments, the output line): the count is made on the level's mesh. Of the level's vertices on the line (k = 0 to per_cell - 1, as now), one counts if its depth is not above 0 and, for the next vertex across the line on either side, that vertex's depth d1 is above 0 and `spacing * -d0 / (d1 - d0) <= 1.0 / 64`, with d0 the line vertex's depth: the drawn shore is within 1/64 cell of the line. (From level -6 on a spacing is that short, and it is the old count.) The line reads `shore lines: the drawn water comes within 1/64 cell of N of M cell lengths between shore cells' centres; L lines over half, the longest straight run R cells`. Help text in `main.cpp`. Commit; build release; `cp build/release/bin/lmcli out/s46f/lmcli-built`. For "before S46f": `git worktree add out/s46f/before-tree 3a807da`, copy the new `detail_command.cpp` into it (it uses only `side` and `at`), build release there, `cp` its `lmcli` to `out/s46f/lmcli-before2`, remove the worktree.
2. **`src/detail/ground.hpp`:** `inline constexpr double shore_edge_slope = 0.03;  // THE DRAWN SHORE: of the depth's limit across the line` with the SHORES constants ("None has a source" covers it; say in THE DRAWN SHORE or beside it that 0.01 to 0.05 were compared in S46f's plan). The header as above. `GroundPoint::water_depth_m`'s comment: the drawn water is where it is > 0; its size is THE DRAWN SHORE's.
3. **`src/detail/ground.cpp`,** `at()`: the depth is `moved_s < 1.0 ? std::min(water - ground, shore_edge_slope * dx_m_ * moved_s) : water - ground`, and 0 where `water` is infinite, as now (today `std::min(water - ground, 0.0)` gives that 0; keep it explicit). No other line of `ground.cpp` changes.
4. **`shaders/terrain.frag`,** the comment at the top: below level 0 a held shore can have its dry vertex below the water, so the water on that triangle slopes down to the land (THE DRAWN SHORE). Comment only.
5. **Tests** (below).
6. **Documents:** what the first round's Changes 6 lists and is not done (`README.md`, `src/io/settings_help.cpp` if it says where a held shore runs, `STATUS.md`, `HISTORY.md`, pictures of `docs/images/` if they change), with this round's additions:
   - `docs/conventions.md`: the sentence above.
   - `STATUS.md`, Known limits, under "The ground finer than a cell": the first round's entry, and: the depth in a tile is not the water's depth within a cell of a shore cell; level -1 draws a held shore in pieces half a cell long (accepted); behind a held line the water's edge is drawn below its level, with the figures above; 28.9 % of the shore cells are held on a new map (accepted), with decision 4's figures. `shore_edge_slope` has no source. Not yet checked: the user's look.
   - `README.md`, the limit on the ground between the cells: lakes are drawn slightly smaller where a shore is held, and from afar such a shore is angular.
   - `HISTORY.md`: two plan rounds and two execute sessions; "Plan changes during execute: the water depth, found by /code-review" and the model lines.

## Numerics

- No simulation code changes: ledger, snapshots and both Python checks are not affected.
- **Bit for bit as built:** `ground_m`, `level_m` and `sand` at every point of every level; the depth where `s' = 1`, where `s = -1` and where no touching square has a wet corner; whether the depth is above 0, everywhere. Levels 0 and up, and detail off, as before S46f.
- `shore_edge_slope` is metres of depth per metre on the ground; `dx s'` is metres across the line where s goes from 0 to 1 over a cell.
- Only +, -, * and `std::min` are added, so REPRODUCIBLE holds.
- **Budgets** as in the first round: a tile at most 1 ms on one thread; the change adds one product and one `min` a point.

## Tests

`tests/test_detail_shores.cpp`:

- **"the drawn shore is the surface's on every level"** (new, written first and seen to fail on the built rule: break 6). On every map of `shore_maps()` at levels -1 to -5, in the squares with both a wet and a dry corner (a sample of them on the large maps and the finer levels, as "water is held back at its edge" takes, so that the case stays under about 30 s in debug): every edge of the level's mesh, east, north and each quad's north-west to south-east diagonal (PATCHES, `core/terrain_lod.hpp`), whose ends are one with `water_depth_m > 0` and one without.
  - (a) `REQUIRE`: the dry end's depth is below 0.
  - (b) t, the share of the edge from the wet end at which the straight line between the two depths is 0, against where the water of `at()` ends on the edge: the first of 8 equal steps from the wet end that is dry, then halved 16 times. The edge is "held" if the dry end's `ground_m` is below the wet end's `level_m`, else "free". `CHECK`, over all maps, per level: the mean of the differences' sizes over held edges is at most 0.15 at level -1, 0.08 at -2 and -3, 0.05 at -4 and -5; over free edges at most 0.10 at every level.
  - Required: at least 50 held edges a level on `low_bench_map` and `shallow_margin_map` together, and 200 free edges a level over all maps. Too few at level -1: say so in Execute notes and require what there is, at least 20.
  - Before fixing the bounds, print the means on the test maps with the rule built and put them into Execute notes. A held mean over 0.13 at level -1 or over 0.07 at a finer level: stop (Risks). Do not widen a bound to pass.
- **"a held shore leaves the grid", "water is held back at its edge", "a held shore runs on the same line on every level":** pass unchanged.

`tests/test_detail.cpp`:

- **"water is level"** (the `REQUIRE` at line 453): at a point with water, the depth is `lowest - ground_m` where `moved_side` is 1, else `std::min(lowest - ground_m, lm::shore_edge_slope * dx * surface.moved_side(u, v))`.
- **The two-levels case** (lines 803 to 810, the shore cells between two waters): the same `std::min` with the lower water's level in place of `0.0 - ground_m` and `30.0 - ground_m`. Its comment stays true: the depth is at or below `W - ground`.
- **Unchanged:** every other case, among them "a vertex has the same ground on every level below 0" (it compares the depth too), all of `test_detail_tile.cpp` (it compares tiles with `detail_point`) and `test_detail_cache.cpp`. Name each change to a case in Execute notes, second round.

Shown to fail once each, output appended to `out/s46f/breaks.txt`:

6. The depth as built (`moved_s > 0.0 ? water - ground : std::min(water - ground, 0.0)`): (a), and (b) on held edges (probe: 0.45 to 0.54).
7. The limit behind the line only: (b) on held edges from level -2 on (probe: 0.28 to 0.38).
8. `shore_edge_slope = 1`: (b) on held edges.

## Done when

```
# after Changes 1, before 2 (and lmcli-before2 from the worktree, Changes 1):
cmake --build --preset release && cp build/release/bin/lmcli out/s46f/lmcli-built
# after 2 to 5:
echo '{}' | .claude/hooks/test-on-stop.sh; tail -5 build/debug/claude-stop-hook.log
cmake --preset tsan && cmake --build --preset tsan && setarch -R ctest --preset tsan
cmake --build --preset release
out/s46f/measure.sh build/release/bin/lmcli after2 && diff out/s46f/figures-after.txt out/s46f/figures-after2.txt
python3 tools/python/run_beside.py build/debug/bin/landmotun --check-shading
python3 tools/python/run_beside.py build/release/bin/landmotun --check-shading
python3 tools/python/run_beside.py build/release/bin/landmotun --smoke
python3 tools/python/run_beside.py build/release/bin/landmotun --config out/s46g/1024.toml --frame-times
python3 tools/python/run_beside.py build/release/bin/landmotun --config out/s46g/4096.toml --frame-times
```

Report:

- **The diff of the figures:** only the `shore lines` lines differ. Any other line: the ground has changed, which this round must not do; stop.
- **Along the grid:** the `shore lines` line on the new default map at levels -1 to -5, in 16 boxes of 128 cells, from `lmcli-before2`, `lmcli-built` and the new build. Expected, about (the probe counted the whole map, the boxes leave out the lines between them): before 1560, 1530, 1550, 1610, 1670 cell lengths; as built 1570, 1010, 18, 0, 0; after 0 at every level, with no line over half. Also after 100 kyr at levels -1 and -5.
- **The two lakes:** hillshades of cells 229..242 x 294..307 and 164..177 x 178..191 from `lmcli-before` and the new build, side by side, as the first round asks. These are made from points and are the same as the first session's; say so.
- **Held cells and mounds:** the figures of Execute notes stand (the diff shows it). They go into Known limits with decision 4.
- **Time per tile, frame times, shading scenes:** as the first round's "Done when" says, with its stops.

The user looks, release, 3D with detail on, at 512 cells: the two lakes from afar, where level -1 is drawn, and while zooming in; lake shores close up on a new map and after a run; a lake's outlet.

Checks of `CLAUDE.md`: 2 not affected; 3 none changed (SHORES exists once; the shader's comment is not a copy of a rule); 4 `/code-review medium` on the whole step's diff against `main`, since the first session's review was cut short by its finding; 5 `/simplify` only if `git diff main --shortstat` shows over 500 changed lines; 6 as the first round names, and the new test case's function; 7 and 8 as under Documents.

## Risks

- **The test maps give other figures than the real ones.** Their lakes are 2 m deep with a bench 0.1 to 0.4 m above the water, so the limit is in force on most wet vertices beside a held line, which should help. If a held mean is over the stop value, stop and write Execute notes with the figures per map and level; do not change `shore_edge_slope` or the maps to pass.
- **`--check-shading` fails or loses a shore branch.** Its reference leaves out pixels "on shore" by the depth's size (`shore_margin_m`, 1 mm in `apps/landmotun/shading_reference.cpp`); across a held line the depth now changes at 0.03, so that band is about 3 cm wide there. Pixel counts may move. A scene that fails is a finding: stop and report, do not change a margin.
- **A use of the depth's size that I did not find.** `grep water_depth_m` shows signs only in `src`, `apps` and `shaders`, but for that margin and the mix between a vertex and its parent (`tile_vertex`, `terrain.vert`), which mixes it with the cells' true depth at level -1's parents; both ends have the same sign rule, and that is as built. If the execute session finds another use, stop.
- **Level -1 looks wrong in the window** though the user accepted the pictures: the user decides at the review; a third plan round would change the noise, not this rule.
- **Branch:** continue on `step/s46f-shore-sills`. `step/s46f-shore-sills-rest` (the worktree `out/s46f/breaks-tree`) is at the first session's last commit, without this round's plan; rebase it or leave it.
- **Session order:** (1) the count, `lmcli-built` and `lmcli-before2`, their figures; (2) the new case, failing; (3) the rule, the two changed cases, the breaks; (4) the diff of the figures, tsan, the window runs, review; (5) documents. If the session ends inside (3) or (4), commit, write Execute notes and tell the user.

## Out of scope

- The moved line, its noise and its three sizes, `shore_shift`, `shore_bank_slope`, `shore_slope`, the floor, the cap, the ground, the drawn level.
- A second value in the tiles, any change to the shaders' code, `src/render`, `src/core`, the tiles' bounds.
- Everything the first round's Out of scope lists.
- A committed study script: the probes stay in `out/s46f/probe/`.

## Execute notes, second round


Execute session of 2026-12-19, Opus. The rule is built as planned and does what it is for. One bound of the new test did not fit the test maps (free shores at level -3), so the session stopped and asked. **Decided by the user, 2026-12-19: the rule stays, and the free bound is asked only where the ground crosses the water at a slope of at most 1** (To decide, 1). Then the rest was done (After the decision).

### What fails

"the drawn shore is the surface's on every level", means over `shore_maps()` in vertex spacings (release; the sample of squares: one in 4 on the maps over 24 cells, and one in 2 at level -4, one in 4 at level -5):

| Level | Held, as built | Held, the rule | Bound | Free, as built | Free, the rule | Bound |
|---|---|---|---|---|---|---|
| -1 | 0.445 | 0.104 | 0.15 | 0.076 | 0.072 | 0.10 |
| -2 | 0.601 | 0.059 | 0.08 | 0.080 | 0.072 | 0.10 |
| -3 | 0.529 | 0.029 | 0.08 | 0.066 | **0.1015** | 0.10 |
| -4 | 0.512 | 0.018 | 0.05 | 0.046 | 0.063 | 0.10 |
| -5 | 0.517 | 0.010 | 0.05 | 0.040 | 0.051 | 0.10 |

- No held mean is over a stop value. Single maps differ: `two_levels_map` has 0.48 at level -1 (31 edges) and 0.20 at level -2 (67).
- At level -3 the free mean of `wet_map(65, 70, 12.5)` goes from 0.059 to 0.474, and of `wet_map(24, 24, 100)` from 0.032 to 0.174.

### Why

Steep free shores. Where the ground crosses the water at a slope far over `shore_edge_slope` within a cell of a shore cell, the wet vertex's depth is cut to `shore_edge_slope dx s'` and the dry one keeps `W - ground`, so the 0 falls beside the wet vertex. "What the probe found" names this for smaller slopes; its maps have next to no such shores. Free edges by the ground's slope across the edge, mean error as built, then with the rule (`out/s46f/probe/steep.cpp`, `steep.txt`):

| Map, level | under 0.1 | 0.1 to 0.3 | 0.3 to 1 | 1 to 3 | over 3 |
|---|---|---|---|---|---|
| Test maps, -3 (every square) | 0.063, 0.055 | 0.045, 0.049 | 0.090, 0.133 | 0.040, 0.346 | 0.059, 0.493 |
| their edges | 13 147 | 1667 | 1775 | 444 | 1172 |
| New default map, -3 | 0.065, 0.056 | 0.025, 0.033 | 0.010, 0.090 | - | - |
| its edges | 188 264 | 34 631 | 12 | 0 | 0 |
| Seed 1, 100 kyr, -3 | 0.041, 0.038 | 0.039, 0.040 | 0.037, 0.083 | - | - |
| its edges | 28 393 | 12 385 | 1591 | 0 | 0 |

Only these two real maps were split by slope, both with 100 m cells, at levels -1, -3 and -5 (over 1: 60 edges at level -1 and 18 at level -5, both after 100 kyr). Maps with smaller cells were not looked at.

### To decide

1. **Keep the rule; ask the free bound only where the ground crosses the water at a slope of at most 1** (recommended). By the table the mean at level -3 is then about 0.06. The steep coasts go into Known limits: there the drawn shore can be most of a vertex spacing too far towards the water.
2. Two values in the tile (Alternatives dropped): exact on steep shores too, at the cost of a third texture, a shader change and a second copy for `--check-shading`. A third plan round.

### Along the grid

`shore lines`, 16 boxes, cell lengths (lines over half), of 21 374 on the new map and 2947 after 100 kyr (`out/s46f/lines-*.txt`):

| Map, level | Before S46f | As built | The rule |
|---|---|---|---|
| new, -1 | 1554.5 (396) | 1564.5 (399) | 0 (0) |
| new, -2 | 1523.2 (633) | 1003.5 (277) | 0 (0) |
| new, -3 | 1543.6 (746) | 17.6 (0) | 0 (0) |
| new, -4 | 1603.3 (849) | 0 (0) | 0 (0) |
| new, -5 | 1654.0 (930) | 0 (0) | 0 (0) |
| 100 kyr, -1 | 137.5 (62) | 137.5 (62) | 0 (0) |
| 100 kyr, -5 | 163.7 (113) | 0 (0) | 0 (0) |

### State at the stop

- **Done:** Changes 1 to 4 and the tests. Changed cases: "water is level" and the two-levels case, as planned. In the new case (a) is a count of dry ends without a depth below 0, checked to be 0, in place of a `REQUIRE`, so that one run shows (a) and (b). "water is held back at its edge" uses a new helper, `water_ends_in`, for the squares it looks at; what it checks is the same.
- **Run:** the `[detail]` cases, in release: all pass but this one bound. The new case was seen to fail on the built rule, on (a) and on held edges at every level (the table).
- **Not done:** the debug build and `ctest`, breaks 6 to 8, the diff of the figures (`measure.sh`), tsan, `--check-shading`, `--smoke`, frame times, time per tile, `/code-review`, `/simplify`, documents (Changes 6), the user's look.
- **Where:** made in the worktree `out/s46f/before-tree` on a detached HEAD that starts at `1632a63`, the end of `step/s46f-shore-sills`.

### After the decision

- **The bound:** edges steeper than 1 are counted apart (`DrawnShore::steep`) and not bounded. The free means over the rest are 0.066, 0.066, 0.073, 0.054 and 0.045 at levels -1 to -5 (bound 0.10); the steep ones 0.10, 0.12, 0.43, 0.15 and 0.11, over 300 to 807 edges.
- **Breaks 6 to 8** (`out/s46f/breaks.txt`) each fail the new case: 6 on (a) and on held edges at every level (0.44 to 0.60), 7 on held edges at every level (0.17 at level -1, else 0.33 to 0.39), 8 on held edges at every level (0.15 to 0.48) and on free ones at level -1. Breaks 6 and 7 also fail "water is level".
- **`/code-review medium`** on the step's whole diff, three findings, no code changed for them:
  1. Steep free shores: the decision above.
  2. The depth is not limited where `s' = 1`, so beside a wet centre the 0 can fall near the dry vertex at level -1. True: "only the sign is read" (Approach, `s' = 1`) is wrong at level -1, where an edge runs from a wet centre to a dry vertex. Measured with the limit there too, on four real maps (`out/s46f/probe/mesh2.txt`): no held figure changes, and the free ones at level -1 get worse (0.070 to 0.075, 0.069 to 0.084, 0.061 to 0.067, 0.064 to 0.072). Left as planned.
  3. Between levels -1 and 0 a vertex's limited depth is mixed with the cells' true one. A dry vertex is at least as far below 0 as before this round, so it floods no sooner; a wet one with a dry parent can dry sooner. Not measured: for the user's look (zooming).
- **The plan's figures hold:** the probe gives the built code the table's values for `min(f, 0.03 dx s')` on the new map, and the ones under "Other maps" on three more.
- **`/simplify`** (over 500 changed lines): one row loop and a printing function of its own in `detail_command.cpp`; one walk over the shore squares, on a surface of one square each, in `test_detail_shores.cpp`; the tests' second definition of the depth written once (`drawn_depth`); the depth's comment in `PatchVertex`, `TileValues` and `terrain.vert`. Same assertions, same figures. Skipped: leaving out the dry side's noise in `at()` (about 0.01 ms a tile), and merging the two halvings in the tests. To Open questions: the shore noise's lattice at levels -1 and -2.
- **Tests on the final code:** debug 631 of 631 (861 s, one at a time), release 631 (52 s), tsan 631 (359 s); one huge-pages case is skipped in debug and tsan, as always. `.claude/` is not in the worktree, so the stop hook's commands were run by hand.
- **The diff of the figures** (`figures-after.txt`, `figures-after2.txt`; the front, six seeds at three times, three maps in 16 boxes): only the `shore lines` and the time lines differ.
- **`--check-shading`**, debug and release: every scene passes, with the same counts in both. "Finer ground": 396 pixels `fine water beyond`, 6347 `fine land beyond`, largest difference 1. "Tiles missing": 1 291 851 pixels, 3788 held, largest difference 1. `--smoke`, release: 33 checks pass.
- **Time per tile** (one thread, ms, cells 128..255 x 256..383 of the new map, and a smaller box at levels -6 and -7; `main` and this build in turn, twice; `out/s46f/timings.txt`): level -1 0.31 and 0.45, -2 0.34 to 0.35 and 0.39 to 0.41, -3 0.34 and 0.36, -4 0.36 and 0.38 to 0.39, -5 0.35 and 0.39 to 0.40, -6 0.36 to 0.37 and 0.41, -7 0.38 to 0.39 and 0.42. Budget 1 ms.
- **Frame times** (release, `main` and this build in turn; one run each at 1024 cells, three at 4096; `out/s46f/frames-*.txt`): with detail on, no settled camera's median is more than 0.4 ms slower (0.5 ms faster at most), and at 4096 cells the runs of the two builds overlap or lie within 0.2 ms. Tile memory is unchanged, as a tile holds the same values.
- **Beside the step:** at the user's request the test presets now run 8 tests at once, in a commit of its own (debug 861 to 334 s).
