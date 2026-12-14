# S46c plan: detail that stays

Planned by: Fable, effort high, 2026-12-14
Approved by user: 2026-12-14

## Goal

A missing tile makes only its own place coarser, and everything whose tiles are there stays as sharp as it was. Patches may now meet where the distance alone would not let them, so the choice, the slide and the proof that there are no cracks change. Step: `IMPLEMENTATION.md`, M4d, S46c. Up to two execute sessions.

Decided by the user, 2026-12-14:

1. **Patches meet one level apart.** A square is gone into only when the tiles of its quarters are there; patches that share a side or a corner are at most one level apart; the finer one is fully slid at every vertex a coarser one touches.
2. **The tiles above a drawn one are kept** as long as it is needed, and are made first.
3. **Coarsest first,** and within a level the nearest first.
4. **A place jumps** to its tile in the frame after it is made. The user looks at the review; growing in would be a step of its own.
5. **The tiles a frame:** built with 48; the execute session measures 16, 32 and 48, and the user chooses at the review.

## Conventions touched

All in `docs/conventions.md`, Rendering, unless said.

- **Five 3D rules exist twice:** the mesh vertices and the slide gain FORCED, in `tile_vertex`, `terrain.vert` and the shading check's picture. The numbering of the eight squares around a patch is written in C++ and in the shader.
- **The 3D ground is drawn in patches:** new section HELD BACK and a new NO CRACKS in `core/terrain_lod.hpp`.
- **Tiles are kept and made by FRAME** (`detail/tile_cache.hpp`): rewritten.
- **The 3D target's height:** the eye's lift goes by the patch drawn nearest the eye, not by one floor for the view.
- **What `--check-shading` covers:** frames with tiles missing, shown to fail when broken.
- **`landmotun --smoke`** (The app): the checks that wait for the floor wait for a settled view.
- **Parallel code** (Stepping): `tile_cache.cpp` calls `make_tiles`, so the tsan preset is run.
- **Not touched:** frozen definitions, config keys, the snapshot, Python second definitions, `terrain.frag`, `patch_vertex` and the shader's `from_cells`, anything in `src/sim` or `src/session`.

## Approach

### HELD BACK (`core/terrain_lod.hpp`, after CHOICE)

The caller gives two tests: `in_view` (as `choose_patches` has it) and `ready`, which says whether a square below level 0 may be drawn. Squares from level 0 up are always ready.

A square is THERE if it is one of the top node's quarters or a quarter of a square gone into, has quads, and is in view. A square S of level L that is there is GONE INTO if all three hold, else it is drawn as a patch:

1. L is above the floor and some ground of S is nearer than R(L - 1) (CHOICE, unchanged).
2. Each quarter of S that has quads and is in view is ready.
3. Each of the eight squares of level L around S is there, or has no quads, or is not in view.

It is worked out level by level from the top, since 3 asks about squares of S's own level. The patches come out in CHOICE's order, the nearest first.

Each patch gets COARSER, eight bits, one for each square of its level around it: set if that square has quads, is in view and is not there. Such a square lies in a patch of the next level (by 3 at the patch's parent). The bit of the square at (dx, dy), each -1, 0 or 1, is `(dy + 1) * 3 + dx + 1`; bit 4 is not used.

FORCED (in SLIDING): a vertex (column, row) of a patch below level 0 TOUCHES a coarser patch if a bit of (ex, 0), (0, ey) or (ex, ey) is set, with ex = -1 in column 0, 1 in column `patch_quads`, else 0, and ey the same by rows. There m = 1, whatever the distance. Elsewhere m is the distance's. So only the border row of a patch is forced.

### NO CRACKS, as the header will have it

- **One level apart.** Two drawn patches that share a point in view differ by at most one level: a patch's parent was gone into, so by 3 the squares around the parent are there, and each square around the patch is then there or lies in a patch one level up.
- **The finer side has m = 1** at a shared point: from level 0 up by distance, as before; below level 0 by FORCED.
- **The coarser side has m = 0 there.** By distance: the finer patch is a quarter of a square gone into, so by 1 all its ground is nearer than R(L) + D(L) <= a R(L + 1), as before. And it is not forced there: a patch two levels up from the finer one would have to touch the same point.
- **Patches of one level** give a shared vertex the same m: the distance is the same, and whether it touches a coarser patch is asked of the same squares around the same point.
- **From level 0 up nothing is held back:** 2 asks nothing there, and 3 then holds by the distance alone (S45b's "it never meets level L + 2"). So a held-back patch is of level 0 or below, FORCED is needed only below level 0, and `patch_vertex` and `from_cells` do not change.
- **Between level -1 and level 0** the finer side's parents are worked out from the cells, as before.
- **Out of view** nothing is asked: a border beside a square that is not in view is not in the picture.

LOCAL: a square of level K that is not ready keeps its parent S from being gone into. By 3 that holds back squares of level K beside S, then of level K - 1 beside those, and so on, which reaches less than S's side beyond S. So it changes no patch outside the 3 x 3 squares of level K + 1 around S. With every square ready the choice is CHOICE's; with none ready below level 0 it is the cells'.

### FRAME (`detail/tile_cache.hpp`), with FINEST = `detail_finest_level(dx)`

1. **WANTED:** `choose_patches` at the floor FINEST, without the squares certainly out of view (`map_level_bound`), and of its patches below level 0 only those in view by `tile_level_bound` (as S46a's set). **NEEDED:** the wanted patches below level 0 and every square above one of them, below level 0.
2. **Hold** the needed tiles that are there: none is dropped in this frame. Walk up from each wanted patch and stop at a square already seen in this frame.
3. **Make** the needed tiles that are missing, level -1 first, then -2 and so on, within a level in the order found (the nearest first), at most the frame's count, into free slots or those unused longest. So a tile is made only when the one above it is there. If the needed tiles are more than the cache holds, the last in that order stay missing (`cache_too_small`).
4. **Around the view:** what is left of the count goes to the same for a view `margin_widening` times as wide and high, sparing every tile this frame has used (as now).
5. **Draw.** If no needed tile is missing, the wanted patches are drawn, with no bit set: by NO CRACKS every forced vertex then has m = 1 by distance already, so this is S46a's picture and costs what S46a's frame did. Else `choose_ready` at the floor FINEST with the same `in_view`, and `ready(q)` = q is not a needed tile that is still missing. Either way a patch below level 0 is drawn if its tile is there and its own range of levels is in view. One that is neither there nor needed is left out: nothing wanted inside it is in view.

The frame also reports: the tiles still missing; how many wanted patches are drawn coarser than wanted, the sum of the levels they are coarser by and the most (found by walking up from each wanted patch to the patch drawn over it; only in frames with missing tiles); and the level of the drawn patch nearest the eye by LOD distance (`near_level`).

`floor_level` goes from `DetailFrame` and `DrawStats`. A view is SETTLED when no needed tile is missing.

### The eye's ground

`update_camera` takes `level_at(map, min(drawn.near_level, 0), eye)` in place of the last frame's floor. `seat_target` and `fit_camera` are unchanged (the finest level).

## Changes

- **`src/core/terrain_lod.hpp`, `.cpp`:**
  - Header: HELD BACK, FORCED in SLIDING, the new NO CRACKS and LOCAL, as above.
  - `struct ChosenPatch { PatchId patch; unsigned coarser = 0; };`
  - `std::vector<ChosenPatch> choose_ready(const LodView&, const MapExtent&, const std::function<bool(PatchId)>& in_view, const std::function<bool(PatchId)>& ready);` Empty tests hold for every square.
  - `bool touches_coarser(unsigned coarser, int column, int row);`
  - `double patch_distance(const LodView&, const MapExtent&, PatchId);` the LOD distance of its nearest ground (today's `distance_to` of `cells_of`).
  - `struct PatchIdHash`, moved from `TileCache::PatchHash`.
  - `choose_in_node` takes the "go into" test, so that `choose_patches` (distance) and `choose_ready` (the set of squares gone into) share it. `choose_patches` keeps its results.
- **`src/detail/tile.hpp`, `.cpp`:** `tile_vertex(const Tile&, const LodView&, const MapExtent&, unsigned coarser, int column, int row)`: m = 1 where `touches_coarser`, else `slide(...)`.
- **`src/detail/tile_cache.hpp`, `.cpp`:** FRAME as above. `DetailFrame::Drawn` gains `int coarser`; `DetailFrame` loses `floor_level` and gains `missing`, `coarser_patches`, `coarser_levels`, `coarsest_by`, `near_level`. `frame()` is split into the five steps as private functions, none over 60 lines; the sets it builds are members, cleared each frame. `look`, `lacks_a_tile` and the floors go.
- **`shaders/terrain.vert`:** `layout(location = 1) in int a_coarser;`, `bool touches_coarser(ivec2 at)` with the same bit rule, and in `from_detail` `m = touches_coarser(at) ? 1.0 : slide(...)`. The top comment names FORCED. `from_cells` unchanged.
- **`src/render/terrain_view.hpp`, `.cpp`:** the instance is five ints (attribute 1 at offset 16, `glVertexArrayAttribIFormat`; the `static_assert` grows); the constructor takes `int tiles_per_frame = detail_tiles_per_frame`; the last frame's patches are kept, with `std::span<const DetailFrame::Drawn> drawn() const`; `DrawStats` follows `DetailFrame` (`tiles_missing`, `coarser_patches`, `coarser_levels`, `coarsest_by`, `near_level`; no `floor_level`).
- **`apps/landmotun/view_camera.hpp`, `.cpp`:** `update_camera` as above, and its comment.
- **`apps/landmotun/controls.cpp`** (the ground line; the file has 597 lines, so if it would pass 600 move that function to `view_camera.cpp`):
  - settled: "detail to 0.78 m, made up between the cells" (the finest level the view asks for, as now)
  - tiles missing: "detail to 6.2 m here, more coming" from `near_level`, or "cells only, detail coming"
  - `cache_too_small`: "detail to 6.2 m here: no room for more in this view"
  - the other lines stay.
- **`apps/landmotun/smoke_detail_checks.cpp`:** `wait_for_finest` waits for `tiles_missing == 0` with `near_level` the finest; the switch and the run checks ask for `near_level >= 0` and no tiles needed. No new control, so no new check.
- **`apps/landmotun/shading_reference.*`, `shading_check.cpp`, `shading_scenes.*`:**
  - `Reference` takes the patches to draw as `std::span<const lm::ChosenPatch>`. Settled scenes give it `choose_patches`, every patch and no bit, as now.
  - New entry "tiles missing": the scene "finer ground" again, on a `TerrainRenderer` of its own that makes 6 tiles a frame, one low near view. Frames 1, 2, 4, 8, 16 and 32 after the upload are each compared with a `Reference` of that frame's `drawn()`, with its own tiles.
  - `Branch` gains `held` (a triangle below level -1 with a vertex forced where the distance's m is below 1) and `held_to_cells` (the same at level -1). Both must be reached. If they are not, change the count, the frames or the view, and say so in Execute notes.
  - `draw_settled` waits for `tiles_missing == 0`.
- **`apps/landmotun/frame_times.cpp`:**
  - `at_finest` becomes `settled`; the column is "frames to settle".
  - Turns (0.5, 1, 2 and 4 degrees a frame, 90 frames) and a new zoom (4 km to 50 m, one wheel notch every 2 frames) print per run: tiles a frame, the mean and the worst share of wanted patches drawn coarser, the mean and the most levels they are coarser by, and the frames with anything coarser.
  - The wheel's "frames to settle after a notch" stays.
  - The tile work, the turns and the zoom are run for 16, 32 and 48 tiles a frame (a `Stage` takes the count), one table each.
- **Tests:** below.
- **Documents:**
  - `docs/conventions.md`: the six entries named above.
  - `README.md`: line 50 ("level by level as it is made") and line 280 (detail lost in a fast turn or zoom), with the new figures.
  - `src/io/settings_help.cpp`: the ("view", "detail") entry, if it says how detail arrives.
  - `IMPLEMENTATION.md`: S46c's "Decide at the start" becomes "Decided (2026-12-14)", and S46d's cache figures follow (some 2700 tiles held, not 2014).
  - `STATUS.md`, at approval: the S46a limit "One missing tile in view..." is replaced by the measured table; "Not yet checked" gets the by-eye list of Done when.

## Numerics

- No simulation code changes: the ledger, the snapshot and both Python checks are not affected.
- With detail off, or settled, the instances are S46a's with a fifth int of 0, and the picture is S46a's bit for bit. The five small shading scenes, "patches and sliding" and "finer ground" keep their numbers.
- A forced vertex takes m = 1 exactly, so it is the next level's vertex in the same bits as that level's own patch gives (`slid_vertex` uses `std::lerp`; the shader takes `next` alone at m = 1). At level -1 that is `carried_by` on the cells, the code a level-0 patch runs.
- The cull box of a tile already holds its `next` levels, so a forced vertex stays inside it.
- "Share of the picture" is counted in wanted patches, not pixels: a patch at its range is 64 to 128 pixels wide seen face on, less at a low angle. Say so where the figures are written.
- Budgets (S46, S46a): the worst camera at 4096² stays under 16.7 ms aimed and 33.3 required, settled; 4096 tiles, 142.7 MB.

## Tests

`ctest`, `tests/test_terrain_lod.cpp` (no tiles needed; `ready` drawn at random with fixed seeds, at several densities, on the grids, cameras and floors of `fine_views`):

- With every square ready, `choose_ready` gives `choose_patches`' patches in its order, also with an `in_view` test that leaves out part of the map. With none ready below level 0, the choice at floor 0.
- Whatever is missing, the patches cover the map once, and two that share a side or a corner differ by at most one level.
- A COARSER bit is set exactly where the square beside lies in a coarser patch (against a search of the patches); `touches_coarser` on sides, corners and inside.
- LOCAL: making one more square ready changes no patch outside the 3 x 3 squares around its parent.
- From level 0 up no patch is held back: every vertex of such a patch that a coarser one touches has slide 1 by distance.

`tests/test_detail_tile.cpp`:

- The no-crack test with tiles missing at random: patches that share a side give the same vertices there, every field but `slide` bit for bit, with a held border at every level from -7 to -1 and across -1 and 0, nearer than the distance would put it. The four patches around a shared corner give the same vertex.
- A forced vertex is the next level's own vertex; at level -1 the cell's.
- With every bit clear `tile_vertex` is S46a's (the existing cases).

`tests/test_detail_cache.cpp` (FRAME's cases are rewritten; `Drawer` checks every drawn tile's slot as now):

- Without a source, or with a count of 0, the cells' choice is drawn and tiles are missing.
- Tiles are made level -1 first and never more than the count; no tile is made before the one above it.
- A settled view draws the wanted patches; the same view through `choose_ready` gives the same patches and, with the bits it sets, the same vertices bit for bit.
- While a tile is drawn, every tile above it is in the cache; no needed tile is dropped, over a walk of turns and zooms with a small cache.
- A cache too small says so, keeps the coarser tiles and makes none after the first frames (no tile is made and dropped in turn).
- Turns of 1 and 2 degrees a frame and a zoom from 4 km to 50 m, with 8 tiles a frame on a map of 96 x 96 cells: in every frame, a wanted patch is drawn coarser only if a needed tile of its level or above is missing within the 3 x 3 squares LOCAL names, and no two drawn patches overlap.
- `clear` starts again.

Shown to fail once each, output kept for the summary:

1. FORCED left out of `tile_vertex` (the no-crack test).
2. Rule 3 left out of `choose_ready` (one level apart).
3. `a_coarser` not read in the shader ("tiles missing").
4. The corner squares left out of the shader's `touches_coarser` ("tiles missing").
5. At level -1 the forced parent taken from the tile ("tiles missing").
6. `ready` true for a missing needed tile (the cache's `Drawer`).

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
```

Report: the settled frame times of the eight cameras beside S46a's (`docs/plans/s46a-plan.md`, Execute notes); the settled frame's tile work beside S46a's 1 ms; for 16, 32 and 48 tiles a frame the tile work, the turns and the zoom. If a settled camera is more than 1 ms slower than in S46a, or the worst is over 16.7 ms, stop and tell the user.

The user looks, release, at 512² and 4096²: orbiting and zooming close to the ground without detail vanishing; how new ground sharpens at the picture's edge; whether the jump disturbs; which count. No cracks, flicker or holes, also at the picture's edge.

Checks of `CLAUDE.md`: 2 not affected; 3 the mesh vertices and the slide, changed in `tile_vertex`, `terrain.vert` and the shading check, say so; 4 `/code-review medium`; 5 `/simplify` if over 500 changed lines; 6 name `frame`'s parts and the two files' sizes.

## Risks

- **A crack at the picture's edge,** where squares out of view are not asked. The `in_view` cases and the user's look are the check; if one shows, stop and write it under Execute notes: the rule is not to be patched by eye.
- **Frames that make tiles get slower:** `choose_ready` keeps two sets of some 3000 squares. Keep them between frames; a settled frame does not run it. If a frame that makes 48 tiles takes over 1 ms more than S46a's 10.6 ms, report it.
- **New ground makes its neighbours coarser:** a tile that comes into view missing takes its three siblings one level up until it is made. The table shows how much. The margin, the count and the rule are the user's to change; do not add a second rule.
- **The lift moves** when the nearest patch changes level, by up to the octaves between the two (a metre or two on rough rock). It did so in S46a with the whole view's floor. Report it if the smoke check of the low eye fails.
- **"tiles missing" does not reach both branches** with 6 tiles a frame: see Changes.
- **Session order:** (1) `terrain_lod`, `tile_vertex`, the cache and their `ctest`; the shader and the renderer; the shading check and breaks 1 to 6. Commit. (2) The camera, the panel, smoke, frame times and the tables, documents. If the first session ends inside (1), commit, write Execute notes and tell the user.

## Out of scope

- Growing into a new tile over some frames; any change to `lod_quad_pixels`, the ranges, `margin_widening` or the cache's size; the choice of the count (the user's, at the review).
- Tiles made in the background or during a run (S46d); shores (S46b); river widths (S46e).
- Coarse levels that average (the known limit of S45b); `patch_vertex`, `from_cells` and `terrain.frag`.
- `mesh_slopes` (`STATUS.md`, Open questions).

## Execute notes

Built 2026-12-14 by Opus. The rules are built as planned: no crack, hole or overlap was found with tiles missing at random. Where the plan was changed or added to:

- **The frame's numbers are one struct,** `DetailStats`, in both `DetailFrame` and `DrawStats` (`/simplify`). It has `wanted` too, which the share of patches drawn coarser needs, and `settled()` and `full()` in place of `cache_too_small`.
- **A full cache gives its finest tiles up for coarser ones** (code review). As first built every needed tile that was there was held, also in a view that needs more than the cache has room for, so new ground could stay at the cells for as long as the camera stood still. Now only the first needed tiles in FRAME's order are held, as many as there are slots. The panel says "no room" only once no more tiles are made.
- **No set is kept between frames.** The patches inside any one square follow each other in the choice, so finding the needed squares and counting the coarser patches need no set at all (`/simplify`). `above` and `coarser_bit` are in `core/terrain_lod.hpp`, since the cache, the shading check and the tests need them.
- **Attribute 1 of the instances** must be bound to binding point 0 by hand (`glVertexArrayAttribBinding(vao_, 1, 0)`). By default it reads binding point 1, which is empty, and every scene failed, also without detail.
- **"tiles missing"** makes 3 tiles a frame, not 6, and compares frames 1, 2, 6, 10, 20 and 26 of two views, not 1 to 32 of one: the first view alone showed a forced vertex at level -1 in 3 pixels only, and the second was settled before the last frame.
- **`Branch::held_corner`** was added. With the planned frames break 4 (the corner squares left out of the shader) was not found, since no compared frame had a patch that touches a coarser one with its corner alone. The branch must now be reached, so this can't come back unnoticed. It is 29 pixels; the break changes 9 of them by more than the limit.
- **The shading check leaves out pixels within 1/128 px of the shoreline** too, as it did for triangle edges. In "tiles missing" one pixel some 0.001 px from a steep shore differed by 85: the two sides round the corners differently. It takes 9 pixels from "drawn level, shoreline" and 26 from "finer ground"; the other scenes keep their counts.
- **`--frame-times` also prints the tile work of a settled frame** ("tiles ms"), which Done when asks for.

**Breaks 1 to 6 each failed** where they should (`out/s46c/breaks.txt`, not in git): 1 in the no-crack test with tiles missing, 2 in "whatever is missing, the patches cover the map once...", 3, 4 and 5 on "tiles missing" alone, 6 as a hole found by `Drawer`.

Measured with `--frame-times` (release, Intel Iris Xe, 1920 x 1200; full output in `out/s46c/`, not in git). Settled frames, median ms with detail on. S46a's code was built again and run in turn with the new one, twice each:

| Camera | 1024² S46a | S46c | 4096² S46a | S46c |
|---|---|---|---|---|
| whole map | 3.4, 3.5 | 3.5, 3.5 | 5.8, 5.8 | 5.9, 5.8 |
| halfway | 11.2, 11.5 | 11.6, 11.7 | 8.7, 8.7 | 8.8, 9.0 |
| 2 cells, from above | 5.3, 5.4 | 6.0, 5.9 | 4.5, 6.4 | 5.0, 5.4 |
| 2 cells, low | 9.5, 9.7 | 10.1, 10.1 | 11.1, 11.1 | 11.8, 11.8 |
| 2 cells, low, diagonal | 10.7, 10.8 | 11.3, 11.3 | 11.7, 11.8 | 12.4, 12.6 |
| closest, from above | 3.6, 3.6 | 4.2, 4.3 | 3.4, 3.8 | 4.0, 4.5 |
| closest, low | 7.4, 8.0 | 8.2, 8.0 | 10.7, 10.7 | 11.3, 11.3 |
| closest, low, diagonal | 9.5, 9.6 | 10.1, 9.9 | 12.8, 13.0 | 13.6, 13.5 |

A settled frame's tile work is 1.0 to 2.7 ms. A frame that makes 48 tiles spends 8.6 to 10.3 ms on them, 9.4 on average over four runs, against 7.7 to 10.3 and 8.7 for S46a's code run in turn with it (S46a's notes have 10.6). Before `/simplify` it was 1.4 ms more than S46a's; now it is within the 1 ms the plan allows.

90 frames from the closest low camera, at 1024² and 4096². "Coarser" is the share of wanted patches drawn coarser than wanted, the mean over the run and the worst frame; "levels" the mean number of levels they are coarser by. It is counted in patches, not in pixels.

| | 16 tiles a frame | 32 | 48 |
|---|---|---|---|
| tile work, median ms | 5.2, 6.1 | 6.7, 8.2 | 9.7, 9.7 |
| turn 0.5°: coarser, worst; levels | 0 %, 0 %; 1.0 and 0 %, 1 %; 1.0 | 0 %, 0 %; 0.0 and 0 %, 0 %; 0.0 | 0 %, 0 %; 0.0 and 0 %, 0 %; 0.0 |
| turn 1° | 33 %, 58 %; 1.8 and 26 %, 45 %; 1.8 | 0 %, 0 %; 1.0 and 0 %, 0 %; 0.0 | 0 %, 0 %; 0.0 and 0 %, 0 %; 0.0 |
| turn 2° | 68 %, 78 %; 3.0 and 54 %, 62 %; 3.0 | 44 %, 58 %; 1.9 and 35 %, 45 %; 1.9 | 24 %, 36 %; 1.5 and 19 %, 28 %; 1.5 |
| turn 4° | 78 %, 89 %; 3.5 and 62 %, 71 %; 3.4 | 71 %, 80 %; 2.9 and 57 %, 64 %; 2.9 | 61 %, 69 %; 2.4 and 49 %, 55 %; 2.4 |
| zoom, 4 km to 50 m | 42 %, 56 %; 1.8 and 35 %, 44 %; 1.7 | 25 %, 45 %; 1.4 and 21 %, 36 %; 1.4 | 16 %, 40 %; 1.3 and 14 %, 33 %; 1.3 |
| slowest wheel notch, frames | 25, 24 | 13, 12 | 9, 8 |
| after a jump, frames | 165, 164 | 83, 82 | 55, 55 |

**Chosen by the user at the review, 2026-12-14:** 48 tiles a frame.
