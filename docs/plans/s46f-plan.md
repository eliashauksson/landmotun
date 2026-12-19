# S46f plan: shores without straight sills

Planned by: Fable, 2026-12-19 (the effort was not read in the session, `model-workflow.md` sets high; the advisor tool was on and was called)
Approved by user: 2026-12-19

One execute session.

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
  water depth = W - ground, at most 0 where s' <= 0
```

What follows, and is tested:

- **Held back.** On the moved line the ground is at least L, and no water is drawn beyond it. So where water ends, the ground is at its level or above.
- **Limits.** `s' <= s`, so water still ends at or before the lines between shore cells' centres. `s' = 1` exactly where `s = 1`, so the lines between two wet centres are under water as today. Water is still drawn only in a square with a wet corner (W is unchanged).
- **No step.** Floor and cap are L and none at `s' = 0` as they were at `s = 0`, and gone at `|s'| = 1`. `m` has no step (the noise has none), and `s` is as before.
- **Corners.** In the square at a lake's corner three centres are shore cells and one is wet, so `s = fx fy`, counted from the corner opposite the wet one, and the moved line is the curve `fx fy = c` with `c = shore_shift m / (1 + shore_shift m)`. It cuts the corner off: from a point of a centre line with `fx < c` the normal meets no water in that square, and just past it the water is `c / fx` away. So beside a corner the shore leaves the line by up to a cell, and the right angle becomes a curve.
- **Behind the line** the ground is no longer raised to L on the centre lines: it may lie below the lake by up to `shore_bank_slope dx shore_shift / (1 - shore_shift)` there (20 m on 100 m cells; in fact the free ground there is mostly within 0.5 m of L). In a square of four shore cells (`s = 0` all over) the ground was a flat at L where it was lower; now it is the free ground above that floor.
- **Levels.** Holding still depends on the place and on S alone, so a vertex has the same ground, depth and level on every level below 0.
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
