# S46e plan: river widths, accurate and scenic

Planned by: Fable, effort high, 2026-12-15
Approved by user: 2026-12-15

## Goal

In 3D every river is drawn one cell wide, at least 1.5 pixels, in the water's one blue (`river_coverage`, RIVERS in `core/view3d.hpp`; copy in `terrain.frag`). The drainage area only decides whether there is a river, so a river does not show that it carries more water below a confluence. The user found this when trying S46a.

The rivers painted in the 3D view get a width and a colour that follow their discharge, in two looks chosen by a switch: accurate (the width law) and scenic (wider from afar). A look changes the picture, never the world. Step: `IMPLEMENTATION.md`, M4d, S46e; decision: `PLAN.md`, decision log, 2026-12-14. Up to two execute sessions.

Decided by the user, 2026-12-15:

1. **Width law:** `w = 7.2 Q^0.5`, w in m, Q the mean annual discharge in m³/s (Moody & Troutman 2002). 1.2 m at 0.03 m³/s, 12 m at 3, 39 m at 30, 66 m at 83 (the default map's largest), 228 m at 1000.
2. **Scenic: x10 from afar, true close up.** The factor follows the ground a pixel covers: 1 where a pixel is 1 m or less (camera within about 1.5 km), rising in proportion to 10 where it is 10 m or more (beyond about 15 km). This replaces the draft's constant x10.
3. **Least width grows with discharge, in both looks:** a line of 1.5 px for the smallest rivers to 4 px for the largest, by the logarithm of the discharge. The law's width takes over where it is wider.
4. **Colour:** light to dark blue by the logarithm of the discharge on a fixed scale, 0.03 to 1000 m³/s, the same scale as the least width. Lakes and sea keep their colour.
5. **The app starts scenic.** The look is a view setting like the exaggeration: not in configs or snapshots. Nothing but the rivers differs between the looks in this step; the 2D map is unchanged.

## Conventions touched

`docs/conventions.md`, Rendering and The app:

- **Five 3D rules exist twice:** the river coverage becomes the river paint (coverage and shade), in `core/view3d.cpp`, `terrain.frag` and `shading_reference.cpp`. All three change together.
- **The 3D look and river constants are written once** and passed as uniforms: every new constant goes that way.
- **"The 3D view draws sea, lakes and rivers in one colour"** and **"The two views draw rivers differently"**: both statements change.
- **What `--check-shading` covers:** the river scene is rebuilt; each new rule is shown to fail when broken.
- **View controls need help; `--smoke`:** a help entry and a check for the switch.
- **Screenshots are scene only:** the file name says when rivers are scenic.
- **Not touched:** frozen definitions, config keys, the snapshot, Python second definitions, anything in `src/sim`, `src/detail`, `src/session`, the mesh, the tiles, the 2D map's colours.

## Approach

### The rule (RIVERS, `core/view3d.hpp`)

For a segment from a cell with drainage area A (at least the threshold, source bit set), at a pixel where d, u and k are as today (distance in cells, unit direction to the segment, cells per pixel along u):

```
Q      = A * discharge_per_m2                        m³/s; discharge_per_m2 = rain / seconds_per_year
size   = min(log(max(Q / 0.03, 1)) / log(1000 / 0.03), 1)        0 small .. 1 large
true   = 0.5 * 7.2 * Q^0.5 / dx                      half-width, cells
factor = accurate: 1;  scenic: clamp(k * dx / 1 m, 1, 10)
h      = min(factor * true, 2.4)                     the cap, cells
k'     = min(k, 1.2)                                 cells per pixel, capped as today
line   = (0.75 + 1.25 * size) * k'                   the least half-width: 0.75 to 2 px
w      = max(h, line)
cover  = clamp((w - d) / k' + 0.5, 0, 1)
```

The pixel's coverage is the largest `cover`. Its shade is the largest `cover * size`, divided by the coverage: inside two overlapping rivers the larger one's shade, on a lone segment its own, and continuous everywhere, so float and double cannot disagree by a whole colour at a tie. The river's colour is `mix(small colour, large colour, shade)`, lit as flat water as now.

A segment has one width, its own cell's, so the line steps at each cell centre and most at a confluence; round ends hide the steps' corners. Tapering along a segment was dropped: a tributary would flare to the trunk's width before reaching it.

Constants (all in `core/view3d.hpp`, to the shader as uniforms): coefficient 7.2 m, exponent 0.5; scale 0.03 and 1000 m³/s; scenic factor 10 and true-width pixel size 1 m; line half-widths 0.75 and 2.0 px; `river_max_cells_per_pixel` 1.2 (now written, not derived); `river_max_half_width_cells` = 2.0 px x 1.2 = 2.4; `river_max_reach_cells` = 2.4 + 0.5 x 1.2 = 3.0 (was 1.5). `river_half_width_cells` and its `static_assert` go. The colours are the 2D map's two river blues, (0.30, 0.62, 0.95) and (0.02, 0.10, 0.55), equal by choice and not tied.

**Where the cap bites:** a line wider than 4.8 cells. At 100 m cells: 480 m, so scenic rivers above 44 m³/s (the default map's largest, 83 m³/s, would be 660 m) and no accurate one below 4400 m³/s. At 10 m cells: scenic above 0.44 m³/s, accurate above 44. The cap is tied to the widest line so that both need the same search.

### The search

The C++ copy searches every start within 1 + 3.0 cells. The shader bounds it per pixel, with the same result: with `stretch` the length of (across, up), `most = min(stretch, 1.2)`,

```
reach = max(min(f(stretch) * true(A_max), 2.4), line(A_max, most)) + 0.5 * most
```

where `f` is the factor above taken at `stretch` and A_max is the map's largest drainage area (`MapRenderer::max_drainage_area_m2`). The renderer passes `true(A_max)` and the line's half-width in px for A_max as two uniforms, worked out with the C++ functions. Close up the scenic factor is 1, so the close views, the slowest today, search no further than in the accurate look. Far pixels search up to 9 x 9 cells where they search 5 x 5 today: this is the step's cost, measured below.

Dropped: a coarse texture of the largest river per block, to skip empty ground (more to build and keep equal; only if the measurement fails and lower constants are not accepted, as a step of its own).

### Rain

The shader has the area, not the rain. `MapRenderer::upload` takes the map's `discharge_per_m2` (`rain_m_per_yr / seconds_per_year`, as `sim/drainage.hpp` defines discharge) and keeps it with the area texture, so a picture of a run brings its own.

### Width law, as read

Research by a subagent on 2026-12-15; what follows is its report, not checked again by the planner.

| Source | Law (SI) | Discharge | Range | Read |
|---|---|---|---|---|
| Leopold & Maddock 1953, USGS PP 252 | b = 0.5, f = 0.4, m = 0.1; no general a; two examples give a = 6.3 (humid) and 14.3 (Great Plains) | mean annual | about 1 to 1000 m³/s | full text |
| Moody & Troutman 2002, ESPL 27 | w = 7.2 Q^(0.5±0.02); d = 0.27 Q^0.3 as quoted | not confirmed; applied to mean annual by Allen & Pavelsky 2015 | "five orders of magnitude" | abstract and two secondary quotes only (paywalled) |
| Frasson et al. 2019, GRL | tests Moody & Troutman against Landsat widths: fits the medians at 100 to 5000 m³/s, typically -35 to +81 % | mean annual, modelled | rivers wider than 90 m | full text |
| Miller et al. 2014, HESS | w = 13.4 Q^0.46 | mean annual | Mississippi, above 10 m³/s, wider than 30 m; overestimates below | full text |
| Dunne & Jerolmack 2020; Erikson et al. 2024 | no fitted width law usable here | bankfull; mean annual | | full text |
| Emmett 1975, USGS PP 870-A | Q mean ≈ 0.25 Q bankfull, one region | | | passages |

So: the exponent is read in the primary source; 7.2 only as quoted, and tested in a paper read in full; no source fits streams below about 1 m³/s, where most of our rivers are; scatter about a factor of 2; the width is the water's at mean flow, not the bankfull channel's (for S47). For S47's depth law: the quoted 0.3 may be a misprint for 0.39; check the original first.

## Changes

- **`src/core/view3d.hpp`, `.cpp`** (RIVERS rewritten with the rule above, a WIDTH LAW paragraph with the source and its limits):
  - `enum class Look { accurate, scenic };`
  - `double river_width_m(double discharge_m3_s);` the law; `std::invalid_argument` unless finite and not negative.
  - `double river_size(double discharge_m3_s);` the `size` above.
  - `enum class RiverWidthRule { line, law, widened, cap };` which term gave a segment its half-width (`widened`: the law with a factor above 1).
  - `struct RiverPaint { double coverage; double shade; RiverWidthRule rule; };` `rule` is that of the segment covering the pixel most; only tests and the shading check read it.
  - `struct Rivers { const Field2D<std::uint8_t>& links; const Field2D<double>& area_m2; double threshold_m2; double discharge_per_m2; Look look; };`
  - `RiverPaint river_paint(const Rivers& rivers, vec2 at, vec2 across, vec2 up);` replaces `river_coverage`; dx is the fields'.
  - `double river_true_half_width_cells(double area_m2, double discharge_per_m2, double dx_m);` and `double river_line_half_width_px(double area_m2, double discharge_per_m2);` used by the rule and by the renderer for the search's two uniforms.
  - LOOK: `river_small_colour`, `river_large_colour`.
- **`shaders/terrain.frag`:** `segment_coverage` takes the cell's area and returns coverage and size; `river_coverage` becomes `river_paint` with the bounded search; `main` mixes the river's colour. New uniforms for the constants, `u_discharge_per_area`, `u_river_widening` (1 or 10), `u_river_largest_half_width_cells`, `u_river_largest_line_px`; `u_river_half_width_cells` and `u_river_min_half_width_px` go. Header comment rewritten.
- **`src/render/map_view.hpp`, `.cpp`:** `upload(..., double discharge_per_m2)` (finite, not negative, else `std::invalid_argument`), kept with the pending map as `area_max` is; `double discharge_per_m2() const`.
- **`src/render/terrain_view.hpp`, `.cpp`:** `draw(..., const DetailSource* detail, Look look)`; `set_look` sets the constants, `draw` the four per-picture uniforms; `DrawStats` gains `std::optional<Look> rivers`, the look rivers were drawn in, empty if none were.
- **`apps/landmotun/view_camera.hpp`:** `ViewState::look = lm::Look::scenic`.
- **`apps/landmotun/controls.cpp`, `.hpp`:** in the 3D section after the exaggeration row, two radio buttons "accurate" and "scenic" labelled "look", with `help_marker("view", "look")`; `upload_map` passes the rain; `screenshot` passes whether `views.drawn.rivers` is scenic. `controls.cpp` is at 578 lines: keep it under 600.
- **`apps/landmotun/main.cpp`:** `exaggeration_notice` becomes one notice of up to two lines: the exaggeration when not 1, and "scenic rivers: up to 10x wider" when `views.drawn.rivers` is scenic. `draw_frame` passes `views.look`.
- **`src/io/screenshot.hpp`, `.cpp`:** `screenshot_file_name(local_time, is_3d, exaggeration, scenic_rivers)`: "-scenic" after "-ve…" in 3D.
- **`src/io/settings_help.cpp`:** new ("view", "look"); "overlay" says how 3D rivers are drawn; both say widths below about 1 m³/s are an extrapolation.
- **`apps/landmotun/shading_scenes.hpp`, `.cpp`, `shading_reference.hpp`, `.cpp`, `shading_check.cpp`:** `Scene::discharge_per_m2`, `SceneView::look`; `add_river` takes an area; the river scene has a confluence of two rivers of different sizes, a river at the cap and the lake's outflow, seen in both looks from near (law), from where the scenic factor is between 1 and 10, from where it is 10, and from afar (line; beyond the cells-per-pixel cap). `river_share` returns the paint and marks new branches `river_law`, `river_widened`, `river_width_cap`, `river_line`; `shade` mixes the colour.
- **`apps/landmotun/frame_times.cpp`, `.hpp`:** `Stage` takes a look; every pose is measured in both looks, with the cells and with detail (a "look" column).
- **`apps/landmotun/smoke*.cpp`, `.hpp`:** check "the look switch": accurate, a frame, `drawn.rivers` is accurate; scenic, a frame, scenic; overlay off, a frame, empty.
- **Documents (execute session, checks 7 and 8):** `docs/conventions.md` (the entries above); `docs/research/s46e-river-width.md` with the table above, pointed to from C52 in `docs/research/m4b-m4c-methods.md`; `IMPLEMENTATION.md` (a "Decided" block under S46e; S47's lines on the width law and on the scenic fade); `STATUS.md` (Known limits below; the Open question on the width law closes); `README.md` (Features, the view controls, limits; retake the pictures in `docs/images/` that show 3D rivers, with the user); the comments in `map_view.hpp` and `terrain.frag`.

## Numerics

- View only. No world state, config key, snapshot field or ledger term; `lmcli` writes the same bytes; `check_routing.py` and `check_step.py` are not affected.
- Units: Q in m³/s, widths in m, the rule's distances in cells (`/ dx`), line widths in px. The discharge is `area * rain / seconds_per_year`, the simulation's own definition; rain 0 gives the thinnest line.
- The shader's area is float32 and its `pow` and `log` are float: `--check-shading` keeps its limit of 1 byte a channel. The search bound may be off by rounding; a segment at the bound covers nothing.
- With the scenic factor 1 (a pixel of 1 m or less), scenic and accurate give the same `RiverPaint`, bit for bit.

## Tests

`tests/test_view3d.cpp` (the `RiverGrid` helper gets a discharge; existing cases keep their meaning with a discharge whose true width is one cell):

- The law: 7.2 m at 1 m³/s, 72 at 100, 0 at 0; throws on negative and NaN. `river_size`: 0 at and below 0.03, 1 at and above 1000, 0.5 at their geometric mean.
- Units and rain: four times the rain doubles a law-width line; each segment takes its own cell's area; half coverage lies at the true half-width for two cell sizes.
- Scenic: equal to accurate at 1 m a pixel and below; 5 times the half-width at 5 m a pixel; 10 times at 10 and at 100.
- The cap: half coverage at 2.4 cells, `rule == cap`, nothing beyond 3.0 cells at any pixel size.
- The line: half-widths 0.75 px at 0.03 m³/s, 2 px at 1000, between by size; frozen beyond 1.2 cells a pixel.
- A confluence: across the trunk the line is wider than across each tributary, in both looks, in the law, the widened and the line regime; not asserted at the cap or below 0.03 m³/s.
- The shade: a lone segment's is its size; inside two rivers the larger's; a tributary's edge over the trunk keeps the trunk's.
- Adapted, not removed: round ends, the unbroken diagonal, threshold and source bit, widths along a river's own direction on screen, the search misses no segment (now with the widest rivers and large pixels), grids of different sizes.

`tests/test_screenshot.cpp`: "-scenic". `tests/test_shader_copies.cpp`: unchanged and still passing.

`--check-shading`: the river scene must reach `river`, `river_capped`, `river_law`, `river_widened`, `river_width_cap`, `river_line` and `water`. Shown to fail, one at a time, by breaking the shader: the coefficient; the exponent; the factor applied in the accurate look; the factor's upper clamp; the cap; a line that does not grow with size; the shade taken from the last segment instead of the rule; the two colours swapped; the search bound without the factor; the discharge without the rain.

`--smoke`: the new check, shown to fail by making `draw` ignore the look.

Must not change: every `src/sim`, detail and session test; the other shading scenes' numbers.

## Done when

1. `echo '{}' | .claude/hooks/test-on-stop.sh` passes; the end of `build/debug/claude-stop-hook.log` is shown.
2. `build/release/bin/landmotun --check-shading` passes; the ten breaks above each failed.
3. `build/debug/bin/landmotun --smoke` and the release one pass.
4. `--frame-times`, release, at 1024² and 4096², this branch and `main` run in turn: every pose in both looks is within 16.7 ms where `main` is; the table goes into Execute notes and Known limits. If a pose is over: measure again with the largest line at 3 px (cap 1.8 cells) and at 2 px (cap 1.2), report all three, and the user chooses at the review. That changes two constants, not the plan.
5. The user has followed a river down past a confluence in both looks, from afar and close up, at 512² and 4096², and during a run, and accepts them; the scale's ends, the line's widths and the colours are constants to adjust then.
6. Checks 1 to 8 of `CLAUDE.md`. Review: `/code-review medium` (no numerics). The tsan preset is not needed: nothing in or beside threaded code changes.

## Risks

- **Frame time** in far views, where the search more than triples. Fallback: item 4 above.
- **The shading check near overlaps.** The shade rule is continuous, but if pixels at joins exceed 1 byte, look for a term computed in a different order in the two copies before widening any margin.
- **Scenic at mid distance on small cells:** nearly every river sits at the cap (0.44 m³/s at 10 m cells). Report it; do not raise the cap without the frame times.
- **`RiverGrid` cases** have cells of 1 m: choose the helper's discharge so the old expectations hold, and say which numbers changed and why.
- **The notice** reads the last frame's `drawn`, so it lags a switch by one frame; fine, as the ground lines do.

## Known limits to record

The coefficient was read only as quoted, the law is extrapolated below about 1 m³/s, and widths scatter by a factor of 2; the width is at mean flow; where the cap bites; a line steps at every cell and is painted on the ground, also up valley sides, covering narrower rivers beside it; lines follow D8 until S47; rivers below 0.03 m³/s share the thinnest line and those above 1000 the darkest blue; side-by-side rivers on delta plains show more in the scenic look; the frame times.

## Out of scope

- Channels, depth, smoothed river lines, water in channels (S47).
- The 2D map's rivers; anything else belonging to a look; saving the look.
- A block texture or any other speed-up of the search.
- Widths in the probe or the river threshold row.
- Changing the river threshold's meaning or the link bytes.

## Execute notes

(Execute session only.)
