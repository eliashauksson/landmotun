# UI 4b plan: the colour button and the legends

Planned by: Claude Opus 5.6, 2026-12-25
Estimated time: building about 40 minutes, checks about 1 hour
Approved by user: 2026-12-25, with the draft of the whole ("work on each step after step automatically") and the question "for the overlays, can we also have them in 3d?"; this file was not shown before building
Checked before building: 20 points by a fresh reader, as part of UI 4's first plan; all changed it

## Goal

One button at the top left shows what colours the ground and opens a list: five ground colours, then rivers with the smallest one shown, then sea and lakes. Beside it stands a legend, a colour bar with values. All of it works the same in 2D and 3D. Second half of the fourth step of `docs/plans/ui-refactor-draft.md` (feature 5). Picture: `docs/plans/ui/colours.jpg`; its "2D" marks are gone, since UI 4a draws the colours in 3D too.

It starts from UI 4a's branch, which has `GroundColour`, the list `ground_colours`, `scale_colour` and the two tables of stops in `core/colour_scales.hpp`, and in `MapRenderer` (`render/map_view.hpp`) `ground_colour`/`set_ground_colour`, `show_rivers`/`set_show_rivers`, `show_water`/`set_show_water`, `river_threshold_m2`, `drawn_layers()` (what both views really draw) and `ground_texture(colour)` (0 if it cannot be shown). A new window or panel needs its line in `order_windows` (`places.cpp`) or `forms` (`panels.cpp`); `docs/conventions.md` (The app and the simulation thread) has these rules.

## Conventions touched

- **Frozen definitions, config keys, snapshot version (2), second definitions, rules that exist twice:** none changes. The legend's colours come from `core/colour_scales.hpp`.
- **Help and `--smoke`:** an entry and a check for each new control.

## Approach

The legend's words are made in `src/session/`, where `ctest` reaches them; the app draws the bar from the ramps' stops.

### What was tried
The button, the list and the legend were drawn in UI 1's trial.

### Alternatives dropped
- A legend drawn by a shader: the ramps are 6 colours; ImGui draws the five gradients.

## Steps

### 1. `src/session/legend.hpp`, `legend.cpp` (new)

```cpp
struct LegendRange { double low; double high; };
struct Legend {
    bool two_kinds;                   // hardness: "hard" and "soft" in place of a bar
    bool height;                      // height_ramp, else area_ramp
    std::vector<std::string> labels;  // evenly spaced from left to right
};
Legend legend_of(GroundColour, const LegendInput&);  // heights, water shown, cell area, largest area, uplift rate
```
- natural: lowest and highest height of the colours in whole metres. The low end is "0 m" in 3D always, and in 2D when water is shown and the map has its texture; else the lowest ground. `LegendInput` gets this as `bool from_sea_level` (3D, or `drawn_layers().water`);
- area: one cell, the middle (geometric mean) and the largest, in km², as `years_text(two_digits(x))` (`session/pace.hpp`, `core/number_text.hpp`);
- uplift: 0, half and the whole of the world's uplift in mm/yr; sediment: 1 cm, 10 cm, 1 m, 10 m, 100 m, worked out from the scale's two ends.

### 2. `apps/landmotun/colours.hpp`, `colours.cpp` (new)
- `void colour_group(ControlsState&, lm::MapRenderer&, const ViewState&);` at the top left: the button with a small sample of the scale and the name; the legend beside it, in a narrow window below it.
- The list, an ImGui popup as the bar's: "Natural", "Sediment", "Rock hardness", "Uplift", "Drainage area", in both views. A colour that cannot be shown is grey, with its reason: "this world has none", "the rock is uniform" or "no room on the graphics card". Which one: the world shown (`state.map.world`: `uplift_factor.empty()`, `geology.uniform()`) tells the first two, else `ground_texture` 0 means no room. A choice closes the list.
- Below a line: "Rivers"; while on, a slider "that drain at least 1 km²" (one cell to the map's largest area, logarithmic, as today) with "at least 0.03 m³/s" in soft text; "Sea and lakes", in 3D greyed with "always on". "Rivers" is grey over the drainage area, with "in the colours".
- `ControlsState` keeps what was drawn, for `--smoke`: `std::string colour_shown` and `std::vector<std::string> legend_shown`.
- Marks: "colours", "legend", "colours/button", "colours/sediment" and so on, "colours/rivers", "colours/smallest river", "colours/water".

### 3. `apps/landmotun/controls.cpp`, `src/io/settings_help.cpp`, smoke files
- From the old panel go `drainage_rows` with `scale_line` and `ground_name`, `river_threshold_row` and the checkbox of `water_rows`; its line on the lakes stays until UI 5. The old panel stands below the colour group, measured from it, and cannot be moved. It keeps a window of its own kind, not `fixed_window`: it scrolls and ends above the bar, as today.
- Help entries: "overlay" becomes one for each ground colour (what it says on 3D's sand and gravel goes to "natural"); "rivers" (new in UI 4a) and "river threshold" become one entry "rivers"; "Show sea and lakes" becomes "sea and lakes".

### 4. Documents and pictures (by Claude after the build)
README "Overlays" (also in 3D; two sentences say today that only rivers carry over) with one new picture `overlay-3d.jpg` (left over from UI 4a), and its pictures (`map-eroded`, `drainage-area`, `overlay-*`, retaken with the legend's values named), `docs/conventions.md`, `docs/images/README.md`, `app-3d.jpg`.

## Numerics
None.

## Tests

| # | Test, input | Expected, source | Broken on purpose by |
|---|---|---|---|
| 1 | `test_legend.cpp`: heights -300 to 1234.6, from sea level and not | "0 m", "1,235 m"; "-300 m", "1,235 m" | always from the lowest; digits cut off |
| 2 | area: cells of 100 m, largest 100 km²; largest 2,621 km² | "0.01", "1", "100 km²"; "0.01", "5.1", "2,600 km²" (geometric mean by hand) | the arithmetic mean (50); all digits |
| 3 | uplift 0.002 m/yr; hardness; sediment | "0", "1", "2 mm/yr"; two kinds; "1 cm", "10 cm", "1 m", "10 m", "100 m" | the factor in place of the rate; a scale's end changed to 0.02 m |

`landmotun --smoke`, 3 new checks and one that grows:

| Check | Passes when | Broken on purpose by |
|---|---|---|
| a ground colour chosen | in 2D and in 3D: the list opens, "Sediment" is clicked: the renderer has it, the list is closed, `legend_shown` has its values, rivers and water stay on, the view stays | choosing switches rivers off |
| rivers and water | both boxes and the slider change the renderer; over the drainage area the rivers' box is grey; in 3D the water's is | the box not disabled |
| a world without layers | hardness is chosen, then a map with `hard_fraction` 0 is made: hardness is grey and the ground natural | `show_map` keeps it |
| the groups keep clear (grows) | UI 3's check with the colour group and the legend; in the narrow window the legend's top is below the button's lower edge | the legend beside the button in a narrow window |

Must not change: `--check-shading`, and every other test but for the checks of UI 4a's list, which now click the button.

## Done when

1. `debug`, `release` and `tsan`: configure, build, `ctest`, all pass.
2. `--smoke` in debug and release: OK, with 3 checks more than UI 4a.
3. `--check-shading`: OK, unchanged.

## Out of scope
- Other colour scales; the floors' width.

## Execute notes

- Built as planned, 33 minutes. The smallest river is set to two digits, so that the text says what is drawn. `begin_list` moved from `bar.cpp` to `places.*`, which has `font_sizes` now too. The smoke files got `smoke_colour_checks.cpp`.
- After two readings (18 points, most taken): the slider works in m², since Dear ImGui's logarithmic scale does not go below 0.001 and a map with cells under about 32 m could not reach its smallest areas; the renderer's `has_uplift_overlay`, `has_sediment_overlay` and `has_hardness_overlay` are gone; `colour_key` names a colour's entry for `--smoke`; hard stands before soft in the list's sample as in the legend.
- `begin_list` now opens every list to its full height, the bar's two as well, which have five entries. The reason for a full graphics card is "graphics card memory is full" (Codex's wording).
- `map-eroded` and `drainage-area` were retaken and came out byte for byte the same.
- Left out: the three older checks that set a colour without the mouse stay as they were.
- The pictures of uplift, sediment and hardness now have the rivers over them, as the program shows at the start.
- After Codex's review (8 points, 6 taken): the slider keeps its two ends exactly (one cell of 125 m was rounded up and left out), takes no typed number, and the uplift's values have three digits at most. The check of the slider allows 10 % in place of 22, and that of the water also goes to 3D with the water hidden. Not taken: the legend is one frame late after a switch between 2D and 3D, and three older checks ask `ground_texture` since the functions they used are gone.
- The `reviewer`: no fault in the main behaviour, 6 points, all taken. The rewritten check of the water had lost its power to see that the box is grey in 3D; it is back. The heights' legend no longer runs from 0 m down to a lower number on a map that lies under the sea. The README named a control that is gone, and two captions lacked values.
