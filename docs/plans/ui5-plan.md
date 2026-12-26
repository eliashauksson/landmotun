# UI 5 plan: the pinned probe, zooming to the mouse, the numbers

Planned by: Claude Opus 5.6, 2026-12-25
Estimated time: building about 50 minutes, checks about 1 hour
Approved by user: 2026-12-25, with the draft of the whole ("work on each step after step automatically"); this file was not shown before building
Checked before building: 26 points by a fresh reader, all changed the plan

## Goal

A click on the land pins a small card to that spot, in 2D and 3D, with what the simulation holds there. The card follows a run and closes with Esc or its x. In 3D the wheel zooms to the spot under the mouse, as it does in 2D. F3 shows the technical numbers at the left. Fifth step of `docs/plans/ui-refactor-draft.md` (feature 7 and the F3 half of 12). Picture: `docs/plans/ui/probe.jpg`.

It starts from UI 4b's branch and uses UI 1's to UI 4b's names (`Places`, `begin_place`, `mark`, `Panel`, `open_panel`, `view_group`, `colour_group`, `scale_text`). A new window or panel needs its line in `order_windows` (`places.cpp`) or `forms` (`panels.cpp`); `docs/conventions.md` (The app and the simulation thread) has these rules.

## Conventions touched

- **Frozen definitions, config keys, snapshot version (2), second definitions, rules that exist twice:** none changes.
- **The probe reads the double fields,** never the float32 textures nor the made-up detail. Stays.
- **The 3D target's height** is set from the ground when the camera is fitted or panned, on a new map, at the detail switch and when switching from 2D. New: the wheel moves the target with its height (THE ZOOM), the next drag, N or V puts it back on the ground without moving the picture (THE ANCHOR), and what is left between target and ground stays while panning (`target_over_ground_m`).
- **THE CUT:** a pick only finds ground that 3D draws.
- **Drawn heights** (EXAGGERATION, `detail/ground.hpp`): the pick marches over them.
- **Help and `--smoke`:** an entry and a check for each new control.

## Approach

**The spot under the mouse in 3D** is where the pixel's ray first meets the drawn ground: a march from the eye in steps, then halving the last one. `core/view3d.hpp` gets the march with the ground as a function, so that `ctest` can give it planes and hills. The app gives the drawn ground at the level that the renderer's rule wants at that distance (CHOICE, `core/terrain_lod.hpp`). While a tile is missing, the picture shows a coarser level there and the spot is off by the difference, a few pixels for a moment.

**THE ZOOM.** All of it works on the camera as drawn, so with the lift that keeps the eye over the ground. Eye and target both move on straight lines to the spot by the same factor. Directions don't change, so the spot stays at its pixel exactly. `target_level_m` follows from the target's height.

The zoom's limits hold for the distance to the target, which can be much nearer than the spot: then the wheel would stop far from it. So the target first slides along the line of sight towards the spot's depth: eye and direction stay, and nothing moves on screen. But the eye's clearance grows with the target's distance (4/1000 of it, `eye_lift`), so it only slides as deep as the eye's height over the ground allows without a lift, and never nearer. From 10 m up that is 2.5 km.

Without a spot (sky, or the eye under the ground) the wheel does what it does today, towards the target.

**One pick a gesture.** The spot does not change while the mouse stands still, so it is kept until the mouse moves, something else moves the camera, or a new map comes.

**THE ANCHOR.** After a zoom the target usually hangs over or under the ground. The first drag after it, N, the compass or V slides the target along the line of sight to where the middle of the screen meets the drawn ground, again only as deep as the eye's height allows. Eye and direction stay, so the picture does not jump. What is then left between the target and the ground at the finest level is kept as `target_over_ground_m`: a pan seats the target that much over the ground. Fitting sets it to 0. A new map on the same grid and the detail switch keep it, so they move the view only as far as the ground moved.

**A click** is a press and a release on the land with less than 4 pixels of movement between them, so dragging still turns and moves.

**What the card says** is made in `src/session/`, as text, where `ctest` reaches it.

### What was tried

On the default map (512 x 512 cells of 100 m, 500 kyr, `out/s57/look/new.lmsnap`), one core, other builds running (2026-12-25; `out/ui5/trial/`):

- **The pick** (`pick2.cpp`, `pick2-*.txt`): 60 random pixels and up to 40 just under the skyline, from six distances between 94 km and 50 m, with the renderer's own rule for the level, against steps of 0.2 m (1 m from 4 km up). Steps of 1 % of the distance, at least 1 m and at most half a cell, find the same point within 4 mm, except at skylines from 200 and 50 m: there a ray that only grazes a crest can pass it and end on the ground up to 75 m behind, and one of 98 met nothing. Such a point is still at the mouse's pixel. With at least 1/8 of a cell, 16 of about 290 rays from 1 km and nearer went astray.
- **Its time:** 0.4 to 17 ms in the median, 34 ms at worst. Hence one pick a gesture, and none in every frame.
- **Seating the target at the next pan would jump** (`pick.cpp`) by up to 124 pixels after ten notches from 4 km and 258 after twenty from 50 m. Hence THE ANCHOR.

### Alternatives dropped

- Reading the depth buffer: exact, but the wheel would wait for the GPU, and no test without a window could hold it.
- Seating the target on the ground after every wheel step: the spot would slip away from the mouse. Seating it at the next pan: the jump above.
- Showing values under the moving mouse as well, as today: the user chose the click.

## Steps

### 1. `src/core/view3d.hpp`, `view3d.cpp`

```cpp
// The direction from the eye through a pixel's place (from the lower left corner, y up), unit.
vec3 pixel_ray(const OrbitCamera& camera, ViewportPx viewport, double px, double py);
// Where a world point is drawn; nothing for one behind the eye.
std::optional<vec2> pixel_of(const OrbitCamera& camera, ViewportPx viewport, vec3 point);

// THE PICK: the first point where the ray from the eye goes from above the drawn ground to on
// or below it, inside map (the app gives shown_extent, less the half cell at its edge that 3D does not draw). ground gives the drawn height at a place,
// for a distance from the eye; it must lie within heights (the app: map_level_bound, detail/tile.hpp, times the exaggeration). A step is 1 % of the
// distance from the eye, at least 1 m and at most half a cell. Nothing if the ray
// leaves the map or heights first, or if the eye is under the ground.
using DrawnGround = std::function<double(WorldPoint, double distance_m)>;
std::optional<vec3> pick_ground(const OrbitCamera& camera, ViewportPx viewport, double px,
                                double py, const MapExtent& map, HeightRange heights,
                                const DrawnGround& ground);

// Slides the target along the line of sight to this depth from the eye, above 0. The eye and
// the direction stay, so the picture does too.
void set_target_depth(OrbitCamera& camera, double depth_m);

// The deepest target that lifts the eye no further (eye_lift), or its present depth if that is
// deeper.
double deepest_target(const OrbitCamera& camera, double ground_under_eye_m);

// THE ZOOM about a spot in front of the eye (as zoom_about does in 2D): set_target_depth to the
// spot's depth, but no nearer than now and no deeper than deepest, then the factor within limits as
// in zoom_orbit.
void zoom_orbit_about(OrbitCamera& camera, OrbitLimits limits, double factor, vec3 spot,
                      double deepest_m);
```

### 2. `src/session/cell_card.hpp`, `cell_card.cpp` (new)

```cpp
struct CellCard { std::string title; std::vector<std::array<std::string, 2>> rows; };
CellCard cell_card(const MapData& map, CellIndex cell, WorldPoint spot);
// Every value of the cell as "name = value unit" lines, each number with all digits needed to
// give back the same double (python_float), for a script.
std::string exact_values(const MapData& map, CellIndex cell);
```

| Row | Text |
|---|---|
| title | "685 m high"; in the sea "sea, 120 m deep"; in a lake "lake, 3.2 m deep"; dry ground below the sea "12 m below the sea, dry" |
| ground | "bare rock" below 0.05 m of sediment, else "3.4 m of sediment" |
| rock | "hard", "soft", or no row for a uniform world |
| drains | "0.010 km²" |
| water | "0.32 litres/s" below 1 m³/s, else "12 m³/s" |
| flows | "to the north-east", "ends in the sea", "leaves the map" |
| valley floor | "125 m wide", "none" |
| rises | "1.0 mm/yr" |
| place | "21.5, 30.0 km", the spot's, not the cell's centre |

Heights and depths from 10 m, widths and the angles in whole numbers, below that one digit after the point; the others with 2 digits (`two_digits`), as in the examples. `exact_values` gives, in this order: `cell_i`, `cell_j`, `elevation_m`, `bedrock_m`, `sediment_m`, `lake_depth_m`, `drainage_area_m2`, `discharge_m3_s`, `receiver_i`, `receiver_j`, `floor_width_m`, `uplift_m_per_yr`, `hard_rock`; a layer the world lacks is left out.

### 3. `apps/landmotun/probe_card.hpp`, `probe_card.cpp` (new)

- `ControlsState` gets `std::optional<Pin> pin;` with the spot (x, y) and its cell. A new map of another size or place drops it; a run's picture and a map of the same grid keep it.
- `void probe_card(ControlsState&, const ViewState&, const lm::MapRenderer&, const FrameSize&);` draws the pin (a red dot with a white ring, at the drawn ground; only the ring when a hill hides the spot, seen by a march over the cells from the spot towards the eye in steps of half a cell, up to the highest drawn height. The first one and a half cells are left out: the spot lies on the made-up ground, which can be below the cells', as in a river's bed; nothing outside the window) and the card beside it: right of it, or left where there is no room, kept inside what the groups, the open panel, the old panel ("panel") and the numbers leave free. An x, and "copy exact values" (`ImGui::SetClipboardText`).
- The next click on land moves the pin. One that finds no ground changes nothing. While hidden (H) the pin, the card and the numbers are not drawn, and are back afterwards.
- Where the free part is too narrow for the card (Help open at 900 x 800), the card gives way: it is not drawn until the panel closes, the pin stays. The numbers give way before it.
- Marks: "card", "card/close", "card/copy", "pin".

### 4. `apps/landmotun/numbers.hpp`, `numbers.cpp` (new)

`void numbers(ControlsState&, const ViewState&, const lm::MapRenderer&, lm::ViewportPx);` at the left below the legend, two columns (the old panel, which is at the left until UI 7, stands below the numbers while they show, else below the legend as now): speed; ground (the two lines of `ground_lines`, in one); the line on the lakes from the old panel (`lakes_line`); in 2D the size of a pixel, in 3D direction, angle and distance; steps, step time, picture times; cells and their size; lowest and highest ground; the last three messages. `ControlsState` gets `bool show_numbers` and `std::deque<std::string> messages` (three, set where the status is set; not an empty one, nor one that only says that work has begun). Mark: "numbers".

### 5. `apps/landmotun/view_input.*`, `controls.cpp`, `main.cpp`

- The click (`ViewDrags` keeps the press's place; 4 pixels in window units). Until the mouse has moved that far nothing turns or pans; then the drag follows with all of the movement since the press.
- In 3D the wheel with the spot kept for a gesture, THE ANCHOR at the start of the first drag (turn or pan) after a zoom, F3. Esc closes list, message, card, panel, in this order.
- `info_section`, `ground_lines`, `lakes_line`, `times_line` and `probe_section` with its lines go; the button "Screenshot" stays at the top of the old panel until UI 7. It then holds that, the settings of a new map and the files.
- `frame_times.cpp`'s `turn_wheel` keeps `zoom_orbit`, which zooms to the middle; its comment says so.

### 6. Help, `--help`, `apps/landmotun/smoke_probe_checks.cpp` (new); an entry in the help for each new control in simple words

The README, `docs/conventions.md` and the pictures are Claude's after the build.

## Numerics

Nothing in `src/sim` changes. The pick is geometry in double; its error is the last halved step, below 1 cm.

## Tests

| # | Input | Expected, source | Broken on purpose by |
|---|---|---|---|
| 1 | `pixel_ray` at the centre; `pixel_of(eye + 1000 ray)` for five pixels | `camera_basis().forward`; the same pixel within 1e-6. By definition, and `view_projection`, written apart | the vertical field of view used for the width |
| 2 | `pick_ground`, a flat ground at 0 and a plane rising 1 in 10 | ray and plane, by hand, within 1 cm | no halving |
| 3 | hills of 64 x 64 cells of 100 m (a sum of sines, 300 m high), the ground bilinear between cells, 40 pixels from 5 km | steps of 1 m along the same ray, halved, find the same point within 1 cm; no pixel within 2 pixels of a skyline | a step of 3 cells |
| 4 | a pixel of the sky; a ray that would first meet ground beyond the map given; the eye under the ground | nothing, all three | the whole map in place of the shown part |
| 5 | `zoom_orbit_about` by 1.1, twenty times, then by 1/1.1 twenty times; the spot 300 pixels beside the middle and 3 times as deep as the target; after each step `lifted` over flat ground at 0, as the app does | the spot stays at its pixel within 1e-6; the eye is back within 1e-6 m | the target moved without its height |
| 6 | the same until the closest and the furthest distance | the target's distance stops at the limit, the spot still at its pixel | no limit |
| 6b | the eye 10 m over flat ground, 50 m from its target, a spot 5 km away | `deepest_target` 2,500 m (10 m / 0.004, by hand); after one notch `eye_lift` is 0 | sliding to the spot's depth (lifts by 10 m) |
| 6c | `set_target_depth` to 0.3 and 5 times the distance; to 0 | eye the same within 1e-9 of the distance, the pixels of five points within 1e-6; throws `std::invalid_argument` | the target moved along x and y only |
| 7 | `test_cell_card.cpp`: a map of 8 x 5 cells made by hand, every field different in every cell: sea, lake, river, bare rock, 3.4 m of sediment, a floor 125 m wide, hard and soft rock; and a world without layers | the texts of the table, from the fields by hand | any field read at (j, i) or from its neighbour |
| 8 | `exact_values` | every number read back equals the field's double, bit for bit | `{:.6g}` |

`landmotun --smoke`: a click pins the card in 2D at the cell under the mouse; the same in 3D (the pinned spot's pixel is the mouse's); a drag pins nothing; a click on a button pins nothing; the card's text changes during a run and its spot does not; Esc closes card before panel; the wheel in 3D keeps the spot under the mouse, and after ten notches at the mouse, a right press moved by 5 pixels moves the spot by 5 pixels, give or take 1 (`pixel_of`, and the 4-pixel rule above); F3 shows and hides the numbers; "copy exact values" puts them on the clipboard; the groups keep clear with the card and the numbers.

## Done when

1. `debug`, `release` and `tsan`: configure, build, `ctest`, all pass.
2. `--smoke` in debug and release: OK, with the new checks.
3. `--check-shading`: OK, unchanged. `--frame-times`: as before within the scatter, not measured again if no drawing code changes; the card's cost a frame, timed once at 512 x 512 and at 4096 x 4096, is under 1 ms (Execute notes).

## Risks

- **Time.** A pick of 34 ms at the start of a wheel gesture is one or two late frames. At 4096² a ray can cross 11,000 half cells, 2 microseconds each. If a gesture stutters on the real map, the wheel picks on the cells and only a click on the made-up ground.
- **A middle of the screen in the sky** (low, looking along the land): there is nothing to anchor to, and the target stays where the zoom left it, over or under the ground.
- **A ground that changes.** While tiles are missing, a coarser level is drawn than the one asked for; the pick then uses the level drawn nearest to the eye, as the eye's clearance does.

## Out of scope

- A profile or a drawing of the values over time.
- Pinning more than one card.

## Execute notes

- Built as planned, 65 minutes. `debug` and `release` with 818 tests and 73 window checks; the broken rules are in the record.
- **The card's cost:** 0.07 to 0.32 ms a frame at 512 x 512, 0.09 to 0.37 ms at 4096 x 4096 (medians of six or seven views; slowest single frame 0.40 ms), the card on and off in alternate frames of one run. The first version took 4.2 ms: `drawn_level_at` worked out the rivers around every place, also where only the cells were asked for.
- **After the build** (two readings, 21 points): `drawn_level_at` looks up the four cells itself from level 0 up, which also makes the pick quicker on the cells. The level at a place is `chosen_level` (`core/terrain_lod.hpp`), by the LOD distance that CHOICE uses, no longer the app's own formula with the true distance; so `DrawnGround` has no distance. The march from the pin to the eye is `behind_ground` in `core/view3d.hpp`, with a test. `turn_view` and `pan_view` call THE ANCHOR, which is private to `view_camera.cpp`. The compass names stand once, in `flow_direction_name`. `years_text` is `grouped_text` in `core/number_text.hpp`.
- **Deviations:** the lines of `exact_values` have no second unit ("elevation_m = 685.25"), since the names end in it. The card is 18 font sizes wide and shrinks to 16 where there is little room, before it gives way. Esc closes the card only if it is drawn; if it has given way to a panel, the panel closes first. A click while the controls are hidden pins nothing. A move in 2D sets `target_over_ground_m` to 0.
- **Known:** the card can cover its own pin where the free strip is narrow, as at 1280 x 800 with Processes open: the old panel's title bar takes 516 pixels at the left even when it is folded. It goes in UI 7. A click on the land that only leaves a text field also pins a card.
- **Not caught by a check:** that the card keeps clear of the numbers, since the old panel is wider and hides it. To be asked again in UI 7.
- **After the code reviews** (`/code-review medium` and Codex, both on the tidied change): a target that a zoom out has left beside the map is no longer pulled back to its edge at once by the first pan or by V and back; it follows the mouse and goes no further out (`put_target`). A movement that comes in the frame of the release counts, so a quick drag pins nothing. The spot kept for the wheel is looked for again after a change of the window's size. The tests of the exact values and of the last messages are stricter.
- **Not taken from Codex:** a mesh of level 1 and up leaves out cells that the pick still sees, but there a quad is at most 2 pixels wide. Close to the ground a zoom can shift the spot, since the eye must stay clear of the ground. Over a spot deeper than the largest distance the target can lie beyond that distance, but the eye does not move. A press less than 4 pixels beside the map and a release on it pins. With three long messages the numbers get so tall that the old panel has no room; that is in UI 7's plan.
- **Checks made stronger:** seven rules broken on purpose were not caught at first or only by chance (a turn without THE ANCHOR, a turned camera with the wheel's old spot, a click while hidden in 3D, the card over the notice, the order of the exact values, the last messages, a target beside the map). Two window checks are new for them, 75 in all.
- **After the `reviewer`** (4 points, all taken): in 3D a pin in the outermost strip, which 3D does not draw (THE CUT), is not drawn beside the land; its card stays. V straight after the wheel has its check back, which the change of the switch's check had taken away. Other heights now go through THE ANCHOR too (`anchor_before_heights`), which the plan had forgotten: "true scale" after a zoom moved the ground in the middle of the screen by 21 pixels. The README no longer says "as close as 50 m", which holds for the target and not for the spot under the mouse. 77 window checks.
- A test of the time before had to change: "the switch to 3D keeps the target on the ground shown" starts from a target on the map, since one beside it may now stay there.
