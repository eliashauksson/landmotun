# Status

Read this first after a break. Claude updates it at the end of every step. Step numbers refer to the entries in `HISTORY.md`, the full record of each step.

## Current step

S29 is merged into `main`; S30 is next. M0, M1, M1b, M2 and M3 are complete (tags `m0`, `m1`, `m1b`, `m2`, `m3`). M4's steps are approved (2026-12-05).

## Done

- Step 0: build tools and SDL3 dependencies installed (CMake 4.2.3, Ninja 1.11.1, GCC 13.3).
- S1: repository and build skeleton.
- S2: tests, grid type, random numbers. 20 tests.
- S3: image output and a Python check. 29 tests. Closes M0.
- S4: gradient noise. 43 tests.
- S5: config reader. 72 tests.
- S6: terrain generation. 99 tests.
- S7: snapshots. 120 tests.
- S8: window, OpenGL and UI. 120 tests.
- S9: 2D map view. 131 tests.
- S10: controls, probe, save and load in the app. 138 tests.
- S11: M1 checks, model card, large maps, less shimmer. 138 tests. Closes M1.
- S12: vector and matrix math. 155 tests.
- S13: terrain mesh and orbit camera. 167 tests.
- S14: lighting and true scale. 172 tests.
- S15: haze, sky and screenshot. 181 tests. Closes M1b.
- S16: boundaries and depression filling. 198 tests.
- S17: flow directions and drainage order. 217 tests.
- S18: drainage area, discharge and water ledger. 230 tests.
- S19: river and lake display. 250 tests. Approved 2026-12-01.
- S20: independent check and timing. 254 tests. Approved 2026-12-01.
- S21: buffer and M2 review (documents only). 254 tests. Closes M2. Approved 2026-12-01.
- S22: time steps, uplift and the command queue. 270 tests. Approved 2026-12-01.
- S23: implicit stream power, n = 1. 281 tests. Approved 2026-12-02.
- S24: analytic checks, then n ≠ 1. 293 tests. Approved 2026-12-03.
- Stricter checks (between S24 and S25): warnings are errors in debug, and `ctest` runs the Python checks. 301 tests. Approved 2026-12-03.
- S25: geological mode in the app (a worker thread, `lm_session`, ThreadSanitizer preset). 309 tests. Approved 2026-12-03.
- Settings help (between S25 and S26): a (?) beside every setting and an F1 Help window; CLAUDE.md's review checks changed. 313 tests. Approved 2026-12-04.
- S26: hillslope diffusion (`[hillslope] diffusivity_m2_per_yr`, explicit substeps; lake, sea and outlet cells fixed). 331 tests. Approved 2026-12-04.
- S27: time-step and resolution study (`docs/studies/s27-timestep-resolution.md`), the model card `docs/models/stream-power.md` and `lmcli run --routing`. 333 tests. Approved 2026-12-04.
- S28: buffer and M3 review (four long pieces split, a test for the shaders' copied constants, M4 drafted). 335 tests. Closes M3. Approved 2026-12-04.
- Speed step (between S28 and S29): threads, a radix heap in both floods, water computed once per ground in the app, release `-O3`; Generate and the app's runs about 3× faster, `lmcli run` about 2×, results unchanged. The app's peak memory is about as before it. 346 tests. Approved.
- README (during S29): `README.md` with pictures in `docs/images/`; CLAUDE.md gained check 8 (keep the README current). 346 tests. Approved 2026-12-05.
- S29: river deposition (`[erosion] g`, 0 by default) in the implicit solve with Gauss-Seidel passes, bedrock and sediment as two layers, and a rock ledger over both; `g = 0` without creep keeps M3's bits. 367 tests. Approved 2026-12-05.

## Not yet checked

- By eye in the app, S19: rivers in 2D and 3D, the water and overlay controls, the log-area view, a closed edge, the probe (full list in S19).
- By eye, S23 and S24: the hillshade and rivers of an eroded map (`out/s23/rel.lmsnap`, `out/s24/def.lmsnap`, `def2.lmsnap`, not committed).
- In the app, with no result reported: S16 (the all-closed message, loading an older snapshot), S18 (the rain field), S22 to S24 (the new fields; Save and Load were not exercised in S22 and S24).
- Generate, Save, Load and Export at 16384² in the app (S11, S15); memory in the app was not measured (S19).
- The paths where the GPU cannot make the lake, water, drainage or river link texture (S16, S19).
- The lag case: a river mouth left below a lake level raised by uplift (S23; at n ≠ 1, S24).
- A step with a clamp or with `z_up <= b` in the Python check: on `check-64` neither occurs, so only the C++ tests cover them (S24).
- S25 in the app: the user reported the checks as good, without results per item. Not tried by eye: right-dragging against the map edge during a run (changed after those checks). Not measured: memory during a Generate on the worker at 4096²; anything at 16384² (S25).
- Settings help, in the app: the (?) tooltips, F1, the Help window's place and size (also in a low application window) and its search. The help texts' claims about behaviour have no test.
- S26 in the app: the Hillslope row, its (?) and F1 entry, and its lock while playing.
- By eye, S26: the hillshade of `out/s26/def.lmsnap` (not committed).
- S26: nothing run at 16384². How much of diffusion's input comes from dry outlet cells and how much from water surfaces was not measured.
- S27: no time step below 1000 yr at 1024², and its runs not steady at 1 Myr; one seed and one set of rates; the slope-area plot (`out/s27/slope-area.png`, not committed) not looked at by the user as far as reported.
- S28: the app's keys and mouse after the split (V, F1, F12, drags, wheel, Home, play) were not tried by eye, and no test covers them; nor was the overlay combo's own row in 3D.

- Speed step, in the app: Generate, Play and Load by hand, and whether the window stays responsive during a Generate or a run at 4096². No `ctest` covers the texel arrays of `MapRenderer::upload`, now built on threads (`--check-shading` OK at 512² and 4096², but it draws no water or rivers). Nothing run at 16384², and no machine or compiler other than this one.

- S29, by eye in the app: the `g` row, its (?) and F1 entry, and Save, Load and Export of a world that holds sediment. No run produced a negative flux, so the allowance for it, and the shallow pit it could leave (NEGATIVE FLUX, `sim/erosion.hpp`), have not been exercised.

## Known limits

- Results depend on cell size and are not converged at 200, 100 or 50 m: with creep, channels get steeper as cells shrink, and without it heights still grow. Large steps (10 000 yr at 100 m or finer) give clearly different maps. No step below 1000 yr was run at 50 m, and its runs were not steady at 1 Myr (S27, `docs/studies/s27-timestep-resolution.md`).
- Lake cells never erode: under uplift, a lake whose spill erodes faster than uplift raises it disappears, because the lake bed rises and the spill does not (S23).
- Newton makes the erosion stage about 4× slower at n = 2; for n < 1, cells with a large G bisect (S24).
- The snapshot reader (Load, `lmcli`) holds the whole file while filling the fields, so its peak memory is about twice the file size; since S19 a file at 4096² is 671 MB (S7, S19).
- After `lmcli run --from`, the saved config text is the run's config: its `[terrain]`, `[climate]` and `[uplift]` need not describe the world, and the app's panel shows them after Load (S22).
- The 3D view's drawing limits: no ground collision, aliasing with a stride above 1, water sloping on coast triangles, haze never reaching 100 %, thin and shimmering far river lines, river gaps at diagonal lake steps (S13 to S15, S19).
- The 3D camera holds its target height during a run, so a zoomed-in camera can end up under rising ground until a pan or Home; the first pan after a run moves the view up or down to the ground at once. No test covers the app's seating of the target (S25).
- Quitting waits for the step, picture or new map in progress (a few seconds at 4096² while playing). The upload stays on the UI thread and stalls the window (about 0.4 s at 4096²). At 4096² a run shows a picture every 5 to 6 s (17 s before the speed step), with a peak memory of 3.0 GiB (2.9 before): the picture and the worker share the water. Scaled to 16384², the app would need about 48 GiB (46 before), more than this machine has (an estimate).
- Play and Step are refused if any panel section is invalid, also one the run does not use (S25).
- Creep into the sea or a lake is gone, and so is what rivers deliver to the sea or an outlet; lakes take no river sediment and the ground under them does not diffuse (S26, S29; S30 and S32).
- Two layers cost time and memory also at `g = 0` (S29, on battery, `main` as built just before): with the default config `lmcli run` takes 20.1 s against 17.7 s for 300 steps at 512², and at 4096² 28.0 s against 25.6 for 5 steps, with a peak of 1.71 GiB against 1.44. In a 90 s `--play` of the app at 4096² a step took 2.1 s against 1.4 and the peak was 3.01 GiB against 2.96 (measured before the last cleanup, which made `lmcli` slightly faster). With `deposition_tolerance` 1e-4 (release, on mains power, 300 steps of the default map at 512²) the erosion stage takes 12 ms a step at g = 0, 46 at 0.1, 96 at 1 and 120 at 2, with 4.1, 8.9 and 11.2 passes on average and at most 5, 9 and 12; at 4096², 0.8 s a step at g = 0 and 9.5 s at g = 1 (13 passes, 5 steps).
- Deposition (`g > 0`) costs several passes a step, and a large `g` with a long step is refused at the pass limit; convergence is not proven for the form used (the paper's proof, `g ≤ 1` and n = 1, is for its own grid form), so it rests on the cases tried (S29). The most seen in a case that converged: 59 of the 100 allowed passes on `check-64` with n = 1, `k = 1e-4`, `g = 3`, 10 000 yr steps and no uplift, over 500 kyr (41.7 on average).
- The passes' tolerance is looser than `U * dt` alone would make it where the first pass moves heights by more than that (S29, `PASSES` in `sim/erosion.hpp`). Against a build with tolerance 1e-8 on the default map at 512², the first step of a new world ends within 0.11 mm (g = 0.1, 1 and 2; steps later in a run were not compared at this tolerance), and 300 kyr at `g = 0.1` within 0.75 m, no cell off by more than 1 m, mean difference 0.15 mm. Other maps and settings were not compared.
- A water surface can give rock back to a shore cell that erosion brought below it within the step; the ledger counts it as an input (S26).

## Conventions (later steps depend on these)

- **The noise definition is frozen** (written out in `src/sim/noise.hpp`): lattice hash, 16-entry gradient table, quintic fade, blend order. Changing any of it changes all generated terrain and breaks golden hashes. Pinned values in `tests/test_noise.cpp` come from a separate Python version written from the header (not committed).
- **Noise range:** |n| <= sqrt(2)/2 for a single octave.
- **A year is 365.25 days** (`lm::seconds_per_year`, `core/units.hpp`). Every per-year rate uses it, S20's Python too.
- **The drainage definition is frozen** (written out in `src/sim/drainage.hpp`): cell counts, area = count * (dx * dx), discharge = area * (rain_m_per_yr / seconds_per_year), in that order of operations. S20's Python must reproduce it.
- **Drainage is derived state,** like fill and routing. `drainage_area_m2` and `discharge_m3_s` in a snapshot are records for tools that read it; `world_from_snapshot` ignores them, so anything that needs drainage recomputes it.
- **Conservation is checked with `lm::Ledger`**, whose sums are compensated; plain summation misses the 1e-12 water target. Add up the two sides separately, so that a residual of 0 means something. Never build with `-ffast-math`.
- **The fill is derived state:** it follows from the ground and the boundary, is not saved, and belongs to the map (`MapData`), not the panel. Anything that changes the ground must fill again.
- **Lakes are `lake_depth > 0`**; sea has depth 0. `base_level` is sea plus outlet cells, and a step holds those fixed.
- **The routing definition is frozen** (written out in `src/sim/flow.hpp`): ε, the seeds and queue order, the ε rule, the D8 slope and tie-break, donor order and stack order. S18 sums along the stack, S20's Python must reproduce the rules, and M3's solver uses the stack.
- **Roots of the stack are exactly the base-level cells.** The stack goes upstream when walked forwards; S18 accumulates by walking it backwards.
- **`FlowRouting::surface` is for routing only.** Its slopes across lakes and flats are made by ε (ε per cell, so 1e-8 at `dx` = 100 m) and are not physical, so erosion must not take slopes from it.
- **`tools/python/check_routing.py` is the second definition** of the fill, routing and drainage. `ctest` runs it on a `lmcli route configs/check-64.toml --save <file> --routing` snapshot and on the same map after a 10 000 yr `lmcli run ... --routing` (tests `python: check_routing.py on check-64` and `... on a run of check-64`); for any other config, run it by hand. It takes the rain from the snapshot's scalar, and from the config text only in a file without one. A change of definition goes into the headers first, then into the script from the headers.
- **Routing is derived state,** like the fill: it follows from the ground and the boundary. `route_flow` needs the fill of the same ground, and checks only that the grids match.
- **Config keys:** every key is required; there are no defaults in C++. A step that adds a key updates every file in `configs/`, the struct, the schema in `src/io/config.cpp`, `parse_config` (with its range check), `format_config`, `check_config`'s finite check (for `f64`), the app's panel (`settings_section`) and the help table (`src/io/settings_help.cpp`). The accepted values are defined in `parse_config` (some `lm_sim` functions check their arguments again; the app also limits loaded grids to 2..16384 cells per side, `load_map`). `check_config` validates an in-memory `Config` by formatting and parsing it. The help table restates the ranges as data; tests `settings help covers every config key` and `settings help ranges match parse_config` hold it. Its texts, the model cards' tables and the comments in `core/config.hpp` are copied by hand.
- **View controls and run settings need help too:** each has a help entry (`src/io/settings_help.hpp`, which says what has none) and a `help_marker` beside it. No test covers the app's own controls, and a changed behaviour needs its entry's text changed.
- **The app's map is one unit** (`lm::MapData`, `session/map_data.hpp`: world, elevation, config text and water). A new one is uploaded first and replaces the shown one only if that succeeds. Save and Export write the shown map and its own config text, never the panel's settings; once a world has been stepped, that text is the run's config (`lm::run_config`).
- **The simulation thread's rules** are written out in `src/session/sim_thread.hpp`: the worker owns the world it steps, each step is `lm::run` with one step, and a new map's world is stepped only after the app has it on screen (`adopt`). All GL calls stay on the UI thread. The stop hook does not run ThreadSanitizer: after a change in `src/session/`, in how the app talks to it, in `src/core/parallel.*`, or in or beside code that calls `parallel_for` or `parallel_invoke` (the thread test compares results, it does not find races), run `cmake --preset tsan && cmake --build --preset tsan && ctest --preset tsan`.
- **Exported `bedrock.pgm` needs a decision (S33):** `lmcli generate` passes `world.bedrock` to `write_exports` for a new world, which has no sediment; the app passes the ground, `bedrock + sediment`, and since S29 a stepped world can hold sediment.
- **The fBm definition is frozen** (written out in `src/sim/terrain.hpp`): octave draws, offsets, the Nyquist rule (octaves with wavelength < 2·dx are left out), and normalisation over all configured octaves. Changing it changes all generated terrain.
- **`relief_m` is a bound** (|z| <= relief_m), not the typical height range. With default settings, maps typically reach 0.5·relief_m, with a standard deviation of 0.17·relief_m. The share below 0 m is 49 % at the median but 25–79 % across 200 seeds (matters for sea in S14 and S16). The user kept this mapping after seeing these numbers.
- **Hillshade:** sun azimuth clockwise from north (default 315°, altitude 45°). Edge cells replicate neighbours. The map shader matches it (`landmotun --check-shading`).
- **PGM quantisation:** offset = min, scale = (max − min)/65535; scale 1 for a flat field.
- **Snapshot config text is a record only.** Loading restores state from the header values and fields and does not re-parse it, so keys added later don't break old snapshots.
- **The world RNG seeding is frozen:** `make_world_rng(seed) = Xoshiro256ss(splitmix64_mix(seed ^ 0x73696d5f726e6721))`. Never seed it with the terrain seed directly, which would reuse the fBm octave draws.
- **Snapshot compatibility:** version 2 is written; versions 1 and 2 are read. A new `f64` field or scalar keeps version 2. A layout change or a new type needs version 3. The reader requires the exact data offsets the spec gives. `world_from_snapshot` needs `bedrock`, `sediment` and the forcing scalars, and ignores other fields and scalars, so a step that adds state to `World` must save and load it there, and decide what older files without it mean.
- **The forcing is world state** (`Forcing`, `sim/world.hpp`). `[uplift]` and `[climate]` only give a new world its starting values. Anything that uses rain or uplift for an existing world reads `world.forcing`, not the config; the app changes it only by queueing commands ("Apply uplift", "Apply rain"). A snapshot with neither forcing scalar (any version 1 file) gets the caller's fallback, which the caller must report; one with only one of them is refused.
- **Parallel code follows the rules in `src/core/parallel.hpp`,** which keep results the same for any number of threads. One pool on `std::thread`; no OpenMP (ThreadSanitizer cannot check it).
- **Both floods use `detail::FloodQueue` and `detail::seed_flood`** (`src/sim/neighbours.hpp`). The queue gives the (level, index) order of the routing definition, and takes only levels above the last one taken.
- **Water handed to a step must be of the world's current ground** (`advance`, `src/sim/evolution.hpp`); only edges and grid are checked. Only the app's worker does it (`src/session/sim_thread.hpp`, PICTURES): anything new there that changes or replaces the world must drop `water_`. The picture shares that water, so it is never changed, and `MapData::water` holds no routing surface or donors (`src/session/map_data.hpp`).
- **Release builds are `-O3`,** with `-ffp-contract=off` and without `-march=native` (`PLAN.md`: nothing CPU-specific). Link-time optimisation gained nothing (speed step).
- **The step, command and ledger rules** are written out in `src/sim/evolution.hpp` and `src/sim/commands.hpp`. Time is built up by adding `dt_s`, which is what lets a split run match a single one. Pending commands are not saved: whoever drives the run queues them again.
- **The river rules are in `sim/erosion.hpp`** (flux order, passes and tolerance, clamp order, the Newton iteration for n ≠ 1, and the one departure from the paper), **the step and the two layers in `sim/evolution.hpp`**. `tools/python/check_step.py` is the second version of one step and reproduces them bit for bit. `ctest` runs it on one step of `check-64` at n = 1, 2 and 0.5, at a diffusivity that needs several substeps, at g = 1 and 2, and from a ground with sediment at g = 1 (tests `python: check_step.py at ...`; `tests/CMakeLists.txt` makes those configs and that start from `check-64.toml`). For any other case, run it by hand on `lmcli route <config> --save A --routing` and `lmcli run <config> --from A --years <one step> --save B`. `erode_and_deposit` takes the area and the cell counts as arguments so that a test can supply its own.
- **`[erosion] n` is 0.5 to 4 and required.** n = 1 (exactly) is the direct formula and must stay bit for bit (a pinned hash; with g = 0 and no creep, S29 kept M3's bits). The stopping test comes before the bracket test in the Newton loop; do not swap them (see S24). K's unit is m^(1 - 2m) per year for every n.
- **The rock ledger counts both layers,** and what rivers deliver is the flux summed from the final heights, so it does not depend on the passes converging. Its limit is derived in `sim/evolution.hpp` (ITS LIMIT), with the ROUNDING sections of `erosion.hpp` and `diffusion.hpp`. A cell changed but not recorded shows up; a wrong formula does not (the tests catch that).
- **The diffusion rules are in `sim/diffusion.hpp`** (fixed and free cells, substeps, order of operations), with `check_step.py` as their second version. Sea, outlet and lake cells are fixed, measured at their water surface; creep into them leaves the system.
- **K, m, n, g and the hillslope diffusivity belong to the run's config,** not to the world: they are not saved in snapshots, and `lmcli run --from` reads them from its config. Base level is found again at the start of every step.
- **Snapshot checksums are CRC-32**, which Python checks with `zlib.crc32`. FNV-1a stays for golden hashes. Snapshots allow 1..65536 cells per side (configs allow 2..16384).
- **Python snapshot arrays are south-up:** `read_snapshot` returns shape `(ny, nx)` with cell `(i, j)` at `arr[j, i]`; plot with `origin="lower"`. This is the opposite of `read_pgm16`.
- **Images are north-up:** image row 0 is `j = ny−1`. `write_pgm16` flips rows itself; callers of `write_png8` must build their buffer north-up.
- **PGM sample meaning:** `value = offset + scale * code`.
- **Sidecar:** same path with `.toml` (`pgm16_sidecar_path()`), table `[pgm16]` with `file`, `nx`, `ny`, `scale`, `offset`, `dx_m`, `origin_x_m`, `origin_y_m`, `row_order = "north_up"`.
- **Python `read_pgm16`** returns file order, shape `(ny, nx)`: field cell `(i, j)` is `arr[ny-1-j, i]`.
- **The debug build treats our warnings as errors** (`LM_WERROR`, on in the debug preset only; third-party code never gets our flags). `ctest` includes the Python checks, so it needs `tools/.venv` (`tools/python/requirements.txt`).
- Tests that write files use `LM_TEST_TMP_DIR` (in the build tree), with a unique file name per test case.
- **Graphics boundary:** `lm_render` links `lm_core`, `lm_sim` (for `sun_direction` and the sun defaults) and glad, but not SDL, and its headers expose no GL types. Only `apps/landmotun` (and `lm_imgui`) link SDL. `lm_core`, `lm_sim`, `lm_io`, `lm_session`, `lmcli` and the tests link neither SDL nor GL.
- **Shaders** live in `shaders/` and are read at run time through the `LM_SHADER_DIR` compile definition.
- **`View2D` is the only screen <-> world transform.** The probe and later overlays use it. Its pixels are framebuffer pixels with y up (as `gl_FragCoord`); SDL/ImGui mouse positions are window units with y down.
- **Zoomed out, the map shows an average** of nearby cells' colours (`MapRenderer`'s mipmapped colour texture, built at upload). Where the GPU cannot make it (16384² on the Iris Xe), the map shows one cell per pixel and can shimmer.
- **The colour ramp exists three times** (`src/io/preview.cpp`, `shaders/map.frag`, `shaders/terrain.frag`); `tests/test_shader_copies.cpp` compares the stops. The ranges it spans are not tested: the preview spans the lowest to the highest ground, and so does the 2D map with water hidden; the 2D map with water shown, and the 3D view, span sea level to the highest. `terrain.frag` uses the ramp's grey for rock. After any change to the map shader, the ramp or the hillshade, run `landmotun --check-shading` (needs a GPU; `ctest` doesn't cover it, and it does not cover the 3D shaders).
- **The GPU elevation copy is float32, for display only.** Anything that reports values reads the double fields.
- **ImGui's GLSL version** is passed explicitly as `#version 460 core`.
- **The `tsan` preset runs our executables under `setarch`** with address randomisation off, since GCC 13's ThreadSanitizer aborts on this kernel otherwise. The app too: `setarch -R build/tsan/bin/landmotun`. Run that way it reports two findings inside system libraries (Mesa's shader thread, libdbus), seen in S25.
- **LeakSanitizer suppressions:** `LM_SANITIZE` builds of the app compile in `__lsan_default_options()`, which points at `tools/lsan.supp`. An `LSAN_OPTIONS` setting in a preset would not apply to a directly run app. Only `LSAN_OPTIONS=suppressions=...` replaces the file; other flags keep it. System libraries only, and only for leaks actually reported.
- **Testing the software-renderer guard:** `LIBGL_ALWAYS_SOFTWARE=1`.
- **Matrices** (`core/math.hpp`): column vectors (`M * v`), column-major storage (row r, column c is `m[c*4 + r]`), upload with `transpose = GL_FALSE`. World z is up (x east, y north, as in `View2D`). Eye space looks along −z with y up. `perspective` gives GL's default NDC z in [−1, 1].
- **Combine matrices in double** and convert only the product with `to_float_array`; world coordinates reach 1e5 m, where floats are 8 mm apart.
- **`inverse` rejects only an exactly zero determinant** or a non-finite result. A matrix singular only up to rounding gives meaningless numbers.
- **Orbit camera angles:** `azimuth_deg` is the compass bearing the camera looks along, clockwise from north (0 looks north from the south). `elevation_deg` stays in 1..89: `look_at` throws looking straight down or up with up = (0, 0, 1). For an exact top-down view, up = (0, 1, 0) with the camera straight above matches the 2D map's orientation. The app's `ViewState` keeps the 2D view and the 3D camera apart.
- **Keep the camera within its limits** (`core/view3d.hpp`): an exception ends the app, and `look_at` and `perspective` throw on bad input.
- **The 3D target's height** is `ViewState::target_level_m` (true metres), which the app sets from the double field (`seat_target`) only when the camera is fitted or panned and when Generate or Load shows a new map. A run's pictures must not move it: a camera rising with the land makes the sea seem to sink. Each frame the camera is given its `shown_height`; the camera functions never read the elevation field.
- **Drawn heights:** the 3D view draws each cell's `drawn_level` (sea level on sea, `z + lake_depth` on lakes, else `z`) times the exaggeration. Every height given to the camera functions (`HeightRange`, `ground_z_m`, `target.z`) must be a drawn one: `shown_height` of the **filled** height, and `shown_heights` of the ground's range, which bounds it. `shown_height` assumes sea level is 0 (a `static_assert` holds it). Exaggeration is a view setting, kept in `ViewState`; it is not saved in configs or snapshots.
- **The lighting normal exists twice**, in `mesh_normal` (`core/view3d.cpp`) and `shaders/terrain.vert`, and so do `drawn_level` and `vertex_water_depth` (with `shown_height`'s sea lift as the fallback without a water texture); change both together. `ctest` covers only the C++ ones.
- **Sea and lakes reach the GPU as one texture** of water values (`core/view3d.hpp`: -1 sea, depth on lakes, 0 dry), which both views read. Do not guess sea from the float elevation.
- **The 2D water, river and area colours** are in `shaders/map.frag` only. The 3D view draws sea, lakes and rivers in one colour (`water` in `terrain.frag`).
- **The two views draw rivers differently.** Both show drainage area >= threshold and never start a river on sea. 2D (`shaders/map.frag`) colours cells, and not lake cells while water is shown. 3D draws segments from cell to receiver on dry ground; which cells have one is `river_link_byte` (`core/view3d.cpp`), computed on the CPU at upload, lake outflow included.
- **The 3D river coverage rule exists twice**, in `river_coverage` (`core/view3d.cpp`) and `shaders/terrain.frag`; change both together. `tests/test_shader_copies.cpp` compares the constants and direction codes (it reads `const <type> <name> = ...;` from the shader's text, so keep them written so); the formula is covered by `ctest` only in C++.
- **Mesh vertices are at cell centres**, every stride-th cell and always the last, so the mesh ends half a cell inside the 2D map's edge. The rule exists twice, in `mesh_vertex_cell` (`core/view3d.cpp`) and `shaders/terrain.vert`; change both together. `ctest` covers only the C++ one.
- **3D precision:** vertex x and y are relative to the centre of the cell under the camera's target (the anchor). The shader subtracts cell indices as integers, and the large offset goes into the double matrix (`view_projection`).
- **The haze rule exists twice**, in `haze_amount` (`core/view3d.cpp`) and `shaders/terrain.frag`; change both together. `ctest` covers only the C++ one. Anything else drawn in the 3D view should be hazed by the same rule (S19's water is part of the terrain shader).
- **The sky's horizon colour is also the haze colour.** Both sky colours are written once, in `render/terrain_view.cpp`.
- **Screenshots are scene only:** `main.cpp` takes them after the map or 3D view is drawn and before ImGui. Anything that must appear in them has to be drawn before that point.
- **Texture names change on every upload.** Ask `MapRenderer` for them at each draw and never keep them.
- **Depth test:** only `TerrainRenderer::draw` turns it on, and it turns it off again. The 2D map and ImGui are drawn without it.

## Next action

S30, lakes fill (`IMPLEMENTATION.md`), on a new `step/s30-...` branch.

## Open questions

- Waiting for the user: the repository is private and has no licence file; `README.md` names none. Choose a licence before sharing it (README work, 2026-12-05).
- Further speed (speed step, 1024²): the two floods are the floor (about 0.13 s of a 0.23 s step, side by side). Erosion, drainage counts and diffusion run on one thread (about 0.07 s of the step); threading them bit for bit would need their ledger terms buffered and summed in order. A GPU (float32 on the Iris Xe) or other changes that alter results were ruled out for that step (user, 2026-12-04); the GPU decision stays at G1.
- Speed and memory left over (speed step): lake depth, drainage area and discharge are stored though they could be computed again exactly (about 0.25 GiB at 4096² per copy of the water, estimated); the app holds several copies of the world, and diffusion a full working copy where two rows would do (a few hundred MiB, estimated; better looked at in or after M4, which adds sediment); Export at 4096² takes about 10 s in `lmcli generate`, mostly writing the PNGs, one after another; the first step after Generate or Load computes its water again.
- Deltas and moving coasts (asked for by the user, 2026-12-03) are M4 (`IMPLEMENTATION.md`; decisions in `PLAN.md`). Research notes are in `out/research/` (not committed, claims not re-checked). Choices left open are listed under each step.
- Long on purpose (S28), one reason per group: `write_snapshot`, `read_snapshot` and `lmio.read_snapshot` follow the file format top to bottom; `MapRenderer::upload` and `draw_pass` and `TerrainRenderer::draw` are straight-line GL setup; `accumulate_drainage` and `diffuse_hillslope` each follow one written definition; `main` in `check_routing.py` reads against the headers.
- Kept (S28): `Drainage::upstream_cells` (the drainage definition's count, read by tests); no shared settings struct for `run`/`advance` and no shared same-grid helper (no need yet; the copies compare different things); `check_step.py` repeats `check_routing.py`'s fill-to-drainage calls; test files each read files their own way.
- Not done, if wanted: the worker keeps extra copies of the world (a new map carries two); diffusion's full copy of the heights (8 bytes a cell, 2 GiB at 16384², every step) could be a two-row buffer (bit identical in a throwaway benchmark), and a byte mask for fixed cells gained about 8 % there; the "stored config not used" list could come from the schema; the study runs one case at a time (about 55 min) and repeats its 176 one-step probes on every analysis.
- The river constants in `terrain.frag` could be passed as uniforms, as the haze ones are, which would remove those copies instead of testing them (noticed by `/simplify`, S28).
- S29, speed and memory not done: the passes recompute F in every pass (caching it, 8 bytes a cell when g > 0, cut the erosion stage by 45 % at 512², g = 1, n = 1 in a throwaway build); the three working fields are allocated every step (a workspace kept by `run` saved about 0.1 s a step at 4096²); `after_uplift` could be recomputed from the layers instead of stored (134 MB at 4096², at some cost in time).
- S29, for a buffer step: `StepReport` and `RunResult` copy `ErosionReport` field by field; `check_erosion_overflow` (`evolution.cpp`) repeats the F and G of `erosion.cpp`; erosion's `h_up` is `ground + rise`, and building it as the layers' sum would simplify one rounding term but change last bits; the "rise on every cell that is not base level" loop is written twice in `evolution.cpp`. `settings_section` and `run` are now 61 lines, `diffuse_hillslope` 63.
- S29: a step refused at the pass limit late in a long `lmcli run` saves nothing, and the message does not name the step or time.
