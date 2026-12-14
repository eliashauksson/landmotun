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

Built 2026-12-14 in one session, to the plan. Nothing contradicted it. What differs from its text, or was found:

- **The first frame was not settled,** as Risks foresaw. A run leaves the camera's target where it is, but the eye is raised over the ground under it (`eye_lift`), and the land had risen by 1 to 2 m (drawn) since the picture before. So `want_detail` takes a `WantedDetail`: the camera without its lift, and the level the app reads the ground under the eye at. The worker raises it over its own picture's ground with the function the app uses (`lifted`, `detail/tile_cache.hpp`). The smoke check was not loosened.
- **`detail_of` moved** from the app to `session/map_data.hpp`, since the worker needs it. `shows_detail` is gone, and the camera's functions read `ViewState::detail` themselves.
- **A picture whose detail fails is shown without it,** and the error pauses the run (found by `/code-review`): the map was finished, but was dropped with the tiles.
- **Breaks:** 1 to 4 each failed where they should. Three more did too: the worker not raising the camera (worker test and smoke), a limited run whose wait ignores a due picture, a failed detail that drops the picture. Output in `out/s46d/breaks.txt`, not in git.

**A run** (`--frame-times`, release, Intel Iris Xe, 1920 x 1200, on battery, until 12 pictures or 60 s; two runs, before `/simplify`; full output in `out/s46d/`, not in git). "Frame" is the mean frame that shows a new picture, "others" the median of the rest:

| Map, camera | Detail | Steps a s | Pictures a s | Detail, ms | Tiles | Upload, ms | Frame, ms | Others, ms |
|---|---|---|---|---|---|---|---|---|
| 512², whole map | off | 9.5, 10.2 | 9.5, 10.2 | 0 | 0 | 9.6, 8.4 | 19, 16 | 7.0, 6.7 |
| | on | 9.1, 10.7 | 9.1, 10.7 | 1 | 0 | 10.4, 8.4 | 21, 16 | 6.7, 6.8 |
| 512², closest, low | off | 9.6, 10.2 | 9.6, 10.2 | 0 | 0 | 10.0, 8.6 | 17, 15 | 5.7, 5.1 |
| | on | 5.3, 6.1 | 1.5, 1.7 | 285, 245 | 2855 | 109, 98 | 144, 131 | 15.2, 13.4 |
| 4096², whole map | off | 0.12, 0.12 | 0.12, 0.12 | 0 | 0 | 767, 824 | 802, 859 | 8.2, 8.2 |
| | on | 0.13, 0.12 | 0.12, 0.12 | 45, 45 | 0 | 759, 759 | 791, 793 | 8.1, 8.2 |
| 4096², closest, low | off | 0.13, 0.12 | 0.12, 0.12 | 0 | 0 | 767, 770 | 804, 805 | 8.5, 8.4 |
| | on | 0.12, 0.12 | 0.10, 0.10 | 348, 343 | 3046 | 928, 935 | 952, 959 | 15.4, 15.3 |

At 512² once more after the last change, on mains, closest low camera: 15.6 steps and pictures a second without detail, 8.4 steps (54 %) and 3.0 pictures with it; detail 142 ms, upload 73 ms, the frame that shows a picture 102 ms, the others 13.3 ms.

Steps with detail on are 56 and 60 % of those without at 512² (stop limit 40 %). The stall grows by about 0.12 s at 512² and 0.15 s at 4096². The peak memory at 4096² is 6.2 to 6.3 GiB with detail against 6.0 to 6.2 before it in the same run, the table's own copies of the map included.

**Without the margin** (step 4 left out of `fill`), closest low camera, detail on, in turn with it, twice at 512²: 1.8 and 1.9 pictures a second against 1.6 and 1.6; detail 231 and 219 ms (2442 tiles) against 268 and 260 (2855); the frame that shows a picture 123 and 124 ms against 135 and 137; but the frames between take 16.6 and 16.8 ms against 14.0 and 14.2, since they make the margin themselves. Steps a second are the same. At 4096², once: 279 ms and 2612 tiles. The user keeps the margin (2026-12-14).

**Settled frames** are not slower. All runs were on battery, where `main` is slower too than in S46c's table (on mains), so `main` (S46b) and this step were run in turn, twice. Median ms, detail on:

| Camera | 512² `main` | S46d | 4096² `main` | S46d |
|---|---|---|---|---|
| whole map | 4.1, 4.1 | 3.5, 3.8 | 5.7, 5.6 | 5.8, 5.7 |
| halfway | 11.8, 12.3 | 11.9, 12.0 | 8.8, 8.7 | 8.8, 11.5 |
| 2 cells, from above | 9.8, 10.2 | 9.6, 10.1 | 9.6, 9.8 | 9.6, 8.6 |
| 2 cells, low | 10.7, 11.1 | 10.8, 10.6 | 12.4, 12.7 | 12.6, 12.9 |
| 2 cells, low, diagonal | 10.1, 10.9 | 10.8, 10.7 | 13.4, 12.4 | 13.5, 13.5 |
| closest, from above | 6.8, 7.3 | 7.3, 7.4 | 7.0, 6.9 | 6.9, 7.0 |
| closest, low | 9.8, 10.6 | 10.5, 10.7 | 12.1, 12.2 | 13.3, 11.3 |
| closest, low, diagonal | 10.5, 10.8 | 11.0, 11.0 | 14.3, 14.5 | 14.8, 14.4 |

The 11.5 of "halfway" at 4096² is a disturbed run (slowest frame 21.7 ms; 8.8 twice otherwise).

**tsan:** `ctest` without a report; the app under `--smoke` gives only the two known system-library reports.
