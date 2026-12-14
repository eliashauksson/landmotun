# History

The full record of each step: what was built, the checks and measurements, the decisions, and what was not done. Moved here from `STATUS.md` on 2026-12-03; each approved step adds its entry at the end.

This is a frozen record. Entries are not edited later, even when something they list is checked, fixed or decided: `STATUS.md` says what is still open.

## Steps

- Step 0: build tools and SDL3 dependencies installed (CMake 4.2.3, Ninja 1.11.1, GCC 13.3).
- S1: repository and build skeleton. Presets `debug` (ASan + UBSan) and `release` (`-O2`), option targets `lm_warnings` / `lm_sanitize` / `lm_options`, `lm_core` with a per-build git version header, `lmcli --version`. Include root is `src/` (`#include "core/version.hpp"`). `.claude/` is gitignored.
- S2: Catch2 v3.16.1 (pinned tarball + SHA-256) with `ctest --preset debug|release`; `Field2D<T>` (row-major, i east/fastest, j north, origin = outer corner of cell (0,0), signed int indices, `Field2D<bool>` blocked); `SplitMix64`, `splitmix64_mix`, `Xoshiro256ss` with `uniform01` (top 53 bits) and state save/restore; FNV-1a 64 and `hash_field` (hashes nx, ny, then raw LE values; excludes dx and origin). Known-answer values come from Vigna's reference C code. 20 tests.
- S3: image output and Python check (closes M0). 29 tests.
  - `lm_io` library (`src/io/`), linking `lm_core` and the vendored stb only.
  - Vendored stb_image_write v1.19 (`third_party/stb/`, target `lm_stb`, built without our warnings, `STBI_WRITE_NO_STDIO`).
  - `lm::write_png8(path, w, h, channels, pixels)`: raw buffer, rows top to bottom, 1–4 interleaved channels.
  - `lm::write_pgm16(path, Field2D<uint16_t>, scale, offset)`: P5, maxval 65535, big-endian, plus a sidecar.
  - `lm::toml_float(double)`: shortest round-trip TOML float; adds `.0` only when there is no `.` or `e`. Reusable for S5/S6 config output.
  - `lmcli test-image <dir>`: writes `gradient.png` and `pattern.pgm` (+ `.toml`).
  - Python venv `tools/.venv/` from `tools/python/requirements.txt` (numpy 2.5.5, matplotlib 3.11.2, dependencies pinned). `lmio.read_pgm16`, `check_pgm.py`.
- S4: gradient noise. 43 tests, passing in debug and release. Noise image checked by eye.
  - `lm_sim` library (`src/sim/`), linking `lm_core` only.
  - `lm::gradient_noise2(x, y, seed)` (lattice units) and `lm::gradient_noise2_m(x_m, y_m, wavelength_m, seed)`.
  - `lmcli noise-image <dir> [--seed N]`.
- S5: config reader. 72 tests, passing in debug and release.
  - `lm::toml::parse(text, source)` (`src/io/toml_subset.hpp`, which lists the subset). Everything it accepts is valid TOML 1.0 that Python's `tomllib` reads identically; checked once with about 300,000 random inputs (script not committed).
  - `lm::Config` (`MapConfig` with `dx_m()`, `TerrainConfig`) as plain structs in `src/core/config.hpp`.
  - `lm::parse_config(text, source)` and `lm::load_config(path)` (`src/io/config.hpp`). Errors are `lm::ConfigError` with `source()` and `line()` (0 = no line).
  - `configs/default.toml`.
- S6: terrain generation. 99 tests, passing in debug and release. Images checked by eye.
  - `lm_sim`: `fbm_octaves`, `fbm_kept_octaves`, `fbm_height_m`, `generate_bedrock` (`sim/terrain.hpp`); `World { bedrock, sediment }` with `elevation()`, and `generate_world(config)` (`sim/world.hpp`); `hillshade` (`sim/hillshade.hpp`).
  - `lm_io`: `quantise16`, `write_height_pgm`, `grey_pixels`, `colour_pixels`, `write_grey_png`, `write_colour_png` (`io/preview.hpp`). They take `Field2D`, so the app can reuse them.
  - `lm::format_config(config, header_comment)` writes a config that `parse_config` reads back to an equal `Config`. `toml_float` and `toml_string` are now in `io/toml_write.hpp`.
  - `lmcli generate <config> --out <dir>` writes `bedrock.pgm` (+ `.toml`), `hillshade.png`, `colour.png`, `config.toml`.
  - Golden bedrock hashes, the same in both presets: 256², seed 7 (inline config in `tests/test_terrain.cpp`) `a485ae217d71aba7`; `configs/default.toml` as of S6 `90f268b890dfa4eb` (not tested by `ctest`; `lmcli generate` still printed it in S11). The 256² hash and the pinned point values were reproduced by a separate Python version written from the headers (not committed).
  - Model card `docs/models/terrain-noise.md`.
- S7: snapshots. 120 tests, passing in debug and release. Bedrock plot checked by eye.
  - `lm::Snapshot` / `NamedField` plain data (`core/snapshot.hpp`); `lm::crc32` (zlib's CRC-32) in `core/hash`.
  - `lm::write_snapshot` / `lm::read_snapshot` (`io/snapshot.hpp`, whose header comment is the format v1 specification). Errors are `lm::SnapshotError`, with the path in the message.
  - `World` now has `time_s` and `rng`; `to_snapshot` and `world_from_snapshot` (`sim/world.hpp`).
  - `lmcli generate <config> --out <dir> --save` also writes `world.lmsnap`; `lmcli info <file.lmsnap>`.
  - Python: `lmio.read_snapshot` (written from the spec) and `inspect_snapshot.py <file> [--plot out.png]`.
  - The C++ reader holds the whole file while filling the fields, so peak memory is about twice the file size (530 MB at 4096² with two fields). Relevant to Load in S10.
- S8: window, OpenGL and UI. 120 tests, passing in debug and release (no new ones: tests don't link `lm_render`). Approved by the user.
  - SDL3 3.4.20 (static) and Dear ImGui 1.93.1 via FetchContent; glad2 2.0.8 GL 4.6 core loader committed in `third_party/glad/` (regeneration command in `THIRD_PARTY.md`).
  - `lm_render` (`src/render/gl_context.hpp`): `load_gl`, `query_gl_info`, `is_software_renderer`, `install_debug_callback`, `clear_framebuffer`.
  - App `landmotun [--allow-software-renderer]`: shows the ImGui demo, vsync on, debug context and callback in debug builds.
  - Observed: video driver `wayland`, Mesa 26.1.6 Iris Xe, 4.6 core. Runs ended with SIGINT had no sanitizer reports, on Wayland and on X11 (`SDL_VIDEO_DRIVER=x11`).
  - With llvmpipe and the override flag, the debug build exits 1: LeakSanitizer reports 112 bytes from Mesa's libraries. Not suppressed; details in `tools/lsan.supp`.
- S9: 2D map view. 131 tests, passing in debug and release. Approved by the user after checking the map against `colour.png`, the controls, and the frame rate at 2048².
  - `lm::View2D` and free functions (`core/view2d.hpp`): `fit_view`, `pixel_to_world`, `pan_by_pixels`, `zoom_about`, `scale_limits`, `cell_at` (with `MapExtent`, `CellIndex`; usable by the S10 probe). Zoom runs from 16 pixels per cell out to 8× the fitted metres per pixel.
  - `lm_render`: `ShaderProgram` (`render/shader.hpp`) and `MapRenderer` (`render/map_view.hpp`: `upload`, `draw`, `render_one_pixel_per_cell`). `shaders/map.vert`, `shaders/map.frag`.
  - `lm::sun_direction` (`sim/hillshade.hpp`), shared by the CPU hillshade and the map renderer. The default config's `colour.png` and `hillshade.png` were byte-identical before and after.
  - App: `landmotun [--config <file>] [--check-shading] [--allow-software-renderer]`, default config `configs/default.toml`. Drag to pan, wheel to zoom, Home to fit. The S8 ImGui demo window is gone. S10's Generate and Load can call `MapRenderer::upload` again.
  - `--check-shading` on the Iris Xe: largest channel difference 1 of 255 (default and 2048² in both presets; 301×157 and a flat map in debug). It failed, as it should, with deliberately wrong edge clamping, north slope sign and one ramp stop.
  - A fitted 2048² map has several cells per pixel and shimmered while panning (changed in S11).
- S10: controls, probe, save and load in the app. 138 tests, passing in debug and release. Approved by the user after running the panel checks in the app.
  - `lm_io` additions: `check_config`, `settings_from_snapshot` and `resolved_config_header` (`io/config.hpp`), `ConfigError::message()`, and `write_exports` (`io/preview.hpp`), which `lmcli generate` now uses too. `lmcli`'s output was unchanged apart from the git version in the header comments of `config.toml` and `bedrock.toml`.
  - `format_config` leaves out the `dx` comment when `dx` is not finite (e.g. `nx = 0`), so `check_config` can report the real problem.
  - App: the panel is in `apps/landmotun/controls.cpp` (config fields, Generate with elapsed time, Save, Load, Export, hover probe). File paths are text fields, chosen by the user over a system file dialog; defaults are `out/world.lmsnap` and `out/export/` in the source directory. A new grid is refitted to the window; the same grid keeps the view. `lm_imgui` now also builds `misc/cpp/imgui_stdlib`.
  - Tests don't link the app. The button handlers were run once under the sanitizers by a temporary program (not committed): Save after unsaved edits, Load restoring map and settings, failed loads changing nothing, Export byte-identical to `lmcli`, and one probe value equal to Python's.
  - Generate runs on the UI thread, so the window freezes for large maps. The "not enough memory" message is not guaranteed to appear: the system or AddressSanitizer may end the app first. 16384² was first tried in S11.
- S11: M1 checks, model card, large maps, less shimmer (closes M1). 138 tests, passing in debug and release. The user approved committing, merging and tagging; no results of the two checks listed as not done below were reported.
  - A fresh clone built and passed all tests in debug. Its only warnings came from `wayland-scanner` checking an XML file in SDL3.
  - Zoomed out, the map now averages from a mipmapped copy of the coloured map. `--check-shading` still passes (at most 1 of 255): default and 16384² in release, 2048² in debug. It covers only the one-cell-per-pixel path.
  - The averaged path was checked with a temporary program (not committed). At 2, 4 and 8 cells per pixel it was within 1 of 255 of a block average at 512² and 2048² (up to 8 at 301², where the sizes do not halve evenly). At 1.3, 2.7 and 5.5 cells per pixel, its RMS error against an area average was 32–62 % lower than one cell per pixel. Crossing 1 cell per pixel changes pixels by up to 17 of 255 when they sit half a cell off.
  - On the Iris Xe (Mesa 26.1.6), an RGBA8 texture with mipmaps at 16384² fails with `GL_OUT_OF_MEMORY` even when it is the only large texture; one level of that size, and the full chain at 8192², work. The first version of this change therefore could not show a 16384² map. The renderer now falls back to one cell per pixel when the copy cannot be made.
  - Large maps with `lmcli generate --save`, release, `dx` = 100 m, default seed. Peak is resident memory; time is mostly writing the files.

    | Grid | Time | Peak | Bedrock hash |
    |---|---|---|---|
    | 4096² | 19 s | 0.9 GiB | `691887b0f84aeaa8` |
    | 8192² | 74 s | 3.5 GiB | `50c50497829b088e` |
    | 16384² | 296 s | 14 GiB | `4c2dd37fdb15ad7d` |

    At all three sizes the south-west 512² block was bit-identical to the default map. At 16384² the snapshot is 4 GiB, `lmcli info` read it with good checksums (30 s, 8 GiB), and both PNGs decoded.
  - The work behind the app's Generate button, release, timed by a temporary program (not committed): 0.12 s at 512², 0.49 s at 1024², 1.9 s at 2048², 7.8 s at 4096², plus at most 0.14 s of upload. The window is frozen for that long. The user decided to make no change for now (2026-11-30), although 4096² is over S11's limit of about 2 s; look at it again with the S20 timings or in M3.
  - Not yet checked by eye: the averaged view at 2048² (no shimmer while panning, sharp cells zoomed in, the change across 1 cell per pixel, 30 fps or more).
  - Not yet tried in the app: Generate, Save, Load and Export at 16384².
- S12: vector and matrix math. 155 tests, passing in debug and release. Approved by the user.
  - `vec2`, `vec3`, `vec4`, `mat4`, `dot`, `cross`, `length`, `normalize`, `transpose`, `inverse`, `translation`, `perspective`, `look_at`, `to_float_array` (`core/math.hpp`, whose header comment states the conventions). Nothing in the app or `lm_render` uses it yet.
  - Checked by temporary programs (not committed) on the test's 100 km camera and 1999 random ones. Against numpy versions of the gluPerspective and gluLookAt formulas, the largest differences (relative, or absolute below 1) were 2.5e-16 and 3.7e-13. Against an inverse in exact rational arithmetic, `inverse` of the view-projection matrix was off by at most 1.3e-11 of the largest value in the column.
  - The identity check in `tests/test_math.cpp` first failed with a limit of 1e-12 (error 2.5e-12, allowed 1.7e-12), which ignored the error of the inverse itself. The limit is now 1e-10 + 1e-10 · size; the scaled error reached 6.1e-12 on those cameras.
  - With `mat4` deliberately changed to row-by-row storage, only the storage layout test failed.
- S13: terrain mesh and orbit camera. 167 tests, passing in debug and release. Approved by the user; no separate results of the checks by eye (movement, flicker, 2D view, frame rate) were reported.
  - `lm::OrbitCamera`, mesh layout and anchor functions (`core/view3d.hpp`), `lm::TerrainRenderer` (`render/terrain_view.hpp`), `shaders/terrain.vert` and `terrain.frag`. `MapRenderer` has `elevation_texture()` and `colour_texture()`; `GlInfo` has `depth_bits` (24 on the Iris Xe under Wayland).
  - App: V or the panel switches between 2D and 3D. In 3D: drag to orbit, right-drag to pan, wheel to zoom, Home to fit. The probe works in 2D only. `--check-shading` still passes (at most 1 of 255, default config, release).
  - The surface is coloured with the 2D map's coloured, hillshaded texture, chosen by the user; there is no 3D lighting yet. Where that texture cannot be made, the surface is plain grey. The grey path has not been run.
  - The debug app ran for 8 s, temporarily set to start in 3D, with no sanitizer or GL debug messages. No mouse input, key press or button was tested that way.
  - Checked by a temporary release-build program (not committed) that drew offscreen at 1600 × 1000 with `TerrainRenderer` and a 24-bit depth buffer, on 100 km maps at 1024², 2048² and 4096² and on 301 × 157 (30.1 km). No GL errors. Close top-down views that should fill the screen showed no background pixels. At 301 × 157, the view from above had the orientation of `colour.png`.
  - Depth: the same frames were also drawn with linear depth in a 32-bit float buffer. In the worst view (4096², 250 m away, 15° elevation) 47 pixels differed by more than 1 of 255 and 4 by more than 16, so reversed-Z was not added. These were still frames compared by colour, which can miss overlaps of similar colour.
  - Known limits: there is no ground collision, so close up and low the camera can be inside a hill, which looks like a hole. A stride above 1 picks every s-th cell without averaging, so very large maps can alias. A fitted view leaves a wide margin, because it keeps the whole map in view from every angle.
- S14: lighting and true scale. 172 tests, passing in debug and release. Approved by the user; no separate results of the checks by eye were reported (matching slope sides on V, coastline in motion, slider and notice, frame rate in the app at 2048², a 4096² map).
  - `lm::mesh_normal`, `sea_level_m`, `shown_height` and `shown_heights` (`core/view3d.hpp`). `terrain.vert` and `terrain.frag` light the surface (Lambert with the 2D hillshade's sun, ambient 0.25, no cast shadows) and colour land by true elevation, from sea level to the map's highest point (the user's choice).
  - Sea is part of the mesh, with no separate geometry: vertices below 0 m are lifted to 0, and fragments whose interpolated true elevation is below 0 are water, lit as flat ground.
  - Vertical exaggeration, 1 to 20, default 1, rounded to one decimal. A notice in the lower right corner shows it when it is not 1.
  - The 3D view no longer uses the coloured texture. S13's plain grey fallback and `MapRenderer::colour_texture()` are gone.
  - Rock fades in from 30° to 45° of true slope. On the default map the slope away from the edges has a median of 4.5°, a 99th percentile of 11.0° and a maximum of 17.3° (Horn, 100 m cells), and the mesh normals give no cell above 30°, so no rock shows. The user decided to keep 30–45°.
  - `--check-shading` passes (at most 1 of 255, default config, release). The debug app ran without sanitizer or GL debug messages, for 8 s set to start in 3D at 5× (before the exaggeration rounding and the final rock colour) and for 5 s starting in 2D with the final code. No mouse input, key press or button was tested that way.
  - Checked by a temporary release-build program (not committed), offscreen at 1600 × 1000 on the Iris Xe:
    - Shader against C++: about 500 mesh vertices in each of four straight-down views (stride 1 and 3, exaggeration 1 and 2, with sea, rock and edge vertices, away from the coast) differed from colours computed with `mesh_normal` by at most 1.6 of 255. An earlier run caught a flipped north slope, a fixed divisor at the edges and an ignored stride (the last at stride 3 only).
    - Fine detail in a top view of the default map correlated 0.58 with `hillshade.png`, and about 0 with that image flipped either way.
    - Frame time with `glFinish`: 3.3–4.1 ms at 2048², 2.3–2.5 ms at 4096² (exaggeration 1 and 5). Not measured in the app with vsync.
    - Coastline: at 15° elevation and 250 m, 2.5 km and 25 km, changing the distance by 0.001 % changed at most 41 pixels by more than 1 of 255.
  - Known limits: on a triangle that crosses the coast, the water slopes up towards the land. Lighting uses only the mesh's cells, so large maps zoomed out may shimmer (not tried in motion); S15's haze may soften it. At the map's edge the 3D slopes differ from the 2D hillshade's.

- S15: haze, sky and screenshot (last step of M1b). 181 tests, passing in debug and release (closes M1b). Approved by the user.
  - `lm::haze_amount`, `haze_distance_m` (40 km), `haze_scale_height_m` (2 km) and `lm::camera_basis` (`core/view3d.hpp`). `shaders/sky.vert` and `sky.frag`; `TerrainRenderer` draws the sky, then the terrain faded into the horizon colour.
  - Haze thins with height, chosen by the user. The plan first had uniform haze with 40 km, but that would have replaced 85-95 % of the default map's colour in the fitted view (97-100 % at 100 km). With the height rule, the target of a fitted camera gets less than 10 % on 10, 51.2 and 100 km maps (tested).
  - `lm::read_framebuffer_rgb` (`render/gl_context.hpp`); `lm::flip_rows`, `screenshot_file_name` and `unused_path` (`io/screenshot.hpp`). App: F12 or the panel button saves the 2D map or 3D view, without the panel or the exaggeration notice, to `out/screenshots/`. The 3D name ends in `-3d`, plus `-ve5.0` when the exaggeration is not 1.
  - Camera reset needed no work: Home in 3D has fitted the whole camera since S13.
  - `--check-shading` passes (at most 1 of 255, default config, release).
  - The debug app was temporarily set to start in 3D, take screenshots in 3D and 2D, and quit. No sanitizer or GL debug messages; the 3D and 2D pictures opened showed the scene only, north-up. F12 and the button themselves were not pressed that way (the user checked them by eye, below).
  - Checked by a temporary release-build program (not committed), offscreen at 1600 x 1000 on the Iris Xe, on 10, 51.2 and 100 km maps, each in five views (fitted, from above, low, low at 5x, 250 m away). At mesh vertices visible in the depth buffer (about 200 to 21,000 per view), the colour was within 1.4 of 255 of S14's shaders' colour with the C++ `haze_amount` mixed in. Uniform 40 km haze was off by a median of 26 to 141 in the fitted, top and 51/100 km low views. No uncovered pixels and no GL errors.
  - Checked by eye by the user in the app (2026-11-30), all reported as working; no frame rates or other numbers were reported:
    - M1b: orbit, pan and zoom in 3D; pan, zoom and probe in 2D.
    - S15: haze while moving, the sky at low elevation, F12 and the button in 2D and 3D, Home as camera reset.
    - From S13 and S14: 3D at 2048² at 30 fps or more without flicker or shimmer, coastlines in motion, the exaggeration notice, matching lit slopes in 2D and 3D, a 4096² map in 3D.
    - From S11: the averaged 2D view at 2048² (no shimmer while panning, sharp cells zoomed in, the change across 1 cell per pixel, 30 fps or more).
    - This covers the checks by eye that the S11, S13 and S14 entries list as not done or not reported. Generate, Save, Load and Export at 16384² have still not been tried in the app.
  - Known limits: haze never quite reaches 100 %, so the map's far edge can be seen against the sky. With an exaggeration other than 1, the haze is that of the stretched scene. The 2D map has no haze.
- S16: boundaries and depression filling (first step of M2). 198 tests, passing in debug and release. Approved by the user; no separate results of the checks in the app were reported (lakes in basins and sea not tinted, the toggle zoomed in and out, closing edges, the all-closed message, loading an older snapshot).
  - Config `[boundary]`: `west`, `east`, `south`, `north`, each `"outlet"` or `"closed"`, at least one outlet. `configs/default.toml` has four outlets. The app has a combo box per edge. The default map's bedrock hash is still `90f268b890dfa4eb`.
  - `lm::fill_depressions`, `lm::is_outlet_cell` and `lm::summarise_lakes` (`sim/depressions.hpp`, whose header comment states the rules). `lm::sea_level_m` moved to `core/sea_level.hpp`. Nothing from the fill is saved in snapshots.
  - `lake_depth` is `filled - z`, but 0 on sea cells. This differs from the step text, so that "depth above 0" means lake.
  - App: the fill is part of `MapData`, made by Generate and Load with that map's boundary. The 2D view has a flat blue lake overlay, a "Show lakes" box and a summary line. `MapRenderer::upload` takes the lake depth too.
  - `--check-shading` passes (at most 1 of 255, default config, debug and release). The debug app ran for 10 s with no input, with no sanitizer or GL debug messages. No button, box or combo was used that way.
  - Tests compare the fill on 64 x 64 terrain, bit for bit, with a slow reference computed from the definition. Four deliberate breakages (4 neighbours, sea depth kept, shore not seeded, highest level first), tried before that comparison was added, each failed tests. The index tie-break cannot be tested through `filled`, which does not depend on the order.
  - Default map, release, fill only (temporary program, not committed). Sea is 33.8 % at all three sizes, and filling twice changed nothing.

    | Grid (51.2 km) | Lake cells | Lake area | Largest depth | Fill time |
    |---|---|---|---|---|
    | 512² | 5.82 % | 152.5 km² | 81.4 m | 0.04 s |
    | 2048² | 6.40 % | 167.9 km² | 85.1 m | 0.74 s |
    | 4096² | 6.44 % | 168.9 km² | 85.2 m | 3.3 s |

    Generate runs on the UI thread, so the fill adds to the freeze: at 4096², S11's 7.8 s plus about 3.3 s (the sum was not timed in the app).
  - Overlay checked offscreen on the Iris Xe by the same program at those sizes. At one cell per pixel, lake pixels were within 1 of 255 of the intended colour and all others equal to the picture without lakes. At 4 cells per pixel, before and after toggling, within 1 of 255 of a block average. Toggle kept across uploads, no GL errors.
  - At 16384², renderer only with made-up fields: the lake texture was made, a second upload replaced the first, and a zoomed-out draw and a toggle gave no GL errors. Peak resident memory 5.1 GiB. The whole app was not run at that size; the fill needs 18 bytes per cell for its results (4.5 GiB) plus working memory.
  - Not run: the path where the GPU cannot make the lake texture.
  - Known limits: the 3D view has no lakes. It shows all ground below 0 m as water at 0 m, so in a cut-off lake only the part below 0 m looks wet, lower than the lake's real level; lake beds above 0 m look dry. The 2D map does not mark sea. Both are left to S19 (the user decided on 2026-11-30 to leave 3D lakes there). A snapshot saved before S16 has no `[boundary]`, so Load keeps the panel's terrain and boundary settings (and says so), and Save or Export of that map writes its old config text, which `parse_config` now rejects. The user decided on 2026-11-30 to leave this as it is; adding `[boundary]` to an exported file by hand makes it run again.
- S17: flow directions and drainage order. 217 tests, passing in debug and release. Approved by the user. Only `lm_sim` and the tests changed: nothing in the app, `lmcli` or snapshots uses the routing yet.
  - `lm::route_flow(z, fill)` (`sim/flow.hpp`, whose header comment states the rules) returns `FlowRouting`: routing surface, D8 receivers, donor lists, stack order and `max_lift_m`. `lm::routing_epsilon_m` = 1e-6.
  - Flow ends at every base-level cell (sea and outlet cells), each its own receiver. The step text says only outlet edge cells; the user chose this on 2026-11-30.
  - `for_neighbours` and the queue order moved, with their code unchanged, from `depressions.cpp` to the internal `sim/neighbours.hpp`, which both floods use.
  - Tests compare the routing surface, bit for bit, on 64 x 64 terrain with a slow version that uses no queue, and the stack with a recursive version. Seven deliberate breakages each failed tests: no √2, √2 without `dx`, receivers chosen on `z`, sea not seeded, ties to the highest index, donors reversed in the stack, a recursive stack. The `std::logic_error` for a cell with no lower neighbour is a safeguard that no test reaches.
  - Default map, release (temporary program, not committed). At all three sizes the stack had one entry per cell, every cell that is not a root had a lower receiver, and every root was base level. Fill times match S16's.

    | Grid (51.2 km) | Fill time | Routing time | Largest ε lift | Longest flow path | Roots |
    |---|---|---|---|---|---|
    | 512² | 0.04 s | 0.05 s | 0.05 mm | 232 cells | 34.2 % |
    | 2048² | 0.74 s | 0.89 s | 0.20 mm | 927 cells | 33.9 % |
    | 4096² | 3.30 s | 3.87 s | 0.40 mm | 1847 cells | 33.9 % |

  - The lift grew about in step with the cells per side. At 16384² that suggests about 1.6 mm (an estimate, not run).
  - Routing takes about as long as the fill. If Generate runs both on the UI thread, the freeze at 4096² would be about 15 s (S11's 7.8 s plus the two times above, not timed together in the app). This bears on the freeze the user chose to leave for now.
  - Memory: the results take 24 bytes per cell, besides the fill's 18 (about 6 GiB more at 16384²), plus working memory. The temporary program (terrain, fill and routing) peaked at 0.91 GiB at 4096², which scales to about 15 GiB at 16384² (an estimate, not run).
- S18: drainage area, discharge and water ledger. 230 tests, passing in debug and release. Approved by the user; no separate results of the checks in the app were reported (the rain field in the panel, a negative value disabling Generate, Generate still working).
  - `lm::accumulate_drainage(routing, fill, rain_m_per_yr)` (`sim/drainage.hpp`, whose header comment states the rules) returns `Drainage`: upstream cell counts, drainage area in m², discharge in m³/s, the water ledger, and the outflow split into sea and other outlet cells. The step text says to accumulate area in m²; instead exact cell counts are accumulated and multiplied by dx² once, so the result does not depend on the order of additions and S20's Python can match it bit for bit.
  - `lm::Ledger` and `lm::CompensatedSum` (Neumaier), in `core/ledger.hpp`. `lm::seconds_per_year` = 31 557 600 (Julian year), in `core/units.hpp`.
  - Config `[climate] rain_m_per_yr` (>= 0; 1.0 in `configs/default.toml`). In the app, only the panel's new "Climate settings" field: nothing there computes routing or drainage yet, so snapshots saved by the app hold no area or discharge. The user chose on 2026-11-30 to leave that to S19.
  - `lmcli route <config> [--save <file.lmsnap>]` prints the ledger (m³/s, steady state) and exits with 1 if the relative residual is above 1e-12. `--save` adds the fields `drainage_area_m2` and `discharge_m3_s` (`lm::add_drainage_fields`). Receivers are not saved: they are integers, which would need snapshot format version 2.
  - Tests: ramp, symmetric cone, ledger and definitions on 384 x 320 terrain (dx not exact in binary, one closed edge), zero rain, bad input, snapshot round trip. Deliberate breakages that failed tests: roots adding to themselves, the stack walked forwards, one contributing cell's water lost, plain summation in the ledger. Dropping the last stack entry failed only the ramp and cone tests (presumably because on the test terrain it is a root with no donors; not checked).
  - Release: relative residual 0 on five grids: default settings (51.2 km) at 384², 512², 2048² and 4096², and a 384 x 320 map with the west edge closed and 1.3 m/yr. On that last map, Python found the discharge summed over base-level cells (worked out from the saved bedrock) equal to rain x map area. With plain summation, `route` fails at 512² (2.07e-12) and at 4096² (1.17e-10).
  - Times and memory (accumulation timed by a temporary program, not committed; `route` is the whole command, with terrain, fill and routing):

    | Grid (51.2 km) | Accumulation | `route` wall time | `route` peak memory |
    |---|---|---|---|
    | 512² | 0.006 s | 0.22 s | 25 MiB |
    | 2048² | 0.09 s | 3.7 s | 342 MiB |
    | 4096² | 0.37 s | 15.5 s | 1.34 GiB |

  - `Drainage` takes 20 bytes per cell (5 GiB at 16384²). Scaled from 4096², `route` would peak at about 21 GiB at 16384², and more with `--save` (estimates, not run).
  - Run in the debug app: 10 s with no input, with no sanitizer or GL debug messages.
  - Known limits: S16 and S17 snapshots have no `[climate]`, so Load keeps the panel's terrain, boundary and climate settings (and says so). Their lakes are then filled with the panel's edges, which may differ from the saved ones. `config.toml` files exported before S18 are rejected by `load_config` until `[climate]` is added by hand. The user decided on 2026-11-30 to leave old configs as they are.
- S19: river and lake display. 250 tests, passing in debug and release. Approved by the user on 2026-12-01.
  - App: `hydrology_map` computes fill, routing and drainage for Generate and Load; `MapData` keeps the receivers and `Drainage` (24 bytes per cell). Save now adds `drainage_area_m2`, `discharge_m3_s` and `lake_depth_m` (`lm::add_lake_depth_field`; `lmcli route --save` adds it too). Format stays v1.
  - 2D: "Show sea and lakes" box (sea is now marked) and an overlay combo: off, rivers (default, from 1 km2, logarithmic slider, with the matching discharge) or log drainage area (viridis, half hillshade). With water hidden, the overlay runs across lake beds, never onto sea.
  - 3D: sea and lakes at their water surfaces. This fixes S16's cut-off lakes. The user checked the lakes in 3D by eye on 2026-11-30: they look alright.
  - 3D rivers: the approved plan left rivers 2D only; the user asked for them in 3D after trying it (2026-11-30). They are drawn in `terrain.frag` as segments from each river cell's centre to its receiver's, on dry ground only, in the 3D water colour, flat lit and hazed (not the 2D size gradient). Water is unchanged. The overlay combo and threshold slider show in 3D too; log drainage area is 2D only (the panel says so). The threshold is a uniform in 3D, but the slider still rebuilds the 2D colour copy.
  - Earlier versions painted cells. Painting any cell with enough area, lakes and sea included, made lake edges blocky (about 9-36% of land pixels in lake cells repainted, six views at 512² and 2048²). Painting dry cells only gave dashed diagonals and gaps at water. On 2026-12-01 the user chose lines to receivers, one cell wide, with a minimum width on screen. The rule is RIVERS in `core/view3d.hpp`: at least 1.5 px wide up to 1.2 cells per pixel, beyond which the shape stays as at 1.2 and so narrows on screen, searching at most about 5x5 cells. `MapRenderer` uploads one more texture, a link byte per cell (R8UI). **The plan was wrong about the far fade (corrected, below) and about the cost.**
  - 2D height colours (the user's choice, 2026-12-01): with sea and lakes shown they run from sea level to the highest ground, as in 3D, because with the sea painted over, land had lost the greens. With water hidden, and in the preview images, they still run from the lowest ground, so `--check-shading`, which draws without water, compares as before. Checked offscreen at 512² and 2048², all 6 combinations of water and overlay: one cell per pixel within 0.51 of 255 of independently computed colours, 4 cells per pixel within 1.3 of a block average; with water shown, the old ramp disagrees on over 10 % of cells. `--check-shading` passes and a 12 s debug run was clean.
  - Shoreline rule changed from the approved plan: only **wet** neighbours lower a dry vertex's water level. With the planned rule (any neighbour), ground falling away beyond a rim pulled the shore inward. Two tests failed on it, and put back into a copy of the shader it gave 2,600-4,500 wrong pixels per view. Sea coasts are as in S14.
  - Probe: also lake depth (or sea/none), area, discharge and flow direction. Numbers in brackets are written as Python's `repr` does (`lm::python_float`, since `toml_float` writes 1000000 as `1e+06`); 299,953 values matched Python, after a first run found large values written in plain notation.
  - `tools/python/probe_snapshot.py <file> i j` prints a cell's saved values. It checks cell indexing and units, not the computation (S20). Flow direction is not saved.
  - `--check-shading` passes (at most 1 of 255, default config, release). The debug app ran for 12 s with no input, and again, with 3D rivers, temporarily set to start in 3D, with no sanitizer or GL debug messages.
  - Checked by a temporary program (not committed) that includes `controls.cpp`, on the Iris Xe, offscreen, release at 512², 2048² and 4096², and at 512² also with debug libraries, sanitizers and the GL debug callback (clean):
    - 2D, all 6 combinations of water and overlay: one cell per pixel within 0.51 of 255 of the intended colour; 4 cells per pixel within 1.4 of a block average, so the mipmapped copy follows each change.
    - 3D, near-vertical views at a lake and a coast, exaggeration 1 and 3, stride 1, 2 and 4: at every pixel centre inside the mesh triangles (away from their edges, and where the C++ water depth is over 1 cm), water or land as `vertex_water_depth` says, none wrong. Water pixels within 0.5 of 255.
    - At 512²: the app's Save and Load gave back the same drainage and receivers; the probe's text at a river, lake, sea, land and outlet cell matched `probe_snapshot.py` (16 numbers, none differ).
  - 3D river lines, checked on 2026-12-01 by a second temporary program (not committed), same GPU, offscreen, release, 512², 2048² and 4096² (stride 1, 2, 4):
    - Shader against `river_coverage` (a temporary shader copy that outputs coverage), at pixel centres on visible land: near-vertical views, exaggeration 1 and 3, three thresholds and a view 8x farther out, worst difference 1.6 of 255. In a 25° view (512², 2048², 4096²), 0, 1 and 0 pixels differ by more than 8 (worst 6.3, 60, 5.2); the cause was not examined. With the C++ position shifted by 0.25 cells, 435 to 30,260 pixels per view differ by more than 8. Water pixels are the same with rivers on and off; so are land pixels with no coverage, but for one in each of two views (by 1 of 255).
    - Steps with unpainted land along them (stride-1 mesh rule, 1 km2), old cell painting -> lines: dry to lake 54-60% -> 0; dry to sea 47-57% -> 0; lake to dry 19-25% -> 0; dry diagonal 100% (corner contact) -> 0.
    - Pictures (512², `out/s19-lines/`): diagonals are continuous, and the channel through a one-cell lake is joined.
    - Fitted view, 2560x1600, 3x. "Mean" is river coverage averaged over land pixels. "Swing" is the share of land pixels whose coverage changes by more than half while the view pans across one pixel in 8 steps.

      | Grid | Mean: old / lines | Swing: old / lines |
      |---|---|---|
      | 512² | 3.74 / 5.24 % | 1.62 / 1.69 % |
      | 2048² | 0.88 / 1.91 % | 0.47 / 2.17 % |
      | 4096² | 0.43 / 0.95 % | 0.04 / 1.90 % |

      The plan also multiplied the coverage by 1.2 / k beyond the cap (k cells per pixel). That was a mistake: the capped shape already narrows on screen. With the factor, mean coverage was 5.20, 1.01 and 0.25 % (swing 1.69, 0.83, 0.00 %), and rivers nearly vanished at 4096². Shown the pictures and counts, the user chose to remove it (2026-12-01). Far rivers are now thin, partly broken lines that shimmer more than the old painting did (judged from still pictures and the counts; motion not watched).
    - GPU time per 3D frame at 2560x1600, ms, rivers off / lines / old painting. The plan expected lines to be cheaper close up; mostly they are not.

      | Grid | Fitted | 5x closer | The same at 8° elevation |
      |---|---|---|---|
      | 512² | 1.2 / 4.9 / 3.1 | 2.4 / 4.3 / 4.1 | 2.1 / 4.3 / 3.8 |
      | 2048² | 3.5 / 12.2 / 6.5 | 4.0 / 12.1 / 7.6 | 3.5 / 8.4 / 5.7 |
      | 4096² | 4.6 / 15.6 / 8.1 | 5.1 / 16.7 / 9.4 | 4.7 / 11.2 / 7.2 |

      Closer still (60 mesh steps from the target): lines 3.2, 5.3, 7.0; old 3.7, 5.0, 6.3. Reading the area only for segments that could raise the coverage gave the same picture and was slower, so it was dropped.
    - Upload with the link bytes: 0.02, 0.15 and 0.64 s (the table below is from before them).
    - `--check-shading` passes (at most 1 of 255). The debug app ran 12 s in 2D, and 12 s temporarily starting in 3D, with no sanitizer or GL debug messages.
  - Times, release, the first temporary program, not in the app:

    | Grid (51.2 km) | Generate (terrain, fill, routing, drainage) | Upload | River threshold change |
    |---|---|---|---|
    | 512² | 0.22 s | 0.01 s | 1 ms |
    | 2048² | 3.7 s | 0.10 s | 3 ms |
    | 4096² | 15.4 s | 0.42 s | 22 ms |

    The window is frozen for Generate plus upload, now about 16 s at 4096² (S11: 7.8 s). No threading yet. The slider redraws while dragged.
  - Snapshots from Save and `route --save` now have five f64 fields instead of two, 2.5x the size: 10.5 MB at 512², 671 MB at 4096². At 4096², `lmcli route --save` took 18.6 s with a 1.97 GiB peak, and `lmcli info`, with the same whole-file reader as Load (S7), 4.7 s with a 1.25 GiB peak. Load reads the three water fields, then ignores them and recomputes.
  - Memory in the app was not measured. 16384² was not tried, nor the paths where the GPU cannot hold the water or drainage texture.
  - The user reported 60 FPS in the app with a 4096² map (2026-12-01; window size, build, view and river setting not recorded).
  - Not yet checked by eye in the app: rivers in 2D and 3D; for the 3D lines, a diagonal stretch close up, rivers entering a lake and the sea, a river leaving a lake, panning a fitted view at 2048² and 4096² (shimmer); the slider and combo, the log-area view, lakes and sea in 2D, a closed edge, the probe, the panel's height. Claude looked at offscreen pictures of the default map (fitted rivers and log area, 3D at 3x).
  - Known limits: in 2D, zoomed out, rivers one cell wide are averaged and fade. 3D river lines: far away they are thin, partly broken and can shimmer, and a frame with rivers takes up to 16.7 ms (tables above). Lake-to-lake and lake-to-sea steps have no segment, so where the water breaks at a diagonal step the river does too, as before: 47, 38 and 28 steps with an area of 1 km2 or more have land on them (512², 2048², 4096²), all diagonal, none along the mesh's own diagonal split. A cell at base level with enough area but no donor with enough is a river in 2D and not in 3D. If the GPU cannot hold the link texture, 3D has no rivers although the panel still shows the controls (not tried). Dragging the river slider in 3D still rebuilds the 2D colour copy (22 ms at 4096²). With a stride above 1, rivers are placed per cell but lie on the coarser mesh, so they may miss its valley floors. In 3D, water on shore triangles slopes up towards the land; beside two water levels it slopes towards the lower; with a stride above 1, water lying wholly between mesh vertices is not drawn, and a lake's surface can slope down to lower dry ground. The river threshold stays at its value across Generate and Load: where one cell is at least that large (1 km2: dx of 1000 m or more), every land cell is a river, and above the largest area there are none. In 2D, sea and shallow lakes look much alike.
- S20: independent check and timing. 254 tests, passing in debug and release. Approved by the user on 2026-12-01.
  - `tools/python/check_routing.py <file.lmsnap>`: a second version of the fill, routing and drainage in pure Python, with no priority queue and no stack (its docstring says why relaxing to a fixed point gives the same surfaces). It compares `filled_m`, `lake_depth_m`, `routing_surface_m`, `receiver_index`, `drainage_area_m2` and `discharge_m3_s` bit for bit. It was written from the header comments of `depressions.hpp`, `flow.hpp` and `drainage.hpp`, before `flow.cpp` and `test_flow.cpp` were opened to add the export (`depressions.cpp`, `drainage.cpp` and their tests had not been opened either). The internal `sim/neighbours.hpp` had been read during planning. The first run printed `OK`, and the script was not edited after it was written.
  - `lmcli route <config> --save <file> --routing` adds `filled_m`, `routing_surface_m` and `receiver_index` (`lm::add_routing_fields`, `sim/flow.hpp`), chosen by the user (2026-12-01). Format stays v1. Without `--routing`, and in the app, snapshots are as before.
  - `OK` in debug and release on both 64² maps. What they exercise:

    | Map | Sea cells | Lake cells | Below 0 m, not sea | Closed edge cells | D8 ties |
    |---|---|---|---|---|---|
    | `configs/check-64.toml` (west closed, 1.3 m/yr) | 1095 | 553 | 278 | 62 | 83 |
    | default settings at 64² | 1391 | 134 | 5 | 0 | 107 |

    `check-64.toml` has a width that makes `dx * dx` inexact: for 1057 of the counts 1..4096, `(count * dx) * dx` differs from `count * (dx * dx)`. On both maps the cells raised above the fill by epsilon are as many as the lake cells (553 and 134). Presumably neither has a dry flat; the rule for ground less than epsilon above a flat is covered by a C++ test, not by this check.
  - Deliberate breakages, reverted afterwards, each made the check fail on `check-64`: D8 ties to the highest index (83 receivers differ, the number of ties; area and discharge in 135 cells), and area as `(count * dx) * dx` (area in 282 cells, discharge in 231); and a routing flood that rises by 2 epsilon (`routing_surface_m` differs in 553 cells, as many as epsilon raises, and no other field). No breakage was aimed at the filled surface; S16's C++ test compares it with a slow version.
  - `lm::ScopedTimer` and `lm::Timing` (`core/timer.hpp`). `lmcli route` prints the time of each stage.
  - Times, release, i7-1165G7 on mains power, `powersave` governor, `lmcli route` without `--save`, default settings (51.2 km), median of 3 runs. No stage varied by more than 0.05 s between runs. Seconds:

    | Grid | Terrain | Fill | Routing | Drainage | Sum of stages | `route` wall time | Peak memory |
    |---|---|---|---|---|---|---|---|
    | 512² | 0.12 | 0.04 | 0.05 | 0.005 | 0.22 | 0.22 | 25 MiB |
    | 1024² | 0.48 | 0.17 | 0.22 | 0.022 | 0.89 | 0.90 | 89 MiB |
    | 2048² | 1.91 | 0.75 | 0.91 | 0.089 | 3.65 | 3.72 | 342 MiB |
    | 4096² | 7.66 | 3.29 | 3.87 | 0.38 | 15.20 | 15.46 | 1.34 GiB |

    Generate exceeds S11's limit of about 2 s at 2048² and 4096² (in the app, upload comes on top: S19 measured 0.10 and 0.42 s). PLAN.md's proposed once a second at 1024² for geological mode: fill, routing and drainage take 0.41 s there, before any erosion or drawing.
  - `perf` at 4096² (999 Hz, 15 568 samples, frame pointers; a throwaway `-O2 -g -fno-omit-frame-pointer` build whose stage times matched release within 0.1 s). Shares of the whole run: terrain 49.7 %, routing 24.4 %, fill 21.3 %, drainage 2.4 %, other 2.1 %.
    - Terrain is noise: `gradient_noise2` 23.3 %, `noise_lattice_hash` 18.5 % and `fbm_height_m` 6.8 % of the run, each its own samples.
    - The priority queue (samples with a heap function on the stack) is 43 % of the fill and 38 % of routing.
    - Within routing: the epsilon flood 78 %, receivers 10 %, stack 7 %, donors 2 %.
  - Nothing was optimised. Any speed-up must leave results bit for bit the same (golden hashes, tests, `check_routing.py`).
  - Not run: the Python check above 64², and the app (no app code changed).
- S21: buffer and M2 review (closes M2). Documents only; no code, shader or config changed. The user approved the model card and the M3 steps on 2026-12-01; no results of the checks in the app were reported.
  - Model card `docs/models/flow-routing.md`. The M3 steps, S22 to S28, are in `IMPLEMENTATION.md`.
  - Checks on `main` at `03cfd15`: 254 tests pass in debug and release. A fresh clone built in debug and passed them all; its only 2 warnings came from XML checks in the SDL3 build, as in S11. `check_routing.py` printed `OK` on `configs/check-64.toml` in debug and release. `--check-shading` passes (at most 1 of 255, default config, release).
  - Default map at 512²: all fields of `lmcli route --save --routing` were bit-identical in debug and release (bedrock, sediment, filled and routing surfaces, lake depth, receivers, area, discharge). The ledger's relative residual was 0 in both. Larger grids were not compared across presets.
  - D8 bias, measured by a temporary program (not committed); tables in the model card. On a cone (512² and 1024²), the 5° sectors centred on the 8 grid directions carried 21 % of the flow (even: 11 %). On the default map at 512², 83 % of lake cells flow N, E, S or W, against 56 % of dry cells. On a flat, ε adds the same rise on straight and diagonal steps, so straight ones win.
  - Not done: the S19 checks by eye that the S19 entry lists as not yet done.
- S22: time steps, uplift and the command queue. 270 tests, passing in debug and release. Approved by the user on 2026-12-01; no results of the checks in the app were reported.
  - `sim/evolution.hpp` (one step, a run, the rock ledger and its limit, `whole_steps`) and `sim/commands.hpp` (`CommandQueue`) hold the exact rules. So far a step only uplifts: bedrock rises on every cell that is not base level. Each step fills the ground to find base level.
  - `World` has a `Forcing` (uplift and rain). New config keys `[time] dt_yr` (> 0) and `[uplift] rate_m_per_yr` (>= 0; sinking ground would change base level during a run). The user chose to reject configs without them, as for every key.
  - Snapshot format version 2 adds a table of named f64 scalars, chosen by the user over uniform fields (2026-12-01). The forcing is saved as `uplift_m_per_yr` and `rain_m_per_yr`. Version 1 is still read, by C++ and `lmio.py`.
  - `lmcli run <config> [--from <file.lmsnap>] --years N --save <file.lmsnap>`. It takes no commands; only the tests and the C++ API queue them. N must be a whole number of steps. With `--from`, the snapshot's forcing wins over the config's; edges and `dt_yr` come from the config; `[map]` must match the snapshot's grid.
  - Changes from the approved plan:
    - It said a command is due once the step's start is "at or past" its time minus half a step, and also that a tie goes to the later boundary. These conflict. The rule is strict (`c - t < 0.5 * dt`), so a tie goes later.
    - Its drift case, 1000 yr in steps of 0.1 yr, does not drift: 0.1 yr is a whole number of seconds. The tests use steps of 0.001 yr (31557.6 s).
    - `whole_steps` also caps its tolerance at 0.001 of a step.
    - The ledger's limit has a second part, for rounding while evaluating the ledger. Both parts are worst-case bounds derived in `evolution.hpp`, not tuned.
  - Ledger, release, |residual| / limit:

    | Run | Ratio |
    |---|---|
    | Default map (512²), 100 steps | 0.0078 |
    | The same, 1000 steps | 0.0009 |
    | 512², 1000 steps of 700 yr at 0.00033 m/yr (rise not exact in binary) | 0.20 |
    | Test: flat 64², 1000 steps, every cell rounding alike | 0.63 |

    A cell missing its uplift in each step left a residual of 2e5 m³ in 20 steps on the default map, against a limit of 8e-4 m³.
  - On the default map, 100 000 yr in one run and as two runs of 50 000 yr gave byte-identical files. A separate NumPy calculation (base level from its definition, then 100 additions of the rise; not committed) matched that run's bedrock bit for bit.
  - `check_routing.py` printed `OK` on version 2 snapshots of `check-64.toml` from debug and release, and on a version 1 file saved before the change, whose eight fields are byte-identical to the new file's.
  - Breakages made on purpose and reverted: command ties going earlier, commands waiting for their exact time, one cell missing its uplift, and the saved forcing ignored each failed tests. Dropping the per-cell part of the ledger's limit passed them all until the flat-ground test was added.
  - Time, release, 512², 100 steps: fill 4.0 s, uplift 0.18 s.
  - The app shows `dt_yr` and `rate_m_per_yr` but has no time controls (S25). Claude ran the debug app for 12 s with no input (no sanitizer or GL debug messages), and `--check-shading` passed. Save and Load were not exercised in the app.
  - Known limits:
    - Snapshots from before S22 have no forcing, and their stored configs no longer parse. `lmcli run --from` takes the forcing from the run config and cannot compare edges. The app takes the panel's edges, rain and uplift, so the water can differ from what was saved. Both say so.
    - After `lmcli run --from`, the saved config text is the run's config. Its `[terrain]`, `[climate]` and `[uplift]` need not describe the world, and the app's panel shows them after Load; the water uses the saved rain.
    - `check_routing.py` takes rain from the config text. That is right for `lmcli route` snapshots; if a run ever saves routing fields, it must read the scalar.

- S23: implicit stream power, n = 1. 281 tests, passing in debug and release. Approved by the user on 2026-12-02; the hillshade and rivers of an eroded map were not yet looked at by eye (`out/s23/rel.lmsnap`, not committed), and no results of the checks in the app were reported.
  - `erode_stream_power` and the step's exact rules are in `sim/evolution.hpp`: Braun & Willett's solver along the routing stack, `z = (z_up + F*b) / (1 + F)` with `F = k_dt * A^m / d`, then clamped to `[b, z_up]` in that order. Base-level cells and lake cells do not erode. The base `b` of a cell is its receiver's water surface at the start of the step if that is base level or lake, else the receiver's new height. Slopes never come from the routing surface.
  - New config `[erosion]` with `k` (>= 0, m^(1-2m)/yr) and `m` (0..2), required in every config (older ones are rejected, as the user chose). Both configs have `k = 1e-5`, `m = 0.5`. K and m are not saved in snapshots: `lmcli run --from` takes them from the run config, like `dt_yr` and the edges. The app's panel has the two inputs but the app does not step yet.
  - `advance` and `run` take an `ErosionConfig`. All refusals come before any height changes: `k` and `m` range, `k_dt` finite, `F * (largest |height|)` finite at the largest drainage area, and sediment all 0 while erosion runs. With `k_dt == 0` a step does no routing or drainage and refuses what S22's step refused.
  - The rock ledger now has outputs (erosion). The limit gains `half_spacing(z_up - z)` per eroded cell and `|outputs|` in the evaluation part.
  - Changes from the approved plan:
    - The draft header said uplift and erosion never change which cells are base level. That holds within a step only: a cell eroded to exactly sea level (rounding, or a very large F) is sea from the next step on.
    - The sediment check applies only while erosion runs.
  - Checks:
    - A test pins the bedrock hash of a few uplift-only steps on random terrain, taken from S22's code before any change: `k = 0` reproduces it bit for bit (debug and release).
    - Default map (512²), 100 000 yr in 100 steps, release: 16 878 566 cell-steps eroded, 0 clamped; erosion removed 5.36e10 m³ against 1.72e11 m³ of uplift; ledger residual 2.3e-5 m³ against a limit of 3.75e-3 (ratio 0.0061).
    - The same run in two halves with `--from`: byte-identical file. The same run in debug: byte-identical file (4 min 22 s).
    - `check_routing.py` printed `OK` on `configs/check-64.toml`.
    - Time per stage, release, 512², 100 steps: fill 4.15 s, routing 5.58 s, drainage 0.54 s, uplift 0.17 s, erosion 1.16 s. So one step with erosion takes about 0.1 s at 512².
    - Breakages made on purpose and reverted: one cell's erosion left out of the ledger (the ledger tests fail), lake cells eroding (the lake tests fail), the base taken from the routing surface (nine tests fail).
    - The debug app ran 12 s with no input and no sanitizer or GL messages; the panel was not looked at.
  - Not tested: the lag case where a river mouth is left below a lake level raised by uplift. At n = 1 with one K it could not be built: the spill has at least the mouth's F, so the mouth ends at or above the spill. The case where the lake level drops is tested by hand over two steps.
  - Known limits: lake cells never erode, so under uplift a lake whose spill erodes faster than uplift raises it disappears (the lake bed rises, the spill does not). K and m are the same everywhere. n is fixed at 1 until S24.

- S24: analytic checks, then n ≠ 1. 293 tests, passing in debug and release. Approved by the user on 2026-12-03; no separate results of the checks in the app (the `n` field in the panel, Generate) were reported.
  - **Knickpoint** (`tests/test_evolution.cpp`): a straight channel of 3 rows, m = 1, a made-up area, steady start, outlet lowered by 10 m. The step is linear in the deficit e = background − z, so the cut length dx·Σe/Δ grows by exactly F·dx = k·A^m·dt per step less F·dx·e_last/Δ, the little the implicit step carries to the end of the channel (the plan left that term out; the test asserts e_last/Δ < 1e-3 at every step). The test asserts it to 1e-9·dx per step for dx in {100, 37.5} and F in {0.25, 1, 4}. Halving dx and dt together (F = 0.5, 4 levels): the L1 error shrinks at order 0.49–0.50 (a step is smeared with a width that grows like √dx) and the half-height offset at order 1.00–1.02 (about 0.17 cells at every level). The test asserts only that both shrink, by at least 1.2× and 1.5× per halving.
  - **Steady state** (`run_to_steady`, `check_steady`): `advance` on a 32 × 24 map (200 m cells, seed 7, closed west edge, sea and lakes) until receivers are the same in two steps and no cell moves by more than 4 half-spacings, then `k·A^m·((z−b)/d)^n = U` for each of the 431 eroding cells on the last routing, within a rounding allowance. The allowance is (8u + 4u(1+F))·max(|z|,|b|)/(F·(z−b)) times n, from F(z−b) = U·dt + (z_old − z_new) + e(1+F). A first allowance of a fixed multiple of u failed for the smaller step, because rounding at a fixed point is amplified by (1+F)/F. Worst deviation over allowance, and steps to settle:

    | k | m | n | dt (yr) | Steps | Worst ratio |
    |---|---|---|---|---|---|
    | 1e-4 | 0.5 | 1 | 10000 | 98 | 0.45 |
    | 1e-4 | 0.5 | 1 | 4000 | 188 | 0.38 |
    | 1e-6 | 1 | 1 | 10000 | 58 | 0.62 |
    | 1e-4 | 0.5 | 2 | 10000 | 166 | 2e-4 |
    | 1e-4 | 0.5 | 0.5 | 10000 | 25 | 3e-4 |
    | 1e-3 | 0.4 | 1.5 | 10000 | 108 | 2e-4 |

    The test reports the receiver changes of every 10th step: they were a few to a dozen early on and 0 from about step 60 on (one change at step 51 at n = 2), and all six cases settled. For n ≠ 1 the allowance adds the Newton stopping term, which dominates, so those ratios are small: the real error is far below it. The two surfaces from the two dt values are not compared.
  - **Python one-step check** `tools/python/check_step.py BEFORE AFTER` (BEFORE from `lmcli route <config> --save --routing`, AFTER from `lmcli run <config> --from BEFORE --years <one step> --save`). It reuses the fill, routing and drainage functions of `check_routing.py`, takes the step length as the difference of the two times, forcing from AFTER's scalars, and erodes in ascending order of the routing surface (no stack). `OK` in debug and release on `configs/check-64.toml` at n = 1, 2 and 0.5, on variants with k up to 3e-2 and dt up to 20000 yr (F up to 2e4) and on n = 3.5 and 4. The C++ and Python counts of bisected cells and Newton iterations agreed where compared (n = 0.5: 4 bisected cells, 8471 iterations; n = 2: 6996; n = 3.5: 4838); with n = 0.5 and k = 1e-2, all 2348 cells bisect and the heights still match bit for bit.
    - **Independence is limited.** `evolution.cpp` had been read in this session before the script was written, and the SLOPE EXPONENT text in `evolution.hpp` and the Python were written by the same session, so the script checks that the header and the code say the same thing, not the header's soundness. The Newton algorithm itself is checked by the tests (hand case, sweep, agreement with the direct formula, steady relation).
    - On this map one step never has a cell with `z_up <= b` or a clamp (both counts 0, at every strength tried), so those rules are covered only by the C++ tests.
    - Breakages made on purpose in the C++ and reverted, each making it fail: d = dx on diagonals (1331 cells differ), the receiver's area (2348), b from the routing surface (1861), the stack walked backwards (1861); and in the Newton path: tolerance 1e-6 (985), pow(d, n) replaced by d (2348), the bracket update swapped (2348), the derivative without n (2271), the bracket test before the stopping test (331). Among the C++ tests, a 1 % error in F failed all three analytic tests, and d = dx on diagonals failed only the steady-state test (a straight channel has no diagonals).
  - **n ≠ 1** (rules in `sim/evolution.hpp`, SLOPE EXPONENT): x + G·xⁿ = x_up with G = k_dt·A^m / d^n, solved by Newton inside a bracket [0, x_up]. n = 1 keeps the direct formula, and the default map's 100 000 yr run at n = 1 is bit for bit what S23 gave (bedrock compared against `out/s23/rel.lmsnap`, 16 878 566 cell-steps eroded, ledger ratio 0.0061); a test pins the bedrock hash `51cc1f5029ebd590` of six steps from S23's code, taken before the solver was changed. Reports now count bisected and not converged cells and iterations; `lmcli run` prints them for n ≠ 1.
  - New required config key `[erosion] n`, 0.5 to 4 (the user chose the range); `ErosionConfig::n` starts at 0 so that one built in code without it is refused. Older configs are rejected, as before. The app's panel has an `n` input. **The unit of K does not depend on n** (S has no unit), against what the approved plan said; the comments say so.
  - Changes from the approved plan and what the checks found:
    - `check_step.py` takes the uplift and rain from AFTER's saved forcing, not BEFORE's (the plan said BEFORE's), because `lmcli route` snapshots carry the same scalars and no command ran, so they are equal; BEFORE's time must be exactly 0.
    - The first version tested the bracket before the stopping test. Near convergence rounding can make `next == x`, which is not inside the open bracket, so the cell was thrown back to the middle of a wide bracket and ended on a bisection, with an error of order the tolerance. In the steady-state test at n = 1.5 about 33 cells then kept moving by 100–6000 half-spacings in a cycle and it never settled in 800 steps. The stopping test now comes first (written in the header). The case settles in 108 steps.
    - The sweep (6 exponents, 4 values of x_up from 1e-10 to 1e3, 9 values of G from 1e-12 to 1e12) found a cell that needed 118 iterations (n = 0.5, x_up = 1e-10, G = 1e12, root about 1e-44, reached by halving). The cap went from 100 to 200. Any cell hitting the cap is counted and keeps its last x, which is inside the bracket; none did in any test or run here.
  - Checks:
    - Default map (512²), 100 000 yr in 100 steps, release: at n = 2 with k = 1e-4, 16 473 260 cell-steps eroded, 56 100 338 Newton iterations (3.4 per cell), none bisected or unconverged, ledger ratio 0.0021; erosion stage 5.4 s against 1.2 s at n = 1. The hillshade and rivers of these maps were not looked at (`out/s24/def.lmsnap`, `def2.lmsnap`, not committed).
    - `check_routing.py` printed `OK` on `check-64` in debug and release. `--check-shading` passes (at most 1 of 255). The debug app ran 14 s with no input and no sanitizer or GL messages; the panel and the new field were not looked at.
  - Not tested: Save and Load in the app with the new key. The behaviour of the lag case at n ≠ 1 (see S23).
  - Known limits: `lmcli run` takes K, m and n from the run's config, not from the snapshot. Configs exported before S24 are rejected until `n = 1.0` is added by hand. Newton makes the erosion stage about 4× slower at n = 2. For n < 1 the first Newton step overshoots below zero when G is large and the cell then bisects: 4 of 2348 cells at n = 0.5 with k = 1e-5, all 2348 with k = 1e-2 (check-64, one step); the rest is fast. The knickpoint test has no diagonal steps and the Python check no step with a clamp.
- Stricter checks (between S24 and S25, approved 2026-12-03): the debug preset turns warnings into errors (`LM_WERROR`), and `ctest` runs `check_routing.py` and `check_step.py` on `check-64` (n = 1, 2, 0.5). 301 tests pass in debug; in release only the 8 Python tests were run. `main()` in `check_step.py` (144 lines) is left for S28.

- S25: geological mode in the app. 309 tests, passing in debug, release and under ThreadSanitizer. Approved by the user on 2026-12-03 after their checks in the app ("all good"; no results per item).
  - **What it does:** a "Run" section (Play, Pause, Step, steps per second, simulated time on screen, "Apply uplift", "Apply rain") and a `--play` option. Stepping, Generate and Load run on a worker thread, `lm::SimThread` in the new library `lm_session` (no SDL or GL; rules in `session/sim_thread.hpp`). `MapData`, `generate_map` and the CPU half of Load moved there. New preset `tsan`.
  - **Decided** (2026-12-03): `dt_yr` and k, m, n are read at Play or Step and locked while playing; uplift and rain go through the command queue; Save during a run writes the run's config text (`lm::run_config`).
  - **Changed from the approved plan:** no accept/reject exchange for new maps; the app hands a new world to the worker (`adopt`) only once it is on screen.
  - **Done when:**
    1. A run through the handover is `lmcli run` bit for bit (test "sim thread: a run through the handover is lmcli run bit for bit").
    2. `ctest --preset tsan` is clean. The app run under TSan reports two findings inside system libraries (Mesa's shader thread, libdbus).
    3. Default map at 1024², release, `--play`: 48 pictures, mean 0.800 s apart, longest 0.871 s (step 0.426, copy 0.003, water 0.370, upload 0.036).
    4. The window during a 4096² Generate: checked by the user.
  - At 4096² while playing: a picture about every 17.9 s (step 9.26, water 8.22, copy 0.23, upload 0.79), peak RSS 3.05 GB, quit about 5 s (measured before the last small cleanup).
  - **GCC 13 ThreadSanitizer** aborts on this kernel ("unexpected memory mapping"), so the preset runs executables under `setarch --addr-no-randomize`.
  - **Reviews:** `/code-review high` found 9 things and 7 were fixed (among them: Save could overwrite a file while it was loading; a refused step replaced the map's config record). `/simplify` removed duplicated helpers, a command queue, a flag and a second rain value. A rounding correction added in `lm_io` during it could never trigger ((dx·nx)/nx == dx) and was reverted.
  - **Sea level fault, found by the user:** during a run the sea seemed to drop. The sea and sea bed did not move (default map, 500 000 yr: 88 721 sea cells before and after); the 3D camera re-seated its target on the ground every frame (older code, exposed by stepping), so it rose with the land: the map-centre ground went from 362 to 581 m, and the target in the app from 366 to 518 m in 60 s. The target's height is now kept in `ViewState` and set only on fit, pan and a new map; in the app it then stayed at 362.1 m.
    - Its review (`/code-review high`) found that right-dragging against the map edge still re-seated the target; fixed (seated only if the target moved). The three other findings are in STATUS's Known limits (camera under rising ground, the jump at the first pan) or left (no test of the app's seating). `/simplify` made three small changes. These came after the user's checks.
  - **Why the mountains rise while the coast stays** (the user's question): uniform uplift against a fixed sea is as designed; eroded rock leaves the model, so no coast can grow. Heights on the default map settle after about 500 000 yr (out to 3 Myr: highest land about 950 to 980 m, mean about 340 to 350 m). This led to research on deltas and a plan for after M3 (STATUS, Open questions).
  - Lakes: the default map's 15 252 lake cells at the start were all gone at 500 000 yr (see S23's known limit).
  - Size: `run()` in `main.cpp` went from 206 to 217 lines; no other new or lengthened function is over 60 lines and no source file over 600.
  - Not tested: memory during a Generate on the worker at 4096²; anything at 16384². The app's own code (seating, panel) has no tests.

- Settings help (between S25 and S26, approved 2026-12-04). 313 tests in debug; release and ThreadSanitizer were not run.
  - **What it does:** a (?) beside every config key, view control and run setting, and a Help window (F1) with search. The entries are a table in `src/io/settings_help.cpp`, with each key's allowed range as data.
  - **Tests:** the table covers every config key; its ranges match what `parse_config` accepts.
  - **Decided** (2026-12-04): the ranges stay stated in both `parse_config` and the help table, guarded by the test.
  - **Process:** CLAUDE.md now asks for `/code-review medium` (`high` for buffer and numerics steps) without a separate hand read, and for `/simplify` only in a buffer step or above 500 changed lines.
  - **Reviews:** `/code-review medium` found no important bugs; 5 nits fixed, 1 older layout issue left in Open questions. `/simplify`: one change; F1's place and overlapping Conventions left for S28.
  - Size: `run()` in `main.cpp` stays 217 lines; no new function over 60 lines and no changed source file over 600.
  - Not tried in the app: see STATUS, Not yet checked.


- S26: hillslope diffusion. 331 tests, passing in debug, release and under ThreadSanitizer. Approved by the user on 2026-12-04.
  - **What it does:** linear diffusion after erosion in every step, on `bedrock`; config `[hillslope] diffusivity_m2_per_yr` (0.01 in both configs; 0 switches it off, bit for bit), a panel row and a help entry. Rules in `sim/diffusion.hpp`.
  - **Decided** (2026-12-04): lake cells are fixed like base level, and creep into a lake or the sea leaves the system. The user asked first how it works in real life.
  - **Method:** explicit 4-neighbour fluxes, Jacobi, substeps = ceil(4 D dt / dx^2), more than 1000 refused. At cells of 25 to 200 m and realistic D and dt the count is 1 to 7, so no implicit solver. The ledger takes flux from fixed cells as input and into them as output, with a derived rounding term.
  - **D values:** about 0.001 to 0.01 m^2/yr on temperate soil-covered slopes, from MIT OCW 12.163 notes (secondary; primary studies not checked).
  - **Done when:** default map, 100 000 yr: in 172 472 000 000 m^3 uplift and 92 188 diffusion, out 51 670 382 497 erosion and 188 454 688 diffusion; residual 3.05e-05 against a limit of 0.00711. Diffusion stage 0.87 s for 100 steps before `half_spacing` was made faster; after it, 0.037 s for 10 steps.
  - **Second definition:** `check_step.py` matches bit for bit at n = 1, 2, 0.5 and in a new `ctest` case at D = 500 (4 substeps).
  - **Surprising:** rock also enters from fixed cells: dry outlet cells above their neighbours, and a water surface above a shore cell that erosion cut below it within the step.
  - **Reviews:** `/code-review high` found a half-done step if diffusion's allocation failed (fixed) and 5 nits (4 fixed; older snapshots losing their stored config is as with earlier new tables). `/simplify`, run afterwards: `DepressionFill::holds_level` now holds erosion's and diffusion's fixed-cell rule, shared test helpers (`tests/test_worlds.hpp`), `half_spacing` by `bit_cast` (tested against `nextafter`); the rest is in STATUS's Open questions.
  - Older configs are rejected until `[hillslope]` is added; snapshots from S23 to S25 load their world, but not their stored settings.
  - Size: `advance()` about 147 lines, `cmd_run` 84, `diffuse_hillslope` 63, `main()` in `check_step.py` 163; no non-test source file over 600.
  - Not tried: the app's new row by eye; the hillshade of `out/s26/def.lmsnap`; anything at 16384².
- S27: time-step and resolution study. 333 tests, passing in debug and release. Approved by the user on 2026-12-04.
  - **What it made:** `tools/python/study_stream_power.py`, `docs/studies/s27-timestep-resolution.md` (method, findings, tables), the model card `docs/models/stream-power.md` (diffusion included) and `lmcli run ... --routing`, which saves the water fields of the saved ground with the world's rain. `check_routing.py` now takes the rain from the snapshot's scalar, and from the config text only in a file without one. A new `ctest` case checks a run's routing with a rain its config text does not hold (the script from `main` fails on it).
  - **Cases** (chosen by the user): default rates, 1 Myr; dt 100 to 10000 yr at 256² and 512², 1000 and 10000 yr at 1024². About 55 min in release.
  - **Time step:** at 1 Myr, within about 1 % of dt = 100 yr up to 5000 yr at 200 m and 2000 yr at 100 m. 10000 yr at 100 m: mean height +9 %, p95 +23 %. At 50 m, 10000 against 1000 yr: mean +20 %. All runs were stable.
  - **Cell size: not converged.** At dt = 1000 yr: mean dry height 305, 393, 558 m (the last not steady) and channel S*sqrt(A) 106, 121, 165 m at 200, 100, 50 m. theta stays about 0.5.
  - **Added beyond the plan:** the same three sizes without creep. S*sqrt(A) is then 100.0, 99.9, 100.0 m, so creep makes the steepness depend on cell size; height still grows (mean 295, 346, 399 m). That steep one-cell walls feed the channels is an explanation, not measured.
  - **Reviews:** `/code-review medium`, 8 findings, all addressed (the 256² start's missing octave is documented, not removed). `/simplify`: one config-variant helper in `tests/CMakeLists.txt`, simpler `--routing` argument handling, and a water-ledger failure in `run --routing` now saves the run and then exits 1. These edits were not re-reviewed.
  - Size: `apps/lmcli/main.cpp` 601 lines, `cmd_run` 87, `run()` 69, `main()` in `check_routing.py` 88.
  - Not tried: steps below 1000 yr at 1024²; other seeds, rates, exponents, diffusivities or boundaries; ThreadSanitizer (nothing in the app or session code changed).
- S28: buffer and M3 review. 335 tests, passing in debug, release, under ThreadSanitizer and in a fresh clone. Approved by the user on 2026-12-04. Closes M3 (tag `m3`).
  - **Refactors, behaviour unchanged** (user: all four): `advance()` split into prepare and apply; `lmcli run` moved to `run_command.cpp` with shared helpers in `report.cpp`; the app's `run()` split, with new `app_window` and `view_input` files; `check_step.py`'s `main()` split. Saved `lmcli` outputs from before matched, and so did `check_step.py`'s.
  - **Small changes:** one drag rule for both views, one number parser in `lmcli`, F1 handled with the other keys, the 3D overlay combo on its own row, `lm::run`'s refused step documented (user: document only), a changed `SEGMENT_YR` now reruns the study's cases.
  - **New test** `tests/test_shader_copies.cpp`: the colour ramp, river constants and direction codes in the shaders against the C++. Deliberately broken shaders failed it.
  - **Milestone review:** M3's checks met (S24 tests and `check_step.py`, S27 study and model card; ledger residual at most 0.064 of its limit in the reference runs). Default settings at 1024², `--play`: 65 pictures, mean 0.901 s apart, longest 0.968 s (step 0.483, copy 0.003, water 0.414, upload 0.038). `--check-shading` OK (at most 1 of 255).
  - **M4:** steps S29 to S37 drafted. Decided: sediment reaching a map-edge outlet leaves the map; uplift will come from a map that fades offshore. The user first chose uplift everywhere, and changed it after a measurement: by uplift alone the default map's sea inside the edges goes from a third of the map to 20 % in 100 kyr, 2 % in 500 kyr and none by 1 Myr.
  - **Reviews:** `/code-review high`, 5 findings, all fixed. `/simplify`: applied in part; skipped as minor or older than the step: `check_step.py`'s `Refusal` class and shared counters, `sdl_failure`'s return value, an ImGui guard, code shared between the Python checks or the test file readers, doubled balance calls, river constants as uniforms.
  - Size: no new or lengthened function over 60 lines, no source file over 600; older long ones are listed with reasons in `STATUS.md`.
  - Not checked: the app's keys and mouse by eye after the split (approved without results reported); anything at 16384²; the research claims behind M4.
- Speed step (between S28 and S29), asked for by the user on 2026-12-04: make generating and running terrain as fast as possible. 346 tests, passing in debug, release and under ThreadSanitizer. Approved by the user on 2026-12-05.
  - **Decided** (user): results stay bit for bit, so no GPU simulation (the Iris Xe has no float64); that decision stays at G1.
  - **What changed:** a thread pool (`core/parallel`); terrain rows, receivers and the upload's texel arrays on threads; the fill's flood beside the routing (`fill_and_route`, `ground_water`); a radix heap in both floods in place of a binary heap, and a plain list for cells inside a depression; no edge tests for inner cells; the terrain's per-cell checks and sums taken out of the loop; the app's worker computes the water once per ground and hands it to the next step; release at `-O3` (link-time optimisation gained nothing; with `-O3` it made routing slower).
  - **Deviation from the plan:** a radix heap where a 4-ary heap was planned. It keeps the (level, index) order by sorting the cells of each level; a test compares it with `std::priority_queue`. The hillshade and colour preview were not threaded: only Export uses them.
  - **Times** (release, i7-1165G7, `main` at 733f2ff against this step). `lmcli route`: 0.22, 0.91, 3.70, 15.42 s before at 512² to 4096², 0.07, 0.27, 1.10, 4.85 s after. 10-step `lmcli run`: 1.32, 5.40, 22.55, 97.52 s before, 0.64, 2.47, 10.76, 48.83 s after. App `--play`, mean time between pictures: 0.215, 0.876, 3.81, 17.25 s before, 0.061, 0.251, 1.18, 5.67 s after. All on mains power, both builds back to back.
  - **Memory:** app at 4096², peak 2.9 GiB on `main`. Keeping the water and copying it into the picture raised that to 3.8 GiB; the user then asked for less memory, and after the addition below it is 3.0 GiB. `lmcli` unchanged.
  - **Addition** (user, after the first review of the step): the picture and the worker share one water, which is never changed (`MapData::water`), and its routing surface and donors are freed. `advance` and `run` only borrow it, so a refused step now leaves it for the next. In a 2-minute `--play` at 4096² on battery: peak 2.99 GiB, a picture every 5.15 s (not comparable with the mains figures above). Outputs still match `main`; `--play` under ThreadSanitizer shows only the two known findings. `/code-review high` on the addition: no important findings, 3 minor, all fixed. `/simplify` not run on it (under 500 lines). Left for later: see `STATUS.md`.
  - **Bit for bit:** saved snapshots, ledgers, error texts and one-step records from `main` match; the only difference is that the "time per stage" line now says fill and routing run side by side. `check_routing.py` and `check_step.py` pass. New tests: results with 1, 2, 3 and 8 threads, the flood queue's order, routing on terraced ground against a plain queue, kept water not used for other edges or an adopted world.
  - **App runs:** `--play` in debug without sanitizer reports; under ThreadSanitizer only the two findings in system libraries known since S25 (Mesa's shader thread, libdbus).
  - **Reviews:** `/code-review high`, 7 findings, all addressed (memory: partly, see `STATUS.md`). `/simplify`: one seeding rule for both floods, one `same_grid`, the step keeps only what it uses, unused code removed; skipped as larger or minor: sharing the picture's water instead of copying it, trimming the kept water, passing `GroundWater` to `show_water`, further serial passes of a few tens of ms at 4096². The `/simplify` edits (the step's reuse of water, `seed_flood`, `fill_and_route`'s timings, `same_grid` in `core/field2d.hpp`) were not re-reviewed; outputs matched and the tests passed after them.
  - Size: `MapRenderer::upload` 80 to 89 lines (the two range scans side by side); straight-line, left for a buffer step. No non-test source file over 600.
  - Not checked: the app by hand (Generate, Play, Load; responsiveness at 4096²; approved without results reported); anything at 16384²; other machines or compilers.
- M4's steps (S29 to S37, drafted in S28) approved by the user on 2026-12-05. Added at their request: S36 also compares statistics of our maps with a real elevation model.
- README (2026-12-05, at the user's request, while S29 was in progress in another session): `README.md` (what it does, pictures, features, install, usage, limits, roadmap), and CLAUDE.md check 8: every new feature or user-visible change updates the README in the same step.
  - Pictures: the default map, as generated and after 500 kyr, drawn by the app's own rendering code from a temporary script that is not in git; `docs/images/README.md` has the settings.
  - Checked: debug build and `ctest`, 346/346 at `cb0c848` (only documents and pictures changed); a fresh clone built in release and ran `lmcli generate`, `run`, `run --from`, `info`, the snapshot plot and `--check-shading`. `/code-review medium`: 9 findings, all addressed. `/simplify` not run (under 500 lines).
  - Not checked: making the venv and the debug preset in a clean clone; the page as GitHub renders it; other machines.
  - The two sessions shared one checkout, so the work was finished in a separate git worktree.
- S29: river deposition and two layers. 367 tests, passing in debug and under ThreadSanitizer. Approved by the user on 2026-12-05.
  - **What it made:** the deposition term of Yuan et al. (2019) in the implicit stream-power solve (`[erosion] g`, 0 to 10, 0 in every config), now in `src/sim/erosion.hpp` and `.cpp`; erosion and creep take sediment first, then bedrock, and what they put down is sediment; only uplift raises bedrock; the rock ledger counts both layers, with what rivers deliver summed from the final heights; `check_step.py` has its own version.
  - **Decided** (user): `Q` includes the cell's own erosion, a departure from the paper's grid form (`erosion.hpp` says why). Added by Claude: a floor of 16 floating-point spacings on the tolerance, and a limit of 100 passes.
  - **Tolerance, changed twice in review** (user): the spec's `1e-3·U·dt` refused `U` = 1e-9 on `check-64` at `g` = 3 where `U` = 0 converged, so the reference became the larger of `U·dt` and the first pass's largest change. Claude first called its effect last-digit changes, which was wrong: a 300 kyr run of the default map at 512², `g` = 0.1, then differed from a 1e-8 build by up to 22 m, 30 cells over 1 m (0.7 m and none before). The factor became 1e-4: 0.75 m and none.
  - **`g` = 0:** without creep, M3's pinned hashes bit for bit. With creep, its change is now added to sediment, so the ground differs from M3 by the rounding of that sum (a test holds it below 1e-9 m after 6 steps).
  - **Passes and times** (release, mains power, default map at 512², 300 steps): erosion 12, 46, 96 and 120 ms a step at `g` = 0, 0.1, 1 and 2, with 1, 4.1, 8.9 and 11.2 passes on average (at most 1, 5, 9, 12). At 4096²: 0.8 s at `g` = 0, 9.5 s at `g` = 1 (13 passes). Against `main` at `g` = 0 (on battery): `lmcli run` 20.1 s against 17.7 for 300 steps at 512², 28.0 against 25.6 for 5 at 4096², peak 1.71 against 1.44 GiB.
  - **Second definitions:** `check_step.py` bit for bit in `ctest` (also `g` = 1 and 2, and from ground with sediment), and by hand at `g` = 1 with 4 creep substeps.
  - **Reviews:** `/code-review high`, 10 findings: fixed or documented, or left as following existing patterns or listed as open (a late pass-limit failure in `lmcli run` saves nothing). `/simplify`: applied in part, the rest in `STATUS.md`. A second `/code-review high`, since the tolerance rule came after the first: 7 findings, 6 fixed (among them refusal tests that had left `n` = 0, so that negative sediment with erosion alone was never tested), 1 documented (a shallow pit a negative flux could leave). `/simplify` was not run on the later changes. The study script's new refusal of `g` != 0 was not run.
  - Size: `settings_section` 61 lines, `run` 61, `diffuse_hillslope` 63 (as before). No non-test source file over 600.
  - Not checked: the app by eye (the `g` row and its help; Save, Load and Export of a world with sediment; approved without results reported); a negative flux (none occurred); anything at 16384².
- Check-up (between S29 and S30): "Not yet checked" emptied; no code changed. Approved by the user on 2026-12-06.
  - **App, by hand (user):** 16 items, all ok: Generate at 4096² and Play at 1024² responsive; right-drag at the edge during a run; the all-closed message ("at least one boundary must be open"); loading an older snapshot; rivers, water, overlays, closed edge, probe, hillshade; V, F12, Home, drags, wheel; rain and S22 to S24 rows; tooltips, F1 and the Help window; Hillslope and `g` rows; Save, Load and Export of a world with sediment. Nothing broken. The S27 slope-area plot was skipped by choice.
  - **16384², `lmcli`, release:** Generate with `--save` 2:49, 14.7 GB peak, 4.3 GB snapshot; load and one 1000 yr step 2:29, 26.4 GB peak (of 31 GB, no swap), ledger residual 6e-05 m3 (0.1 % of its limit).
  - **Step size, 1024², 200 kyr, default map:** dt = 1000 yr 50 s, dt = 250 yr 200 s; mean height 80.62 vs 80.73 m, rms difference 2.0 m (spread about 290 m), at most 168 m at a few cells; both ledgers close.
  - **`check_step.py`:** five hand runs on `check-64` (k up to 3e-2, n = 0.5, 1, 2, g up to 2, uplift up to 0.02 m/yr, one step after 30) matched bit for bit; none reached a clamp or `h_dep <= b`.
  - **Moved to Known limits:** the lag case (never built), the clamp branches, the diffusion-input share and negative flux (no counters), 16384² and its memory, the GPU-fallback paths, the slope-area plot. No code, test, README or config change.
- S30: lakes fill. 383 tests, passing in debug. Approved by the user on 2026-12-06.
  - **What it made:** `src/sim/lakes.hpp/.cpp`. Lake cells with the same exit are a group; a group keeps what rivers bring it (capture inside FLUX, at the exit, dry donors first) and what creep gives it (tallied in diffusion), up to its room, and every cell rises by the same fraction (a full group is raised to bedrock + sediment >= top, bit for bit). The excess creep leaves, counted in `diffusion_out_m3`. Diffusion-only steps now route, to find exits. New timing stage \"lakes\"; `lmcli run` prints a lakes line.
  - **Decided** (user): lakes fill at every g, g = 0 included, so maps with lakes no longer match M3; the S23 pin was made again on a lake-free start (same hash on `main` and the branch, 6 steps), with a separate pin for the lake map (`0x4a6702f3c7db13c7`). The flat-bed river switching is left for S31.
  - **Second definition:** `check_step.py` mirrors groups, capture, creep and filling; bit for bit in `ctest` (n = 1, 2, 0.5, substeps, g = 1, 2, sediment, a lake-fill case on seed 1 and a base-level-exit case on seed 3) and by hand on 11 more seeds.
  - **Study** (`docs/studies/s30-lakes.md`, default map, 300 kyr): `main` keeps 145 lakes and 3.1e8 m3 of water at 50 kyr; the branch 435 small lakes and 2.4e5 m3, with 1.0e9 m3 of sediment (1.9e7 on `main`); neither has a lake at 300 kyr.
  - **Found after the review, from the user's saved world:** the old bed of a filled lake is a flat in which creep and uplift leave pits that the next fill fills again, so lakes blink on and off and the flow direction of a former lake cell changed in 3.8 of 6 steps (0.05 elsewhere). The views now draw no lake shallower than 0.5 m (a first fix, holding a vanished lake one step, did not help); the routing is unchanged. In Known limits.
  - **Reviews:** `/code-review high`, 5 findings (stale help text for `g`, a stale model-card line, the precision of the new line, the study doc, a full lake possibly one rounding below its exit under uplift: nudged and mirrored in Python; one pre-existing: creep from a lake surface counts as input). `/simplify`: top stored once per cell and a named nudge constant; the structural findings are in Open questions.
  - Size: `fill_lakes` 77 and `find_lake_groups` 66 lines (one rule each). No non-test source file over 600.
  - Not checked: the app on the new drawing beyond the user's run (flicker gone, river switching seen); `g` above 0 over a long run; the tsan preset (no `parallel_for` caller changed); anything at 4096² or more.

- App smoke run (between S30 and S31): `landmotun --smoke`. 384 tests. Approved by the user on 2026-12-06.
  - **What it made:** `apps/landmotun/smoke.hpp`, `smoke.cpp`, `smoke_checks.cpp`: 19 named checks in the real window, with keys, wheel and drags pushed through SDL's event queue (decided by the user; buttons call shared `*_action` functions instead of being clicked). Files go to `out/smoke/`; `imgui.ini` is off. `lm::world_difference` (`sim/world.hpp`) now backs the tests' `check_same` and the Load check.
  - **Found while building:** ImGui clears `io.MouseWheel` at the end of a frame, so checks use the pushed wheel step.
  - **Shown to fail:** V handler disabled gives `FAILED V switches to 3D`; the old edge-drag re-seating gives `FAILED right-drag against the map edge during a run: the target's height followed the run`. Both reverted.
  - **Runs:** debug (sanitizers), release and tsan all pass 19 of 19; tsan reports only the Mesa shader thread and libdbus findings in system libraries.
  - **Review:** `/code-review medium`, 5 nits, all fixed. `/simplify` skipped (tracked diff 167 lines). Size: `run` 59 lines; no file over 600.
  - Not checked: X11; `ctest --preset tsan`; looks; the buttons' own wiring.
- S31: uplift map. 404 tests, passing in debug and release. Approved by the user on 2026-12-07.
  - **What it made:** `src/sim/uplift.hpp/.cpp`: a factor from 0 to 1 per cell, made once by `generate_world` from the starting ground by exact Euclidean distance to the coast; `CellRise` is the one place that gives a cell's rise (uplift, erosion, the lakes' room). Sea cells rise by their factor; outlet cells that are not sea stay. The map is saved as `uplift_factor` (snapshot still version 2); a file without it keeps M3's rule. App: 2D overlay "uplift factor", a probe line, two panel rows; the 3D view does not draw it.
  - **Decided** (user): uplift offshore fades to zero, not sinking; `[uplift] fade_inland_m` and `fade_offshore_m`, 2 km and 5 km by default, 0 and 0 for no fade.
  - **Sea area, default map:** 33.8 % at the start, 13.9 % at 500 kyr, 10.0 % at 1 Myr. Without a fade it stays at 33.8 % (88721 cells), as M3. With uplift almost everywhere (offshore 1e7 m), 1.75 % at 500 kyr and none at 800 kyr.
  - **Second definition:** `check_step.py` mirrors RISE and ROOM; bit for bit in `ctest`, also a no-fade case.
  - **Reviews:** `/code-review high`, 7 nits, 3 fixed, the rest left. `/simplify` was first skipped on a wrong line count (about 460 reported; `git diff main --shortstat` showed 463 insertions and 149 deletions, over the 500 limit). It was run after a first approval, before any commit: existing helpers used, the `uplift_map_missing` flag removed, no distance transforms without a fade, one shader function for the two scales; speed, memory and structure findings are in Open questions. Default and no-fade snapshots at 0 and 100 kyr were byte for byte as before it. `/code-review` was not run again on those edits. The user approved again.
  - **Runs:** `--smoke` 20 of 20 in debug and release; `--check-shading` OK (972 of 262144 pixels differ by 1, none by more). `lmcli` peak at 4096²: 1.93 GiB (not measured on `main`).
  - Size: four functions already over 60 lines grew: `MapRenderer::upload` 89 to 100 (one more texture) and `draw_pass` 78 to 82 (the overlay choice), both straight-line GL setup; `settings_section` 61 to 63 (two rows); `find_lake_groups` 66 to 67 (the rise per cell). `check_step.py` (651 lines) was already over 600.
  - Not checked: the app by eye (approved without results reported); memory against `main`; anything at 16384²; the tsan preset.
- S32: deltas, the sea takes sediment. 418 tests, passing in debug. Approved by the user on 2026-12-07 ("looks right", after being asked to watch a delta grow in the app).
  - **What it made:** `src/sim/deltas.hpp/.cpp`: after diffusion and lakes, each mouth's volume (rivers' delivery plus creep) is placed by an exact-volume fill, a surface of revolution rising inland at `[delta] topset_slope` and falling at `foreset_slope`, the last cell partly. The ledger takes what the fans keep off the output side. `[delta]` in every config, two panel rows; texts without it still load.
  - **Decided** (user): slopes 0.001 and 0.05 (the foreset is unsourced); mouths largest first, ties by cell index; the lake flat-bed flicker stays a known limit.
  - **Edge rule, changed twice by the user.** A fan stopping whole at the first outlet cell lost 65 % of the fans' volume over 500 kyr on the default map; filling on and exporting only the edge cells' share lost 46 %; counting an edge cell as no deeper than the cell the fan reached it from loses 0.6 %.
  - **Sea area, default map:** 17.0 % at 100 kyr, 0.2 % at 500 kyr. A lasting sea would need subsidence or sea-level change.
  - **Second definition:** `check_step.py` mirrors the fill, bit for bit in `ctest` and on a default-map step at 100 kyr (no fan reached the edge there). The "n = 1 on random terrain with lakes" hash was pinned again.
  - **Reviews:** `/code-review high` three times (the step: 7 findings, all fixed; the second edge rule: 8, six fixed, two were rule decisions; the third: 5 nits, all fixed). `/simplify` run once, before the edge changes.
  - **Runs:** `--smoke` 20 of 20 in release; 500 kyr ledger balances, deltas about 1.1 s of the run.
  - Size: `fill_fan` (`check_step.py`) 108 lines; `check_step.py` 829 lines. Other long functions are in Open questions.
  - Not checked: the panel's delta rows by eye; other time steps and cell sizes in whole runs; memory and time at 4096² and 16384²; the pocket height since the last edge rule; tsan, the debug smoke run and `/simplify` after the last edge change.
- 3D shading check (between S32 and S33). 418 tests, passing in debug. Approved by the user on 2026-12-08.
  - **What it made:** `apps/landmotun/shading_check.hpp/.cpp` and `shading_scenes.hpp/.cpp`: `--check-shading` draws five small scenes with the real terrain pipeline offscreen (`lm::draw_offscreen`, also used by the 2D check) and compares each pixel with a CPU picture made from `mesh_normal`, `drawn_level`, `vertex_water_depth`, `mesh_vertex_cell`, `ramp_colour`, `sun_direction`, `river_coverage` and `haze_amount`. Each scene is there for some rules and keeps others quiet, and fails if it no longer shows what it needs.
  - **Decided** (user): the CPU reference lives in the check only; the river constants, ambient light, water colour and rock cosines are written once in `core/view3d.hpp` and passed as uniforms (closes S28's open question). The horizon colour moved there too.
  - **Limit:** 1 byte, as the 2D check; every picture stays within it, debug and release, on Intel Iris Xe. Left out (about 1 % of a scene): pixels within 1/128 px of a front triangle's edge, where the GPU showed the surface behind, and pixels right on a shoreline. With `dFdxFine` or `dFdxCoarse` forced, the river scene stayed within the limit.
  - **Shown to fail:** 14 deliberate shader changes (normal, drawn level, water depth, mesh vertices, haze, river coverage and cap, ramp, rock blend, sun) each fail the check; all reverted. A change to the haze's near-level branch could not be made to show (such ground is near), so that branch is listed as not covered.
  - **Found while building:** the renderer draws lakes under 0.5 m as dry, which the check does not repeat; its scenes keep lakes at 1 m or more.
  - **Reviews:** `/code-review medium`, 8 findings: 7 fixed or documented (among them branch counts that included pixels never compared), 1 left with a comment (an exception only if a triangle's horizon passes exactly through a sample). `/simplify` applied in part, the rest in `STATUS.md`.
  - **Runs:** `--smoke` 20 of 20 in debug and release (run with the 2x default exaggeration then uncommitted in the working tree).
  - Size: `Reference::shade` 67 lines (follows `terrain.frag`'s `main`); `shading_check.cpp` 554 lines.
  - Not checked: other GPUs; the sky; drawing without a water texture; the 2D map's water, river, area and uplift colours.
- 3D view starts at 2x vertical exaggeration (the user's own change, 2026-12-08, after the 3D shading check; was 1x since S14). The README's 3D pictures were already taken at 2x.
- S33: sediment and bedrock differ, and sediment is shown. 430 tests, passing in debug. Approved by the user on 2026-12-08 ("looks good").
  - **What it made:** `[erosion] k_sediment` and `g_sediment` beside `k` and `g`, now bedrock's; `sim/erosion.hpp`, THE TWO MATERIALS: a cell's `k * dt` and `g` for the whole step go from bedrock's to sediment's with `min(1, s / 1 m)`, `s` its sediment at the step's start. A 2D "sediment" overlay (log, 1 cm to 100 m), a probe line, a sand tint in 3D. Export writes `ground.pgm` for `bedrock.pgm`, and `sediment.pgm` when there is sediment. Stored configs without the keys read them as `k` and `g`. `tests/test_materials.cpp`.
  - **Decided** (user): the two keys; `k_sediment = 2·k` and `g_sediment = g` by default; the export files; a sand tint by thickness.
  - **The material rule, changed twice by the user.** "Three tries" (solve with sediment, then bedrock, else stop at the bedrock top) was discontinuous, and with harder sediment the passes did not converge. A continuous form of it, `max(z_sediment, min(z_bedrock, top))`, was wrong: bare bedrock eroded at sediment's `k` where sediment was the harder. Blend by cover converged in all 8 settings that had been refused (averages 6.2 to 10.9 passes, at most 15).
  - **Second definition:** `check_step.py` mirrors the blend, bit for bit in `ctest` (two materials at n = 1 and 2, harder sediment) and by hand on a default 512² step from 100 kyr. Equal values gave `main`'s results bit for bit at 512² over 100 kyr (g = 0; g = 1; g = 1 with n = 2).
  - **Default map:** sea 16.7 % at 100 kyr, 0.2 % at 500 kyr; fans lose 0.4 % and 0.6 % of their volume off the edge. Erosion stage over 100 kyr at 512²: 1.39 s against 1.35 s (n = 1), 5.27 against 5.20 (n = 2).
  - **Reviews:** `/code-review high`, 7 findings (two important: refusal tests passing for the wrong reason, and the S27 study script running two materials); six fixed, the old `bedrock.pgm` left in place and documented. `/simplify` applied in part.
  - **Runs:** `--check-shading` OK and `--smoke` 21 of 21 in debug and release; tsan 430 of 430 (before a last two-line change to the overlay reset). Both new checks were shown to fail.
  - Size: `MapRenderer::upload` 108, `draw_pass` 93, `TerrainRenderer::draw` 86, `Reference::shade` 73, `settings_section` 71 lines, four more at 61 to 63; `controls.cpp` 617 and `check_step.py` 854 lines.
  - Not checked: the app by eye (approved without results reported); dependence on time step and cell size; the S27 study with two materials; a GPU failing to make the sediment texture; memory and time at 4096² and 16384²; other GPUs.
- S34: rock hardness. 446 tests, passing in debug. Approved by the user on 2026-12-08 ("I approve").
  - **What it made:** `[geology]` (seven keys) and `sim/geology.hpp`: at Generate each cell gets a height offset from a dip and folds; bins of `layer_thickness_m` in `bedrock + offset` are hard or soft by a hash. Hard rock multiplies bedrock's `k` by `hard_k_factor` before the sediment blend. The offsets are world state in the snapshot, with four scalars; files without them are of uniform rock. A 2D "rock hardness" overlay, a probe line, panel rows. `tests/test_geology.cpp`.
  - **Decided** (user): tilted, folded layers (after a look at the literature: contrasts of about 10x in K, dip and layer order shaping the land); 2D overlay and probe, no 3D tint. Default `hard_k_factor` 0.2 (0.1 was tried first).
  - **Changed after the first review round** (user): the layers first followed uplift through one total-rise number, which looked up the wrong layer on cells of an outlet edge closed in a later run. Now each step lowers a cell's offset by what its bedrock rises. The 500 kyr default run's ground was the same bit for bit.
  - **Second definition:** `check_step.py` (`rock_factors`, and the moved offsets) reads the layers from the snapshot; `ctest` runs it on `check-64` with layers at n = 1 and 2, reaching hard and soft rock and hard rock under part cover. Without hard cells the results keep S33's bits.
  - **Default map:** sea 20 % at 100 kyr, 0.6 % at 500 kyr; fans lose 0.2 % and 0.5 % of their volume off the edge. At 500 kyr the highest ground is 1073 m. At 1 Myr 1493 m against 991 m on uniform rock.
  - **Reviews:** `/code-review high` twice (the step: 8 findings, all addressed; after the offsets change: 5 nits, all fixed, those fixes tested but not reviewed). `/simplify` once, before the offsets change.
  - **Runs:** tsan 446 of 446 without warnings; `--smoke` 22 checks and `--check-shading` OK in release, and in debug before the last five small fixes. README pictures retaken.
  - Size: `MapRenderer::upload` 119, `draw_pass` 97, `settings_section` 73, `format_config` 72, `erode_and_deposit` 71, `parse_config` 70, `check_step_amounts` 62, `probe_section` 61 lines; `controls.cpp` 662 and `check_step.py` over 900 lines.
  - Not checked: the app by eye (approved without results reported); other seeds, time steps and cell sizes; memory and time at 4096² and 16384²; other GPUs.
- S35: slope collapse. 458 tests, passing in debug. Approved by the user on 2026-12-08 ("looks good").
  - **What it made:** `[landslides]` (`sediment_slope`, `soft_rock_slope`, `hard_rock_slope`) and `sim/landslides.hpp`, a stage after diffusion: CUT lowers what stands above its limit (a queue, over 8 neighbours), RUNOUT carries the debris downhill and drops it by slope, SWEEPS settle what still fails. Debris that reaches a lake or a mouth goes to the lakes and deltas as creep does (`sim/fixed_cells.hpp`). `tests/test_landslides.cpp`. Old configs read as off.
  - **Decided** (user): landslide events; every over-limit cell, every step; cut to the limit; debris runs downhill and thins (Carretier et al. 2016, as in HyLands); on by default with 0.6, 0.8 and 1.5.
  - **Changed during the step** (user): the planned rounds of cut and runout turned a collapsing column into a cross-shaped sheet (debris stayed in the first flat cell and each round pushed it one cell on). Now one cut, one runout, then sweeps; a column ends as a round cone at 100 and 50 m.
  - **Second definition:** `check_step.py` has its own version (CUT by repeated passes, not a queue), bit for bit in two `ctest` cases and by hand with all processes on.
  - **Default map:** 512², 300 kyr: 27.5 s against 24.1 s on `main`; 2.3 sweeps a step on average, 84 at most; ledger residual 7.6e-6 against a limit of 0.065 m³. 4096², 20 kyr: 130 s and 2.93 GiB peak, 119 s and 2.28 GiB with landslides off.
  - **Reviews:** `/code-review high`, 8 findings, all addressed (the important ones: a possible out-of-memory in mid-step, and the S27 study's ledger). `/simplify` applied in part, the rest in `STATUS.md`; results the same bit for bit.
  - **Runs:** tsan 458 of 458 without warnings; `--smoke` 22 checks in release. README pictures retaken, and all five overlays added to the README (user).
  - Size: `settings_section` 81, `parse_config` 78, `run` 77, `format_config` 76, `read_case` 71, `check_step_amounts` 62 lines; `controls.cpp` 670, `evolution.cpp` 618 and `check_step.py` 1137 lines.
  - Not checked: the app by eye (approved without results reported); the sweep limit; other time steps and seeds; the app's memory at 4096².
- S36: sediment study, comparison with real land, model card. 465 tests, passing in debug. Approved by the user on 2026-12-08 ("the regions look fine, commit and merge").
  - **What it made:** `lmcli route --heights` (`io/heights.hpp`, `world_on_ground`); `landform.py` (the measures, one definition), `study_runs.py`, `study_sediment.py`, `compare_real_land.py`, `snapshot_heights.py`; `docs/studies/s36-sediment-real-land.md` and `docs/models/sediment.md`. No simulation numerics changed.
  - **Decided** (user): Copernicus GLO-30; 100 and 200 m cells; several regions with one in the Swiss Alps; real heights through `lmcli route --heights`; landslides on; g = 0 and 1.
  - **Sediment study** (1 Myr, 18 cases, none refused): mean height at g = 0 is 7 to 11 % lower at 1000 yr steps than at 500, and about a third lower at 5000. With landslides off, one rock and one material together, 500 and 5000 yr agree within 1 %. The sea fills to about 12 km² or less by 400 to 800 kyr.
  - **Real land** (four unglaciated squares): Hack's law and the hypsometric integral alike; median slope 0.70 against 0.18 to 0.33 at 100 m; filled depressions far fewer on our maps.
  - **Reviews:** `/code-review medium`, 7 findings, all fixed. `/simplify` applied; the S27 slope-area plot keeps its own binning. After it both studies' tables and the S27 analysis were unchanged; the code was not reviewed again.
  - Size: no new or lengthened function over 60 lines and no file over 600.
  - Not checked: the absent-tile case; the cause of the time-step dependence (a likely one is written down); the closed depressions; the odd patches in some hillshades (one is in the raw tile); dams and mines in the regions.
- Time-step step (between S36 and S37): the dependence on `dt` found by S36, shown and fixed. 475 tests, passing in debug. Approved by the user on 2026-12-09 ("approve", after the g > 0 limit below was reported).
  - **Cause shown:** keeping the cover's and the rock layer's `k` for a whole step. 5000 yr, 256², g = 0 (S36 rule): layers alone 599 against 446 m at 500 yr (-26 %), cover alone 253 against 218, slides alone -1 %. A throwaway build with the erosion in 10 parts and `k` found again gave 577 m (359 m with `k` held); parts of 100 yr gave 602 to 606 m at every step length.
  - **Decided** (user): target 500 vs 5000 yr within 5 % and 500 vs 1000 within 2 %; method "split the solve" (over substeps, which cost 2.8 times at 10 parts); thin cover takes sediment's `k` outright (the 1 m blend stays for `g`).
  - **Built:** THE COLUMN, THE SPLIT and THE HELD COEFFICIENT in `sim/erosion.hpp/.cpp` (`split_step`, `equivalent_coefficient`, `CellRoots`); `rock_layer`, `layer_k_factor` in `sim/geology`; `solve_erosion` passes geology and bedrock; `check_step.py` second version bit for bit with new expectation flags; tests in `test_materials.cpp`, `test_geology.cpp`; `study_sediment.py` variants layers-only, cover-only, slides-only; `docs/studies/time-step.md`. No snapshot version change, no config key.
  - **Result** (mean height at 1 Myr, 500/1000/2000/5000 yr): g = 0, 256²: 597.8/597.0/596.4/595.6 m (S36: 567/525/455/359); 512²: 651/650/649/649 (597/530/461/419). g = 1: -1.8 % (256²) and -3.4 % (512²) over 500 to 5000 yr (S36: -22, -19 %), exported rock still +11 and +26 %. Uniform rock and one material: bedrock and sediment bit-identical to S36. Cell size is now the larger dependence (597, 650, 696 m at 200, 100, 50 m).
  - **Real land again:** median slope 1.2 to 2.6 times too steep (was 2 to 4), ksn higher, hypsometry now at or just above the range.
  - **Cost** (1024², 100 steps of 1000 yr): g = 0 34.5 s against 33.3 s; g = 1 58 s against 82 s. Erosion holds 8 more bytes a cell at g > 0.
  - **Reviews:** `/code-review high` twice. First: refusals with harder sediment at g > 0, fixed (held coefficient). Second: the coefficient is latched at the first solve's receiver height and can miss a boundary later passes reach; not fixed. Measured: in a five-cell channel with 0.2 m cover at g = 1 one long step errs 0.17 to 1.7 times the drop against many short ones (main 0.10 to 0.24); at g = 0 0.004 to 0.05 (main 0.12 to 0.32). Accepted by the user as a known limit. Skipped nits: held-root flags lost after pass 1 in the report; convergence test does not assert a split. `/simplify` applied, results identical.
  - Size: `run_pass` 60 to 71, `erode_and_deposit` 71 to 75, `cell_height` (Python) 44 to 67 lines; `evolution.cpp` 623 and `check_step.py` 1247 lines.
  - Not checked: the app; other seeds and rates; README pictures (compared in Python at 500 kyr, not retaken); the real-land comparison at g = 1 in detail.
- S37 (buffer step, M4 review): approved 2026-12-09. 475 tests, passing in debug.
  - **Not yet checked:** all 14 entries closed. Claude ran the memory and time figures (4096² app 4.85 GiB, 7.6 s a picture; `lmcli run` 2.91 GiB; 16384² `generate --save` 3:53 at 18.0 GiB, load plus step estimated at 45 GiB and no longer fits), other seeds and the absent tile. The user checked the app items by eye; all passed.
  - **Refactors** (user chose all four; outputs bit for bit on three configs): `run` into `sim/run.cpp`; settings rows into `apps/landmotun/settings_controls.cpp`; `check_step.py` (1247 lines) into five files; `drawn_water` and `min_drawn_depth_m` once in `core/view3d`, with a shallow-lake scene in `--check-shading`.
  - **Conventions:** four 3D rules merged into one bullet pointing at the tests. **Reviews:** `/code-review high` (no bugs, 7 nits fixed) and `/simplify`.
  - **Plan:** decision D16 added for deltas. E1 drafted (E1a interface review, E1b a script drives a world).
  - Not checked: the app at 16384²; `--check-shading` on other GPUs; ThreadSanitizer after the refactors.
- E1a (interface review): approved 2026-12-09. 475 tests, passing in debug.
  - **Decided** (user): of the three candidates only the one struct for the process configs; snapshots do not carry the processes.
  - **Built:** `Processes` and `Config::processes()` (`core/config.hpp`), taken by `advance` and `run` and held by `RunSettings`; `docs/engine-api.md`.
  - **Left, with reasons** (`docs/engine-api.md`): the report field copies, `check_erosion_overflow`'s F and G, the splices in `parse_stored_config`, a refused late step saving nothing.
  - **Same results:** `generate`, `run` and `run --from` on default, check-64 and a two-materials variant of it: all snapshot fields and scalars, exports and logs (timings removed) the same; only the version string gained `-dirty`.
  - **Reviews:** `/code-review medium`, no bugs, 5 nits fixed (one older). `/simplify` skipped (under 500 lines). `landmotun --smoke` 22 checks.
  - Not checked: ThreadSanitizer; `--check-shading` (rendering unchanged).
- E1b (a script drives a world): approved 2026-12-10. 476 tests, passing in debug. Closes E1.
  - **Decided** (user): `lmcli` and `lmio`, no C interface or bindings (`PLAN.md`); edits are timed commands.
  - **Built:** `lmcli run --command <time_yr> <name> <value>`, refused before stepping if the run would not reach it; `tools/python/drive_world.py`, in `ctest` on a `check-64` variant with rock layers and landslides: three segments through files give the bytes of one run; it also checks the refusals. `lmcli run` labels its forcing "at the start".
  - **By hand:** the default 512² map matches; the README's calls give the script's last snapshot.
  - **Reviews:** `/code-review medium`, 6 nits fixed. `/simplify` skipped (under 500 lines).
  - **Milestone:** E1's check (a script creates, runs, edits and reads a world without the app) is met; edits are to the forcing only, the ground from M5.
  - Not checked: ThreadSanitizer, the app and shading (untouched).
- M4b and M4c planned (2026-12-10, at the user's request; documents only, no code, shader or config changed). Approved by the user on 2026-12-10.
  - **Decided** (user): before M5, a milestone for rivers on plains and hillslopes (M4b), then one for meanders (M4c), as a centreline for large rivers and without live water (`PLAN.md`, decision log). The rivers the user sees side by side appear mostly after a run, on plains of filled lakes and deltas; the likely cause (with `g = 0` these plains are flat lake beds and delta cones) is to be confirmed by S39 before anything is built.
  - **Added at the user's request:** S38, a research step on how others simulate plains, hillslopes and meanders, whose document the method choices of S41, S42 and S45 start from.
  - **Drafted:** S38 to S44 (M4b) in detail, S45 to S49 (M4c) coarsely, to be detailed at S44. `PLAN.md` §4: M4b and M4c rows, M9 no longer holds meanders. README's Roadmap, `STATUS.md`'s next action and two Open questions point at the new steps.
  - Checks: build, tests, second definitions, rules that exist twice, review and size not affected (documents only); `/simplify` skipped (about 140 lines).
- S38 (research: plains, hillslopes, meanders): approved 2026-12-10. Documents only; no code, shader or config changed. 476 tests passed at the start of the step.
  - **Decided at the start** (user): 5 to 8 sources per question, searched in parallel by research agents; S39's real-land data left to S39.
  - **Built:** `docs/research/m4b-m4c-methods.md`, with 60 numbered claims, a sources table with licences and 13 proposals.
  - **How it was checked:** separate AI agents read the sources, the code and the arithmetic; no human checked them. They found, among others: "plains are mostly former sea" not established; goSPL's fill and FastScape's marine step misdescribed; one delta slope fit reversed; one wrong citation and one wrong claim on how coarse a grid keeps bank history.
  - **Main answers:** no source found shows any method merging parallel rivers on a plain in a grid model; converging flat routing acts only on exact flats, not on dried lake beds or former sea; for hillslopes calibrate existing settings first; no published coupling of a meander line to a one-receiver grid.
  - **Decided** (user, one at a time): proposals 1 to 8 accepted (S39 splits the ground and adds three measures; S40 only if S39 shows the problem on current lakes; S41 starts with two experiments, new surfaces must drain and gather, spreading is of sediment only, which changes an M4b default; S42's order and capped nonlinear creep). 9 to 13 (meanders) wait for S44.
  - **Asked by the user:** why lakes and sea disappear; noted in Open questions. The user also sees odd rivers where the sea was (in S39).
  - Also fixed: `STATUS.md` said a whole step was 12x slower with deposition at 4096²; it was the erosion stage.
  - Checks: second definitions, rules that exist twice, size and README not affected; review and `/simplify` skipped (documents only).
  - Not obtained: Ikeda et al. 1981, Howard & Knutson 1984, Roering et al. 1999. River widths are from memory.
- S39 (measure the plains and hillslopes): approved 2026-12-10. 476 tests, passing in debug. Python study tooling and documents; no C++, config or snapshot change.
  - **Decided** (user, one at a time): a river from 10 km², low ground under a slope of 0.01, hillslope-only slopes for S42. Real plains first Taquari, Llanos and Kansas in Copernicus data; the pilot showed forest and noise fill a quarter of the flat squares, so Texas coastal plain, Yazoo basin and Kansas in bare-earth USGS 3DEP data.
  - **Built:** `plain_measures` and hillslope measures in `landform.py`; `study_plains.py`; `docs/studies/s39-plains.md`.
  - **Found:** the side-by-side, straight rivers are on delta ground (78 to 88 % of low-ground river cells with the former sea around it); current lakes 4 to 9 % at 1 Myr. Straight reaches of 1 km or more: 15 to 31 % at 100 m against 4, 14 and 0 % real and 5 % off low ground (a measure added after seeing the maps; sinuosity did not tell them apart). Hillslope median 1.4 to 2.9 times too steep.
  - **Limits:** real trunks enter the squares from outside, so the crossing counts are weak; our maps have hardly any plain that is not delta.
  - **Checked:** the new measures on hand-made grids with known answers (by hand, not kept); the 100 kyr snapshot matches the time-step study's bit for bit.
  - **Reviews:** `/code-review medium`, 6 findings fixed. `/simplify` applied, both studies' tables unchanged; left: tile code in `compare_real_land.py`, two like path walks, small repeats.
  - Not checked: the app.
- S41 (experiments before rivers build the plains): approved 2026-12-10. 476 tests, passing in debug. A Python study script and documents; no C++, config or snapshot change is kept.
  - **Target set at the start** (user): straight river cells on low ground 15 to 8 % at the config's seed, 22 to 10 % for the mean of seeds 1 to 3; crossings not up; largest river's share 48 % or more.
  - **Built:** `study_deposition.py`; `docs/studies/s41-experiments.md`. The roughness patch was throwaway: its diff is in the study, its binary in `out/s41/`.
  - **Changed from the plan:** the roughness is a fixed offset per cell that fans see, not noise on each step's deposit, which would have random-walked. Roughness runs added for seeds 2 and 3, the other time steps and 200 m.
  - **Found:** straight reaches depend strongly on the time step (39, 23, 15, 20 % at 100 to 5000 yr), which S39 did not see; most were sea earlier. Roughness 3: 6 to 10 % at every step; `g = 1`: 8 to 42 % and more crossings. The seed mean target is missed (14 %), and neither merges rivers.
  - **By eye** (user): at 1000 yr a little better with straight lines left; at 100 yr a big difference, a few longer diagonals left.
  - **Decided** (user): build the roughness as S41b; merging and the leftover straight reaches have no step yet.
  - **Reviews:** `/code-review medium`, 9 findings fixed, tables unchanged. `/simplify` skipped (276 lines).

- S41b (rough delta surfaces): approved 2026-12-10. 483 tests, passing in debug.
  - **Built:** `[delta] roughness` (0 to 10, 3 by default; 0 keeps the old bits): fans see each cell lowered by a fixed offset within `roughness * topset_slope * dx` (ROUGHNESS, `sim/deltas.hpp`), with `step_fills.py` as its second version. `fill_deltas` takes given offsets, used by tests only. An old snapshot's text without the key reads as 0. No new world state or snapshot version.
  - **Decided** (user): the offset from the cell index alone; `check-64` at 0 with one case at 3.
  - **Measured:** 100 m, 1 Myr, the config's seed: straight 6.2, 9.2, 7.7 and 10.3 % at 100, 500, 1000 and 5000 yr; crossings 3.57, 3.03, 3.82 (3.86 smooth) and 3.49; largest river 63 to 70 %. Four rough runs and two smooth ones match S41's patched and `main` runs at all 101 snapshots.
  - **Missed:** 10.3 % at 5000 yr against 10 % (S41's table had rounded it to 10); accepted (user).
  - **Reviews:** `/code-review high`, 5 nits: 4 fixed (among them `study_deposition.py` would have replaced S41's saved runs), the pictures retaken. `/simplify` skipped (under 500 lines).
  - **Runs:** `--smoke` 22 checks in release. README pictures retaken (they predated the time-step step) with a temporary patch to the app, from a segmented run's 500 kyr snapshot.
  - Not checked: the app by eye (`STATUS.md`); rough runs at 200 m (S41 measured them); tsan; `--check-shading` (no shader or renderer change).
- File picker (between S41b and S42): approved 2026-12-10. 487 tests, passing in debug. No simulation, config or snapshot change.
  - **Built:** **Browse...** opens the desktop's file dialog and loads the pick; the snapshot field completes with `Tab` and a list to click (`apps/landmotun/path_field.*`, `src/io/path_complete.*`). S10 had chosen text fields over a system dialog; the text field stays.
  - **Reviews:** `/code-review medium`, 9 findings: 8 fixed (among them the list covered Save, Load and Browse, and a dialog that never answered blocked the next), the folder scan recorded as a limit. `/simplify`: two small cleanups; left: ImGui's reload call instead of the widget counter, the list's offset written for the one caller.
  - **Runs:** `--smoke` 25 checks in debug and release; the new checks each failed with their feature broken. tsan: the tests pass; `--smoke` passes 25 checks with two warnings, one against a Mesa driver thread and one inside `libdbus`.
  - Not checked: the real file dialog and the look of the list (`STATUS.md`); the `zenity` fallback.
- S42 (hillslopes): approved 2026-12-11. 487 tests, passing in debug. No simulation code or snapshot change; `check-64` unchanged.
  - **Decided** (user): median hillslope at most 1.2 times and 95th percentile at most 1.3 times the top of the real range, mean height and relief inside it, at 100 and 200 m; then to adopt `k` 1.25e-5, `k_sediment` 2.5e-5, `hard_k_factor` 0.5 and `D` 0.2 (were 1e-5, 2e-5, 0.2, 0.01).
  - **Measured** (`docs/studies/s42-hillslopes.md`, seeds 1 to 3): median 0.91 to 1.13 times the real top (was 1.28 to 1.93), 95th percentile 0.86 to 0.95 (was about 2). `ksn` stays above real at 100 m. The straight share of rivers on low ground rose at 200 m on all three seeds. Ten steps at 4096² take about 15 % longer (6 diffusion substeps).
  - **Not built:** the channel head and nonlinear creep, since config values met the targets.
  - **Reviews:** `/code-review high`, 6 findings, all fixed. `/simplify` skipped (under 500 lines).
  - **Runs:** the ledger closed in all 600 segments of the study. README pictures retaken with a temporary patch to the app.
  - Not checked: `g > 0`, other time steps, cells finer than 100 m (S43); tsan, `--smoke`, `--check-shading` (no threading, control or shader change). The app by eye: see `STATUS.md`.
- S43 (study and model cards): approved 2026-12-11. 487 tests, passing in debug. No code, config or snapshot change.
  - **Measured** (`docs/studies/s43-study.md`): S27's check with today's processes (`study_sediment.py`), the real-land and plains comparisons, and timing, beside M4's values. Slopes, `ksn` and drainage density nearer real; landslides under a tenth of M4's volume; straight river reaches fewer, crossings still about twice real; about 15 % more time per run at 4096², a picture every 9.4 s in the app.
  - **Found:** from 500 to 5000 yr mean height falls 4.9 % at 200 m and 6.4 % at 100 m (M4: under 0.5 %), past the time-step step's targets; each halving of the cell size adds about 30 % (M4: 7 to 9 %).
  - **Diagnosis** (asked for by the user in the step): the time-step effect comes mainly from S42's `D = 0.2`, partly from `hard_k_factor = 0.5`; not from `k` or roughness. The mechanism is not shown. Cell size: no single value, `hard_k_factor` most.
  - **Decided** (user): rivers that do not merge are a known limit, to look at again at S44.
  - **Reviews:** `/code-review medium`, 9 findings, all fixed; later edits not re-reviewed. `/simplify` skipped (under 500 lines).
  - Not checked: time steps above 5000 yr; other seeds except for the plains; the app timing against M4's values on the same day.
- M4d planned (zoom into detail; documents only): approved 2026-12-11. 487 tests, passing in debug. No code, config or snapshot change.
  - **Asked** (user): zoom far into a large map, with more detail the closer one gets, down to trees, rocks, vegetation and simulated rivers; and whether this allows time steps down to real time.
  - **Decided** (user): detail is derived from the simulated world, with real simulation only in a local window (M8); M4d comes after M4c and before M5. Real-time steps exist only in the window.
  - **Written:** `PLAN.md` decision log and roadmap, `IMPLEMENTATION.md` (M4d, pieces Z1 to Z5), `README.md` roadmap, `STATUS.md`.
  - **Reviews:** `/code-review medium`, 9 findings fixed except the small-maps wording in `PLAN.md` §2, kept as the reasoning record. `/simplify` skipped (under 500 lines).
  - Not checked: nothing was tried in code, so neither the Z checks nor the 30 frames a second target.
- S44 (buffer and M4b review): approved 2026-12-11. 489 tests, passing in debug. No behaviour, config or snapshot change. Closes M4b (tag `m4b`).
  - **Decided** (user): M4b closes though rivers on plains do not merge; M4c waits and its drafts are C1 to C5; M4d goes next without a centreline, then M5; the dependence on the time step and cell size is a known limit. M4d's steps S45 to S51 approved.
  - **Not yet checked:** the user tried all three app entries (S41b, file picker, S42) and reported them good.
  - **Copies:** `tests/test_python_copies.cpp` (new) holds the constants Python repeats from C++; `exit_nudge_ulps` moved to `sim/lakes.hpp`. A drifted value was shown to fail it.
  - **Complexity:** no new long function from M4b; `parse_word` (98 lines) added to the list; no source file over 600 lines. No refactor: two candidates were kept at E1a already, a shared number formatter and a lake report struct are not worth a change now.
  - **Documents:** conventions tidied; plan drift checked (skipping S40 is in `IMPLEMENTATION.md`, not the decision log, left so).
  - **Reviews:** `/code-review high`, 5 small findings, all fixed. `/simplify`: small fixes; a `tsan.supp` left as an open question.
  - **Runs:** tsan `--smoke` passed 25 checks with the two system-library warnings known since S25, and exited 66.
  - Not checked: `--check-shading` and release builds (no shader or app change).
- Model workflow (between S44 and S45; documents only): approved 2026-12-13. 489 tests, passing in debug. No code, config or snapshot change.
  - **Asked** (user): use `model-workflow.md` (written by the user: Fable plans, Opus builds, a handoff file between them, a one-month trial on the Max plan from S45) as the coding workflow.
  - **Written:** `IMPLEMENTATION.md` "How every session runs" as a plan session and an execute session; `CLAUDE.md` "Two sessions per step" and a line under "Buffer steps"; `model-workflow.md` committed with gaps filled. The local `.claude/settings.json` (not committed) pins `opus` instead of `opusplan`.
  - **Decided** (Claude, where the file was silent; accepted by the user with the change): the plan session commits the plan file on the step branch; the execute session rebases that branch if `main` moved; when a plan proves wrong the work so far is committed on the step branch and a fresh execute session continues after the plan is corrected; a buffer step uses both sessions; milestone drafts and `PLAN.md` decisions are written by the plan session on their own branch; one-session work checks `main` and uses its own branch.
  - **Reviews:** `/code-review medium`, 7 findings, all fixed; the fixes were not reviewed again. `/simplify` skipped (under 500 lines).
  - Models: one session, Fable/high, advisor off. Review rounds before approval: 1.
  - Not checked: the workflow in use (S45 is its first step); the user's `advisorModel` setting, which is `opus`.
- M4d draft revised (between S44 and S45; documents only): approved 2026-12-13. 489 tests, passing in debug. No code, config or snapshot change.
  - **Asked** (user): what is weak or missing in S45 to S51, then to write the findings into `IMPLEMENTATION.md`.
  - **Found:** nothing said what detail does while a run plays or who makes tiles; S45 left out the camera's closest distance (10 cells) and the depth range (near is distance / 1000, far the map's corner); the mean rule fails for rivers wider than a cell and shores had no decision or test; no rule covered agreement between levels; the "says what is simulated" rule had its decision only in S48; no budget between S45 and S49; the noise amplitudes have no source; S49 was several steps.
  - **Written:** `IMPLEMENTATION.md`, M4d: S46b (shores) split from S47 and S49b (trees and plants) from S49, so 9 steps; rules for all steps on levels, a run, the detail switch and budgets; more "Decide at the start" entries in S45 to S49b, each a recommendation and not a decision; S50 compares roughness with real ground; S51 decides whether the detail definition is frozen and writes down what M8 needs. `PLAN.md` unchanged.
  - **Reviews:** `/code-review medium`, 5 findings, all fixed (the noise rule alone keeps no mean; reversed depth touches the window's depth buffer, the depth test and `--check-shading`; S39's data is about 30 m; the mean rule had no exception for wide rivers; a channel constant against the painted line's view threshold); the fixes were not reviewed again. `/simplify` skipped (under 500 lines).
  - Models: one session, Fable (saved effort high), advisor off. Review rounds before approval: 1.
  - Not checked: none of the recommendations was tried in code; the width coefficient in S47 is from memory and marked "(verify)".
- S45 split and planned (between S44 and S45; documents only): approved 2026-12-13. 489 tests, passing in debug. No code, config or snapshot change.
  - **Asked** (user): plan the next step.
  - **Decided** (user, one choice at a time): patches in a quadtree with sliding vertices, no skirts; a patch named (level, x, y) with the level counted from the cell, so S46 goes on to negative levels; a coarse level shows every 2^L-th cell, not an average; the heights stay in the one float texture; reversed float depth with no far plane; closest 3D distance 2 cells; 2D zoom to 256 pixels per cell; aim for 60 frames a second in the worst pose at 4096² and require 30; S45 split into S45 (depth, camera, zoom, `--frame-times`) and S45b (patches).
  - **Written:** `IMPLEMENTATION.md` (M4d has 10 steps; S45 and S45b with their choices), `STATUS.md`; the plans `docs/plans/s45-plan.md` and `docs/plans/s45b-plan.md` on their step branches.
  - **Reviews:** `/code-review medium` on the documents and both plans, 1 finding, fixed (S45b removes `mesh_stride`, which the 3D panel's mesh line calls; the plan now says what the line shows instead); the fix was not reviewed again. `/simplify` skipped (under 500 lines).
  - Models: one session, Fable (saved effort), advisor off. Review rounds before approval: 1.
  - Not checked: the argument that sliding leaves no cracks was checked by hand only; nothing was tried in code; today's frame time is not known, so whether a quad of 2 to 4 pixels reaches 60 frames a second is open until S45 measures it.
- S45 (depth range, a closer camera and frame times; first step of M4d): approved 2026-12-13. 490 tests, passing in debug. No config or snapshot change.
  - **Built:** `perspective_reversed` (NDC z = near / distance, no far plane), drawn into `lm::SceneTarget` (float depth) and copied to the window, which has no depth buffer any more; closest 3D distance 2 cells (was 10), closest 2D zoom 256 pixels per cell (was 16) with the 2D origin split into a whole cell and an offset; `landmotun --frame-times`.
  - **Measured** (release, Intel Iris Xe, 1920 x 1200, median ms at 1024² and 4096²): whole map 6.9 and 11.3, halfway 5.3 and 6.8, closest from above 4.1 and 5.8, closest low 4.1 and 6.1, closest low along the diagonal 4.2 and 6.5. On battery; earlier runs on mains gave the first three cameras within about 0.1 ms.
  - **Checks:** `--check-shading` has a scene for the depth range (400 km strip), which fails without `glClipControl` (909 pixels over) and with 24-bit depth (525 over); `--smoke` has 27 checks, the two new ones (closest zooms) shown to fail with a doubled limit. Both pass in debug and release. The breaks were made before the `/simplify` edits and not repeated.
  - **Reviews:** `/code-review medium`, 1 finding, fixed (one `--frame-times` camera was 14 m under the ground at 4096²; cameras are now lifted clear, and the figures above are from after that). `/simplify`: small fixes (`camera_limits` shared, `SceneTarget` simpler, no depth clear of the window); not reviewed again.
  - **Size:** `TerrainRenderer::draw` (about 90 lines) and `MapRenderer::draw_pass` (106) grew a little; `smoke_checks.cpp` is 605 lines.
  - Models: plan Fable (saved effort), execute Opus (saved effort), advisor off. Review rounds before approval: 1. Plan changes during execute: none (small differences in the plan's "Execute notes"). Fixes needed after merge: (filled in later).
  - Not checked: the app by eye (three entries in `STATUS.md`); tsan (no threading change); other GPUs.
- S45b (terrain that gets finer near the camera; M4d): approved 2026-12-14. 503 tests, passing in debug. No config or snapshot change.
  - **Built:** `core/terrain_lod` (patches of 32 x 32 quads named (level, x, y), chosen from a quadtree by distance from the eye, near ones first; vertices that slide to the next level between 70 and 95 % of a level's range; culling); `terrain.vert` and `TerrainRenderer::draw` use it with instanced patches. `mesh_stride` is gone. The 3D panel says how far every cell is shown. `--frame-times` prints patches and triangles.
  - **Measured** (release, Intel Iris Xe, 1920 x 1200, on battery): the table in `STATUS.md`, Known limits. At 4096² the slowest camera takes about 7 ms, against 11.3 before.
  - **Decided** (user): a quad of 2 pixels at its range's end (the plan's rule), not 1, which shows the whole map nearly as before but takes about 13 ms at worst.
  - **Checks:** `--check-shading` (scene "patches and sliding") and `--smoke` pass in debug and release. Five deliberate faults fail it; the four in the shader were repeated on the final code, the culling one was not. The no-crack test fails with wrong constants.
  - **Reviews:** `/code-review medium`, 1 finding, fixed (the panel said "every cell within ..." with the eye too far away for it). `/simplify`: one owner for the drawn heights and the metres per pixel, a simpler shader and shading check, and near patches first (a low camera looking south-west took 12.9 ms, now 6.6). The fixes were tested, not reviewed again.
  - **Size:** `TerrainRenderer::draw` 103 lines (was 91), `Reference::shade` 83 (was 73).
  - Models: plan Fable (saved effort), execute Opus (saved effort), advisor off. Review rounds before approval: 1. Plan changes during execute: none (small differences in the plan's "Execute notes"). Fixes needed after merge: (filled in later).
  - Not checked: the app by eye (three entries in `STATUS.md`); tsan (no threading change); other GPUs.
- S46 split and planned (between S45b and S46; documents only): approved 2026-12-14. 503 tests, passing in debug. No code, config or snapshot change.
  - **Asked** (user): plan S46.
  - **Decided** (user, one choice at a time): smoothing with an exact mean (a curved piece per cell that does not pass through the centre's height), not through the centres; noise tied at the cell borders, so that each octave has no mean over a cell; the same roughness at all scales (0.15, 0.08 and 0.02 by material); the seed as two scalars in version 2, seed 0 for a file without; shores as the cells draw them until S46b; cells alone while a run plays; tiles made in the frame on the pool, drawn down to the last complete level; a cache of 4096 tiles (142 MB), not the 2048 recommended; closest distance 50 m, target and eye on the drawn ground; constants in the code; not frozen during M4d; the 2D map shows the cells alone; S46 split into S46 (seed, detail library, tests) and S46a (drawing).
  - **Tried** (in memory, nothing written; `out/s43/plains/runs/n512-every10000/t99.lmsnap`, 512² at 100 m, 990 kyr): with the exact mean the centre is off by 3.0 m rms, over 12 m in 1 % of dry cells and 38 m at worst (4.4, 17 and 52 m with plain averages at the borders); ground over 30 degrees goes from 9.5 % to 16 %; 4 % of cells dip below their lowest neighbour. A tile's vertex mean is off by 17, 1.1, 0.07 and 0.004 m at worst with 2, 8, 32 and 128 vertices per cell. Tied noise has a mean of 0 over every cell; free noise leaves 28, 10 and 4 % of its rms at 2, 4 and 8 lattice cells per cell.
  - **Written:** `IMPLEMENTATION.md` (M4d has 11 steps; S46 and S46a with their choices), `STATUS.md`; the plans `docs/plans/s46-plan.md` and `docs/plans/s46a-plan.md` on their step branches.
  - **Reviews:** `/code-review medium` on the documents and both plans, 5 findings, all fixed in the plans (three tests would have integrated every cell of `check-64` at level -10, hours in debug; the eye was held above the finest level while a coarser one is drawn; tiles of floors left behind could keep the finest level out of the cache; a quick turn loses the finest levels, now with tiles made outside the view and a measured turn; a level -1 patch was culled by a range that left out the cells' heights). The fixes were not reviewed again. `/simplify` skipped (under 500 lines).
  - Models: one session, Fable (saved effort), advisor off. Review rounds before approval: (filled in at approval).
  - Not checked: nothing was built; the tile time (0.5 to 1 ms), the tiles a view needs (700 to 1600 at 1920 x 1200) and the tiles a turn needs (23 per degree) are estimates; whether the 50 m octave shows the cell grid; the roughnesses have no source.
