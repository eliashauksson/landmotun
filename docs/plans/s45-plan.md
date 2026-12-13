# S45 plan: depth range, a closer camera and frame times

Planned by: Fable, 2026-12-13
Approved by user: 2026-12-13

## Goal

The 3D view gets a depth buffer that holds from 0.2 m to past 400 km, the camera comes as close as 2 cells, the 2D map zooms to 256 pixels per cell, and `landmotun --frame-times` measures the 3D view's frame time. The step ends with the frame times of today's mesh at 1024² and 4096², which S45b is measured against. Step: `IMPLEMENTATION.md`, M4d, S45. One execute session.

The mesh itself does not change here. At 4096² it still shows every 4th cell, also up close; S45b changes that.

## Conventions touched

All in `docs/conventions.md`, Rendering, unless said.

- **Matrices:** `perspective` gives NDC z in [-1, 1]. It is replaced; the entry changes.
- **Depth test:** only `TerrainRenderer::draw` turns it on. It now also sets and restores the clip control and clears the depth.
- **Screenshots are scene only:** read from the window before ImGui. The 3D picture must be in the window by then.
- **Graphics boundary:** `lm_render` headers expose no GL types.
- **Keep the camera within its limits:** `orbit_limits` changes; a throw ends the app.
- **What `--check-shading` covers:** it tells ground from sky by depth, and its CPU picture clips and compares depths.
- **`View2D` is the only screen <-> world transform:** its closest scale changes.
- **`landmotun --smoke`** (The app): a new zoom range gets a check, shown to fail by breaking the feature once.
- **Rules that exist twice:** none changes. The mesh vertices, normal, water depth, river coverage and haze stay as they are.
- **Not touched:** frozen definitions, config keys, snapshot version, Python second definitions, `src/session/` and threads.

## Approach

Decided by the user on 2026-12-13:

1. **Reversed float depth, no far plane.** NDC z is 1 at the near plane and falls to 0 at infinity. `glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE)`, depth compare `GL_GREATER`, depth cleared to 0, on a `GL_DEPTH_COMPONENT32F` buffer. Near stays the distance / 1000. A float stores near / distance with a relative step of about 1e-7, so two surfaces 5 cm apart at 400 km still differ, whatever the near distance is. Dropped: two depth ranges (a dividing line, and redone at S46); logarithmic depth written by the fragment shader (turns off the early depth test).
2. **The 3D view has its own framebuffer.** The window's depth buffer is fixed-point, so the 3D view is drawn into an RGBA8 colour and a float depth buffer of its own, and the colour is copied to the window before the screenshot and ImGui. The window stops asking for a depth buffer.
3. **Closest 3D distance: 2 cells** (was 10).
4. **Closest 2D zoom: 256 pixels per cell** (was 16). Each cell stays a flat square.
5. **Frame-rate target at 4096²,** for S45b and later: aim for 60 frames a second in the worst pose (16.7 ms), require 30 (33.3 ms, D10). S45 only measures today's mesh; it has no target of its own.

Why `clip_planes`' far goes: with reversed float depth a far plane adds nothing, and without it the matrix no longer needs the map or its heights.

## Changes

### `src/core/math.hpp`, `math.cpp`

- Remove `perspective` (its only caller is `view_projection`).
- Add `mat4 perspective_reversed(double fovy_rad, double aspect, double near_dist)`: eye to clip coordinates with clip `x = f / aspect * x_eye`, `y = f * y_eye`, `z = near_dist`, `w = -z_eye`, where `f = 1 / tan(fovy_rad / 2)`. So NDC z = near / distance along the view direction: 1 on the near plane, towards 0 far away, above 1 nearer than the near plane. Throws `std::invalid_argument` unless `0 < fovy_rad < pi`, and `aspect` and `near_dist` are positive and finite (negated conditions, so NaN fails, as now). The header comment says that it needs a clip control of 0 to 1 and a compare of "greater".

### `src/core/view3d.hpp`, `view3d.cpp`

- `closest_cells` 10 -> 2. Update the comment above `OrbitLimits`.
- Remove `ClipPlanes`, `clip_planes` and `far_margin`. Add `double near_distance(const OrbitCamera& camera)`: `camera.distance_m / 1000`. `furthest_corner` stays (`fit_orbit` uses it).
- `view_projection` loses `map` and `heights`: `mat4 view_projection(const OrbitCamera& camera, double aspect, vec3 anchor)` = `perspective_reversed(fovy, aspect, near_distance(camera)) * look_at(...) * translation(anchor)`.

### `src/render/gl_context.hpp`, `gl_context.cpp`

- Add `class SceneTarget`: a framebuffer with an RGBA8 colour and a `GL_DEPTH_COMPONENT32F` depth renderbuffer. No GL types in the header (`unsigned` names).
  - `void bind(ViewportPx size)`: makes the buffers again if the size changed, then binds the framebuffer for drawing. Throws `std::runtime_error` if it cannot be made or the size is not positive.
  - `void copy_to_window() const`: `glBlitNamedFramebuffer` of the colour to framebuffer 0, same size, `GL_NEAREST`, then binds framebuffer 0.
  - Destructor deletes the names; not copyable; "must be destroyed while its GL context is current", as the renderers say.
- `draw_offscreen` makes the same two attachments today. Write the attachment code once and use it in both.
- Remove `GlInfo::depth_bits` and `window_depth_bits`.
- `OffscreenImage::depth`: the comment says what the terrain view leaves there (0 where only sky was drawn).
- `clear_framebuffer` is unchanged.

### `src/render/terrain_view.hpp`, `terrain_view.cpp`

- `draw`: the bound framebuffer must have a float depth attachment (`SceneTarget` or `draw_offscreen`). `draw` clears the depth itself; the caller clears nothing for it (the sky covers every pixel).
- Order in `draw`: sky first, as now, with the depth test off. Then `glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE)`, `glEnable(GL_DEPTH_TEST)`, `glDepthMask(GL_TRUE)`, `glClearDepth(0.0)`, `glClear(GL_DEPTH_BUFFER_BIT)`, `glDepthFunc(GL_GREATER)`, the mesh. At the end: depth test off, `glClipControl(GL_LOWER_LEFT, GL_NEGATIVE_ONE_TO_ONE)`, `glClearDepth(1.0)`, `glDepthFunc(GL_LESS)`, so that nothing drawn later sees the change.
- The call to `view_projection` loses its arguments; the local `heights` goes.
- The shaders do not change: the matrix carries the depth.

### `apps/landmotun/app_window.cpp`, `controls.hpp`, `controls.cpp`, `view_input.cpp`, `main.cpp`

- `set_gl_attributes`: `SDL_GL_DEPTH_SIZE` 0 (SDL's default is 16, so set it). Remove the "depth bits" line of `check_renderer`.
- Remove `ViewState::has_depth` and its uses: the disabled 3D button and its notice (`controls.cpp`), the `V` key's condition (`view_input.cpp`), `main.cpp`, and the check in `smoke_checks.cpp`.
- `main.cpp`: a `lm::SceneTarget` declared after the window, beside the renderers. `draw_frame` in 3D: `scene.bind(viewport)`, `terrain.draw(...)`, `scene.copy_to_window()`; the window is still cleared first. 2D is drawn straight to the window, as now. The screenshot and ImGui follow, unchanged.
- New option `--frame-times` (below): parsed in `main`, in `usage`, refused together with `--smoke`; it opens the window hidden, as `--check-shading` does.

### `apps/landmotun/frame_times.hpp`, `frame_times.cpp` (new), `CMakeLists.txt`

`int frame_times(const lm::MapRenderer& map, const lm::TerrainRenderer& terrain, const lm::MapData& data)`: draws the 3D view of the loaded map into a `SceneTarget` of 1920 x 1200 pixels, whatever the window's size, and prints a table. Returns 0.

- Exaggeration 2 (the app's start value), the river overlay as the app starts with it. The target's height is `shown_height` of the filled height under it, as `seat_target` does.
- Poses, each from the map's extent alone:
  1. whole map: `fit_orbit`.
  2. halfway: the same target and angles, distance `sqrt(fitted * closest)`.
  3. closest, from above: target at the map's centre, closest distance, elevation 89.
  4. closest, low: the same, elevation 5, azimuth 0.
  5. closest, low, along the diagonal: target a tenth of the way in from the south-west corner, azimuth 45, elevation 5.
- Per pose: 20 frames unmeasured, then 100 frames, each ended by `glFinish`, timed with `std::chrono::steady_clock` (`core/timer.hpp`, `seconds_since`). Print the median and the slowest frame in ms.
- Above the table: `GL_RENDERER`, the map's cells, the picture's size, the build (debug or release, `NDEBUG`).
- It measures drawing the terrain only: no copy to the window, no ImGui, no swap. The header comment says so.

### `apps/landmotun/shading_check.cpp`, `shading_scenes.cpp`, `shading_scenes.hpp`

- `Reference`: follow the new clip space. In front of the near plane is `w - z >= 0` (`screen_box`, with the crossing point found from `w - z`). `depth_at` returns nothing unless `w > 0` and `z <= w`. The nearer surface has the larger NDC z, so `Seen::depth` and `edge_depth` start at 0 and their comparisons turn round. `Reference`'s call to `view_projection` loses its arguments.
- `compare`: ground is where `gpu.depth[k] > 0.0f`.
- New scene "depth, near and far" (`depth_scene`). Requirements:
  - A strip 4096 x 256 cells of 100 m (409.6 km long); at stride 4 that is about 131 000 triangles for the CPU picture.
  - Views at the closest distance (200 m), so near is 0.2 m, with ground a few hundred metres from the eye and ground 300 to 400 km away in the same picture. Two views, one from each end looking along the strip: the mesh is drawn west to east, and which way a depth tie falls depends on the order.
  - Far away, surfaces that hide one another and are 10 to 30 km apart in depth: ridges across the strip, one every 256 cells, so that S45b's coarse levels still show them. The eye stands on high ground at its end of the strip and looks down on them.
  - What hides and what is hidden differ by far more than a byte: full sediment tint (`sediment` of 1 m or more) on every other ridge.
  - Little haze: put the ground some kilometres up (the air thins by 1/e every 2 km).
  - `needs` has `land` and `sand`.
- Shown to fail when broken, both ways, with the output kept for the summary: (a) leave out the `glClipControl` call; (b) give `draw_offscreen` a `GL_DEPTH_COMPONENT24` attachment. If a break does not fail the scene, change the scene, not the limit.

### `src/core/view2d.hpp`, `view2d.cpp`, `shaders/map.frag`, `src/render/map_view.cpp`

- `closest_pixels_per_cell` 16 -> 256; the comment above `ScaleLimits`.
- `map.frag` adds `u_cell_origin` (a float, up to 16384) to a pixel offset; at 256 pixels per cell a pixel is 1/256 cell and the sum would be rounded to about a quarter of that. Replace it by `uniform ivec2 u_origin_cell` and `uniform vec2 u_origin_offset` (in [0, 1)): `vec2 within = u_origin_offset + gl_FragCoord.xy * u_cells_per_pixel; ivec2 cell = u_origin_cell + ivec2(floor(within));`. The colour-texture branch uses `(vec2(u_origin_cell) + within) / vec2(size)`; it runs only when zoomed out, where the rounding does not matter.
- `map_view.cpp`, `draw_pass`: split the double origin with `floor`. The view can be panned arbitrarily far, so clamp the whole part to a range an `int` holds (say ±1e9) before the cast.

### `apps/landmotun/smoke.hpp`, `smoke.cpp`, `smoke_checks.cpp`

- Two checks, each one wheel event large enough to reach the limit: "2D wheel zooms to the closest scale" (the view's `metres_per_pixel` equals `scale_limits(...).min_metres_per_pixel`, and a frame is drawn there) after "2D wheel zooms"; "3D wheel zooms to the closest distance" (`distance_m` equals `orbit_limits(...).min_distance_m`) after "3D wheel zooms". Each is followed by what the later checks need (the existing Home checks fit the view again; keep that order).
- Show each to fail once by breaking the limit the input handler passes.

### Documents

- `docs/conventions.md`: Matrices (`perspective_reversed`, NDC z from 1 to 0, what it needs from GL); Depth test (`draw` sets and restores the clip control, the compare and the clear value, and needs a float depth attachment; the window has no depth buffer); Screenshots (the 3D picture is copied to the window first); What `--check-shading` covers (the depth scene).
- `README.md`: the usage line and option table (`--frame-times`), Features or limits where the zooms are described, Development (how the frame times are measured).
- `STATUS.md`, Known limits: the 3D drawing limits entry (the stride shows up close at 4096² until S45b); the measured frame times.
- Help: the texts of `src/io/settings_help.cpp` and the panel's hints do not name a zoom limit today; if one does, change it.

## Numerics

- No simulation code changes: the ledger, the snapshot and both Python checks are not affected. Of `ctest`'s 489 tests, only the cases named under "Tests" change.
- Depth: float NDC z = near / d. Adjacent floats differ by a relative 6e-8 to 1.2e-7, so the smallest depth difference resolved at distance d is about 1.2e-7 d: 5 cm at 400 km, 24 micrometres at 200 m. The fixed 24-bit buffer it replaces resolves d² / (near * 2^24): with near 0.2 m, 12 km at 200 km.
- The vertex shader computes clip w in float from positions relative to the anchor, as now. Nothing about precision near the camera changes.
- The 3D picture must not change at distances the old depth buffer resolved: every existing `--check-shading` scene passes with its limit of 1 byte unchanged.

## Tests

`ctest` (Catch2, as the existing files):

- `tests/test_math.cpp`: replace the three `perspective` cases. "reversed perspective puts the near plane at z = 1 and infinity at 0" (also: nearer than near is above 1; z falls as distance grows; as floats, the depths at 400 km and at 400 km + 10 cm differ with near 0.2 m); the edges of the field of view at -1 and 1 and clip w equal to the distance, as now; refused arguments. The "inverse of a view-projection matrix over a 100 km map" case takes the new matrix; if its tolerance has to change, say why in the summary.
- `tests/test_view3d.cpp`: "near is a thousandth of the distance" (`near_distance`); "zoom stops at two cells and at four times the fitted distance" (1000 -> 200 on `large`); "view_projection works at every limit" and "an anchored matrix puts relative positions where the world ones go" with the new signature.
- `tests/test_view2d.cpp`: the limit cases at 256 ("zoom stops at the limits", "a map that fits at more than 256 pixels per cell can still be fitted").

Existing tests that must not change: everything outside these three files.

Needs a GPU, run by hand: `--check-shading` (new scene, both breaks), `--smoke` (two new checks, each broken once), `--frame-times`.

## Done when

```
echo '{}' | .claude/hooks/test-on-stop.sh; tail -5 build/debug/claude-stop-hook.log
    -> 100% tests passed, 0 tests failed
cmake --preset release && cmake --build --preset release
build/debug/bin/landmotun --check-shading && build/release/bin/landmotun --check-shading
    -> every scene OK, "depth, near and far" among them; exit 0
build/debug/bin/landmotun --smoke && build/release/bin/landmotun --smoke
    -> every check passes, the two new ones among them
mkdir -p out/s45
sed -e 's/^width_m = .*/width_m = 409600.0/' -e 's/^nx = .*/nx = 4096/' -e 's/^ny = .*/ny = 4096/' \
    configs/default.toml > out/s45/4096.toml
sed -e 's/^width_m = .*/width_m = 102400.0/' -e 's/^nx = .*/nx = 1024/' -e 's/^ny = .*/ny = 1024/' \
    configs/default.toml > out/s45/1024.toml
build/release/bin/landmotun --config out/s45/1024.toml --frame-times
build/release/bin/landmotun --config out/s45/4096.toml --frame-times
    -> a table of five poses each; both go into the summary, STATUS.md and HISTORY.md
```

Check that the two `sed` lines changed what they should (`grep -n 'width_m\|^nx\|^ny' out/s45/4096.toml`).

The user looks, in the release app at 4096² (`--config out/s45/4096.toml`): the 3D view zoomed to its closest at a low angle shows no flickering or striped ground far away; the picture from the fitted camera looks as before; F12 in 3D saves the scene without the panel; the 2D map at its closest zoom has sharp cell edges, also near the map's far corner.

Checks of `CLAUDE.md`: 2 (second definitions) not affected; 3: no rule that exists twice changes, say so; 4: `/code-review medium`; tsan not needed (no change in `src/session/` or to threads).

## Risks

- **The depth scene does not fail when the depth is broken.** Far surfaces are small on screen and a tie can fall the right way by drawing order. That is why there are two views and two breaks. Tune the scene (ridge height and spacing, eye height) until each break fails at least one view by a clear margin; if an hour does not get there, write it under "Execute notes" and go on with the rest.
- **Clip control left on.** ImGui and the 2D map are drawn after the 3D view. `draw` restores it before returning, on the early return too (which happens before anything is set).
- **`GL_ZERO_TO_ONE` and the sky.** `sky.vert` puts its triangle at z = 0, w = 1, which is inside both clip volumes. It is drawn before the clip control changes; keep it so.
- **The copy to the window.** The sizes are the viewport's own; a resize makes the buffers again. If the copy shows a wrong picture on a scaled display, the viewport passed to `bind` is not the framebuffer size in pixels.
- **`--smoke`'s screenshot check** reads the window: it must still see the 3D picture after the copy.
- **The inverse test's conditioning** with the new matrix.

## Out of scope

- Patches, levels, sliding vertices and any change to `terrain.vert`, `terrain.frag` or the mesh functions: S45b.
- A closest distance in metres, ground collision, the eye against the ground: S46.
- Anything the 2D map shows inside a cell.
- A frame-time readout in the panel, or vsync off in the app.
- Averaging, mipmaps of the elevation, anti-aliasing.
- Faster uploads or pictures during a run.

## Execute notes

Opus, 2026-12-13. Nothing in the plan proved wrong; small differences:

- `glFinish` is called through a new `lm::finish_drawing()` in `render/gl_context.hpp`: the app does not link glad (graphics boundary).
- `test_view3d.cpp`: the "tiny map fits closer than the limit" case used 2 x 2 cells, which no longer fits closer than the new limit, so it would have tested nothing. It is 1 x 1 cells now.
- `check_shading` no longer clears the framebuffer before `draw`, as the new contract says.
- The closest cameras of `--frame-times` are lifted, where needed, until the eye is a tenth of a cell above the highest cell within 4 cells (`lift_clear`), keeping their angles. With the target on the ground as planned, the eye of "closest, low, diagonal" was 14 m under the mesh at 4096² (found by the code review). S45b's test writes these poses again: it needs the same lift if its ground is not flat.
- After `/simplify`: `clear_framebuffer` clears the colour only (the window has no depth buffer), `draw` clears depth with `glClearBufferfv` so that no clear value needs restoring, and `camera_limits` (`controls.hpp`) gives the wheel and `--frame-times` the same limits.
- Depth scene: plateaus at 32 km, ridges 8 to 12 km high. It failed on the first try with each break and needed no tuning: 909 of 188 180 pixels over the limit (largest 79 bytes) without `glClipControl`, 525 (largest 72) with 24-bit depth. Every other scene still passed with both breaks.

Frame times of today's mesh (release, Intel Iris Xe, 1920 x 1200, median ms of 100 frames; on battery; the two runs agreed within 0.3 ms, and the first three cameras within 0.1 ms with two earlier runs on mains power):

| Camera | 1024² | 4096² |
|---|---|---|
| whole map | 6.94, 6.88 | 11.27, 11.32 |
| halfway | 5.35, 5.21 | 6.77, 6.79 |
| closest, from above | 4.13, 4.11 | 5.78, 5.78 |
| closest, low | 4.11, 4.06 | 6.07, 6.05 |
| closest, low, diagonal | 4.15, 4.16 | 6.38, 6.67 |

So S45b's stop condition (already slower than 33 ms) is not met.
