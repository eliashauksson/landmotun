# UI 3 plan: the view group and the corner button

Planned by: Claude Opus 5.6, 2026-12-25
Estimated time: building about 40 minutes, checks about 1 hour
Approved by user: 2026-12-25, with the draft of the whole ("work on each step after step automatically"); this file was not shown before building
Checked before building: 16 points by a fresh reader, all changed the plan

## Goal

Three buttons at the right edge turn the view: a compass (north up), 2D or 3D, and "whole map". Switching between 2D and 3D keeps the place and the size on screen. In 3D the notice in the lower right corner, which says what is not to scale, becomes a button that opens the settings of the 3D look. Third step of `docs/plans/ui-refactor-draft.md` (features 4 and 6). Pictures: `docs/plans/ui/screen.jpg`, `look.jpg`.

It starts from UI 2's branch, which has what this plan builds on: the table `forms` of the panels in `panels.cpp` (name, title, width, height, whether it stands on the lower limit, key, content), `toggle_panel`, `panel_button`, `last_box` and `edge_above`, `order_windows` in `places.cpp` (a new window needs its line there), `show_wanted_help`, `Places`, `mark` and `explain`. `docs/conventions.md` (The app and the simulation thread) has their rules.

## Conventions touched

- **Frozen definitions, config keys, snapshot version (2), second definitions, rules that exist twice:** none changes.
- **The 3D target's height** is set only when the camera is fitted or panned, on a new map and at the detail switch. New: a switch from 2D that moves the target counts as a pan.
- **What is not to scale is said on screen** (`scale_notice`): the text becomes the button's and now also says "true to scale". Still shown while H hides the controls.
- **"The app's `ViewState` keeps the 2D view and the 3D camera apart"** (Orbit camera angles, and the comment above `ViewState`): no longer so at a switch, which carries place and size over. Between switches each still moves alone.
- **"Keep the camera within its limits":** the limits hold for the wheel. A switch from 2D may give a distance beyond the furthest (about 494 km against 380 on the start map); nothing throws there, since the distance is finite and above 0 and the target is on the map. The text says so.
- **Drawn heights, eye clearance, 3D precision:** unchanged.
- **Help and `--smoke`:** an entry and a check for each new control.

## Approach

**One size on the ground.** `orbit_metres_per_pixel(distance, viewport)` already gives the size of a pixel at the target's distance. Equating it with the 2D scale gives both directions of the switch. No limits are applied to the zoom: `zoom_about` and `zoom_orbit` both leave a view that lies beyond their limits where it is, so going there and back changes nothing even from 50 m. Only the target is kept on the shown part of the map, as when panning: a 2D view whose centre lies beyond it comes back centred on the nearest point of it (1,050 m off on each axis for the start map's corner). That is accepted.

**The first switch** takes the angles of the fitted camera (looking north from 35 degrees) and the 2D view's place and size.

**The compass** draws a needle, whose direction is a small function in `core/view3d.hpp`, so that `ctest` holds it.

### What was tried
Nothing new. The group and the corner button were drawn in UI 1's trial, and the camera functions are in use.

### Alternatives dropped
- Clamping to each view's zoom limits: from 50 m in 3D, V twice would end at 377 m (100 m cells).
- Turning north in a smooth movement: more code, and `--smoke` would have to wait for it.
- The look settings in a list that closes at a click outside: one wants to turn the camera while changing the heights.

## Steps

### 1. `src/core/view3d.hpp`, `view3d.cpp`

```cpp
// THE SWITCH between the views keeps the place and the size of a pixel on the ground:
// view.metres_per_pixel = orbit_metres_per_pixel(camera.distance_m, viewport).
View2D flat_from_orbit(const OrbitCamera& camera, ViewportPx viewport);
// camera with its target at the view's centre, or the nearest point of map (the app gives
// shown_extent), and that distance. Its angles and target.z stay.
OrbitCamera orbit_from_flat(OrbitCamera camera, const View2D& view, const MapExtent& map,
                            ViewportPx viewport);
// Where north points on screen, a unit vector, x right and y up.
vec2 north_on_screen(double azimuth_deg);
```
`pan_orbit` and `orbit_from_flat` share the clamping of the target.

### 2. `src/session/messages.hpp`, `messages.cpp`

`std::string scale_text(double exaggeration, std::optional<Look> rivers);` gives "heights 2x, rivers wider", with only what applies, else "true to scale". The exaggeration with `{:.3g}`; "rivers wider" for `Look::scenic`; `rivers` is `DrawStats::rivers`, so empty when none are drawn.

### 3. `apps/landmotun/view_camera.hpp`, `view_camera.cpp`

```cpp
// Shows the same place at the same size in the other view. Fits the camera first if it has not
// been, and seats the target if its place changed.
void switch_view(ViewState& views, ViewMode mode, const lm::MapData& map,
                 const lm::MapRenderer& renderer, lm::ViewportPx viewport);
void north_up(ViewState& views);   // azimuth 0; nothing else moves; nothing in 2D
void whole_map(ViewState& views, const lm::MapData& map, const lm::MapRenderer& renderer,
               lm::ViewportPx viewport);  // Home, in either view
```
`switch_view` to the mode already shown does nothing. The target's place counts as changed if x or y differ, as in `handle_orbit_input`.

### 4. `apps/landmotun/view_group.hpp`, `view_group.cpp` (new)
- `void view_group(ControlsState&, ViewState&, const lm::MapRenderer&, lm::ViewportPx, ViewDrags&);` a column at the right edge below the top buttons: the compass (a round button of 2.6 font sizes, red half to the north, light half to the south), "2D" and "3D" side by side with the shown one highlighted, "whole map" in two lines. Marks: "view/north", "view/2D", "view/3D", "view/whole map".
- In 2D the needle points up and the compass button is off.
- Switching clears the drags, as V does.

### 5. `apps/landmotun/look_panel.hpp`, `look_panel.cpp` (new)
- `void corner_button(ControlsState&, const ViewState&);` in 3D only, at the lower right above the bar, with `scale_text`. Opens and closes `Panel::look`. While hidden the text alone stands in the corner, without a frame or button. Recorded as "notice" and "notice/look"; the text drawn is kept in `ControlsState::corner_text`, where `--smoke` reads it.
- `Panel::look` and its row in `forms`: "look", "3D look", 22 font sizes wide, as high as its content, standing on the lower limit. Its content, `look_panel`, needs the views, which the table's functions do not get today: give all contents `(ControlsState&, ViewState&)`, or keep what it needs in `ControlsState`, whichever changes less. It has:
  - "Heights 2x" with "true scale" (off at 1x) and the slider of today (1 to 20, logarithmic, rounded to 0.1);
  - "River width": "true" and "wider from afar" (`Look::accurate`, `Look::scenic`);
  - "Detail between cells" (`switch_detail`), below it "Made-up ground below 100 m, seen close up. Off is fastest while playing." with the map's cell size.
- Where the panels are drawn, `Panel::look` is closed first if the view is 2D, whoever switched it.

### 6. `apps/landmotun/panels.cpp`
Panels stand left of the view group: their right edge is `place_gap()` from its left edge, by its last size. Their place is worked out in `begin_panel` (`panels.cpp`). As in UI 2, every panel ends above the corner button if there is one, else above the bar; the look's stands on that limit like uplift and rain. UI 2's rule for the message goes by what is free left of the panel, now less by the view group's width, so at 900 x 800 it may lie over the panel where it did not before.

### 7. `apps/landmotun/controls.cpp`, `settings_controls.*`, `main.cpp`, `view_input.cpp`, `help.*`, `src/io/settings_help.cpp`
- From the old panel go: 2D and 3D, both Fit buttons, "Detail between cells", `scale_rows` with its two rows, and the line on dragging. "m per pixel", the camera's line, the ground lines, the frame rate, "Screenshot" and "Help" (if UI 2 left it) stay as they are.
- `scale_notice` goes; `corner_notice` too if nothing uses it, with its rule to go behind the windows while a list is open: the button is a window with its line in `order_windows`, behind the message and the lists.
- `handle_keys` also gets the renderer and the viewport. V calls `switch_view`, N `north_up`, Home `whole_map`; the two Home branches in the input functions go. N follows V's rule on text fields.
- Help entries of section "view": the keys stay and get names (UI 2): "vertical exaggeration" is "heights", "look" is "river width", "detail" is "detail between cells". Texts that say "accurate", "scenic" or "see look" (also the overlay's) use the new words; new are "north up", "2D and 3D" and "whole map". The last says that Home does it. First wordings by the builder.
- `usage` gets N.

### 8. `apps/landmotun/smoke_view_checks.cpp` (new) and the other smoke files
The checks below. Existing checks press V; what they expect of the view after it changes only where the switch now carries place and size over, and each such change is named in the report. A check of UI 2 that sets `views().mode` directly may keep doing so.

### 9. Documents and pictures (by Claude after the build)
README (keys, "In 3D", the notice), `docs/conventions.md` (target height, what is said on screen), `docs/images/app-3d.jpg` and that folder's README.

## Numerics

None. The camera's functions work in double, as before.

## Tests

| # | Test, input | Expected, source | Broken on purpose by |
|---|---|---|---|
| 1 | `test_view3d.cpp`: 100 m a pixel, 1280 x 800 | distance 96,568.5 m (100 x 800 / (2 tan 22.5 deg), by hand), to 0.1 m | using the width |
| 2 | 512 x 512 cells of 100 m, 1280 x 800; there and back from the camera over cell (100, 200) at 50 m, 10 km and 400 km, azimuth 200, elevation 60 | target x and y equal; distance to 1e-12 of itself; angles and target.z equal | `orbit_from_flat` clamping to that map's `orbit_limits` |
| 3 | a 2D centre 10 km west of the map | the target half a cell inside the west edge of `shown_extent` (the centre of its first cell, as `pan_orbit`), same y | without the clamp |
| 4 | `north_on_screen` at 0, 90, 180, 270 | (0, 1), (-1, 0), (0, -1), (1, 0) by hand; and for 37 degrees x equals `camera_basis().right.y` | the sign of the sine |
| 5 | a point 1 km east of the centre, drawn in both views, the camera at 89 degrees over flat ground | the same distance from the middle of the screen within 0.1 %, by `pixel_to_world` and `view_projection` | the full angle in place of half of it |
| 6 | `test_messages.cpp`: `scale_text` (2, scenic), (1.5, none), (1, scenic), (1, accurate), (1, none) | "heights 2x, rivers wider"; "heights 1.5x"; "rivers wider"; "true to scale" twice | leaving out the last case |

`landmotun --smoke`, 5 new checks and one that grows:

| Check | Passes when | Broken on purpose by |
|---|---|---|
| the switch keeps the place | after a pan and a zoom in 2D, the button "3D", then V: target, distance and the 2D view are as the two functions say, and the 2D view is the one before, to 1e-12 of itself (the pan stays inside the map) | V only sets the mode |
| the target's height at a switch | during a run in 3D, with a target on land: once the ground under it has risen since it was seated (as `edge_push_on` waits), V twice leaves `target_level_m`; with a pan in 2D between, it is the ground's at the new place | always seating the target |
| north up | after a turn in 3D, N and the compass give azimuth 0; the target's x and y, `target_level_m`, distance and elevation stay (`target.z` may be lifted for the eye) | calling `fit_camera` |
| whole map | after a pan, Home and the button give the fitted view, in 2D and 3D | the button only in 3D |
| the corner button | it opens the panel; the slider, "true scale", both river widths and the detail switch change the view; `corner_text` follows; with 1x and true rivers it says "true to scale", and also with 1x, wider rivers and the rivers overlay off; hidden, the text stays | the text from `views.look` while rivers are not drawn |
| the groups keep clear (grows) | UI 2's check with the view group and the look panel added, in 3D, at the three sizes | the panel's right edge at the window's gap |

Must not change: `--check-shading`, and every other test but for what step 8 allows.

## Done when

1. `debug`, `release` and `tsan`: configure, build, `ctest`, all pass.
2. `--smoke` in debug and release: OK, with 5 checks more than UI 2.
3. `--check-shading`: OK, unchanged.

## Risks

- **2D closer than its own limit.** At 50 m from 3D a cell of 100 m is about 1,900 pixels wide, 7 times more than 2D allows by the wheel. The shader is ready for it: it gets the corner of the screen as a whole cell and an offset within it (`u_origin_cell`, `map.frag`). Check 1 of `--smoke` also goes there and back from the closest 3D distance.
- **The first 3D view is closer than the fitted one of today.** On the start map the whole map is still in view in a window wider than high (worked out for 1280 x 800); in a half screen its sides are cut, and "whole map" shows all of it.

## Out of scope

- Flying (S49c), which the group leaves room for.
- Zooming to the mouse in 3D (UI 5).
- The numbers of the view (UI 5) and "Screenshot" (UI 7).

## Execute notes

Built 2026-12-25 by the `executor`, without a stop. As built:

- The panels' content functions take the views as well; the three older panels keep their own form behind `without_views`.
- One help entry more, "3D look", for the corner button. The slider shows "2.0x" although the heading says "Heights 2x", since a value typed into it (Ctrl and click) needs the number.
- While the controls are hidden the corner's text has a thin dark edge.
- The panel "3D look" stands left of the view group, as step 6 says, and not at the window's edge as in `look.jpg`.
- The planned way to break "the groups keep clear" is caught earlier, by "one panel at a time"; a panel that overlaps the view group by one gap was broken in its place.

From `/simplify` (two readings, 1,024 changed lines, 16 points):

- `move_camera` (`view_camera.*`) is the one rule for a camera whose target may have moved: a pan and a switch use it.
- `edge_below` and `right_edge` stand beside `edge_above` in `places.*`.
- `view_group` and `handle_keys` no longer take the drags: the mouse code ends the drags of the view not shown in every frame.
- The window checks share their comparisons of views, a drag (`queue_drag`) and one more frame (`queue_frame`).
- Left: the names of the panels stand in `forms` and in `order_windows`; the check of the closing 3D look with the mode set directly stays.

The final interface texts are Codex's, two of them shortened again by Claude.

From the code reviews (`/code-review medium`: nothing; Codex: 7 points):

- Taken: the check of the slider expects 4.5x in its middle and no longer takes any value; the checks of Home name the view they expect; the help entry "whole map" names the Home key. The first two were seen to fail (a linear slider; Home that goes to 2D).
- Not taken: a drag that lives on when two switches come one frame apart, which nobody can do by hand; the 3D look that is still open after H, V, V, H, since it opens in the view it belongs to; the corner's text one frame late after the rivers are turned off; the event helpers in older checks, which came from `/simplify`.

From the `reviewer` (3 findings, all fixed, none in the program): the switch's check also compares the place after a click on "2D", with the 3D view moved before it; the corner button's check closes the 3D look by its x and by Esc and exchanges it with Processes; a comment in `smoke.hpp`.
