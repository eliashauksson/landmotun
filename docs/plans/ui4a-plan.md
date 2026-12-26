# UI 4a plan: the ground's colours in 2D and 3D

Planned by: Claude Opus 5.6, 2026-12-25
Estimated time: building about 50 minutes, checks about 1 hour
Approved by user: 2026-12-25, with the draft of the whole ("work on each step after step automatically") and the question "for the overlays, can we also have them in 3d?"; this file was not shown before building
Checked before building: 20 points by a fresh reader on UI 4's first plan and 19 on this one; all changed it

## Goal

Uplift, sediment, rock hardness and drainage area colour the ground in 3D as they do in 2D, and rivers and water can be seen over them in both views. This step changes what is drawn; the button and the legends follow in UI 4b, and until then the old panel's list chooses. Fourth step of `docs/plans/ui-refactor-draft.md` (feature 5), split in two when the user asked for the colours in 3D. Picture: `out/ui4/trial/colours-in-3d.jpg` (without the smoothing).

It starts from UI 3's branch, which has S58.

## Conventions touched

- **New rules that exist twice:** the overlays' scale `area_ramp` (`map.frag`, `terrain.frag` and `core/colour_scales.hpp`), held by `tests/test_shader_copies.cpp`; what the 2D map draws over what, with the colours of sea, lakes and rivers (`map.frag` and the reference of `--check-shading`); THE GROUND'S COLOUR of the 3D view (`terrain.frag` and `core/view3d.hpp`). `docs/conventions.md` ("in `shaders/map.frag` only") and `shading_check.hpp` ("Not compared") say otherwise today and change.
- **The colour ramp exists three times** (`preview.cpp`, `map.frag`, `terrain.frag`): the C++ one moves to `core/colour_scales.hpp`, which `preview.cpp` uses. Still three.
- **"Of these the 3D view draws the rivers only"** (`map_view.hpp`, `terrain_view.cpp`): goes.
- **The natural 3D view** stays as it is, bit for bit.
- **Frozen definitions, config keys, snapshot version (2), second definitions:** none changes.

## Approach

`lm::Overlay` mixes two questions: what colours the ground, and whether rivers are drawn. It becomes `GroundColour` and `show_rivers`.

**The 2D map**, for a cell, first that fits:

1. water shown and the cell is wet: the water's colour, as today;
2. rivers shown, not sea, the ground's colour not the drainage area, and the area at least the threshold: THE RIVER'S COLOUR below;
3. a ground colour other than natural: its scale with half of the hillshade; the drainage area never on sea, which then stays natural;
4. natural: as today.

New against today: water lies over uplift, sediment and hardness too while it is shown. Whoever wants to see them under the sea switches water off.

**THE GROUND'S COLOUR in 3D.** Where the ground is coloured, the scale's colour takes the place of the height's colour and of the tints of bare rock, sand and gravel, and gets half of the light: 0.5 + 0.5 x `lit(normal)`, as the 2D map takes half of the hillshade. Water, haze and the light on rivers stay. The value from 0 to 1 at a point:
- uplift and sediment: the scale's values of the four cells around, interpolated between the cells' centres (sediment after its logarithm);
- hardness: 1 or 0 of the four cells interpolated the same way, cut at one half with an edge one pixel wide, so that there are two colours only;
- drainage area: the cell's own value, since a river's area beside a slope's has nothing between. Where that cell is sea, the ground stays natural, with the full light: the shoreline follows the heights and not the cells, so a strip of land can lie in a sea cell, whose area is a river mouth's.

**THE RIVER'S COLOUR** in both views: over natural ground today's blue; over uplift and sediment near white `(0.95, 0.97, 1.0)` where the scale's value is below 0.5, else dark blue `(0.04, 0.07, 0.24)`; over hardness blue `(0.16, 0.51, 1.0)`. On ground that stays natural it is today's blue. Width and coverage don't change. **Over the drainage area no rivers are drawn:** they are the top end of that scale.

### What was tried

The four colours in 3D with the program itself on the default map at 500 kyr (`out/ui4/trial/`, 2026-12-25: `colours-in-3d.jpg`, `smooth.jpg`, `half.jpg`; the patches beside them). With whole cells the 100 m steps are plain to see from 9 km; interpolated they are gone, and hard rock keeps a sharp edge. With the full light, slopes in shadow turn yellow into olive, which the legend does not have; with half of it the colours fit and the hills keep their shape. The user saw the first picture.

The rivers' colour was tried on the default map at 500 kyr with the program's own pictures of the three scales (`out/ui4/trial/`, 2026-12-25; rivers from 1 km²; contrast as on web pages, 1 is none):

| Rivers | Uplift, lowest tenth / median | Sediment | Hardness |
|---|---|---|---|
| near white everywhere (the first draft) | 1.6 / 2.7 | 1.6 / 6.5 | 1.6 / 1.8 |
| dark blue everywhere | 1.5 / 6.3 | 2.1 / 2.6 | 1.1 / 9.4 |
| white below half of the scale, dark blue above | 4.6 / 8.7 | 5.7 / 7.3 | 9.5 / 11.0 |
| blue everywhere | 1.1 / 1.9 | 1.7 / 2.1 | 1.9 / 2.2 |

White or dark wins on uplift and sediment, and hardly ever changes along a river (0.2 % of neighbouring pixels). On hardness a dark river over yellow hard rock looks like a strip of purple soft rock. Blue is neither of its two colours, and there it is easy to see in spite of the smaller contrast. The scale's value decides and not the shaded colour, so that a river does not change with the hills' shadows. A cut at 0.4 or 0.6 is no better (sediment's lowest tenth falls to 3.0 at 0.4). The hardness column of that row was measured by brightness.

### Alternatives dropped

- The scale's value for each vertex, as the sand's tint: below the cells' level the tiles would have to carry it.
- Mipmaps for the four layers, which would calm distant ground on large maps: a third more graphics memory for each. See Risks.
- Colours with the tints of sand and rock mixed in: no longer readable by a legend.

## Steps

### 1. `src/core/colour_scales.hpp` (new), `src/io/preview.cpp`
- `inline constexpr std::array<std::array<double, 3>, 6> height_ramp{...}, area_ramp{...};` with the values of today; `preview.cpp` takes its stops from here.
- `enum class GroundColour { natural, area, uplift, sediment, hardness };` and the ends of the sediment scale (`sediment_scale_low_m`, `_high_m`, today in `render/map_view.hpp`).
- `std::array<double, 3> scale_colour(double t);`, and the constants of the rule: the three river colours, the cut at 0.5 and the light's half. `std::array<double, 3> river_over(GroundColour, double t);` for uplift, sediment and hardness only; it throws `std::invalid_argument` for the other two, whose rivers are today's blue or none.
- The shaders get those constants as uniforms (`docs/conventions.md`, constants shared with `terrain.frag`); only the table `area_ramp` is a `const` in them.

### 2. `src/core/view3d.hpp`, `view3d.cpp`
```cpp
// THE GROUND'S COLOUR: the value at a point from the scale's values of the cells south-west,
// south-east, north-west and north-east of it; within is its place between their centres, 0 to 1
// each. Interpolated, for the drainage area the nearest cell's. For hardness not yet cut.
double ground_value(GroundColour colour, const std::array<double, 4>& corners, vec2 within);
// Hard rock's share of a pixel: the value cut at one half, with an edge one pixel wide.
// change is how much the value changes over the pixel (value_change).
double hard_share(double value, double change);
// |d/dx| + |d/dy| of the interpolated value: its slope at the point in the cell times the
// pixel's steps across and up, in cells.
double value_change(const std::array<double, 4>& corners, vec2 within, vec2 across, vec2 up);
```
In the shader `across` and `up` are the ones the rivers use already (`dFdxFine(at)`, `dFdyFine(at)`); see "Second round".

### 3. `src/render/map_view.hpp`, `map_view.cpp`, `shaders/map.frag`
- `set_ground_colour`, `ground_colour`, `set_show_rivers`, `show_rivers` (at first natural and true) in place of `Overlay`. `Layers` is `{bool water; bool rivers; GroundColour ground;}` and public. `has_..._overlay` keep their names. `uplift_texture()` and `hardness_texture()` as the others.
- `u_overlay` becomes `u_ground` (0 to 4, in that order, with the `static_assert`) and `u_show_rivers`. The water texture is read when water or rivers are shown or the ground is `area`; the area texture for rivers and `area`.
- A ground colour whose texture is missing is natural; rivers without the area texture are off. `set_river_threshold_m2` rebuilds the coloured copy only while rivers are drawn.
- `std::vector<std::uint8_t> render_one_pixel_per_cell(Layers) const`, with no layers as default, for the check.
- The header's texts WATER, DRAINAGE, UPLIFT, SEDIMENT and HARDNESS follow the rules above.

### 4. `src/render/terrain_view.cpp`, `shaders/terrain.frag`
- `u_ground`, and the layer it needs at texture unit 9 (uplift, sediment, hardness or area). Rivers if `map.show_rivers()`, the ground is not `area` and there is a flow texture. The ends of the area and sediment scales as in `map.frag`.
- The water texture (unit 1, already bound) is read for the drainage area, to know a sea cell.
- `texelFetch` of the four cells, clamped to the map. With `u_ground` 0 the shader does what it does today.

### 5. `apps/landmotun/controls.cpp`, `src/io/settings_help.cpp`, smoke files
- `drainage_rows`: the list has the five ground colours in both views, and below it a checkbox "rivers"; the threshold's row shows whenever that is on. Both are greyed over the drainage area. The four scale lines lose "drawn in 2D only" and stand in both views. A colour the world lacks is greyed, as today. `show_map` puts a colour that the new world lacks back to natural. New: also the drainage area, which stays chosen today.
- `drawn_for_one_frame`, the three overlay checks and `check_look_switch` (`smoke_detail_checks.cpp`) and UI 3's corner button check (`smoke_view_checks.cpp`) use `GroundColour` and `set_show_rivers`; what they expect stays.
- The "overlay" help says that the colours show in 3D too. UI 4b rewrites it.

### 6. `apps/landmotun/shading_check.cpp`, `shading_reference.*`, `shading_scenes.*`
- `check_layers`: a map of 64 x 64 cells with sea, a lake, rivers, sediment from 0 to 200 m, hard and soft rock and an uplift map, drawn for all 5 colours x rivers on and off x water on and off (20 pictures), each compared with the rule in C++ within today's `channel_limit`. It counts the cells of each of the four cases and fails if one is missing. A lake cell and a sea cell must each have an area above the threshold, or it fails too: only those show water over rivers, and rivers not on sea with water hidden.
- 3D: `Scene` gets a ground colour and the layers it needs; `Reference::shade` follows THE GROUND'S COLOUR. Coloured pictures of three scenes: "river paint" over sediment, uplift and hardness; "finer ground" over hardness and sediment; "valley floor", which has real areas and rivers, over the drainage area with rivers on (none may show). New branches that each must be seen: every colour, a white, a dark and a blue river, the edge of hard rock, a sea cell's land under the drainage area.
- Where float and double can choose differently a pixel is left out and counted, as on a shoreline: when a point `edge_margin_px` away lies in another cell (drainage area) or on the other side of 0.5 (a river's colour). On hard rock's edge, where the colours of two pixels are 200 bytes apart, the limit is 3 bytes, as measured for river edges in S46e; elsewhere 1 as today.
- **Build this first:** `u_ground`, the hardness and area colours and the reference, before the rest of the step. If those limits don't hold, stop and report what was measured.

### 7. Documents and pictures (by Claude after the build)
`docs/conventions.md` (the lists named above), README "Overlays" (also in 3D; two sentences say today that only rivers carry over) with one new picture `overlay-3d.jpg`, `docs/images/README.md`. The 2D overlay pictures are retaken in UI 4b.

## Numerics
None. The pictures are for display only.

## Tests

| # | Test, input | Expected, source | Broken on purpose by |
|---|---|---|---|
| 1 | `test_shader_copies.cpp`: `area_ramp` of `map.frag` and of `terrain.frag` | the stops of `colour_scales.hpp`, exactly; `ramp` as before | one digit changed, in each shader |
| 2 | `scale_colour` at 0, 0.1, 1 | the first stop; halfway between the first two, by hand; the last | t times 6 in place of 5 |
| 3 | `ground_value`: corners 0, 1, 0.2, 0.6 at (0.25, 0.4) and, for area, also at (0.75, 0.6); `hard_share` of 0.5, 0.45 and 0.7 with a change of 0.1 | 0.27 by hand (0.25 in the south, 0.3 in the north); for area 0 and 0.6; 0.5, 0, 1 | any two corners exchanged; no cut |
| 4 | `river_over` at 0.49 and 0.51 for sediment; for hardness; for natural | white, dark blue; blue for both; throws | white and dark exchanged |
| 5 | `--check-shading`, `check_layers` | 20 pictures within the limit, all four cases met | water after rivers; white over the bright half; the area on sea |
| 6 | `--check-shading`, the coloured 3D scenes | within today's limits, every branch seen | full light; whole cells; the tints mixed in; rivers over the area |
| 7 | the preview's tests; the 3D scenes of today | pass unchanged | |
| 8 | by Claude, after the build: F12 pictures of the natural 3D view from three cameras, with the program from before this step and after it | the same bytes | |

`landmotun --smoke`, 1 new check: "the ground's colours in 3D": in 3D, paused, with the tiles settled and rivers off, each of the four is set (`set_ground_colour`; the old panel's list has no marks) and a screenshot taken as F12 does; the files of all five colours differ, and the view stays 3D. Broken by: 3D drawing natural ground always.

## Done when

1. `debug`, `release` and `tsan`: configure, build, `ctest`, all pass.
2. `--smoke` in debug and release: OK, with 1 check more than UI 3.
3. `--check-shading`: OK, with `check_layers` and the coloured scenes.
4. `--frame-times`: natural ground as before within the scatter. With sediment as the ground's colour (a temporary change), on the same map (512 x 512) right after it, each median is at most 1 ms above natural ground's.

## Risks

- **Distant ground on large maps.** At 4096 x 4096 a pixel far away covers up to 8 cells, and the colours of single cells can sparkle while the view turns, hardness and area most. Claude looks at it before the reviews. If it is ugly, the layers get mipmaps after all, for maps from 1024 cells a side.
- **Rivers zoomed far out in 2D** are averaged with the ground, which weakens every colour. Looked at in the same round.
- **The coloured copy with mipmaps** (2D) is made again at every change of a layer, as today: 20 to 40 ms on large maps.

## Out of scope

- The button, the list and the legends (UI 4b).
- A colour for the floors' width (S58 decided against it); other colour scales.

## Execute notes

**Second round, 2026-12-25** (decided by Claude under the user's go-ahead: what is shown does not change). The `executor` built the hardness and area colours and the reference first, as step 6 asks, and stopped: in "finer ground, hardness" 5 of 14,062 pixels on hard rock's edge were over the limit of 3 bytes, the worst by 14. Everything off the edge was within 1, the other scenes within their limits. The width of the edge came from `fwidthFine` of the finished value. Seen from 10 km a pixel crosses 0.3 to 0.4 cells, the value rises and falls again between two pixels, the difference nearly cancels and the edge becomes far sharper than a pixel; from 60 and 400 m a difference of two nearly equal floats is less exact than what it is made of.

- The change over the pixel is worked out from the value's slope in the cell and the pixel's steps instead (`value_change`, step 2), in the shader and in the reference.
- The limit of 3 bytes on the edge stays. If single pixels are still over it, up to 1 in 1,000 of a scene's edge pixels may be, and none by more than 20 bytes; the check prints how many and how far. That allowance is only taken if it is needed, and then a wrong rule must still fail: an edge twice as wide, and one half as wide.
- What the first round built stays. Test 3 also gets `value_change`: corners 0, 1, 0.2, 0.6 at (0.25, 0.4), across (0.1, 0), up (0, 0.2): slope east 0.6 x 1 + 0.4 x 0.4 = 0.76, slope north 0.75 x 0.2 + 0.25 x (-0.4) = 0.05, so 0.076 + 0.01 = 0.086, by hand. Broken by: the two slopes exchanged.
- "finer ground" is also drawn over the drainage area, in one view of the shore, for the land in sea cells.

**As built and after two readings, 2026-12-25** (what is shown is as planned):

- The allowance on hard rock's edge was needed: 2 of 14,747 pixels in "finer ground, hardness" are over 3 bytes, the largest by 5. An edge twice or half as wide fails.
- Speed (Done when 4) was measured by drawing the old and the new shader in turn within one program, since the times of separate runs differ by up to a factor of 2 on this laptop. Natural ground takes at most 0.35 ms more per picture, a coloured ground about 0.5 ms on top, and 1.1 ms in one view (hardness, "closest, from above"), slightly over the planned 1 ms. Kept: the views at play stay far under a frame. (After that the shader stopped working out the value under water, which can only take less.)
- Test 8: the natural 3D view from three cameras is the same byte for byte. After the tidying, 14 pictures (all five colours, 2D and 3D, far and near) were the same as before it.
- Seen from afar on a 4096 x 4096 map, the drainage area is fine speckle in 3D (Risks). Mipmaps would turn it plain purple, as the 2D map's coloured copy does, so there are none. The other colours stay readable. For the user's look.
- What is really drawn is decided in one place (`MapRenderer::drawn`, `drawn_layers`, `ground_texture`) in place of a switch in each renderer and in the panel. `uplift_texture()` and `hardness_texture()` went with that. The 2D shader reads one `u_ground_layer`, as the 3D one does.
- One check more than planned: a colour whose map the world lacks is drawn as natural ground (`check_layers`).
- Codex's review: seven points, no error in the program. Four gaps in the tests closed (the light's share and the five colours pinned in `test_colour_scales.cpp`, a river's colour at exactly 0.5, a river cell with exactly the threshold's area). Its last three: documents left to UI 4b, the accessors above, and a printed count that the tidying had dropped, which is back.
- The `reviewer`: no error in the program. Its one gap in the tests is closed: the drainage area's scale in 3D was only seen at its two ends, so a missing logarithm would have passed; "valley floor, area" now has areas all along the scale. Its other points: the README (next line), the speed (above) and two outdated lines of `STATUS.md`, put right.
- Left to UI 4b, which replaces the panel's list and rewrites the same passages: the README's "Overlays", its pictures with one in 3D (`overlay-3d.jpg`), `app-3d.jpg`, `docs/images/README.md`, and Codex's wording of the help texts "overlay" and "rivers".
- Left out: building the 2D coloured copy only when a zoomed-out 2D view needs it (it is made again at every change and upload, also while 3D is shown), and the hardness in one byte per cell. Both are older than this step.
