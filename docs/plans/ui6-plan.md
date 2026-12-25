# UI 6 plan: the New map page

Planned by: Claude Opus 5.6, 2026-12-25
Estimated time: building about 50 minutes, checks about 1 hour
Approved by user: 2026-12-25, with the draft of the whole ("work on each step after step automatically"); this file was not shown before building
Checked before building: 25 points by a fresh reader, all changed the plan

## Goal

A button "New map" at the top right opens a page that takes the place of the land: the main choices at the left, a live picture of the starting land at the right with its four edges to click, 13 more settings behind a button. "Create" makes the map, "Back" or Esc keeps the old world. The page says when that one would be lost. Sixth step of `docs/plans/ui-refactor-draft.md` (feature 8). Picture: `docs/plans/ui/newmap.jpg`.

It starts from UI 5's branch and uses UI 1's to UI 5's names (`Places`, `begin_place`, `mark`, `explain`, `top_buttons`, `open_panel`, `ProcessSetting`, `slider_place`, `refusal`, `config_problem`).

A new window or panel needs its line in `order_windows` (`places.cpp`) or `forms` (`panels.cpp`); `docs/conventions.md` (The app and the simulation thread) has these rules.

## Conventions touched

- **Frozen definitions, config keys, snapshot version (2), second definitions:** none changes. `fbm_height_m` (`sim/terrain.hpp`) is called as `generate_bedrock` calls it.
- **The colour ramp** is used from its C++ place (`ramp_colour`), so it stays three times. The preview's sea blue is the preview's own and is held to nothing.
- **Config keys** name the app's panel: map, terrain, boundary, geology, uplift and climate move to the page.
- **Help and `--smoke`:** an entry and a check for each new control.

## Approach

**The page has its own copy of the settings,** `new_map`, taken from `state.settings` when it opens. "Create" checks it, puts it into `state.settings` and calls `SimThread::generate`. "Back" drops it. So nothing on the page can touch the run or its record. The five process tables are not on the page; a line says "The processes keep your values" and, when some differ, how many.

**The preview** shows the map's own height at up to 200 x 200 of its cells: `fbm_height_m` at those cells' centres with the map's own cell size, so with every octave the map will have. (Making a small map of the same width instead would leave out the octaves shorter than two of its coarse cells. With hills of 2 km on a map 300 km wide that is all of them, and the land would look flat.) Between the points it leaves out what is there, so narrow hills can look rough. It is made on the app's thread, only when a value it depends on has changed, and while a slider is dragged too. It is made only from values that are allowed; else the last one stays.

**Not saved.** The app remembers at how many steps the world on screen was last saved. It is saved when that is the worker's count now. Load sets it to 0 steps, "Generate" empties it.

**Lost** means not saved and older than 0 yr. A world of 0 yr can be made again from its settings.

### What was tried

`out/ui6/trial/preview.cpp` (2026-12-25, one core, two other builds running, 40 seeds each): land, shading and colours of 200 x 200 cells take 13.5 ms in the median and 17.7 at worst with the 6 octaves that such coarse cells keep. The default map keeps 8, which makes it about 17 ms, and all 32 (a size ratio of 1.1) about 60 ms. At 128 x 128 it is 5.5 ms, at 256 x 256 25 ms. So the preview can follow a slider while it is dragged, a little behind in that last case. The mockup draws the same preview with the app's formula.

### Alternatives dropped

- The preview on the worker: it would have to stop the run, and 17 ms do not need it.
- Every setting at once, or three pages in a row: the user chose the main choices with a preview.
- A preview of the eroded land: takes minutes.

## Steps

### 1. `src/session/map_preview.hpp`, `.cpp` (new)

```cpp
struct MapPreview {
    int nx = 0;
    int ny = 0;
    std::vector<std::uint8_t> rgb;  // north-up, as io/preview.hpp
    double highest_m = 0.0;
    double sea_share = 0.0;         // of the cells, 0..1
};
inline constexpr int most_preview_cells = 200;  // on the longer side
// How many points the preview has on each side: the map's cells over max(nx, ny) / 200, rounded, at
// least 2 and never more than the map has. Point k of n stands at the map's cell
// floor((k + 0.5) nx / n).
std::array<int, 2> preview_size(const MapConfig& map);
// The land before any erosion. config must pass check_config but for its edges.
MapPreview map_preview(const Config& config);
```
Land: `ramp_colour(height / highest)` times the light. Below 0: a blue that darkens to 500 m of depth. The light is the approved mockup's (`newmap.js`): `hillshade` of the heights times 4, then 0.42 + 0.82 x it, at most 1.

### 2. `src/session/new_map_settings.hpp`, `.cpp` (new)

The page's 16 numbers that are not whole, as entries of UI 2's `ProcessSetting`, which is renamed `NumberSetting` and moves with its functions to `src/session/number_settings.*`; `process_settings()` stays where it is. 6 are on the page at once, the others behind "more settings". `SliderRange` gets `bool from_zero`: width and size of the hills have no 0, so their sliders reach from the smallest value to the largest over their whole length. `refusal` is asked with all four edges as outlets, so that closed edges, which have a message of their own, do not refuse every number.

| Group | On the page: name, key, unit, slider | Behind "more settings (13)" |
|---|---|---|
| Land | height of the land, `terrain.relief_m`, m, 0 to 5000 linear; size of the hills, `terrain.base_wavelength_m`, km, 2 to 200 log | layers of detail (`octaves`), their size ratio (`lacunarity`), their strength ratio (`gain`) |
| Size | map width, `map.width_m`, km, 1 to 1000 log | cells west to east (`nx`), cells south to north (`ny`) |
| Rock | hard rock, `geology.hard_fraction`, %, 0 to 100 linear | layer thickness, m; hard rock erodes at, x soft; layers tilt by, degrees; they go down towards, degrees; folds, height, m; folds, size, km |
| At the start (can be changed later) | uplift, mm/yr; rain, m/yr (numbers, no slider) | |
| Where the land rises | | full uplift, inland, km; no uplift, at sea, km |

The seed is named "seed", the edges "west edge", "east edge", "south edge", "north edge".

**One row for all.** UI 2 left two copies of the same sequence, in `process_panel.cpp` and `forcing_panel.cpp`: take the slider's place, draw it, show the held value in the number, take a number or keep the refused text with its reason, mark all of it. The page would be the third. `number_field.*` gets it as one function: it is given the name of the control, the shown value, the slider's two directions if it has one, and a function that takes a value and returns why it is refused. Layout, unit and "reset" stay with the callers; both panels use it, and what they do and look like does not change. `explain` gets the unit and range on screen from its caller in place of looking up the process table (`help.cpp`).

UI 2's `slider_value` rounds a logarithmic slider to 2 digits; a linear one here gives steps of 1/100 of its range.

The four whole numbers (seed, cells, octaves) are fields of their own: `std::optional<std::uint64_t> typed_whole(std::string_view, std::uint64_t least, std::uint64_t most)`, in the same file, takes digits only, and nothing for a number too large for 64 bits.

### 3. `apps/landmotun/new_map_page.hpp`, `.cpp` (new)

```cpp
struct NewMapPage { bool open = false; bool more = false; lm::Config config; std::optional<lm::MapPreview> shown; ... };  // no GL in it
void open_new_map(ControlsState& state);  // pauses the run, closes the panel, copies the settings
void new_map_page(ControlsState& state);  // while open
bool world_would_be_lost(const ControlsState& state);
```
- The page covers the window. While it is open the bar, the other groups, the view's mouse and all keys but Esc and F1 are off. A message stands above the page's foot (marked "page/foot"). Help opens over the page, at the right as elsewhere. Esc closes a list, the message, Help, then the page; a pinned card waits behind the page and takes no Esc. In a window narrower than 75 font sizes the preview stands above the settings, at half the window's height at most.
- "seed" with "new seed": a random whole number from 1 to 999,999 (from `std::random_device`; not the simulation's generator).
- "detail": 256, 512, 1024, 2048 cells on the longer side; the map keeps its shape (the shorter side rounded, at least 2). One is lit if the longer side is just that; below it "100 m cells, map 51.2 x 51.2 km".
- The preview's four edges are buttons beside it, "water leaves" or "closed", all with level text, since Dear ImGui cannot turn it. Below it "highest 812 m, 34 % below sea level" and "before any river has cut it; hard rock is not shown".
- Header: "New map", "default values" (the page's 24 settings, the seed too; not the processes or the step size), x. Foot: at the left what stands in the way or is lost, at the right "Back" and "Create".
- "Create" is off while a map is being made (`busy`), and while `config_problem(page.config)` says something, which stands in the foot in `error_colour`: with all edges closed "At least one edge has to let water leave.", else the check's own text. Else, if the world would be lost: "Replaces your world of 400,000 yr, which is not saved." in yellow.
- `config_problem` formats and parses a whole config, so the page asks it only when its settings differ from those last asked about (`Config` has `==`), not in every frame as `generate_row` did.
- A refused number stays in its field with a red border and `refusal` below, as under Processes; the preview keeps the last good one, and "Create" is off. While a hidden number is refused, "fewer settings" is off, so it cannot be hidden.
- `apps/landmotun/pictures.hpp` (new): `class Pictures`, GL textures by name (`set(name, width, height, rgb)`, `ImTextureID get(name)`, `clear()`), freed by its destructor. It is made in `run()` after the window, next to `scene`, and handed to the page, since `ControlsState` outlives the GL context. UI 7 uses it too.

### 4. The rest of the app
- `ControlsState` gets `std::optional<std::int64_t> saved_at_steps;`. A save that succeeded sets it to the shown world's steps (inside the action, since `run_action` swallows what it throws), a loaded map to 0, a generated one empties it. `bool world_saved(const ControlsState&)`: it equals `run.status.steps`.
- `top_buttons` (UI 2): "New map" left of "Processes", until UI 7 moves it to the page of worlds.
- `settings_controls.*` goes, with `generate_row` and `config_problem`'s line in the old panel. The old panel keeps "Screenshot" and "files".
- `load_action` gives `state.settings`, as today.

### 5. `src/io/settings_help.cpp`
Names for the 24 entries, as in the table; ranges in shown units at the mouse. New entries in the section "run", where the app's own controls stand: "new map", "new seed", "cells" (named "detail"), "create". `rate_m_per_yr` and `rain_m_per_yr`: "A new map starts with it; the bar changes it later." Final wordings through `write-docs`.

### 6. `apps/landmotun/smoke_page_checks.cpp` (new)

### 7. Documents and pictures (by Claude after the build)
README (first map, controls), `docs/conventions.md`, `docs/images/app-3d.jpg` and a new `new-map.jpg`, `STATUS.md` (the line on invalid panel sections goes for good).

## Numerics

None changes. `lmcli generate` and the app's "Create" with the same settings still give the same world, bit for bit (row 7).

## Tests

| # | Test, input | Expected, source | Broken on purpose by |
|---|---|---|---|
| 1 | `test_map_preview.cpp`: `preview_size` of 512 x 512; 1024 x 256; 100 x 50; 16384 x 2 | 200 x 200; 200 x 50; 100 x 50; 200 x 2 | no lower limit of 2 |
| 1b | 300 km wide, hills of 2 km, 1024 x 1024 cells: `highest_m` | the largest of `generate_bedrock`'s cells (floor((k + 0.5) 5.12), ...), exactly, and above 0 | a small map in place of the map's own cell size (0 m) |
| 2 | heights: `check-64` config (64 cells, so nothing is made coarser) | `highest_m` is the maximum of `generate_bedrock`, exactly; `sea_share` the share of its cells below 0 | the share of cells at or above 0 |
| 3 | pixels: relief 0; and of the seeds 1 to 50 of `check-64` the first whose north-west cell is sea and south-west cell is land | one colour in all pixels, `highest_m` 0, `sea_share` 0; blue is the largest channel in the picture's first pixel and not in the first of its last row | rows from south to north |
| 4 | `test_new_map_settings.cpp`: each of the 16 set to another allowed value | `format_config`, read as TOML, differs in that key alone (its comment on the cell size changes with the width) | two accessors exchanged |
| 5 | the 16, the 4 whole numbers and the 4 edges against `settings_help()` | exactly the entries of map, terrain, boundary, climate, uplift, geology; each with a name | leaving one out |
| 6 | `typed_whole`: "0", "9223372036854775807", "9223372036854775808", "18446744073709551617", "-1", "1.5", "" with 0 to 2^63 - 1 | 0; that number; nothing for the other five | a double in between (changes the second); wrapping round (the fourth would be 1) |
| 7 | none new: the worker's map against `generate_world`, which `lmcli generate` calls, is held by `test_sim_thread.cpp` | | |

`landmotun --smoke`, 7 new checks:

| Check | Passes when | Broken on purpose by |
|---|---|---|
| the New map page opens and Esc keeps the world | the run is paused, nothing else is drawn; once the run has settled, Esc: the same world, steps and settings, after a changed value on the page | the page editing `state.settings` |
| the preview follows | a typed seed gives another picture and another "highest" | made only at opening |
| the edges | clicking all outlets shut turns "Create" off, with the reason; one open again turns it on | not asking `config_problem` |
| a refused number | 0 in "map width": the reason, "Create" off, the preview unchanged; the slider of the width dragged to its left end: 1 km and a preview | taking the number unchecked |
| Create | seed 7, 64 cells typed: the new map has both, the page is closed, the processes keep a changed value | the defaults' processes |
| not saved | after a step the foot warns; after Save it does not; after one more step it does; after a save that fails (a folder's name) it still does; after Load it does not | comparing nothing but "was saved once"; setting it after `run_action` |
| the page fits | with "more settings" open, a message and Help shown, at the three sizes: header, foot, preview and settings inside the window and apart, the message above the foot | the preview's size in pixels |

The older checks that set `state.settings` and generate stay. Those that need the old panel's rows open the page instead.

## Done when

1. `debug`, `release` and `tsan`: configure, build, `ctest`, all pass.
2. `--smoke` in debug and release: OK, with 7 checks more than UI 5.
3. `--check-shading`: OK, unchanged.

## Risks

- **The preview while dragging** costs about one frame in the 60 a second. If it is felt on a slower computer, it is made when the slider is let go.
- **A very long, thin map** gives a preview 2 cells high. It is drawn stretched to at least 1 font size.
- **`run.status.steps` is ahead of the picture** while playing. The page pauses first, and a step in progress can still finish; the warning is worked out in every frame.

## Out of scope

- Climate at the page (M6), a seed list, a picture of the eroded land.
- Asking before Load replaces a world, the worlds page and names for saves (UI 7).

## Execute notes

**Built** 2026-12-25 on `step/ui6-new-map` by the `executor` (21:35 to 21:54, then 22:20 to 22:56, with two pauses by the user), on top of UI 5. Its report names these deviations:
- `new_map_page` takes `Pictures&`. The page's `config` is a whole `Config`, but only its six tables of a new map count (`with_new_map`, `session/new_map_settings.hpp`), so a load that ends while the page is open keeps its process values.
- `map_preview` can refuse a map that every check of the settings allows (a width so small that a cell has none). The foot then says so and "Create" is off.
- The foot names a refused number ("map width: must be greater than 0"), and says "making the map..." while one is made. A closed edge's button is brown, as in the mockup.
- `help_marker` went with its last user. The check on the message's place lays the message over the pinned card, since the old panel is now too short for it.
- Tests beyond the plan: `with_new_map`, `with_cells`, closed edges refuse no number, the slider without 0.

**After the build** (Claude):
- An 8th window check, "the New map page's other buttons": the four buttons of "detail", "default values", "Back", x, and a map that cannot be made. The plan asks for a check for each new control, and these had none. So `--smoke` has 85 checks.
- "Create" is checked only once the worker's step count is the new map's: before, the check looked one frame too early and let "a new map counts as saved" pass.
- From two readings (`/simplify`, 20 points, all taken): nothing is drawn behind the page; the preview is made on all cores (test "threads do not change the preview"); a page is known to the message and the panels by its marks "page/header" and "page/foot"; the rule that pairs the two rates of the valley floors is in `process_settings.*` again and not in the shared `number_settings.*`; `typed_whole` stands beside `typed_number` in `core/number_text.*` and not where the plan put it; `pause_run`, `shown_steps`, `name_on_screen` and `allowed_range` replace two copies each; `generate_seconds`, `find_process_setting` and `create_action` are gone.
- Codex's wording: "height of folds", "space between folds", "full uplift inland", "no uplift at sea", "Rivers have yet to cut into the land. Hard rock is not shown.", "Create replaces your unsaved world. It is 400,000 yr old."
- The lock for heavy jobs became one for the whole computer (`cd6952e` of `main`), taken into this branch on the user's word.
- **Codex's review** (10 points). Fixed: a first step whose picture is not there yet counts as something to lose; Esc in the frame after the click on "New map" closes the page and not the card behind it; a preview that fails keeps the shape of the last good one; the settings scroll sideways in a window narrower than their rows (below about 470 units); "more settings", "default values", "Back" and x explain themselves (Claude's wording; UI 8 reads all texts as a whole). Checks made stronger: the seed typed first is one that "new seed" cannot give; a process value that is not allowed stops "Create" (the edges have a text of their own, so they did not prove that the whole config is asked about); F12 on the page saves nothing; the unit of each number against the config's. Not taken: "default values" also resetting the page's copy of the process values would change nothing, since "Create" takes the six tables of a new map alone.
- Measured on the finished program (medians of 40 seeds, six runs): a preview takes 4.7 ms on all cores and 17 ms on one with the usual settings, 13 and 59 ms with 32 layers of detail.
- **The `reviewer`** (5 points, no crash, no wrong world), all taken. A version 1 snapshot, which stores no uplift and rain, takes those that the world open before it began with, no longer those typed on a page; the README, the message and the two help texts now say so. A load that ends while the page is open brings the page over to the loaded world's settings (before, "Create" would have used the old world's land), and the foot says "a map is being made or loaded...". The buttons of "detail" start from the cell counts that were there before the first of them was pressed, so 1000 x 3 stays that shape from button to button. A test for the preview's light and the colour of the sea, which nothing checked. Comments that still named "Generate" or the old panel. The check on the sideways scroll now asks for the bar itself: it had let its broken rule pass.
