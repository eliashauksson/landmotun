# S46a plan: drawing the finer ground

Planned by: Fable, effort high, 2026-12-14
Approved by user: 2026-12-14

## Goal

The 3D view draws S46's finer ground: patches below level 0 from tiles kept on the GPU, arriving level by level, with a switch that draws the cells alone, cells alone while a run plays, and a camera that comes to 50 m and stays above the ground. Tile time, tile memory and frame times are measured against the budgets. Step: `IMPLEMENTATION.md`, M4d, S46a. Up to two execute sessions. The choices behind it were made by the user on 2026-12-14 and are listed under the step in `IMPLEMENTATION.md`.

This plan was written before S46 was built. Read S46's "Execute notes" (`docs/plans/s46-plan.md`) and its `HISTORY.md` entry first; where a name differs, follow the code. If S46 measured a tile above 1 ms, stop and tell the user before building.

## Conventions touched

All in `docs/conventions.md`, Rendering and The app, unless said.

- **Five 3D rules exist twice** and **The 3D ground is drawn in patches:** the mesh vertices and the slide go below level 0, in `core/terrain_lod.*`, `terrain.vert` and the shading check's CPU picture. Whatever a vertex carries is mixed between a tile's `own` and `next`.
- **The 3D look and river constants are written once:** new constants reach the shader as uniforms.
- **The 3D target's height** and **Drawn heights:** the target is seated on the drawn ground at its point; a per-frame lift is new; the closest distance is in metres.
- **Texture names change on every upload:** the tile cache is emptied on every upload (`MapRenderer::generation()`).
- **What `--check-shading` covers:** a scene for the levels below 0, shown to fail when broken.
- **`landmotun --smoke`** and **View controls need help too:** the detail switch gets a check and a help entry.
- **Parallel code** and **The simulation thread's rules:** the UI thread calls `parallel_for` while the worker may; run the tsan preset. `src/session/` does not change.
- **Graphics boundary:** `lm_render` links `lm_detail`; the cache's bookkeeping has no GL.
- **Not touched:** frozen definitions, config keys, the snapshot, Python second definitions, `terrain.frag`, the 2D map.

## Approach

### Levels below 0 (`core/terrain_lod`)

- A level's spacing in cells is 2^level for any sign; R(L) = rho 2^L dx as now; the choice goes down to a **floor level** (0 = cells alone), which `LodView` carries. NO CRACKS holds unchanged: it never used the sign of the level.
- Below 0 the last vertex index is even, so the parent is index / 2 and the last cell still never moves.

### The frame (FRAME, in `detail/tile_cache.hpp`, no GL)

With `finest = detail_finest_level(dx)`, a cache of `detail_cache_tiles` (4096) and at most `detail_tiles_per_frame` new tiles:

1. If detail is off or a run plays: floor 0, today's drawing, no tiles.
2. A floor's **set** is the patches below level 0 of `choose_patches` at that floor that are in view (by the tile's own range of levels if it is cached, else by `tile_level_bound`; both hold the tile's `next` levels too, since a sliding vertex is drawn between the two). A floor is **complete** when its whole set is cached.
3. If the finest floor is complete, it is drawn. Else go from F = -1 down: a complete floor becomes the drawn floor; at the first incomplete one, make its missing tiles in the choice's order (nearest first) while the frame's count lasts, and go on only if that completed it. If the drawn floor's set and the set being filled do not fit the cache together, stop there.
4. Draw `choose_patches` at the drawn floor, culled the same way.
5. What is left of the frame's count goes to tiles just outside the view: the finest complete floor's choice, in view with every side widened by a quarter (`patch_in_view` with a margin), nearest first.
6. Only the tiles of the drawn floor's set and of the set being filled are held in this frame. Of the others, the one unused longest is dropped first, so the stand-in tiles of floors left behind and the tiles outside the view never keep a finer level out.

So detail arrives coarsest first, a level only when it is complete in the view, and patches always meet by the sliding rule. A turn of the camera that brings in more tiles a frame than the count loses the finest levels until they are made; step 5 covers short turns, and the count covers steady ones (about 23 tiles per degree of azimuth at 1920 x 1200, an estimate).

### Tiles on the GPU

Two RGBA32F textures of 64 x 64 tiles of 33 x 33 texels (2112² each, 71 MB each), made when detail is first drawn. A = (ground, level, water depth, sand) of `own`; B = (own slopes, next slopes). Each instance carries its patch and its slot (-1 at level 0 and above).

### The vertex shader below level 0

- `fine = 1 << -level`; `last = (size - 1) * fine`; `vertex = min(patch.xy * P + local, last)`; offset in cells `vec2(vertex - u_anchor_cell * fine) / float(fine)`, the integers subtracted first.
- `m` as now, with the range `ldexp(u_lod_range0, level)` (exact; not `exp2`).
- `parent = vertex / 2` on level + 1; drawn at `mix(vertex, 2 * parent, m)`.
- Own values: the tile's texel. Parent's: for level <= -2, A at the parent's texel of the same tile (the levels agree there) and B's next slopes there; **for level -1, `carried_by` on the cell textures**, the code a level-0 patch runs, so both sides of that border have the same bits.
- Mixed as now; `terrain.frag` unchanged.

`tile_vertex` in `lm_detail` is the CPU copy: `own` mixed with the parent's `next`.

### A run, the switch, what the app says

- `ViewState::detail` (true at start). The app passes a `DetailSource` to the renderer only if it is on and the run is not playing.
- 3D panel: a checkbox "Detail between cells" with help ("view", "detail"), and the ground line says what is drawn: "detail to 0.78 m, made up between the cells", "detail to 6.2 m, finer coming" (floor above finest), "cells only: detail is off", "cells only while the run plays". The probe is unchanged (2D, cells).

### The camera

- `closest_distance_m = 50` and `eye_clearance_m = 2` in `core/view3d.hpp`. Closest = the least of 50 m, 2 cells and the fitted distance.
- Drawn ground at a point: `detail_point(floor).level_m` at the floor drawn in the last frame, or `cells_point(...).level_m` when that floor is 0; the nearest point of the mesh for a point outside it. Not the finest level: while tiles arrive, or in a view too large for the cache, coarser ground is drawn, and it can be metres higher.
- `seat_target` and `fit_camera` take it at the target, but at the finest level whenever detail is on (the target is set once and should fit the settled view), at the same moments as now and when the switch is changed. A run's pictures still do not move it.
- Each frame `update_camera` sets `target.z = shown_height(target level) + lift`, where the lift is what the eye lacks to be `eye_clearance_m` above the drawn ground under it (as drawn, with the exaggeration), or 0. It can change by metres while levels arrive.

## Changes

- **`src/core/terrain_lod.hpp`, `.cpp`:** `LodView::floor_level`; `lod_view(..., int floor_level)`; spacing by `std::ldexp`; boxes in cell coordinates (`level_vertex_cell`); `choose_in_node` goes down to the floor; `finest_level` starts at the floor; `patch_in_view` takes the range of heights to use and a margin (1 for drawing). `patch_vertex` stays for level >= 0.
- **`src/core/view3d.hpp`, `.cpp`:** the two constants; `orbit_limits`' rule; `double eye_lift(const OrbitCamera&, double ground_under_eye_m)`.
- **`src/detail/tile.hpp`, `.cpp`:** `PatchVertex tile_vertex(const Tile&, const LodView&, int column, int row);`
- **`src/detail/tile_cache.hpp`, `.cpp` (new):** `detail_cache_tiles = 4096`, `detail_tiles_per_frame` (start at 32); `class TileCache` with `clear()` and
  `Frame frame(const DetailSource*, const OrbitCamera&, const MapExtent&, HeightRange drawn_heights, ViewportPx, double exaggeration, const mat4& view_projection, vec3 anchor)`, where `Frame` = floor level, the patches to draw with their slots, the tiles made in this frame with their slots, and how many were needed. It calls `make_tiles`.
- **`src/render/map_view.hpp`, `.cpp`:** `std::uint64_t generation() const`, raised by every `upload`.
- **`src/render/terrain_view.hpp`, `.cpp`:** owns a `TileCache` and the two textures; `draw(map, camera, viewport, exaggeration, const DetailSource* detail)` is no longer `const` and returns `DrawStats {patches, floor_level, tiles_made, tiles_needed, tiles_cached}`; clears the cache when the generation changes; uploads the made tiles (`glTextureSubImage2D`, doubles to floats); instance = four ints; binds the two textures at units 5 and 6. `lm_render` links `lm_detail`.
- **`shaders/terrain.vert`:** as under "Approach"; `a_patch` becomes `ivec4`; samplers `u_tiles_a`, `u_tiles_b`; the top comment names `tile_vertex`.
- **`apps/landmotun/controls.hpp`, `controls.cpp`, `view_input.cpp`, `main.cpp`:** `ViewState::detail` and the last `DrawStats`; the checkbox and the ground line; `seat_target`, `fit_camera`, `update_camera` take the map (`MapData`) and whether detail is drawn in place of `surface`; `draw_frame` builds the `DetailSource` (`detail_source(map.world, map.elevation, map.water->fill)`).
- **`src/io/settings_help.cpp`:** the entry ("view", "detail"): what is simulated and what is made up, off during a run, the probe reads cells.
- **`apps/landmotun/shading_check.cpp`, `shading_scenes.*`:** `Reference` builds patches below 0 from `make_tile` and `tile_vertex` (its own tiles, not the renderer's cache), with the frame's floor; the GPU picture is drawn again until its floor is the finest, and fails after 200 frames. New scene "finer ground": 48 x 48 cells of 100 m with hard and soft rock, sediment on part, a lake and sea; views from 60 m to 2 km, low and high. `Branch` gains `fine` (a triangle below level 0), `fine_sliding`, `finest`. If `shading_check.cpp` passes 600 lines, move `Reference` to `shading_reference.*`.
- **`apps/landmotun/smoke*.cpp`:** checks: at the closest distance detail reaches the finest level within 300 frames; the switch off gives floor 0 and no tiles needed, and on again brings it back; while the run plays the floor is 0, and after Pause it returns; Generate empties the cache (tiles are made again); the 3D closest check uses the new limit; the eye is at least 2 m above the drawn ground in the closest low pose.
- **`apps/landmotun/frame_times.cpp`:** `lift_clear` goes (`eye_lift`). Poses: S45b's five keep their distance (2 cells), named so; three new at 50 m (from above, low, low diagonal). Each pose is measured with detail off and on; with detail on it first prints frames and seconds until the finest level, then the frame times, tiles needed and cached. Also the time of one frame's tile work at `detail_tiles_per_frame`, and a turn: from the closest low pose the azimuth goes on by 0.5, 1, 2 and 4 degrees a frame for 90 frames each, printing the tiles made a frame and in how many frames the floor was above the finest.
- **Tests:** `test_terrain_lod.cpp`, `test_view3d.cpp`, `test_detail_cache.cpp` (new).
- **Documents:** `docs/conventions.md` (the entries above; FRAME's pointer; `--check-shading` coverage), `README.md` (Features, the control, limits, Roadmap; pictures: ask the user for a close-up), `STATUS.md` (Known limits: the figures; detail off during a run; a view that needs more than 4096 tiles loses its finest levels; the target is not reseated by a run; ground between eye and target can hide it; "Not yet checked" by eye).

## Numerics

- No simulation code changes: the ledger, the snapshot and both Python checks are not affected.
- With detail off or the floor at 0, the patches, the instances' first three ints and the picture are today's: the five small shading scenes and "patches and sliding" keep their numbers.
- Tiles are computed in double and stored as float32, for display only.
- Shared vertices: within a level and between two levels below 0, both sides read the same floats; between level -1 and level 0, both run `carried_by`. `ldexp` keeps `m` the same expression on both sides.
- Units: tiles in true metres; the exaggeration is applied in the shader and in the cull boxes; the lift and the clearance are drawn metres.
- Budgets: tile work near 4 ms a frame; 4096 tiles = 142.7 MB of GPU memory; frame 16.7 ms aimed, 33.3 required, worst pose at 4096².

## Tests

`ctest`:
- Patches at every floor from 0 to -7 cover the mesh once; neighbours differ by at most one level; the first patch is the nearest (S45b's cases, with a floor).
- The no-crack test below 0: for patches that touch, `tile_vertex` (and `patch_vertex` at level 0) give the same vertices on the shared edge, every field but `slide` bit for bit, across -1/0 too. It fails with `slide_start` 0.5.
- A fully slid patch below 0 is the next level's mesh; the last cell never slides.
- FRAME: nothing cached and a count of 0 gives floor 0; enough frames reach the finest level, never making more than the count; levels complete coarsest first; all cached gives the finest at once and makes only tiles outside the view; a cache too small for a level stops above it; a cache that holds the finest floor's set and one stand-in set, but not the sets of all floors, still reaches the finest level; no tile of the drawn floor or of the set being filled is dropped; after a small turn within the margin the finest level is drawn at once; `clear` starts again; no source gives floor 0.
- Culling: a culled tile has every vertex outside one clip plane at every slide from 0 to 1 (level -1 slides to the cells' levels), with its own range and with the bound.
- Camera: the closest distance is 50 m, 2 cells or the fitted one; `eye_lift` is 0 above the clearance and exactly the lack below it.

By hand, needing a GPU: `--check-shading` (all scenes; "finer ground" reaches `fine`, `fine_sliding`, `finest`, water, sand), `--smoke`, `--frame-times`.

Shown to fail once each on "finer ground", output kept for the summary: (1) the parent's slopes taken from the own slopes; (2) level -1's parent taken from the tile instead of the cells; (3) the tile read one texel off; (4) a wrong slot; (5) the cull range too small (stray pixels); (6) the cache not emptied on upload (the smoke check).

## Done when

```
echo '{}' | .claude/hooks/test-on-stop.sh; tail -5 build/debug/claude-stop-hook.log
cmake --preset tsan && cmake --build --preset tsan && ctest --preset tsan
cmake --build --preset release
build/debug/bin/landmotun --check-shading && build/release/bin/landmotun --check-shading
build/debug/bin/landmotun --smoke && build/release/bin/landmotun --smoke
build/release/bin/landmotun --config out/s45/1024.toml --frame-times
build/release/bin/landmotun --config out/s45/4096.toml --frame-times
```

Then set `detail_tiles_per_frame` to the largest count whose frame's tile work stays within 4 ms, rebuild, and run the list again. Report against the budgets: tile ms, tiles needed per pose (stop and tell the user if a 1920 x 1200 pose needs more than 3500), frames to the finest level, the turns, frame ms with detail off and on. If the turn of 2 degrees a frame loses the finest level in any frame, tell the user: the count, the margin or the rule is theirs to change. If the worst pose with detail is over 33.3 ms, stop: write the table under "Execute notes" and tell the user. Between 16.7 and 33.3: report it; `lod_quad_pixels` is the user's to change.

The user looks, release, at 512² and 4096²: zoomed to 50 m on a hillside, a valley floor, sediment and a shore; no cracks or flicker while panning, orbiting and zooming; detail arrives level by level and settles; the switch; a run plays on cells and detail returns on pause; the eye stays above ground.

Checks of `CLAUDE.md`: 2 not affected; 3: mesh vertices and the slide changed in `terrain_lod`, `terrain.vert` and the shading check, say so; 4 `/code-review medium`; 5 `/simplify` (over 500 lines); tsan as above.

## Risks

- **Cracks at the -1/0 border** if the shader's parent path differs from `carried_by`. Break (2) shows the scene would notice.
- **More tiles than estimated** (700 to 1600 a view is not measured). The rule above; do not change `lod_quad_pixels` or add a second quad size without the user.
- **A turn outruns the count,** and the close ground gets coarser and finer again. The margin and the measured count are the answer here; do not keep an incomplete level on screen (cracks) or add a second rule without the user.
- **The stand-in costs tiles of its own** (a level's inner disc, used only until the next level is complete): after a jump up to about twice the tiles are made. Report the frames to the finest level; if a wheel step takes over 10 frames to settle, tell the user.
- **Stalls on upload:** 32 tiles are 1 MB a frame; if `glTextureSubImage2D` shows in the frame time, upload each texture's tiles of a frame in one call per tile row or lower the count.
- **The pool is shared with a single Step in progress:** tiles are slower then; no rule is broken (`core/parallel.hpp`).
- **Session order:** (1) levels, cache and their `ctest`; shader and renderer; shading check and breaks. Commit. (2) the switch, the run, the camera, smoke, frame times and the count, documents. If the first session ends inside (1), commit, write "Execute notes" and tell the user.

## Out of scope

- Any change to the surface's definition or its constants beyond `detail_tiles_per_frame` (S46 owns it; the roughnesses change only if the user asks).
- A background thread; tiles kept across uploads; tiles in the 2D map; detail during a run.
- Shores, channels, materials, rocks, plants. Smooth zoom. Ground between eye and target.
- A model card and the roughness comparison (S50).

## Execute notes

Built 2026-12-14 by Opus. Where the plan was changed:

- **FRAME, step 2, culling.** A floor's set goes by `tile_level_bound` alone, also for cached tiles; a tile's own range only decides whether it is drawn. With the plan's rule (own range once cached) a tile its own range put out of view was left out of the set, could be dropped, and was then needed again by its bound: in a cache too small for a level the drawn floor jumped between -2 and -6 from frame to frame. The test "keeps the finest level that fits" found it.
- **FRAME, step 3, the drawn floor** is the finest complete one, searched from the finest up, not the last complete one from -1 down. It is never coarser than the plan's.
- **"finer ground" has 170 x 47 cells,** not 48 x 48: level -1 starts to slide 90 to 122 cells away, so the smaller map never showed the -1/0 border, nor break (2). It also counts pixels on both sides of that border (`to_cells`, `from_cells`).
- **`detail_source` no longer scans the geology** (`check_geology`), since the app makes a source in every frame. It checks that the grids match.
- **Choosing the tiles** took 6 to 12 ms a frame as first built. Now whole squares out of view are skipped (`choose_patches` takes a test), bounds are remembered until the map changes, and a floor that lacks a tile is left at the first one found. A settled frame's tile work is about 1 ms.

- **The eye's clearance** is 2 m or four times the near plane's distance, the greater: far out, where the near plane is further away, 2 m let it cut the ground away (code review).
- **If the GPU cannot hold the tiles** the cells alone are drawn and the panel says so; the plan had the app stop with an error (code review).
- **After `/simplify`:** the 3D camera's code is in `view_camera.*`, taken out of `controls.*`; `slid_vertex` is the one mix of two levels in C++; `drawn_level_at` (`detail/ground.hpp`) is the one look-up of the drawn ground at a point; a floor that does not fit the cache is said by `DetailFrame::cache_too_small`, not guessed from the tiles made.
- **`ctest --preset tsan` needs `setarch -R` in front,** or the test of `drive_world.py` fails (`STATUS.md`, Open questions). The app under ThreadSanitizer, `--smoke`: 32 checks passed, with the two system-library reports that Conventions names and no other.
- **Breaks 1 to 6 each failed** where they should: 1 to 5 on "finer ground" alone, 6 on the smoke check "a new map drops the old tiles".

Measured with `--frame-times` (release, Intel Iris Xe, 1920 x 1200, median ms of 100 frames; full output in `out/s46a/`, not in git):

| Camera | 1024² off | on | 4096² off | on | tiles needed (1024², 4096²) |
|---|---|---|---|---|---|
| whole map | 3.4 | 3.4 | 5.8 | 5.8 | 0, 0 |
| halfway | 2.8 | 11.1 | 3.3 | 8.4 | 822, 744 |
| 2 cells, from above | 1.4 | 5.4 | 1.2 | 4.4 | 475, 198 |
| 2 cells, low | 1.8 | 9.3 | 4.3 | 11.0 | 2014, 1991 |
| 2 cells, low, diagonal | 2.8 | 10.4 | 6.0 | 11.8 | 1985, 1982 |
| closest, from above | 1.3 | 3.6 | 1.2 | 3.5 | 250, 63 |
| closest, low | 1.8 | 7.3 | 4.4 | 10.6 | 2009, 1997 |
| closest, low, diagonal | 2.8 | 9.4 | 6.0 | 12.7 | 1992, 1996 |

The count, at 1024² and 4096² (90 frames of turning from the closest low camera; one wheel notch at a time from 2 km to 50 m):

| Tiles a frame | tile work, median ms | turn 0.5°: frames above the finest | 1° | 2° | slowest wheel notch, frames | after a jump, frames |
|---|---|---|---|---|---|---|
| 16 | 3.9, 4.1 | 4, 3 | 84, 84 | 90, 89 | 25, 24 | 165 |
| 32 | 7.1, 6.3 | 8, 9 | 42, 37 | 87, 87 | 13, 12 | 83 |
| 48 | 8.9, 8.5 | 5, 6 | 9, 9 | 85, 84 | 9, 8 | 55 |
| 96 | 14.3, 17.9 | 2, 3 | 3, 3 | 6, 5 | 5, 4 | 28 |

So no count near 4 ms meets the plan's two tests, a turn of 2 degrees a frame without losing the finest level and a wheel notch settled in 10 frames. A turn needs about 33 tiles per degree, not the 23 estimated. 

**The user chose 48** (2026-12-14), after seeing detail vanish while orbiting and zooming with 16. Measured again with it: tile work 10.6 and 10.7 ms (slowest 14.4), turns of 0.5, 1 and 2 degrees without the finest level in 5, 9 and 85 frames at 1024² (6, 9 and 84 at 4096²), a wheel notch at most 9 and 8 frames, 55 frames (1.0 to 1.2 s, so about 20 ms each) after a jump. The slowest camera's median is 11.0 ms at 1024² and 13.2 at 4096².

Counting the frames without the finest level hid how far the detail drops. One missing tile anywhere in view takes its level from the whole view, so with 16 tiles a frame a low close view turning 1 degree a frame was drawn at levels -3 and -2 in 78 of 90 frames, and at 2 degrees at -1 in 84; with 48 at -7 in 82, and at -4 in 82 (a scratch program on a rough 1024² map; `out/s46a/floors.txt`). The plan's risk "A turn outruns the count" is therefore worse than it says, and the user wants it gone.
