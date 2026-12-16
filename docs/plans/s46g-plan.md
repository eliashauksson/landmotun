# S46g plan: no mounds on steep shores

Planned by: Fable, 2026-12-16 (the effort was not read in the session, `model-workflow.md` sets high; the advisor tool was on and was not called)
Approved by user: 2026-12-16

One execute session.

## Goal

Why: at AF3's review the user saw rows of sand mounds along delta fronts in 3D. The simulated cells there are flat. The ground drawn between the cells makes them (THE CURVED PIECES, `src/detail/ground.hpp`, since S46): each piece keeps its cell's mean and meets its neighbours with no step or crease, so a land cell at 1.5 m beside sea 50 m deep has its seaward border at -24 m and must rise to 11 m elsewhere; the next cell inland still reaches 5.8 m. Step: `IMPLEMENTATION.md`, M4d, S46g. It changes only `lm_detail`, not the simulation.

Deep water beside land no longer raises the land that is drawn. Every dry cell that is not held keeps its height as mean; where no water near land is deep, the ground stays bit for bit. The counts of mounds and held cells are measured before and after with `lmcli detail`, and the README's 3D pictures are retaken.

Decided by the user, 2026-12-16:

1. **The rule is the draft's** (below, DEEP WATER): land is made as if the water beside it were only `shore_drop × dx` deep, and the fall to the true bed lies inside the first wet cell.
2. **Wet cells that touch land give up their height as mean** where the water is deep. Their bed is under opaque water. This changes an approved rule (THE MEAN).
3. **`shore_drop = 0.02`** (2 m on 100 m cells), not the draft's 0.05. No source.

Tried in the plan session (a throwaway calculation on existing snapshots, the curved pieces and SHORES without noise; nothing kept):

| | Straight front, land 1.5 m, sea 50 m: top, next cell inland | Shoreline | Five maps, 25 to 100 kyr: highest above every dry cell around, cells over 2 m | Shore cells held, new map |
|---|---|---|---|---|
| today | 11.1 m, 5.8 m | 32 m inside the land cell | 29 to 62 m, 690 to 840 | 13.3 % |
| 0.05 | 2.7 m, 2.0 m | 18 m inside | 3.1 to 3.4 m, 80 to 140 | 13.7 % |
| **0.02** | 2.15 m, 1.8 m | 5 m inside | 1.9 to 2.2 m, 0 to 7 | 16.2 % |
| 0 | 1.8 m, 1.6 m | 8 to 14 m outside the border, always | 1.6 to 2.2 m, 0 to 1 | 20.8 % |

On the real front (seed 1, 75 kyr, cells 212..236 x 54..72) tops fell from 11.7 m median and 27 m most to 3.3 and 4.5 m at 0.05; dry cells' means were exact to 1e-15. Wet cells beside land: mean off by 5 to 10 m rms, 40 to 80 m at most. At 0 the shoreline is pinned to the cell borders, so coasts would follow the grid.

## Conventions touched

`docs/conventions.md`, Rendering:

- **Detail is the ground finer than a cell:** "every cell that is not HELD keeps its height as the mean" becomes: every dry cell that is not HELD, and every wet cell that is not HELD and whose ground DEEP WATER leaves alone.
- **What `--check-shading` covers:** not changed in wording; the shore scenes' pixel counts may move. No shader changes.
- **Five 3D rules exist twice:** not changed. The rule exists once, in `lm_detail`; the shaders read tiles.
- **Parallel code** (Stepping): tiles are made on threads, so the tsan preset is run.
- **Not touched:** frozen definitions, config keys, the snapshot, Python second definitions, `shaders/`, `src/core`, `src/render`, `src/sim`, `src/session`, the panel.

## Approach

All in `src/detail/ground.*`, with the bound in `tile.cpp`. A point's ground stays a pure function of the place.

Header text for `ground.hpp` (reword freely, keep the content):

```
PER CELL, added
  z'      its second height: z on a dry cell; on a wet one max(z, L - shore_drop dx)

DEEP WATER. A dry cell beside water far deeper than it is high would be drawn as a mound: its
side by the water falls towards the bed, and the rest rises to keep the mean. So land is made
as if the water were at most shore_drop dx deep, and the fall to the true bed lies inside the
first wet cell.
  c   at a corner of four cells: 1 if any of them is dry, else 0
  w   in cell (i, j), with t = u - i + 0.5, s = v - j + 0.5 and f(x) = x x (3 - 2 x):
      mix(mix(c_sw, c_se, f(t)), mix(c_nw, c_ne, f(t)), f(s))
  G   = B of z where w = 0, B of z' where w = 1, else mix(B of z, B of z', w)
w is 1 all over a dry cell and 0 all over a wet cell with no dry cell in its 3 x 3. It and its
slope are the same on both sides of every border (f is level at 0 and 1), so G has no step and
no crease. Over a dry cell G is B of z', whose mean is z' = z. Where no cell of the 5 x 5 has
z' != z, G is B bit for bit.

THE FREE GROUND   S = G + the octaves (was B + the octaves)
THE MEAN          not over a wet cell where G is not B: its bed is drawn shallower towards land
```

A lake cell uses its own level; a lake too shallow to be drawn is dry (`wet` as now). Cells outside the grid are the nearest inside, as everywhere in the header. SHORES, the noise, THE SURFACE and LEVELS are unchanged: they act on S.

The three branches of G are what keeps the bits and the time: a dry cell costs one sum as today (over z'), a wet cell away from land one sum over z, and only wet cells that touch land cost two.

### Alternatives dropped

- **Keep every cell's mean:** then a land cell whose seaward side falls must bulge. No curved piece does both.
- **`shore_drop` 0 or 0.05:** the table above.
- **A limiter on the curved pieces everywhere:** changes all ground, loses the mean or the smooth borders, and is far more than this step.

## Changes

Order matters: step 1 is committed and built before step 2, so that "before" is measured with the same tool.

1. **`apps/lmcli/detail_command.cpp`** (measuring lines; no change to the ground yet). `add_cell` also finds, from the level's points it already visits:
   - for a shore cell: how far its highest ground (`at().ground_m`) stands above the highest dry cell of its 3 x 3, itself included (a cell's height is `cells_mesh(i, j).ground_m`; dry is `side < 1`);
   - for a wet cell beside land: the mean of `free_ground` less the cell's height.

   Two more lines of output: `shore cells: N drawn more than 5 m above every dry cell around them, the highest by H m` and `wet cells beside land: their bed's mean is off their height by R m rms, M m at most`. Move the printing of the cell lines out of `cmd_detail` (81 lines now) into a function. Update the `detail` help text in `main.cpp`.
2. **`src/detail/ground.hpp`:** the header as above; `inline constexpr double shore_drop = 0.02;` with the other SHORES constants ("no source"). `DetailGround` gains:
   - `double land_weight(double u, double v) const;  // w`
   - `double smooth_ground(double u, double v) const;  // G`
   - private: `Field2D<double> second_heights_` and the cells' dryness, both on the window's grid beside `heights_`.

   `curved_piece(u, v)` stays B of z, unchanged: the tests compare against it.
3. **`src/detail/ground.cpp`:**
   - `Window` also makes z' (it has `water` and `drawn_level`), and the constructor keeps it and which cells are dry.
   - The 25-term sum of `curved_piece` becomes a private function of a heights field, used for z and z'.
   - `land_weight`, `smooth_ground` as defined; `free_ground` starts from `smooth_ground`.
   - Take the corners' dryness from the window's fields, not from `cells_`: a point at u = 3.2 is in cell 3 and needs cell 2, which `cells_` (from `before(first.x)`) does not hold. The window reaches two cells further.
4. **`src/detail/tile.cpp`, `surface_bound`:** z' lies between z and the cell's water level, so the free ground is within the margin of the range from the lowest height to the higher of the highest height and the highest water level. Take the margin from that range and the top from its end. `tile_level_bound` and `map_level_bound` already pass both ranges.
5. **Tests** (below), `tests/detail_maps.hpp` for the new maps.
6. **Documents:**
   - `docs/conventions.md`: the entry above.
   - `IMPLEMENTATION.md`, S46g: "Decide at the start" becomes "Decided (2026-12-16)" with the three choices, the drop being 0.02; M4d's intro line if it needs it.
   - `README.md`: the limit at line 281 (drawn mounds) goes, or shrinks to what the measurements leave; the Roadmap sentence "Next come delta fronts without the mounds..." moves on; `hero-3d` and `app-3d` retaken as `docs/images/README.md` says (the patch is `out/readme-af3/pictures.patch`). If they come out the same, say so.
   - `docs/studies/af3-coast.md`, "The mounds that are drawn": one dated line that S46g mended it, with the figures after.
   - `STATUS.md`, at approval: Current step, Done, Next action (speed step 2); Known limits: the S46 entry on mounds becomes what is left (wet cells beside land without their mean, with figures; a steep bank above water still bulges by its own height; `shore_drop` has no source), the held-cell figures of the first S46 entry are replaced by the new ones, and the Open question on the user's picture goes; Not yet checked gets the by-eye item.
   - `HISTORY.md` with the model lines.
- **Not changed:** `shaders/`, `src/render`, `src/core`, `src/sim`, `src/session`, the app, smoke checks, configs.

## Numerics

- No simulation code changes: ledger, snapshots and both Python checks are not affected.
- **Bit for bit as before:** levels 0 and up, and detail switched off; below level 0, every point whose cell is dry with no deep wet cell (z' != z) in its 5 x 5, and every point of a wet cell with no dry cell in its 3 x 3. In a wet cell that touches land but has no deep cell in its 5 x 5, `mix(B, B', w)` is `B + w * 0`, also the same bits.
- **The mean:** exact to rounding (1e-9 by Gauss quadrature) on every dry cell that is not held. In a wet cell w is cubic and B quartic along each axis, degree 7 together, which the tests' 4-point Gauss rule still integrates exactly.
- **Smooth:** G has the same value and slope on both sides of every border and centre line.
- Units: `shore_drop` is metres of depth per metre of cell; `shore_drop * dx` is metres.
- **Budgets:** a tile at most 1 ms on one thread (0.30 to 0.44 ms at S46b); frame times as S46c's; tile memory unchanged (say so).

## Tests

`tests/test_detail.cpp`, new maps in `tests/detail_maps.hpp`:

- `delta_front_map(dx, depth_m)`: sandy land of 1.4 to 1.9 m (set by hand, not flat) beside sea `depth_m` deep, with a straight front, a cape, a bay, and a lake with its bed `depth_m` below its level in land half a metre above it. Used at (100 m, 55 m), (25 m, 55 m) and, for the bits, (100 m, 1.5 m), where nothing is deep. Add the two deep ones to `shore_maps()`, so that every SHORES case runs on them too.

Cases:

- **No mounds:** on the deep maps at levels -1, -3 and -5, no point of a dry cell within two cells of water is more than 3 m above the highest dry cell of its 3 x 3; and `curved_piece` there is more than 10 m above it somewhere on the front, at the cape, in the bay and by the lake, at both cell sizes (so each map has what the case is for). Written first and seen to fail before step 2 (break 1).
- **The mean:** "a shore keeps the mean of every cell that is not held" holds for every dry cell as now; a wet cell is asked for its mean only where `smooth_ground == curved_piece` at every point used. Required counts stay; change a count only with its reason in Execute notes. New: on the deep maps a wet cell beside land that is not held has a mean above z.
- **No step, no crease:** `smooth_ground` across every cell border and centre line within three cells of water on the deep maps and `wet_map`: two points 1e-9 cells apart agree to 1e-4 m, and the slopes from both sides agree (one-sided differences exact to degree 7, or a small step with a stated tolerance). "the ground has no step beside water" runs on the new maps through `shore_maps()`.
- **The same bits:** on `delta_front_map(100, 1.5)`, `free_ground` equals `curved_piece` plus the octaves in `free_ground`'s order, bit for bit, at every point of a level -3 grid. On the deep maps the same at every point the Numerics section names, and it differs somewhere.
- **Boxes:** a point has the same bits from boxes that start at 3.2, 3.6 and 0 cells (the pitfall of Changes 3), beside the existing box and thread tests, which run on `wet_map` (its sea and its lake are deep at both cell sizes).
- **Bounds** (`tests/test_detail_tile.cpp`): the two bound cases also on the deep maps.
- **Kept unchanged:** every other case of `test_detail.cpp`, `test_detail_tile.cpp` and `test_detail_cache.cpp`.

Shown to fail once each, output kept in `out/s46g/breaks.txt`:

1. The rule off (z' = z): No mounds.
2. w linear, without f: the crease case.
3. c from the cell alone (1 on dry, 0 on wet): the step case.
4. A lake's z' from sea level instead of its own level: No mounds, by the lake.
5. `surface_bound` with the old margin: a bound case. If no map makes it fail, say so; do not invent one.

## Done when

```
mkdir -p out/s46g
# after Changes 1, before 2:
cmake --build --preset release && cp build/release/bin/lmcli out/s46g/lmcli-before
build/release/bin/lmcli run configs/default.toml --years 75000 --save out/s46g/seed1-75k.lmsnap
out/s46g/lmcli-before detail configs/default.toml --from out/s46g/seed1-75k.lmsnap --level -4 --cells 212 54 236 72 --out out/s46g/front-before
# after 2 to 5:
echo '{}' | .claude/hooks/test-on-stop.sh; tail -5 build/debug/claude-stop-hook.log
cmake --preset tsan && cmake --build --preset tsan && setarch -R ctest --preset tsan
cmake --build --preset release
build/release/bin/lmcli detail configs/default.toml --from out/s46g/seed1-75k.lmsnap --level -4 --cells 212 54 236 72 --out out/s46g/front-after
python3 tools/python/run_beside.py build/debug/bin/landmotun --check-shading
python3 tools/python/run_beside.py build/release/bin/landmotun --check-shading
python3 tools/python/run_beside.py build/release/bin/landmotun --smoke
python3 tools/python/run_beside.py build/release/bin/landmotun --config out/s45/1024.toml --frame-times
python3 tools/python/run_beside.py build/release/bin/landmotun --config out/s45/4096.toml --frame-times
```

Report, each before (`lmcli-before`) and after, from the same snapshots:

- **The front:** the two new lines for the box above (expected: the highest about 25 m before, under 3 m after), and the two hillshades side by side for the user.
- **Six seeds** (`configs/default.toml` with `seed` 1 to 6, as `out/s46g/seedN.toml`) at 25, 50 and 100 kyr, `lmcli detail --level -3 --cells 0 0 511 511`: shore cells over 5 m and the highest; wet cells beside land, rms and most. These replace the draft's "low coast cells drawn over 10 m" (71 to 243 a map), which came from a Python copy without noise or SHORES.
- **Held cells as in S46b:** the default map new, after 100 kyr and after 990 kyr, level -5, in 16 boxes of 128 cells: shore cells, wet cells beside land, other wet cells, with rms and most. S46f starts from these.
- **Time per tile** at levels -1 to -7, on the new map and on the 75 kyr map, the two builds in turn, twice. Over 1 ms, or a settled camera more than 1 ms slower: stop and tell the user.
- **Shading scenes:** pass in debug and release; the pixel counts of "finer ground" and "tiles missing", and that `fine_water_beyond` and `fine_land_beyond` are still reached.

The user looks, release, 3D with detail on: delta fronts close up in a default run through its first 100 kyr, a coast and a lake shore on a new map, and zooming in from afar at a front.

Checks of `CLAUDE.md`: 2 not affected; 3 none changed (say so); 4 `/code-review medium`; 5 `/simplify` only if over 500 changed lines; 6 name `DetailGround`'s constructor, `at()`, `add_cell`, `cmd_detail` and the sizes of `ground.cpp` and the test files; 7 and 8 as under Documents.

## Risks

- **A low row of bumps is still seen.** About 2 m is left on 100 m cells by the calculation, plus the noise. `shore_drop` is one constant; the user decides at the review. Do not add a second rule.
- **More shore cells are held** (16 % against 13 % on a new map in the calculation, without noise), so more straight sills until S46f. Over a quarter on the new map or after 100 kyr: finish, report, let the user decide.
- **Existing test counts move** (`maps_with_free_shore_cells`, the `wet > 10` counts): `wet_map`'s water is deep. Change a count only with its reason written down; a case that fails otherwise means the rule is built wrong.
- **A step or crease** where w ends: the cases above are the check. If one fails, stop and write it under Execute notes; do not patch by eye.
- **The shading scene's shore branches are no longer reached:** move a view or change the ground beside the scene's water, and say so.
- **The plan proves wrong** (the front is not mended, or the mean of a dry cell is not kept): stop, Execute notes, tell the user.
- **Session order:** (1) the `lmcli` lines, the before figures; (2) the maps and the failing test; (3) the rule, the bound, the tests and breaks; (4) measurements, pictures, documents. If the session ends inside (3), commit, write Execute notes and tell the user.

## Out of scope

- Straight sills at held shores (S46f); any change to SHORES' floor and cap, `shore_slope`, the noise or the roughness.
- Bumps that are not from water: a steep bank above the water, a ridge between two deep valleys (up to 7 to 16 m on the five maps), valley floors deepened by the pieces (S47).
- Making up the wet cells' lost volume; a limiter on the curved pieces; a config key or view setting for the drop.
- Level 0 and up, the 2D map, the shaders, see-through water.
- A committed study script: the counts come from `lmcli detail`; the sums over boxes are throwaway, in `out/s46g/`.

## Execute notes

Built as planned, with `shore_drop` at 0.02. What differs from the plan's text, and what was found:

- **The bound (Changes 4).** One margin over the joint range of z and z', as planned, made the bounds over open sea far too loose: there the bed is far below the second heights, and the whole depth went into the margin. Found by `/code-review`. Each of the two curved surfaces now has its own margin, and a new case holds the bound over open deep water. Leaving the second heights out of the bound fails no test: no map at hand reaches it, so it is a safeguard only.
- **`lmcli detail` (Changes 1)** takes a cell's free mean at the middles of the level's squares, not at its points: the points on a cell's border belong to two cells.
- **Tests.** "A wet cell beside land has its mean above z" does not hold everywhere (a shallow lake cell beside deeper ones comes out slightly lower), so it is tested on the two deep maps only, and the header says "mostly". The mean case counts 7 maps with free shore cells, not 5: the two new maps are among them.
- **`/simplify`:** dryness is kept as the drawn water; `source_cell` is the one reader of the map's cells for the surface and its bound; no land weight is worked out where a box has no dry cell or no z' above z. The same bits as before it: 135 random tiles on three maps and the whole new map at level -3.

**Result.** Front of the plan (seed 1, 75 kyr, level -4): 31 shore cells drawn over 5 m above their dry surroundings, the highest 25.5 m, became 0, the highest 1.53 m. Six seeds at 25, 50 and 100 kyr, level -3: 102 to 386 such cells, the highest 24.5 to 76.8 m, became 0 on all 18 maps, the highest 1.88 to 3.17 m. The price: the drawn bed of wet cells beside land is off its cell by 4.4 to 11.2 m rms, up to 124 m.

**Held cells**, level -5, share before and after: shore cells on the new map 16.6 to 19.7 %, after 100 kyr 12.7 to 10.2 %, after 990 kyr 68 to 25.2 %; wet cells beside land 2.5 to 0.6 %, 9.9 to 6.7 % and 68 to 0 %. Under the quarter that the user was to decide about on the new map and after 100 kyr.

**Old tiles against new**, level -3, 60 random tiles a map: 6535 of 65340 points changed on the new map and 2083 on the 75 kyr one, none outside the cells that the rule names.

**Time.** A tile on one thread, levels -1 to -7: 0.15 to 0.25 ms before, 0.15 to 0.27 ms after. Tile memory is unchanged. Settled cameras at 1024 cells (two runs of each build) are equal. At 4096 cells one camera, "2 cells, from above", first read over 1 ms slower, against a build that was not `main` (25d1e96 with the pictures patch): 5.9 to 6.8 ms there in four runs. `main` itself, built clean, gives 9.0 to 9.3 ms in three of three runs; this step 9.1 to 9.3 ms in five and 6.1 ms in one. So the same program can give either, this step is no slower than `main`, and why a run lands in one state or the other was not found. The whole map, which draws no tiles, also comes out at 5.0 or 5.9 ms.

**Test time.** "A shore keeps the mean of every cell that is not held" takes 48 s in the debug build, 26 s before the step, mostly for the two new maps.

The frame-time configs: `out/s45/*.toml` lack keys added since; the runs used `configs/default.toml` at 1024 and 4096 cells.

**Pictures.** `hero-3d` came out pixel for pixel the same, and `app-3d` differs in 73 pixels of the panel's text at the top left, so neither was replaced.

