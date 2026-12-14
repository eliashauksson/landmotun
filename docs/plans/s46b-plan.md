# S46b plan: shores

Planned by: Fable, effort high, 2026-12-14
Approved by user: 2026-12-14

## Goal

Lake and sea shores on the ground finer than a cell: the shoreline is where the refined ground crosses the water level, the water is level, and cells beside water keep their mean unless the ground had to be held. Step: `IMPLEMENTATION.md`, M4d, S46b. One execute session; a second only for what "Risks, session order" names.

Why: beside water the finer ground is still the cells' flat triangles, with no noise, creases and a shoreline of straight 100 m pieces. On a new default map that is 13 % of the dry land, so detail seems to be missing until the first step. Cells within two cells of water also do not keep their height as the mean of their detail (`STATUS.md`, Known limits, S46).

Decided by the user, 2026-12-14:

1. **Water stays part of the ground mesh.** No surface of its own. Below level 0 the water depth is taken at every fine vertex, so the shaders do not change.
2. **The ground is free, and held only where needed.** The curved pieces and the noise run up to the water and under it. Water never stands further than half a cell from a wet cell, and dry ground never further than half a cell from a dry one. Where the free ground would break that, it is held to the water level.
3. **The shallow-lake rule is the same on every level.** A lake cell under 0.5 m is dry ground close up too. Beside drawn water its ground is held at that water's level.

Measured for choice 2 on two existing 512² default maps, without noise (new, and after 100 kyr): the curved pieces put 14 and 16 % of a shore cell's area below the water; at 10.3 and 7.6 % of shore cells the centre is below it (median 0.6 and 0.9 m, worst 2.7 and 10.5 m); at 2.1 and 6.8 % of wet cells beside land the centre is above it; of wet cells with only wet neighbours 0.02 and 0.20 % have any ground above it.

## Conventions touched

All in `docs/conventions.md`, Rendering.

- **Detail is the ground finer than a cell:** "every cell away from water keeps its height" becomes "every cell that is not HELD"; `detail/ground.hpp` gets SHORES in place of DRYNESS.
- **Five 3D rules exist twice:** not changed. `drawn_level` and `vertex_water_depth` stay the cells' rule, in C++ and in `terrain.vert`. Below level 0 the water comes from the tiles, which the shader only reads, so SHORES exists once.
- **Sea and lakes reach the GPU as one texture**, SHALLOW LAKES: detail takes "wet" from `drawn_water`, as now. Add that the rule holds on every level.
- **What `--check-shading` covers:** "finer ground" gains two branches for a refined shore.
- **Parallel code** (Stepping): tiles are made on threads, so the tsan preset is run.
- **Not touched:** frozen definitions, config keys, the snapshot, Python second definitions, both shaders, `core/view3d.*`, `core/terrain_lod.*`, `detail/tile_cache.*`, anything in `src/sim` or `src/session`.

## Approach

All of it is in `lm_detail`. A point's ground, water depth and drawn level stay a pure function of the place, so tiles and levels agree as before.

### PER CELL (changes)

- `wet`: as now (its drawn water value is not 0).
- `side`: 1 if wet; 0 if dry with a wet cell in its 3 x 3 (a SHORE CELL); else -1.
- `L`, the water level a cell is held to: wet, its drawn level; a shore cell, the highest drawn level of the wet cells in its 3 x 3; a dry cell that is no shore cell but has one in its 3 x 3, the highest L of those; else none.
- Roughness: 0 on a wet cell; on every dry cell the material and slope rule, without `inland`. `inland` and DRYNESS go.

### THE FREE GROUND

`S = B + the octaves L = -2 .. K`, everywhere. Its mean over every cell is z, wet or dry.

### SHORES

In a square of four centres where every corner has an L, with `s = bilinear(side)` and `L = bilinear(L)`:

```
floor  = L - shore_slope dx |s| / (1 - |s|)                    none where |s| = 1
cap    = L - shore_least_depth_m + shore_slope dx (1 - s) / s  for s > 0, else none
ground = min(max(S, floor), cap)
```

Elsewhere `ground = S`. So on a line between two shore cells' centres (s = 0) the ground is at least L; on a line between two wet centres and in a square of four wet ones (s = 1) it is at least `shore_least_depth_m` under water; in between it is held only where it is far on the wrong side. Floor and cap leave the water level at the slope `shore_slope` and are gone at s = -1 and s = 1 (floor) and s = 0 (cap), so the ground has no step where a rule ends. A cell is HELD if its ground differs from S anywhere on it.

Water: `W` is the lowest drawn level of the square's wet corners, or L if it has none. `depth = W - ground`, and at most 0 where s <= 0. `drawn level = max(ground, W)` where the depth is above 0, else the ground. In a square where a corner has no L the depth is 0.

Constants in `ground.hpp`, neither with a source: `shore_slope = 1.0`, `shore_least_depth_m = 0.01`.

What follows, and is tested:

- **Limits.** Water only in a square with a wet corner and not on its edges between two dry corners; dry ground only in a square with a dry corner and not on its edges between two wet ones. That is "half a cell", and it is the cells' rule too (level 0).
- **Level.** Every water point of a square is at W exactly. Lake cells' levels agree to rounding, so a lake is level to about 1e-12 m.
- **Two water levels.** A shore cell beside two takes the higher L, so its centre lines hold back both, and each water keeps its own level.
- **Shallow lakes.** A shallow cell is dry; beside drawn water it is a shore cell with z below L, so its centre lines are held up to L.
- **Levels.** Holding is a function of the place and of S, and an octave is 0 at the coarser level's vertices, so a vertex still has the same ground on every level below 0. A finer level still moves the ground by at most its octave's bound.

### Alternatives dropped

- **Through the cells' heights beside water:** nothing to hold, but no cell near water keeps its mean (the user's choice 2).
- **Fading the water down to the ground at the limit** instead of raising the ground: the mean stays exact, but a lake slopes into every notch, and the ground would not hold the lake for M8.
- **Fading the ground towards L over a band:** it would lift the bed under all water near the limit, so nearly every shore cell would lose its mean. The clamp touches only ground on the wrong side.
- **A limit a cell further out:** water would pass a lake's spill cell and stand in the valley below it.
- **Making up the held volume elsewhere in the cell:** needs each cell's integral at the finest level in every tile. Left as a known limit, measured.

## Changes

- **`src/detail/ground.hpp`:** the header as above (PER CELL, ROUGHNESS, THE FREE GROUND, SHORES, THE SURFACE, LEVELS, THE MEAN). `shore_slope`, `shore_least_depth_m`. `DetailGround`: `double free_ground(double u, double v) const` (S); `dryness` goes; `Cell` loses `inland` and gains `side`, `held_to_m` and whether it has one. `GroundPoint` is unchanged.
- **`src/detail/ground.cpp`:**
  - `Window`: `wet_around` goes. Three passes over the window give each cell `side` and L (wet; shore cells from wet ones; their dry neighbours from shore cells). The window's two cells of margin are enough: a cell used by a square needs wet cells no further than two away. Only the map's own edges are clamped.
  - `cell_roughness`: 0 for a wet cell; no `inland`.
  - `at()`: free ground, then SHORES in a small function of its own, then depth and level. Keep it under 60 lines.
- **`src/detail/tile.hpp`, `tile.cpp`:** OWN's slopes are `mesh_slopes` on the level's own ground everywhere (the mix with the cells' slopes by `d` goes; `cells_slopes` stays for level -1's NEXT). `tile_level_bound`: the drawn levels of wet cells up to 3 cells away, and `shore_least_depth_m` below. `map_level_bound`: `shore_least_depth_m` below.
- **`apps/lmcli/detail_command.cpp`:** the pictures show the drawn level, so water is flat in the hillshade. One more line of output for the cells of the picture: how many are wet or shore cells, how many of those are HELD at this level's points, and the rms and largest distance of a held cell's mean from the free ground's (over the level's points). Update the help text in `main.cpp`.
- **`apps/landmotun/shading_scenes.*`, `shading_reference.*`:** `Branch::fine_water_beyond` (a water pixel of a patch below level 0 where the cells' mesh has none) and `Branch::fine_land_beyond` (the reverse); "finer ground" needs both. If a view does not reach them, move a view or change the ground beside the scene's lake, and say so in Execute notes.
- **Not changed:** `shaders/`, `src/render/`, `src/core/`, the panel, smoke checks (no new control).
- **Documents:**
  - `docs/conventions.md`: the entries named above.
  - `IMPLEMENTATION.md`: S46b's "Decide at the start" becomes "Decided (2026-12-14)" with the three choices; "Watch out for" keeps its three points.
  - `README.md` line 281 (the made-up ground) and the limits: shores, held cells.
  - `src/io/settings_help.cpp`, the ("view", "detail") entry, if it says what happens beside water.
  - `STATUS.md`, at approval: the S46 limit "Within two cells of water..." is replaced by the measured figures for held cells; the 3D limit "water sloping on coast triangles" gets "below level 0 only within one quad of the shore"; "Not yet checked" gets the by-eye list of Done when.

## Numerics

- No simulation code changes: the ledger, the snapshot and both Python checks are not affected.
- Levels 0 and up, and detail switched off, draw as before, bit for bit: the six shading scenes without tiles keep their numbers.
- Far from water the ground is S46's to rounding, not bit for bit (`B + octaves` in place of `G0 + (B - G0) + octaves`). Nothing pins those bits.
- `side` is 1, 0 or -1, so `bilinear(side)` is exactly 0 on a line between two shore centres and exactly 1 between two wet ones: the limits hold exactly, not to a tolerance. `depth <= 0 where s <= 0` guards the last bit of `W - ground` there.
- The tile textures are float32; the depth is stored as its own value, so 0.01 m stays above 0 at any height.
- Units: `shore_slope` is metres of height per metre on the ground; `dx |s| / (1 - |s|)` is metres.
- The mean: exact to rounding (1e-9 m by Gauss quadrature) on every cell that is not held. A held dry cell is usually too high and a held wet cell too low; the test does not bound by how much, the measurement reports it.
- Budgets (S46): a tile at most 1 ms on one thread (0.32 to 0.48 ms now); frame times and tile work as S46c's.

## Tests

`ctest`, `tests/test_detail.cpp`. Maps: `wet_map` at 24 x 24 (100 m) and 65 x 70 (12.5 m), `check_map(0)` and `check_map(10000)`, and two small maps by hand in `tests/detail_maps.hpp`: `two_levels_map` (two lakes at 30 and 40 m and the sea, each pair with one dry cell between) and `shallow_margin_map` (a lake with cells of 0.2 m beside cells of 2 m). Points: a grid over every square that includes its edges and corners, at levels -1, -3 and -6.

- **Limits:** no point with depth above 0 in a square without a wet corner or on an edge between two dry corners; depth above 0 at every point of a square with four wet corners and on every edge between two wet ones. Both kinds are counted, and the count is required.
- **The water is level:** a point with depth above 0 has the drawn level of its square's lowest wet corner, exactly; a dry point has its ground as drawn level. All water of `wet_map`'s 3 x 3 lake is at 30 m within 1e-9.
- **Held only towards the water:** in a square with a corner without L the ground is the free ground bit for bit; where the ground is above the free ground it is no higher than the highest L of the corners, and where below, no lower than the lowest less `shore_least_depth_m`; on an edge between two dry corners where the free ground is at or above both L, it is untouched.
- **No step:** across every line between centres and every cell border within two cells of water, two points 1e-9 cells apart differ by less than 1e-4 m (free ground and held ground).
- **The mean:** every cell that is not held (ground equal to free ground on a 17 x 17 grid and at the Gauss points) has z as its Gauss mean to 1e-9, at levels -2, -4 and -6. Required counts of such shore cells and wet cells on each map. A held shore cell exists on `wet_map` and its mean is above z.
- **Two water levels:** each lake's water at its own level; no water on the lines through the dry cells between.
- **Shallow lakes:** the lone shallow lake of `wet_map` has detail as any ground (kept); on `shallow_margin_map` the shallow cells' centre lines are dry and at or above the lake's level.
- **Roughness:** 0 on wet cells; a shore cell has its material's.
- **Kept, on the wet maps too:** a vertex has the same ground on every level below 0; a finer level differs by at most its octave's bound; the same bits whatever box and on any number of threads.
- **Replaced:** "beside water the surface is the cells' mesh" by the cases above; "the surface keeps the mean of every cell away from water" by the mean case.

`tests/test_detail_tile.cpp`:

- "a tile's slopes are Horn's on its level's vertices, and the cells' by water" becomes Horn's everywhere.
- Shores continue across tiles and levels: the edge tests, "a tile's next level is the coarser tile's own" and the tiles-missing no-crack tests already run on `wet_map` and compare the depth and the level bit for bit; they must pass unchanged.
- "a tile's range holds its levels, and its bound holds the range" and "the map's bound holds every tile's bound" pass with the new bounds, also on `two_levels_map`.

Shown to fail once each, output kept in `out/s46b/breaks.txt`:

1. The floor left out (Limits).
2. The cap left out (Limits).
3. Holding done before the octaves are added (Limits).
4. A shore cell takes the lowest L, not the highest (Two water levels).
5. `terrain.vert`'s `from_tile` takes the depth as level minus ground ("finer ground", the two new branches).

By hand, needing a GPU: `--check-shading`, `--smoke`, `--frame-times`.

## Done when

```
echo '{}' | .claude/hooks/test-on-stop.sh; tail -5 build/debug/claude-stop-hook.log
cmake --preset tsan && cmake --build --preset tsan && setarch -R ctest --preset tsan
cmake --build --preset release
build/debug/bin/landmotun --check-shading && build/release/bin/landmotun --check-shading
build/debug/bin/landmotun --smoke && build/release/bin/landmotun --smoke
build/release/bin/landmotun --config out/s45/1024.toml --frame-times
build/release/bin/landmotun --config out/s45/4096.toml --frame-times
build/release/bin/lmcli detail configs/default.toml --level -5 --cells <a lake shore> --out out/s46b/lake
build/release/bin/lmcli detail configs/default.toml --level -5 --cells <a coast> --out out/s46b/coast
```

Report:

- Time per tile at levels -1 to -7 beside S46's; the settled frame times and the tile work of a frame beside S46c's (`docs/plans/s46c-plan.md`, Execute notes). If a tile takes over 1 ms, or a settled camera is more than 1 ms slower, stop and tell the user.
- Held cells on the default map, new and after 100 kyr and 990 kyr, at level -5, with `lmcli detail` over the whole map or a large part: the share of shore cells and of wet cells beside land that are held, and the rms and largest distance of their means. These go into Known limits.
- Pixel counts of the shading scenes, with those left out on shores.

The user looks, release, at 512² and 4096², on a new map and after a run: a lake shore and a coast followed close up; detail right down to the water and no flat triangles beside it; the water level; sills where the ground is held; zooming in from far, the shore does not jump; no cracks or flicker.

Checks of `CLAUDE.md`: 2 not affected; 3 none changed (say so: SHORES exists once, the shader reads tiles); 4 `/code-review medium`; 5 `/simplify` only if over 500 changed lines; 6 name `at()` and `DetailGround`'s constructor and the sizes of `ground.cpp` and `tests/test_detail.cpp`; 7 and 8 as under Documents.

## Risks

- **More cells are held than measured**, since the noise was left out: on low shores it crosses the water level often. If more than a quarter of shore cells are held on either default map, finish, report it and let the user decide. Do not add a rule (less noise near water, a wider limit).
- **A sill shows as a straight crest** along the line between two centres where the ground is held, most at lake outlets. That is the rule; the user looks, and `shore_slope` is theirs to change.
- **A step in the ground** where a rule ends: the "No step" test is the check. If it fails, stop and write it under Execute notes; do not patch by eye.
- **The shore shifts between levels**, since a coarser level samples the same depth at fewer points: by eye when zooming. From level -1 to 0 the shore moves by up to half a cell, about 36 km away.
- **The new branches are not reached** in "finer ground": see Changes.
- **The cull bound** misses a held level: the two bound tests are the check; widen the window, do not add a margin by guess.
- **Session order:** (1) `ground`, `tile`, their tests, breaks 1 to 4; (2) the shading scene and break 5, `lmcli detail`, measurements, documents. If the session ends inside (1), commit, write Execute notes and tell the user.

## Out of scope

- A water surface of its own, see-through shallows, waves, foam, another water colour.
- Any change to `drawn_water`, `min_drawn_depth_m`, `vertex_water_depth`, the 2D map or levels 0 and up.
- River mouths and lake outlets as channels (S47); river widths (S46e); detail during a run (S46d).
- Making up held volume within a cell; less noise near water; any change to the curved pieces or the roughness values.
- Pits in the refined ground away from water (Known limits, M8).

## Execute notes

(Filled in by the execute session.)
Built 2026-12-14 by Opus, in one session. The rules are built as planned but for the L of dry cells away from water (Review, 1), and every property named under Tests held the first time. Where the plan was changed or added to:

- **The Limits test also looks at the ground.** With the floor left out (break 1) the planned test still passed, since the depth is at most 0 on those lines whatever the ground does. Between shore cells the ground must now also be at or above the water.
- **`two_levels_map`'s dry cells between the waters are at 31 to 35 m,** below the upper lake, which no real fill leaves. As first built they were above both waters, nothing had to be held, and break 4 passed every test.
- **No free shore cell exists on two of the maps,** so "required counts of such shore cells on each map" holds for the other five: `wet_map` with 12.5 m cells is all cliffs, and on `shallow_margin_map` the shore cells lie below the lake. Free wet cells are required on all seven, `steep_bank_map` (Review, 1) included.
- **The larger maps are tested at 4 points a cell along each axis,** not 8, and the mean on every third cell, every ninth at level -6: the tests took too long in the debug build. The whole-map cases stop at level -3, and "no step" at -4: their points are vertices of those levels, where every finer octave is 0.
- **`DetailGround::side(u, v)`** is public too. `lmcli detail` needs it to tell the kinds of cells apart.
- **`lmcli detail` prints three lines,** not one: shore cells, wet cells beside land and other wet cells, since the report below wants them apart.
- **A cell without an L** holds 0 in `held_to_m`, which the division in `at()` leaves out, and has no flag of its own.

**Breaks 1 to 5 each failed** where they should (`out/s46b/breaks.txt`, not in git): 1, 3 and 4 in Limits and others, 2 in Limits and "held towards the water only", 4 in "two levels" too, 5 on "finer ground" (1749 pixels over the limit) and "tiles missing" (9890).

**The shading scenes.** The seven scenes without tiles keep their numbers. "finer ground" reaches water beyond the cells' in 1572 pixels and land beyond it in 4511, with no view moved; 21 624 pixels are left out (21 848 before), "tiles missing" 14 953 (15 105).

**Time per tile,** ms on one thread (release, default map new, `main` and this step run in turn, twice each). Nothing is mixed with the cells' mesh any more, so it fell by about a fifth:

| Level | -1 | -2 | -3 | -4 | -5 | -6 | -7 |
|---|---|---|---|---|---|---|---|
| before | 0.38, 0.39 | 0.40, 0.40 | 0.41, 0.41 | 0.40, 0.40 | 0.42, 0.42 | 0.44, 0.44 | 0.46, 0.47 |
| S46b | 0.34, 0.32 | 0.33, 0.33 | 0.32, 0.32 | 0.31, 0.31 | 0.34, 0.34 | 0.35, 0.36 | 0.36, 0.39 |

**Frame times,** settled, median ms with detail on (`--frame-times`, release, Intel Iris Xe, 1920 x 1200, on mains; `main` and this step in turn, twice each). Unchanged:

| Camera | 1024² before | S46b | 4096² before | S46b |
|---|---|---|---|---|
| whole map | 3.5, 3.5 | 3.5, 3.4 | 5.9, 5.8 | 5.8, 5.8 |
| halfway | 11.4, 11.5 | 11.5, 11.5 | 8.7, 8.6 | 8.6, 8.5 |
| 2 cells, from above | 5.9, 6.0 | 6.0, 5.9 | 5.2, 5.1 | 5.1, 5.2 |
| 2 cells, low | 9.9, 10.0 | 10.1, 10.0 | 11.8, 11.7 | 11.7, 11.7 |
| 2 cells, low, diagonal | 11.1, 11.1 | 11.0, 10.9 | 12.4, 12.5 | 12.5, 12.5 |
| closest, from above | 4.1, 4.3 | 4.1, 4.1 | 3.9, 4.0 | 4.0, 3.9 |
| closest, low | 8.0, 8.0 | 8.0, 8.0 | 11.3, 11.3 | 11.1, 11.1 |
| closest, low, diagonal | 10.0, 10.0 | 9.9, 9.9 | 13.4, 13.5 | 13.5, 13.5 |

The tile work of a frame that makes 48 tiles is 7.4 to 8.2 ms, against 8.2 to 9.4 before; of a settled frame at most 2.7 ms, as before.

**Held cells** on the whole default map (512², 100 m), at level -5, `lmcli detail` (`out/s46b/held.txt`). "Off" is the distance of a held cell's mean from the free ground's:

| Map | Shore cells held | off, rms and most | Wet cells beside land held | off, rms and most | Other wet cells held |
|---|---|---|---|---|---|
| new | 3434 of 20 630, 16.6 % | 0.03, 0.6 m | 303 of 12 111, 2.5 % | 0.02, 0.1 m | 16 of 90 779 |
| 100 kyr | 222 of 2345, 9.5 % | 0.11, 1.1 m | 236 of 2301, 10.3 % | 0.94, 6.4 m | 95 of 43 213 |
| 990 kyr | 281 of 415, 68 % | 27.6, 45 m | 271 of 399, 68 % | 61.6, 131 m | none |

New and after 100 kyr this is below the quarter named under Risks. After 990 kyr it is far above it, and no rule was added. The water left then is the map's outermost ring alone (397 of 399 wet cells): outlet cells of the sea keep their ground, a median of 446 m below the sea, while deltas have filled everything beside them, so the land drops by 444 m (median) from one cell to the next. The free ground between two such cells swings far past both.

**Review** (`/code-review medium`, 2 findings, both about two waters at different levels close together; both reproduced):

1. **Fixed, and the one change of an approved rule** (user, 2026-12-14): the floor could raise ground that holds no water back. The plan gave a dry cell that is no shore cell the highest L of its neighbours. Beside a lower water, a lake's level then went into the floor of the squares by the lower water, and the ground there rose where the free ground was already right, against choice 2, "held only where needed". In a row of 12.5 m cells (sea, sea, 1 m, 5 m, 51 m, lake at 50 m) the ground midway between the 1 m and 5 m cells was 12.5 m where the free ground is -0.3 m. On the default map it was 0.09 m at most, in 98 squares at level -5 of the new map. Now only wet and shore cells have an L, and L at a point is the bilinear value over those, divided by their share of the weight (SHORES in `ground.hpp`). "a higher lake nearby raises no ground beside a lower water" on `steep_bank_map` tests it; it and "held towards the water only" failed before (`out/s46b/break-7.txt`).
   It also left less to do: where no touching square has a wet corner the depth is 0, not L - ground, and `tile_level_bound` looks for water 2 cells away, not 3.
2. **Fixed: the lower water was drawn up the bank.** A point on a line between two centres took W from the square north-east of it alone. With the higher lake on that side, its depth was about 0 and not far below 0, and the water's edge was interpolated up to the crest: 75 squares at level -1 and 2 at level -5 on the new default map. W is now the lowest level of the wet corners of every square that touches the point. "waters of two levels" tests it, and failed before the fix (`out/s46b/break-6.txt`).

**`/simplify`** (the diff is over 500 lines). Done: side and L are worked out in `DetailGround`'s constructor, with no second pass over the window; `at()` holds all of THE SURFACE; `tile_level_bound` and `map_level_bound` share `surface_bound`; the test maps share `set_ground`, `put_lake` and `put_sea`; "a held shore cell comes out higher than its height" is a case of its own. The pictures and held-cell counts of 15 boxes on the three worlds were the same bytes before and after it. Left, for Open questions: the cells' mesh has moved out of the surface and could be a class of its own (only level -1's next level, `cells_point` and the shading reference read it); HELD is found by comparing `at()` with `free_ground()` in `lmcli` and the tests, which works the free ground out twice.

**On the final code:**

- 562 of 562 tests in debug, and 562 of 562 in tsan without a warning.
- `--check-shading` in release and debug prints the same as before the two fixes. `--smoke`: 32 ok in both; release failed twice first, with the real mouse pointer in the window.
- Breaks 1 to 4 again, and W taken from one square: each fails at least two cases (`out/s46b/breaks-2.txt`).
- The held cells are those of the table above, to the digits shown (`out/s46b/held-final.txt`).
- Time per tile, `main` against this step, in turn, twice: level -1 0.33 against 0.30 ms, -3 0.37 against 0.30, -5 0.47 against 0.39, -7 0.52 against 0.44. The frame times were not taken again after the two fixes.
- **Size:** `Reference::shade` 124 lines (118 before), `cmd_detail` 81 (68), `Reference::Reference` 73 (71), `fine_scene` 69 (68), `print_usage` 62 (60); `make_tile` stays at 64. No source file is over 600 lines but the tests `test_detail.cpp` (798) and `test_detail_tile.cpp` (701).
- **Not done:** the README pictures (made at 47 km, where the cells are drawn), and the frame times after the two fixes.

**The user's review, 2026-12-14:** looked at the app and approved; the held cells after 990 kyr stay as a known limit.
