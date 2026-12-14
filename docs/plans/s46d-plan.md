# S46d plan: detail while a run plays

Planned by: Fable, effort high, 2026-12-14
Approved by user: 2026-12-14

## Goal

Since S46a a playing run draws the cells alone: every picture of a run replaces the world, so every tile is out of date, and making them again in the frame (48 a frame) would take a second per picture. The user found the missing detail when trying S46a. S46d makes the tiles for each picture before it is shown, so that the ground and its detail change together.

A playing run is drawn with detail. The simulation worker makes each picture's tiles from the picture's own copy of the world, for the camera the app last drew with, and hands them over with the picture; the app puts them on the GPU in the frame that shows the map. Step: `IMPLEMENTATION.md`, M4d, S46d. Up to two execute sessions.

Decided by the user, 2026-12-14:

1. **Where:** on the simulation worker, as part of making a picture (the draft's "in the background, while the picture before is still shown").
2. **What it may cost: rarer pictures, never fewer levels.** A picture always has full detail. While playing, the next picture is not begun until as long has passed since the last one was made as its detail took. So detail takes at most about half of a run's time, and pictures get rarer close up.
3. **On the GPU: one pair of textures, in one frame.** The picture's tiles are copied in the frame that uploads its map. That frame stalls for the copy (estimated 60 to 90 ms for 2000 tiles; the map's own upload stalls it already). The step measures it. Spreading it over frames, with a second pair, would be a later step.

## Conventions touched

`docs/conventions.md`:

- **The simulation thread's rules** (`session/sim_thread.hpp`): PICTURES gains the detail and the rule of decision 2. The tsan preset is run, and `--smoke` under it.
- **Graphics boundary:** `lm_session` now links `lm_detail` (no GL either).
- **Tiles are kept and made by FRAME** (`detail/tile_cache.hpp`): new FILLED; "so a run draws the cells alone (`shows_detail`)" goes.
- **`landmotun --smoke`:** the run check is rewritten and shown to fail.
- **What `--check-shading` covers:** a scene whose tiles come from a filled cache.
- **View controls need help too:** the ("view", "detail") entry.
- **Parallel code:** `make_tiles` now also runs from the worker thread.
- **Not touched:** frozen definitions, config keys, the snapshot, Python second definitions, the shaders and every rule that exists twice, anything in `src/sim`, `detail/ground.*` and `detail/tile.*`.

## Approach

### The picture brings a filled cache

The app tells the worker the camera of each 3D frame drawn with detail (`DetailCamera`: camera, viewport, exaggeration), or nothing in 2D, with detail off or with no room on the GPU. It is a camera and not a list of tiles, so the worker finds the tiles on the picture's own map: the heights, and with them the levels' ranges and which tiles are in view, change with every step.

After a picture's water is computed, the worker takes the latest camera, makes a `TileCache` of its own and runs one FRAME on it with no limit on the count (FILLED): every needed tile and those around the view (FRAME's steps 3 and 4), made by `make_tiles` from the picture's `MapData`. The picture carries that cache and its tiles.

The app uploads the picture's map and then gives the cache and the tiles to `TerrainRenderer::adopt`, which replaces its own cache and copies each tile to its slot. The next `draw` runs FRAME as always. With a still camera it finds every tile there and makes none; where the camera has moved on, missing tiles are made 48 a frame and S46c's rule draws the place coarser meanwhile.

Why a whole cache and not a list of tiles: the worker's choice is then FRAME itself, with no second definition of "needed"; the slots and the remembered bounds come ready; and a picture cannot be drawn with the tiles of another, since tiles enter the renderer only with their map (`adopt`) or from the shown map (FRAME), and a map upload without tiles empties the cache as now.

The margin is in the fill so that a still camera's frames make nothing during a run. It makes a picture cost more than the 170 ms quoted for 2012 tiles; the step measures it with and without (Done when), and the user chooses at the review.

Dropped: a list of patch names as the request (wrong for the new heights, and invalid for another grid); a second thread for tiles (more handover for little gain: the pool is the limit); fewer levels under a time limit (flickers without a second rule; the user chose rarer pictures).

### RARER (decision 2), in `SimThread::work`

After a picture made at time t whose detail took D, a playing run begins its next picture no sooner than t + D. Until then it steps, or waits for a limited step's time; that wait also ends when a picture falls due. Once the run has stopped the latest state is published at once, as now, with detail. Wall-clock time and not step time, so that a run held to few steps a second is not starved of pictures. Without a wanted camera D is 0 and nothing changes.

### Step and Pause

The camera stays wanted while paused, so the picture of a single Step and the last picture after Pause come with detail too. Generate and Load are unchanged: their detail is made in the frames.

## Changes

- **`src/detail/tile_cache.hpp`, `.cpp`:**
  - `struct DetailCamera { OrbitCamera camera; ViewportPx viewport; double exaggeration = 1.0; };`
  - `DetailView detail_view(const DetailCamera&, const MapExtent& map, HeightRange elevations);` the set-up now in `TerrainRenderer::draw` (anchor cell and position, `view_projection`, `shown_heights`, `lod_view`), so that the worker and the renderer build the same view from the same inputs.
  - `std::vector<DetailFrame::Made> TileCache::fill(const DetailSource& source, const DetailView& view);` FILLED: one FRAME whose count is the cache's size. `frame` and `fill` share one private function that takes the count.
  - `void TileCache::adopt(TileCache&& filled);` takes the other's tiles, bounds and frame number and keeps its own count. Throws `std::invalid_argument` if the sizes differ.
  - Header: FILLED after FRAME.
- **`src/render/terrain_view.hpp`, `.cpp`:**
  - `void adopt(const MapRenderer& map, TileCache&& filled, std::span<const DetailFrame::Made> tiles);` for the map just uploaded: makes the tile textures if needed, adopts the cache, copies the tiles, sets `tiles_of_` to the map's generation. If the GPU has no room for tiles it takes nothing.
  - `upload_tile(int slot, const Tile&)`; `draw` uses `detail_view`.
- **`src/session/sim_thread.hpp`, `.cpp`, `CMakeLists.txt`:**
  - `void want_detail(std::optional<DetailCamera> camera);` under the mutex, replaces the last, wakes nobody.
  - `struct PictureDetail { TileCache cache; std::vector<DetailFrame::Made> tiles; };`
  - `Picture` gains `std::optional<PictureDetail> detail`, `double detail_s` and `double since_last_s` (from the end of the last picture's making to the start of this one's; 0 for the first of a world).
  - `make_picture`: after the water, lock briefly to copy the wanted camera, then `detail_source(map.world, map.elevation, map.water->fill)`, the map's extent and its lowest and highest ground exactly as `MapRenderer::upload` takes them (share the helper if one exists, else move it to `lm_core`), `detail_view`, `fill`.
  - `work`: RARER. Header: PICTURES gains both.
  - `lm_session` links `lm_detail` (PUBLIC); the comment follows.
- **`apps/landmotun`:**
  - `controls.*`: `shows_detail` goes; its callers read `views.detail`. `ground_lines` loses `playing` and its "cells only while the run plays" line.
  - `run_controls.*`: `apply_sim_update(state, renderer, terrain)`; `show_picture` calls `terrain.adopt` after `show_map`, inside the same `failure_of`; `LastPicture` and `PictureStats` gain `detail_s` and `tiles`; the panel's line reads "step 98 ms; picture: copy 4, water 40, detail 170 (2012 tiles), upload 80 ms"; `print_picture_stats` follows.
  - `main.cpp`: after the 3D draw, `controls.sim.want_detail(...)` with the frame's camera if `views.detail` and not `drawn.no_room_on_gpu`; in 2D or otherwise `std::nullopt`.
  - `smoke_detail_checks.cpp`, `smoke.cpp`: "a run draws the cells alone" becomes "a run is drawn with detail" (Tests).
  - `shading_check.cpp`, `shading_scenes.*`: "finer ground" once more with its tiles from `fill` and `adopt` (Tests).
  - New `run_times.cpp`, `.hpp`, called at the end of `frame_times`: the table "a run". For the cameras "whole map" and "closest, low", with detail off and on: a `SimThread` plays the map; a loop polls, shows pictures as the app does (`upload_map`, `adopt`), draws offscreen, wants the camera and sleeps to 16 ms a frame; until 12 pictures or 60 s. It prints steps a second, pictures a second, per picture the mean detail ms, tiles and upload ms, the mean and slowest frame that shows a picture, the median of the other frames, and at the end the process's peak memory (`getrusage`).
- **Documents:**
  - `docs/conventions.md`: the entries named above.
  - `src/io/settings_help.cpp`, ("view", "detail"): a playing run is drawn with detail, made anew for each picture, so pictures come less often close up; off gives the fastest run.
  - `README.md`: line 280 and Features and limits where a run is said to draw the cells alone; the measured figures.
  - `IMPLEMENTATION.md`: S46d's "Decide at the start" becomes "Decided (2026-12-14)" with the three decisions; speed step 2's "S46d's limit in time for each picture" becomes its rule for how often a picture is made.
  - `STATUS.md`, at approval: Known limits, "It is drawn only while no run plays" is replaced by the measured table and the stall; Not yet checked gets the by-eye list of Done when.
  - `docs/engine-api.md`: no change (`lm_session` is listed under "Expect change").

## Numerics

- No simulation code changes. A run's world is the same bytes with and without a wanted camera: detail reads only the picture's copy. The ledger, the snapshot and both Python checks are not affected.
- A filled cache's tiles are `make_tile`'s bits. With a still camera and the eye clear of the ground, the first frame of a picture has the patches, slots and bits that the frames would have reached on that map.
- `detail_view` must give `draw` the bits it had: the five small shading scenes, "patches and sliding", "finer ground" and "tiles missing" keep their numbers.
- A picture holds up to 4096 tiles of 104.5 kB until it is uploaded (2000 tiles: 209 MB). Report the peak.
- Budgets: frame times between pictures stay S46c's.

## Tests

`tests/test_detail_cache.cpp`:

- After `fill`, `frame` on the same view is settled, makes no tile and draws the wanted patches; every drawn slot holds the tile `fill` returned for it (`Drawer`), and each is `make_tile`'s bits.
- `fill` leaves the cache with the tiles that frames reach when run until they make no more.
- A cache smaller than the view needs: `fill` makes no more tiles than slots and keeps the coarsest, as FRAME's step 2.
- `adopt` keeps the count (the next frame makes at most its own) and refuses another size.

`tests/test_sim_thread.cpp`:

- Without a wanted camera a picture has no detail. With one, each picture taken while playing has the tiles of `fill` run in the test on that picture's own map, bit for bit, in the same slots.
- The world after a run with a wanted camera is `lmcli run`'s, as the first case has it without.
- RARER: of the pictures taken while playing, each has `since_last_s` at least the `detail_s` of the one before.
- A camera wanted before a world of another grid is adopted gives no error, and that world's pictures have detail of their own map.

`--check-shading`: "finer ground, filled": the scene's tiles come from `fill` and `adopt`, one frame is drawn and compared with the reference of its `drawn()`.

`--smoke`, "a run is drawn with detail", at the closest distance with the eye well above the ground: start the run; in the first frame of each picture after the first (the map's generation has changed) the view is settled at the finest level and no tile was made; after 3 pictures switch detail off, and the next picture's frames need no tile and `run.last->tiles` is 0; switch it on, pause, and wait for the finest level.

Shown to fail once each, output kept for the summary:

1. RARER left out of `work` (the `since_last_s` case).
2. `show_picture` does not call `adopt` (smoke).
3. `want_detail` never called (smoke).
4. `adopt` copies a tile to the slot after its own ("finer ground, filled").

## Done when

```
echo '{}' | .claude/hooks/test-on-stop.sh; tail -5 build/debug/claude-stop-hook.log
cmake --preset tsan && cmake --build --preset tsan && setarch -R ctest --preset tsan
setarch -R build/tsan/bin/landmotun --smoke
cmake --build --preset release
build/debug/bin/landmotun --check-shading && build/release/bin/landmotun --check-shading
build/debug/bin/landmotun --smoke && build/release/bin/landmotun --smoke
build/release/bin/landmotun --config configs/default.toml --frame-times
build/release/bin/landmotun --config out/s45/4096.toml --frame-times
```

Report the table "a run" at 512² and 4096², and the settled frame times beside S46c's (`docs/plans/s46c-plan.md`, Execute notes). Run the table once more with step 4 left out of `fill` (a temporary edit, not committed) and report both: the user chooses at the review whether a picture brings the margin.

Stop and write Execute notes if steps a second with detail on, closest low camera, are under 40 % of those with it off (RARER promises about half), or if a settled camera is more than 1 ms slower than in S46c.

The user looks, release, at 512² and 4096²: a run close up and low, standing still and while orbiting and zooming; the ground and its detail change together; how much the stall at each picture disturbs; Pause and Step keep the detail; the switch off plays on the cells.

Checks of `CLAUDE.md`: 2 not affected; 3 not affected (no shader or twice-written rule changes; `--check-shading` is run because `draw`'s set-up moves); 4 `/code-review medium`; 5 `/simplify` if over 500 changed lines; 6 name `make_picture`, `work` and `TileCache`'s shared frame function; 7 and 8 as under Documents.

## Risks

- **The stall.** Copying 2000 to 3000 tiles in one frame may take 60 to 135 ms. Report it; do not spread it over frames or add a second pair here.
- **The first frame is not settled** in the smoke check, because the eye's lift or a height the frame reads differs from the worker's. Find which input differs and make both sides take it from the same function; do not loosen the check to "settled within n frames" without saying so in Execute notes.
- **The pool is shared:** the worker's `fill` and the frames' `make_tiles` can run at once, and `MapRenderer::upload` too. `core/parallel.hpp` allows it; tsan is the check. A new report other than the two system-library ones Conventions names stops the step.
- **Memory:** a full cache of tiles in a picture is 428 MB. If the peak at 4096² grows by more than 0.5 GiB, report it; handing over texels instead of `Tile`s is a later change.
- **A limited run:** the wait for the next step's time must also end for a due picture, or pictures come a step late.
- **Session order:** (1) `tile_cache`, `sim_thread`, `TerrainRenderer::adopt`, their `ctest`, tsan, the shading scene and breaks 1 and 4. Commit. (2) The app, smoke and breaks 2 and 3, `run_times`, the measurements and documents. If the first session ends inside (1), commit, write Execute notes and tell the user.

## Out of scope

- Spreading the tiles' copy over frames, a second pair of textures, texels made on the worker.
- Fewer levels while playing; any change to FRAME's rules, `margin_widening`, the count of 48 or the cache's size.
- Detail that arrives with Generate or Load.
- The map's own upload, the step's speed (speed step 2), river widths (S46e).
- The open questions in `STATUS.md` (the tsan launcher of `drive_world.py`, `tools/tsan.supp`).

## Execute notes
