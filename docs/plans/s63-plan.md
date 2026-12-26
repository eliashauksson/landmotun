# S63 plan: the sea level in the views

Planned by: Claude Opus 5.6, 2026-12-26
Estimated time: building about 1 hour 15 minutes; checks about 1 hour 30 minutes, the user's look not counted (S61, also with the app, two shaders and a look: 40 and about 90 minutes)
Approved by user: 2026-12-26
Checked before approval: 17 points, all of them changed the plan (tests that would have passed with their rule broken or had a wrong expected value, a view test that was missing, a measurement and a picture check that could not have been done as written, the order of the help entries, the width at which the bar gets two rows)

## Goal

The app, the pictures and `lmcli` show the sea where it is, in worlds where it moves (S62). The user can start such a world on the New map page, watch the sea fall and rise in 2D and 3D, and read its level and the part of its cycle. `refuse_moving_sea` goes. Pictures of a world with a fixed sea stay the same, pixel for pixel. The step: `IMPLEMENTATION.md`, "S63: The sea level in the views"; what the milestone decided stands above it, under "Decided for the draft".

**It is built on `main` at 32b6a73.** Line numbers are from there; look for the quoted text if a line has moved.

## Conventions touched

- **Rules that exist twice** (`docs/conventions.md`, the 3D view): `drawn_level`, `vertex_water_depth` and `patch_vertex` (C++ and `terrain.vert`) take the level; the haze (`haze_amount`, `terrain.frag`) is counted from the drawn sea; the heights' ramp starts at another height, in `map_view.cpp`, `terrain_view.cpp` with `terrain.frag`, `shading_reference.cpp`, `legend.cpp` and `world_files.cpp`. The colour tables, the lighting normal and the river rules stay.
- **"Drawn heights":** its `static_assert` that the sea is at 0 goes.
- **The sea's curve is world state:** the sentence on S63 and `refuse_moving_sea` goes. The level in the views is `DepressionFill::sea_level_m` of the drawn map's water, never one of their own.
- **Config keys:** none new. The four of `[sea]` get rows in the app and other help texts.
- **Not touched:** the frozen definitions, the simulation, the snapshot version, the second definitions in Python, the pinned hashes.

## Approach

**The land stays and the sea moves** (the user, 2026-12-26). Heights go on being counted from 0 m, the level of high sea. The level of the moment is a number of its own that comes with the map's water, `map.water->fill.sea_level_m`. Everything that draws gets it from there: the 2D and 3D renderers at `upload`, the finer ground in `DetailSource`, the functions of `core/view3d.hpp` and `core/terrain_lod.hpp` as a parameter without a default, so that the compiler finds every place.

**Exaggeration** still multiplies heights over 0. A sea at -60 m is drawn at -120 m with heights twice as steep, and so are the lakes and the ground beside it, so nothing shifts against anything else.

**The haze** thins with the height over the drawn sea: both heights that `haze_amount` gets have `level * exaggeration` taken off, in `terrain.frag` and in `shading_reference.cpp`. `haze_amount` itself stays.

**The colours of the heights are fixed for the whole run** (the user, 2026-12-26). They span the lowest level that the world's sea will reach to the highest ground, wherever they began at sea level until now (2D with water shown, 3D, the legend, the Worlds page's pictures). A new function in `core/sea_level.hpp` gives it from the curve:

```cpp
// The lowest level that the sea reaches, metres: 0.0 - fall_m, so 0 and not -0 for a fixed sea.
double lowest_sea_level(const SeaCurve& curve);
```

With a fixed sea that is 0.0, and every picture stays the same. The highest ground changes with the run, as it does today. Two places keep their ranges: 2D with the water hidden (lowest to highest ground) and the New map page's preview (time 0, high sea).

**The part of the cycle** has two users, the bar and `lmcli info`, so it is one function beside THE CURVE:

```cpp
enum class SeaPart { falling, rising, high };
// What the sea does at a time, and for how many years more. With t of THE CURVE: falling while
// t < fall_yr, rising while t < fall_yr + rise_yr, else high; at a corner the part that begins.
// The curve must move.
struct SeaMoment { SeaPart part; double left_yr; };
SeaMoment sea_moment_at(const SeaCurve& curve, double time_s);
```

**The bar** (the user, 2026-12-26: beside the clock) gets a group `bar/sea` between the clock and the pace, only if the shown world's sea moves. Above, in the clock's size: `sea -60 m`; below, in the soft colour: `falling, 40,000 yr left`. Level and years in whole numbers, never "-0". The texts come from a function of `lm_session`, so that they can be tested. The group keeps the width of its widest text in this world (the lowest level; the longest of the three lengths), so that no button moves. Where the one-row bar does not fit, the group is the first in the second row: the bar has two rows below 75 font sizes of window width (`narrow_window`), and with this group below 80. In the trial the bar with the group was 76 font sizes wide (1144 of 1280 pixels), and without it 63. Only the bar asks for 80; the other callers of `narrow_window` keep 75.

**The card of a clicked place** (the user, 2026-12-26: over 0 m, with a row). The title stays `<height over 0> m high`, with a minus sign below 0. In a world whose sea moves, dry ground at or above the level gets a first row `over the sea`, `21 m`. Dry ground below the level keeps today's title, `<level - z> m below the sea, dry`, and gets no row; nor do sea and lakes. The sea's depth is counted from the level of the moment. `exact_values` keeps `elevation_m` over 0 and gets no new line.

**The New map page** (the user, 2026-12-26: under "more settings"): a group "Sea" with the four rows, above "Where the land rises". The help lists settings in the page's order (`test_settings_help.cpp:195`), so the four entries of `[sea]` move in `settings_help.cpp` to before `uplift.fade_inland_m`. The button then says "more settings (21)" and not 17.

**`lmcli info`** prints, only for a world whose sea moves, one line after `time`: `sea level       -60 m, falling for 40000 yr more`. The level is in metres to one decimal at most (`-37.5`, `-60`), the years are whole. It needs the curve of a snapshot, so `read_sea` of `sim/world.cpp` becomes public under the name `sea_of_snapshot`, and it now ends with `check_sea_curve`, which `read_sea` left to its caller: a file with a fall of 0 years is refused and not divided by.

**The worker** needs no new rule. A picture's water has the level of its time and the next step needs that of its end; `water_fits` (S62) already makes new water then.

### What was tried

A throwaway program, built from `main` with the level put into the views as above (`out/s63/trial.patch`; scripts in `out/s63/scripts/`, not committed). The worlds are S62's: seed 1, 200 m cells, sinking 0.5, a fall of 120 m.

1. **The sea is where it should be.** Pictures at 197 kyr (0 m), 240 (-60 m) and 280 (-120 m), in 2D and 3D with finer ground, are on `out/s63/look.html`. Coast, river mouths, lakes and shores look right at all three. 23 to 24 % of this map is dry sea floor at the lowest sea.
2. **Ground and sea moved together give the same picture.** `--check-shading` with every 3D scene and its sea 60 m lower (`scripts/shift_patch.py`): all 21 scenes pass against the C++ reference, and each picture is that of the scene as it was: in 16 scenes at most 3 pixels of 120 000 differ, in the worst 13, all by one step but for a single pixel (56 steps, at an edge). With the haze counted from 0 again, over 1000 pixels differ in 16 scenes, up to 28 600. So the count of differing pixels tells a broken rule from rounding, and their size does not.
3. **The same for the finer ground alone** (`scripts/moved_tiles.cpp`, `scripts/breaks.sh`): tiles of levels -1, -3 and the finest on 15 test maps (`shore_maps()`, and `gorge_map`, `outlet_map`, `mouth_map`, `steep_coast_map`, `wide_river_map`) and on the same maps 60 m lower agree to 1e-11 m, with the same sand and gravel. With a sea at 0 put back in any one of four places, some map is off by metres; the river's bed shows only on `mouth_map` and `steep_coast_map`.
4. **With a sea at 0** the same program passes the shading check as before.
5. **Three places for the colours' start, three for the bar and three for the card** were drawn by the trial program and shown to the user (`out/s63/look.html`).
6. **The view's own level** (`scripts/moved_view.cpp`, `scripts/view_breaks.sh`). 192 views of a map and of the same map 60 m lower draw the same patches of cells. With `DetailView::sea_level_m` forgotten, 9 of them draw others. With 0 in the heights that `lod_view` gets, none does, so test 7b checks that by itself.
7. **Times** (`--frame-times`, release, 1920 x 1200, Intel Iris Xe, on mains, one run each). "Rising" starts at -120 m and rises by 12 m a step. "Still" is the same ground with the sea fixed at 0 m.

   | Map | Sea | Pictures a second, whole map | Close and low, with detail | Median frame between pictures, whole map | Close and low, with detail |
   |---|---|---|---|---|---|
   | 1024², 100 m | rising | 2.2 | 0.83 | 10.5 ms | 27.3 ms |
   | | still | 2.9 | 0.83 | 8.8 ms | 26.5 ms |
   | 4096², 100 m | rising | 0.07 | 0.07 | 19.6 ms | 82.5 ms |
   | | still | 0.08 | 0.08 | 19.6 ms | 85.5 ms |

   So a moving sea costs pictures seen from afar, about a quarter of them at 1024², and next to nothing close up, where the finer ground takes the time. The memory at 4096² peaks at 8.8 GiB and not 7.6. Without a run, at 1024² and the lowest sea, 31 of 32 cameras stay under 16.7 ms. The one from halfway, scenic with detail, takes 22.0 ms, and 15.6 at high sea; the whole map, scenic with detail, takes 14.6 and 7.6. More of the view is then dry land with rivers, which is the likely cause. That is over the 16.7 ms that `STATUS.md` counts by and within the 30 frames a second of `PLAN.md` D10.

### Alternatives dropped

- **Heights counted from the sea of the moment.** The rule "the sea is at 0" could stay, but in a run the land would rise and sink in the picture while the sea stood still, and the views would need a moved copy of the ground (134 MB at 4096²).
- **The colours from the sea of the moment** (all land changes its colour with the sea) or **from 0 m** (the dry sea floor in one dark green).
- **The bar's level in the line under the clock** (no room while the note says "playing, 5,000 yr a second") or **as a small drawn curve** (widest, without the years left).
- **The card's height over the sea of the moment:** a hill's number would change with the sea and not match the legend.

## Steps

1. **`src/core/sea_level.hpp/.cpp`:** `lowest_sea_level`, `SeaPart`, `SeaMoment`, `sea_moment_at`; the constant's comment: only the starting ground uses it. Tests 1 and 2.
2. **`src/core/view3d.hpp/.cpp`:** `drawn_level(z_m, water, sea_m)`, `vertex_water_depth(..., stride, sea_m)`, `shown_height(z_m, exaggeration, sea_m)`, `shown_heights(range, exaggeration, sea_m)`; the `static_assert` goes; the comments on heights and on the haze say what is counted from where. **`src/core/terrain_lod.hpp/.cpp`:** `patch_vertex(..., column, row, sea_m)` and `level_vertex`. Tests 3 and 4.
3. **`src/detail`:** `DetailSource::sea_level_m`, set by `detail_source` from the fill; `SourceWindow::sea_level_m`; the calls in `ground.cpp`, `channels.cpp`, `tile.cpp`; `map_level_bound(elevations, dx_m, level, sea_m)`; `DetailView::sea_level_m` and `detail_view(seen, map, elevations, sea_m)` in `tile_cache`. Its callers: `sim_thread.cpp:260`, `terrain_view.cpp:228`, `view_camera.cpp:116`, `shading_check.cpp:301`. Tests 5 to 7.
4. **`src/render`:** `MapRenderer::upload` gets one more parameter, `double colours_from_m`, and keeps it and `fill.sea_level_m` (`colours_from_m()`, `sea_level_m()`), also in the `Source` that a pass reads. `map_view.cpp:496` and `terrain_view.cpp` use them; a new uniform `u_ramp_low` in `terrain.frag`; `u_sea_level` gets the level; the haze as above. `upload_map` (`controls.cpp:86`) passes `lowest_sea_level(map.world.sea)`.
5. **`src/session`:** `refuse_moving_sea` and its three calls go (`sim/world.hpp/.cpp`, `map_data.cpp`, `lmcli/detail_command.cpp:46`), with the line in `load_map` that sets `sea.fall_m = 0.0`; `LegendInput` gets the height that the colours start at; `cell_card.cpp`; `world_picture`; the four rows in `new_map_settings.cpp` (group "Sea", units m and yr, no slider); a new `sea_text.hpp/.cpp` with the bar's two texts for a world and the widest ones. Tests 8 to 12.
6. **`apps/landmotun`:** the bar, whose clock gets a place of its own, `bar/clock`, so that the smoke test can see what lies over it; the group's call in `more_rows` (`new_map_page.cpp`); the legend's input (`colours.cpp:236`). **The shading check:** the reference takes the level and the colours' start from the scene (`Scene::colours_from_m`, 0 by default); the scenes compare with their own `fill.sea_level_m` in place of the constant (`shading_scenes.cpp:124, 281, 358, 571`); `moved_by(scene, metres)`; tests 13 and 14. **The smoke test:** test 15.
7. **`apps/lmcli/main.cpp`:** the line of `info`. Test 16.
8. **Texts by Codex** (`write-docs`), once the code is final: the help of the four `[sea]` keys (`settings_help.cpp:476`; they say that the app cannot show such a world), the texts of the bar, the card's row, `lmcli info`; `README.md` ("Sea level": the paragraph "For now the app ... refuse"; the New map page; the roadmap).
9. **Texts by Claude:** `docs/conventions.md` (the ranges of the ramp, "Drawn heights", the five 3D rules, the sea's curve); `docs/models/sea-level.md` (Limits, Tests); `IMPLEMENTATION.md` ("Decided", "Found"); `STATUS.md` with the limits found; `HISTORY.md`.

**Pictures:** those in `docs/images/` show worlds with a fixed sea and must come out the same, but for `new-map.jpg`, which is retaken for its button ("more settings (21)"). A picture of a low sea comes with S64, which turns the moving sea on and retakes them all.

## Numerics

Heights and levels are double, in metres, until they reach the GPU as float. The simulation does not change, so no ledger or second definition does. **A fixed sea stays bit for bit:** its level is 0.0 and so is `lowest_sea_level`; `x - 0.0` is x, and `max(z, 0.0)` and the ramp's quotient are what they were. The haze subtracts `0.0 * exaggeration`. Test 14 and the pictures under "Done when" hold it.

## Tests

Each is seen to fail once with the broken rule in the last column. "By hand" follows from the rules above.

| # | Test, where | Input | Expected, and where from | Broken on purpose |
|---|---|---|---|---|
| 1 | The part of the cycle, `test_sea_level.cpp` | 120 m, 80, 10 and 10 kyr, at 0, 40, 80, 85, 90, 95, 100 and 497 kyr; the same with `high_yr = 0` at 90 kyr | by hand: falling 80 000 and 40 000 yr left, rising 10 000 and 5000, high 10 000 and 5000, falling 80 000, high 3000; falling 80 000 | `<=` for `<` at each corner; the years left counted from the cycle's start |
| 2 | The lowest level, same file | the curve above; `SeaCurve{}` | -120, equal to `sea_level_at` at 80 kyr; 0 with `signbit` false | `-fall_m`; the level of the moment |
| 3 | Drawn levels, `test_view3d.cpp` | the existing cases at 0, and at -60 m: sea over ground at -100, a lake at -40 with 55 m, dry ground at -30 and at -80; `shown_heights` of -900 to 500 m, times 3 | by hand: -60; 15; -30 and -80; -180 to 1500 | the constant 0 in `drawn_level`; in `shown_height` |
| 4 | A shore's depths, `test_view3d.cpp` | the grids of the existing tests of `vertex_water_depth`, ground and sea 60 m lower, all strides | the depths at 0, to 1e-9 m | the level left out in the land's branch |
| 5 | Finer ground moved with its sea, `test_detail_tile.cpp`; `moved(map, metres)` in `detail_maps.hpp` | the 15 maps of What was tried, 3, with ground and bedrock 60 m lower, `geology.offset_m` 60 m higher and the fill's level (that of `rivers` too) at -60 m; levels -1, -3 and the finest | every vertex: ground and level 60 m lower, depth and slopes the same, to 1e-9 m (tried: 1e-11), sand and gravel equal; `drawn_level_at` at level 0 and the finest, at 200 places of each map, 60 m lower | 0 for the level in turn in `source_cell`, `highest_water_around`, the constructor of `DetailGround`, `river_bed_m` (tried: each is found), and in `drawn_level_at` |
| 6 | Shores and shared edges with a low sea, `test_detail.cpp`, `test_detail_shores.cpp`, `test_detail_tile.cpp` | `shore_maps()` and `maps()` of `test_detail_tile.cpp` with two more maps: `wet_map(24, 24, 100.0)` and `delta_front_map(25.0, 55.0)`, 60 m lower | the rules of the existing tests that loop over the list: a shore at most half a cell from a wet and from a dry cell, water level, no step, shared edges bit for bit | 0 in `drawn_level_of` of `detail_shores.hpp`, which must take the map's level |
| 7 | Bounds with a low sea, `test_detail_tile.cpp` | `map_level_bound` of -300 to -100 m with the sea at -60 m, and of -240 to -40 m with the sea at 0, for each level of 12.5, 100 and 200 m cells; and the two tests of bounds with the moved maps of 6 in `bound_maps()` | the first is the second, 60 m lower, to 1e-9 m; a tile's bound holds its levels and lies inside the map's | 0 in `map_level_bound` (its bound then only gets wider, which the first part alone finds); 0 in `level_bound_without_channels` |
| 7b | The patches of a view, `test_detail_cache.cpp` | `wet_map(96, 96, 100.0)` and the same 60 m lower, views from 60 m to 20 km away, at 5, 20 and 60 degrees, from four sides, heights once and twice as steep, the camera 60 m times the steepness lower | the same patches are drawn, without a source (all views) and settled with one (one view of each distance). By hand: `lod.height_m` is 0 for an eye at -40 m over a map of -300 to 50 m with the sea at -60 m | `DetailView::sea_level_m` not set (tried: found); 0 in `detail_view`'s `shown_heights` (gives 40 m) |
| 8 | The card, `test_cell_card.cpp` | `made_map` with a curve of 120 m at 40 kyr and its fill at -60 m: sea on -100 m, dry ground at -39, 20 and -80 m, a lake; the same with a fixed sea | by hand: "sea, 40 m deep"; "-39 m high" with "over the sea", "21 m"; "20 m high" with "80 m"; "20 m below the sea, dry" without a row; the fixed one as before | the constant 0 in the depth; the row left in for a fixed sea |
| 9 | The legend, `test_legend.cpp` | heights -300 to 1234.6 m, colours from -120 and from 0 m | "-120 m", "1,235 m"; "0 m", "1,235 m" | the constant 0 |
| 10 | The bar's texts, new `test_sea_text.cpp` | the curve of test 1 at 0, 40, 85 and 95 kyr, and at 240 yr (-0.36 m) | by hand: "sea 0 m" "falling, 80,000 yr left"; "sea -60 m" "falling, 40,000 yr left"; "sea -60 m" "rising, 5,000 yr left"; "sea 0 m" "high, 5,000 yr left"; "sea 0 m"; the widest are at least as long as each of them | no rounding before the text (gives "-0") |
| 11 | Worlds whose sea moves open, `test_world_files.cpp` (in place of the test of the refusal) | `check-64` with a fall of 120 m, run to 8 kyr (its fall takes 16 kyr) and saved | `load_map` gives the fill's level -60 m and settings with the fall; `generate_map` accepts them; a world with a fixed sea whose config moves it opens with a level of 0, and its settings keep the fall; `world_picture` of a map with a fixed sea, and of the same 60 m lower with a fall of 60 m and its fill at -60 m: each byte at most 1 apart | the line that sets `fall_m` put back; 0 for the colours' start in `world_picture` |
| 12 | The rows, `test_new_map_settings.cpp`, `test_settings_help.cpp` | the existing lists, with the table `sea` | 18 numbers under "more", 32 settings in all, each in the help | one row left out |
| 13 | `--check-shading`: moved scenes | the first view of each 3D scene once more, with ground, rock, sea, cameras and colours' start 60 m lower, GPU against GPU | the picture of the scene as it was: at most 0.05 % of the pixels differ at all, and at most 0.01 % by more than one step (tried, on the first views: 13 and 1 of 120 000) | the haze from 0 (tried); `u_ramp_low` as 0; `u_sea_level` as 0 |
| 14 | `--check-shading`: the reference with a low sea | two more scenes against the C++ reference: "drawn level, shoreline", its ground and sea 60 m lower, with colours from -120 m, and "finer ground", 60 m lower with colours from -60 m; one more flat picture with colours from -120 m | the limits of the other scenes | in the shader alone: `u_ramp_low` as `u_sea_level`, which 13 cannot see since both move together there; the haze from 0 |
| 15 | `--smoke`: a world whose sea moves | a small world with a fall of 120 m, made on the New map page through the row "sea falls by", then 8 steps of 1000 yr, in 2D and 3D, in windows 1280, 1160 and 900 wide | the text is "sea -12 m" (by hand: 120 * 8 / 80); `bar/sea` lies over neither `bar/clock` nor `bar/pace`, and the bar stays inside the window; `bar/second half` is on the first row at 1280 and on the second at 1160 (77 font sizes) and 900; on the default world `bar/sea` is not drawn, and the bar has one row at 1160 | the group drawn always; two rows only below 75 |
| 16 | `ctest`: `lmcli` | `lmcli info` of the existing `sea-10-kyr` and `sea-20-kyr` worlds; `lmcli tile` of the first (in place of the refusal) | by hand from the lengths of `check-64` (16, 8 and 4 kyr): "-75 m, falling for 6000 yr more" and "-60 m, rising for 4000 yr more"; the tile is written | the part's words swapped |

**Existing tests that must not change:** the pinned hashes, every case of `check_routing.py` and `check_step.py`, the existing scenes of `--check-shading`. **That change on purpose:** the calls with one parameter more (0.0, or the map's own level), "the app opens and makes no world whose sea moves", "lmcli tile refuses a world whose sea moves", the counts of the New map page's settings.

## Done when

1. `echo '{}' | .claude/hooks/test-on-stop.sh` passes, and so do the presets `release` and `tsan`, one after the other.
2. `python3 tools/python/run_hidden.py build/release/bin/landmotun --smoke` and `--check-shading` pass.
3. `grep -rn "sea_level_m\b" src apps` shows the constant only in `core/sea_level.hpp` and `sim/uplift.cpp`, and otherwise members and parameters; `grep -rn "S63\|refuse_moving_sea" src apps tests` shows nothing.
4. **A fixed sea looks the same:** the pictures `map-eroded`, `overlay-3d` and `app-3d`, taken by the script of `out/s61/pics/` (`a.txt`; its world is `out/s57/look/new.lmsnap`) from `main` and from the branch, are the same pixel for pixel, and `lmcli tile configs/default.toml --level -3` at one inland and one coastal place writes the same bytes.
5. **Frame times.** `--frame-times` starts from a config, so at time 0. `out/s63/frame-times.patch` lets it start from a saved world; it is put on a throwaway worktree of the branch and never committed. The two 1024² worlds of What was tried, 7 (`out/s63/worlds/n1024-k180.lmsnap`, `n1024-high.lmsnap`), give the table's figures within a tenth, and no camera's median frame is over 33 ms (`PLAN.md`, D10: 30 a second). With `configs/default.toml` the program is as fast as `main`'s within a tenth, run in turn.
6. **The user has watched a full cycle** of 100 kyr in the app, in 2D and in 3D, from afar and low over a coast.

The review is `/code-review medium`, then Codex and the `reviewer`.

## Risks

- **One place still reads 0.** The parameters have no defaults, so the compiler names the callers; tests 5 and 13 find a wrong value. `DetailSource`, `DetailView` and `LegendInput` are built with named members, where a forgotten one is silently 0: tests 5, 7b and 9 each break one.
- **Something in the finer ground depends on the height itself** and not on differences. The trial's pictures say no, for the scenes of the check. If test 5 finds a place, stop and report it.
- **A low camera while the sea rises.** The target holds its height in a run, and the eye is lifted clear of the water (`lm::lifted`), so the view goes up with the sea. It is part of the user's look.
- **Close up the coast changes in every picture,** by up to 12 m of level in 1000 years. That is the simulation's step and not a fault of the views.

## Out of scope

A picture between two steps; waves, foam or a wet look on the dry sea floor; the sea's level as a command during a run; a measured sea level curve; turning the moving sea on by default (S64); the pictures of `docs/images/` (S64).

## Execute notes

Built by the `executor` on 2026-12-26, steps 1 to 7, in 68 minutes. What differs from the plan:

- **`sea_part_name(SeaPart)`** is new in `core/sea_level`: the bar and `lmcli info` need the same three words.
- **Test 5** runs on the 15 maps of the plan. The two maps with a low sea of test 6, which `shore_maps()` now holds too, are left out there: they are such moved maps themselves.
- **Test 13** also runs on the two new scenes of test 14.
- **Test 14 does not see the haze counted from 0** (its last column says it would): 60 m of level changes no channel by more than one step, which is the limit against the C++ reference. Test 13 finds that break, in 21 of 23 scenes, and the header comment of `shading_scenes.hpp` says so.
- **`MapRenderer::upload`** refuses a start of the colours that is not finite.
- **The card** never shows "-0.0 m high".
- **The test of `lmcli tile`** shows that the command succeeds on a world whose sea moves (with `--from`), not what is in the tile; test 5 has the values.
- **`lmcli info`** on a damaged file with a time below 0 and a moving sea prints a line and does not refuse it: `sea_of_snapshot` checks the curve alone. Opening such a world is still refused.

What the clean-up (`/simplify`) changed after the user's look, with the same results:

- **`SourceCell::level_m`** holds a cell's drawn level, so `river_bed_m`, `drawn_level_at` and `level_bound_without_channels` no longer work it out themselves. Three of the rules that test 5 and test 7 broke one by one (5e, 5f, 7b) are now the one in `source_cell`.
- **`MapRenderer::Source`** has the start of the colours but not the sea's level (step 4 of the plan names both): no 2D pass reads the level.
- **`LegendInput`** has one number for where the colours start, in place of the lowest ground, the flag `from_sea_level` and a level. `shown_legend` chooses it.
- **`number_text`** never writes "-0", so its callers don't have to see to it.
- **`Smoke::check_sea_in_bar`** starts in the view that is on, and not always in 2D.

After the reviews:

- **Test 15** also checks in which row the sea's level stands, and that the legend starts at -120 m while the sea is at -12 m. Before that, no test saw which height `upload_map` and `shown_legend` hand on.
- **Test 11** also has the sea at another level over the same ground: the picture is the same.
- **Tests 4, 5, 7b and 8** are stricter: the sea in each of the nine cells, no difference that is not a number, no empty view, a row "over the sea" found wherever it stands.
- **`lmcli info`** rounds the years as the bar does. They differed by one where half a year is left.
- **Two older help texts** ("natural", "sea and lakes") said that the colours start at sea level.
