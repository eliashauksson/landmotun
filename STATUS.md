# Status

Read this first after a break. Claude updates it at the end of every step. Step numbers refer to the entries in `HISTORY.md`, the full record of each step.

## Current step

The time-step step is done and merged into `main`; next comes S37. M0, M1, M1b, M2 and M3 are complete (tags `m0`, `m1`, `m1b`, `m2`, `m3`). M4's steps are approved (2026-12-05).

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
- Check-up (between S29 and S30): "Not yet checked" emptied. 16 app items passed by hand; 7 entries closed or moved to Known limits. No code changed. Approved 2026-12-06.
- S30: lakes fill. 383 tests. Approved 2026-12-06. A lake keeps what rivers and creep bring it, up to its volume, at every g (`src/sim/lakes.hpp`); `docs/studies/s30-lakes.md`.
- App smoke run (between S30 and S31): `landmotun --smoke` drives the real window with SDL events (19 checks; needs a GPU, not in `ctest`); `lm::world_difference`. 384 tests. Approved 2026-12-06.
- S31: uplift map. 404 tests. Approved 2026-12-07. Uplift per cell is the rate times a factor map made once from the starting coast (`[uplift] fade_inland_m` 2 km, `fade_offshore_m` 5 km; `src/sim/uplift.hpp`), saved with the world and shown by a 2D overlay and the probe.
- S32: deltas (`[delta]`, `sim/deltas.hpp`): the sea keeps what rivers and creep bring; only what lands on outlet cells leaves. 418 tests. Approved 2026-12-07.
- 3D shading check (between S32 and S33): `landmotun --check-shading` also compares the 3D shaders with a CPU picture on five scenes; the 3D look and river constants are uniforms. 418 tests. Approved 2026-12-08.
- S33: sediment and bedrock differ (`[erosion] k_sediment`, `g_sediment`, blended by cover, `sim/erosion.hpp`), shown by a 2D overlay, the probe and a 3D sand tint; export writes `ground.pgm` and `sediment.pgm`. 430 tests. Approved 2026-12-08.
- S34: rock hardness (`[geology]`, `sim/geology.hpp`): bedrock in tilted, folded layers of hard and soft rock, saved with the world, shown by a 2D overlay and the probe; on in the default config. 446 tests. Approved 2026-12-08.
- S35: slope collapse (`[landslides]`, `sim/landslides.hpp`): ground above its material's slope limit slides, runs out downhill and settles, conserving volume; on in the default config (0.6 sediment, 0.8 soft rock, 1.5 hard rock). 458 tests. Approved 2026-12-08.
- S36: sediment study over time steps and cell sizes and a comparison with real land (`docs/studies/s36-sediment-real-land.md`), a model card (`docs/models/sediment.md`), `lmcli route --heights`. Found: results depend strongly on `dt`, and hillslopes are far steeper than real ones (Open questions). 465 tests. Approved 2026-12-08.
- Time-step step: the dependence on `dt` fixed by splitting each river step at material boundaries. 475 tests. Approved 2026-12-09.

## Not yet checked

- `landmotun --smoke` sees only that the app's paths run and the views match the view functions, not how anything looks; it does not click the panel's buttons (their `*_action` functions are called); not run on X11 (smoke run).
- The uplift overlay, the probe's uplift line, the two fade rows and the log drainage area overlay (its shader code was shared with the uplift overlay) by eye: approved without results reported (S31).
- Peak memory with the uplift map against `main`, in `lmcli` and the app; anything at 16384² with it (S31).
- The two delta rows of the panel and their help, by eye (S32).
- Memory and time with deltas at 4096² and 16384² (S32).
- `landmotun --check-shading` on any GPU or driver but this machine's Intel Iris Xe with Mesa (3D shading check).
- The sediment overlay, the probe's bedrock and sediment line, the 3D sand tint and the two sediment rows with their help, by eye: approved without results reported (S33).
- Memory and time of the sediment texture at 4096² and 16384² (S33).
- The rock hardness overlay, the probe's rock line, the `[geology]` rows with their help, and whether hard rock stands out in a default run: approved without results reported (S34).
- Rock layers on other seeds and settings; their memory and time at 4096² and 16384² (S34).
- Landslides by eye (cliffs on hard rock, debris aprons, no grid patterns), their panel rows and help, and `sediment_slope = 0` in the app: approved without results reported (S35).
- Landslides: the sweep limit was never reached, so the left-over report has not appeared; no other seeds; the app's memory at 4096² and anything at 16384² (S35).
- The elevation tiles' absent-tile case (a degree of open ocean, taken as sea) has not run: every region had all its tiles. (S36).
- Time-step step: no run in the app; the new dt comparison is one map, one seed and one set of rates; how much of the g = 1 difference that remains comes from the held coefficient; the README pictures were not retaken: a 500 kyr default run drawn in Python from both builds looks much the same (larger sea, fewer sediment specks in the uplands), but they were not compared in the app.
- Real land has far more closed depressions than our maps; the cause is not known, nor is what the odd rounded patches in some hillshades are, and the regions were not checked for dams or mines (S36).

Otherwise nothing: the check-up step (2026-12-06) closed or moved every earlier entry.

## Known limits

- Results depend on cell size and are not converged at 200, 100 or 50 m: with creep, channels get steeper as cells shrink, and without it heights still grow. Large steps (10 000 yr at 100 m or finer) give clearly different maps. No step below 1000 yr was run at 50 m, and its runs were not steady at 1 Myr (S27, `docs/studies/s27-timestep-resolution.md`).
- Lake cells never erode: under uplift, a lake whose spill erodes faster than uplift raises it disappears, because the lake bed rises and the spill does not (S23).
- Where a lake fills, its bed is a flat at the spill level, and creep and uplift leave pits of millimetres to decimetres in it, which the next fill finds as lakes and fills again, one step on and one off. The water routing across the flat follows them: on a 32 kyr default map, the flow direction of a former lake cell changed in 3.8 of 6 steps, against 0.05 elsewhere, so the river below a vanished lake switches course fast. The 2D and 3D views draw no lake shallower than 0.5 m (`render/map_view.cpp`); the routing is not changed. S32 left it as it is (decided 2026-12-07): the deltas act only in the sea (S30).
- Newton makes the erosion stage about 4× slower at n = 2; for n < 1, cells with a large G bisect (S24).
- The snapshot reader (Load, `lmcli`) holds the whole file while filling the fields, so its peak memory is about twice the file size; since S19 a file at 4096² is 671 MB (S7, S19).
- After `lmcli run --from`, the saved config text is the run's config: its `[terrain]`, `[climate]` and `[uplift]` need not describe the world, and the app's panel shows them after Load (S22).
- The 3D view's drawing limits: no ground collision, aliasing with a stride above 1, water sloping on coast triangles, haze never reaching 100 %, thin and shimmering far river lines, river gaps at diagonal lake steps (S13 to S15, S19).
- The 3D camera holds its target height during a run, so a zoomed-in camera can end up under rising ground until a pan or Home; the first pan after a run moves the view up or down to the ground at once. No test covers the app's seating of the target (S25).
- Quitting waits for the step, picture or new map in progress (a few seconds at 4096² while playing). The upload stays on the UI thread and stalls the window (about 0.4 s at 4096²). At 4096² a run shows a picture every 5 to 6 s (17 s before the speed step), with a peak memory of 3.0 GiB (2.9 before): the picture and the worker share the water. Scaled to 16384², the app would need about 48 GiB (46 before), more than this machine has (an estimate).
- Play and Step are refused if any panel section is invalid, also one the run does not use (S25).
- What rivers, creep and slides bring to an outlet cell is gone; the ground under a lake or the sea does not diffuse, and creep from a lake's or the sea's surface onto a shore counts as diffusion input, not taken from the lake or the deltas (S26, S29, S30, S32).
- Only what a delta fan puts on the outlet cells leaves the map, counted above a floor no deeper than the cell the fan reached each from (`sim/deltas.hpp`, FILL), and nothing for ground beyond: 0.2 % of the fans' volume on the default map over 100 kyr, 0.5 % over 500 kyr (S34), so the sea fills (S32; the user chose this after seeing 65 % lost by stopping the whole fan and 46 % with the edge cells' own depth).
- A fan in a pocket that only outlet cells lead out of has no height limit (highest seen 57 m on a 256² run, before the inside floor; not measured since).
- Delta land rises by the uplift map's factor of its cell, made from the starting coast; straight-line distance gives islands no shadow (S32).
- Two layers cost time and memory also at `g = 0`: about 10 to 14 % more time per `lmcli run` (512² and 4096²), 19 % more peak memory in `lmcli` at 4096² and 2 % in the app (S29; numbers in `docs/studies/s29-measurements.md`).
- Deposition (`g > 0`) costs several passes a step (about 4 to 11 on average at g = 0.1 to 2, and a step 12× slower at g = 1 than at g = 0 at 4096²). A large `g` with a long step is refused at the pass limit. Convergence is not proven for the form used, so it rests on the cases tried (S29; numbers in `docs/studies/s29-measurements.md`).
- The passes' tolerance is looser than `U * dt` alone would make it where the first pass moves heights by more than that: 0.11 mm on the first step, up to 0.75 m after 300 kyr at `g = 0.1`, against a tolerance of 1e-8 (S29, `PASSES` in `sim/erosion.hpp`; other maps and settings were not compared; details in `docs/studies/s29-measurements.md`).
- A water surface can give rock back to a shore cell that erosion brought below it within the step; the ledger counts it as an input (S26).
- The lag case (a river mouth left below a lake level raised by uplift) has never been built: at n = 1 with one K it cannot occur, and at n != 1 nothing was tried (S23, S24; check-up).
- `check_step.py`'s clamp and `z_up <= b` branches are reached by no run: five more runs on `check-64` (k up to 3e-2, n = 0.5, 1 and 2, g up to 2, uplift up to 0.02 m/yr, one step after 30) hit neither and matched bit for bit. Only the C++ tests cover them (S24; check-up).
- Not measured: how much of diffusion's input comes from dry outlet cells and how much from water surfaces (S26), and whether a negative flux ever occurs, so its allowance and the shallow pit it could leave (NEGATIVE FLUX, `sim/erosion.hpp`) are unexercised (S29). Neither has a counter in the code; no run of S29 or the check-up showed a negative flux. A 1024² run at g = 1 since did: lowest flux -0.00037 m before steps were split and -0.0011 m after (time-step step).
- 16384² on the command line (release, check-up): Generate with `--save` 2:49 and 14.7 GB peak (4.3 GB snapshot); loading it and running one 1000 yr step 2:29 and 26.4 GB peak, of 31 GB with no swap. A larger map would not fit. The app at 16384² was not tried.
- Steps shorter than 1000 yr (check-up): at 1024², 200 kyr of the default map at dt = 250 yr takes 4× as long as at 1000 yr and matches it closely (mean height 80.73 vs 80.62 m, rms difference 2.0 m of a 290 m spread, up to 168 m at a few cells, where a river may have moved). One seed and one set of rates; S27's runs are not steady at 1 Myr.
- Each cell takes its `g` from the sediment on it at the start of the step, so a step that cuts through a cover keeps it to its end; `k` follows the material within a step. The 1 m of full cover (for `g`) and the default `k_sediment = 2·k` have no source (S33).
- A split step is two or more implicit steps, so it cuts further than one of the same length would with one material; where F is large a cell under a harder cover can end slightly below a bare one. What a step deposits is not part of the column it splits through, so on a bare cell it is cut at the rock's `k` (time-step step).
- With deposition, one long step can be further from many short ones than before steps were split: in a five-cell channel with a 0.2 m cover at g = 1, the error was 0.2 to 1.7 times the drop in three of four settings (0.1 to 0.24 before), while at g = 0 it is 0.004 to 0.05 (0.12 to 0.32 before). Whole maps at g = 1 with the default materials depend far less on `dt` than before (time-step step).
- With deposition, a cell's split is made once a step from its first solve's receiver height and without deposition, so it can miss or overshoot a boundary: from 500 to 5000 yr exported rock at g = 1 differs by 11 % (256²) and 26 % (512²). Some settings at g = 2 that converged before are refused, and the reverse (time-step step, `docs/studies/time-step.md`).
- Rock is hard or soft only, in layers of our own making with no faults, and rivers cut each at its own `k` within a step. The `[geology]` defaults have no source for this map; `hard_k_factor = 0.2` was chosen by eye from runs (S34).
- Landslides: every cell over its limit fails in every step, with no trigger. The limits have no source for this map. A cell keeps the rock limit it starts the step with, so a slide that exposes softer rock can leave it too steep until the next step. Slopes under lakes and the sea are not limited. Debris is dropped by a share per cell, so how far it runs depends on cell size, and the same slopes do less on coarser cells (almost nothing at 200 m). Excess left at the sweep limit stays for later steps (S35).
- The S27 study script runs with landslides off, to stay comparable (S35).
- Export no longer writes `bedrock.pgm`; one left from an earlier export stays in the folder, out of date (S33).
- The paths where the GPU cannot make the lake, water, drainage, river link or sediment texture (S16, S19, S33) have never run: this machine's GPU always can, and no test forces the failure. Moved here by the check-up.
- The S27 slope-area plot (`out/s27/slope-area.png`, not committed) was not looked at by the user; the user chose to skip it (check-up).

- The uplift map is made once from the starting coast and nothing sinks, so the sea floor rises where the factor is above 0 and coasts move out: the default map's sea falls from 33.8 % to 13.9 % at 500 kyr and 10.0 % at 1 Myr (S31, one material). With deltas and rock layers it is 20 % at 100 kyr and 0.6 % at 500 kyr (S34). With landslides too and 1000 yr steps (time-step step): 5.0 % at 500 kyr and 0.2 % at 1 Myr.
- With the default rock layers and two materials, results depend on cell size more than on `dt`: mean height 597, 650 and 696 m at 200, 100 and 50 m (time-step step).
- Against real land at 100 and 200 m cells, the median hillslope is 1.2 to 2.6 times and the 95th percentile 2 to 3 times too steep, and filled depressions are far fewer (S36, numbers from `docs/studies/time-step.md`).

## Conventions

Moved to `docs/conventions.md` (grouped by area: frozen definitions and routing; stepping, erosion and the ledger; config and snapshots; the app and its thread; rendering; build and tooling). Read the groups the step touches.

## Next action

The time-step step, between S36 and S37 (`IMPLEMENTATION.md`; added 2026-12-08): show the cause of the dependence on `dt` that S36 found, and fix it. Then S37, buffer and M4 review.

## Open questions

- S30, structure left for a buffer step (`/simplify`): capture sits inside FLUX and diffusion takes a nullable `LakeGroups*`; `LakeGroups` mixes layout with working space; a `LakeReport` struct would replace four parallel accumulators and the excess creep now folded into `diffusion_out_m3`; diffusion-only steps now route (a lake-free step could skip it); `find_lake_groups` allocates every step; `fill_lakes` 77 and `find_lake_groups` 66 lines; `least_sediment` and `total_sediment` could move to `tests/test_worlds.hpp`.
- S30, the exit nudge (`exit_nudge_ulps`) came from a review argument; no test distinguishes it (40 steps of terrain found no persistent rounding-deep lake with it off).
- S30, the `ctest` case "creep on two layers gives the ground M3 gave" compares only the steps before a pit forms (one step).
- Build hazard found in S30: an object with `#deps 0` in `ninja -t deps` is never rebuilt after a header change; `test_parallel` and `test_sim_thread` crashed under ASan until touched. Worth a check that no object has 0 deps.
- The flat-bed flicker (Known limits) is still open after S32; if it is fixed, look again at the 0.5 m drawing cutoff (`render/map_view.cpp`).
- S35, not built: creep still rounds bare rock and wears cliffs down; no random or triggered slides; no limit that depends on a face's height or cohesion; no debris flows.
- S35, speed and memory left by `/simplify` (estimates): `LandslideSpace` (41 bytes a cell) is made and zeroed in every step, outside the stage's timer (about 10 % of a 4096² run and 0.7 GiB of peak); it could borrow `step.surface` and `step.space` (256 MiB), leave untouched pages unzeroed, or be kept by `run`; `stable_height` could take the least neighbour per distance before adding.
- S35, structure left for a buffer step: debris shares the lakes' `creep` sum, so debris that overfills a lake is counted in `diffusion_out_m3` (with S30's entry above); the process configs are passed to `advance` and `run` one by one; `StepReport` copies `LandslideReport` field by field.

- Time-step step, left: split `g` as `k` is (not needed at the default g = 0); count what a step deposits as sediment in the column; a split that follows the passes while still converging; landslides keep the rock limit of the step's start.
- Time-step step, long for a buffer step: `erode_and_deposit` 75 lines (71 before) and `run_pass` 71 (60) in `sim/erosion.cpp`, `cell_height` in `check_step.py` 67 (44), each following one written definition top to bottom; `evolution.cpp` is 623 lines (618) and `check_step.py` 1247 (1137).
- S36, found by the comparison: hillslopes are steeper than on real land at 100 and 200 m cells (median 1.2 to 2.6 times after the time-step step). Candidates, untested: stronger creep, a channel head area below which stream power does not act, lower landslide limits.
- Waiting for the user: the repository is private and has no licence file; `README.md` names none. Choose a licence before sharing it (README work, 2026-12-05).
- Further speed (speed step, 1024²): the two floods are the floor (about 0.13 s of a 0.23 s step, side by side). Erosion, drainage counts and diffusion run on one thread (about 0.07 s of the step); threading them bit for bit would need their ledger terms buffered and summed in order. A GPU (float32 on the Iris Xe) or other changes that alter results were ruled out for that step (user, 2026-12-04); the GPU decision stays at G1.
- Speed and memory left over (speed step): lake depth, drainage area and discharge are stored though they could be computed again exactly (about 0.25 GiB at 4096² per copy of the water, estimated); the app holds several copies of the world, and diffusion a full working copy where two rows would do (a few hundred MiB, estimated; better looked at in or after M4, which adds sediment); Export at 4096² takes about 10 s in `lmcli generate`, mostly writing the PNGs, one after another; the first step after Generate or Load computes its water again.
- Deltas and moving coasts (asked for by the user, 2026-12-03) are M4 (`IMPLEMENTATION.md`; decisions in `PLAN.md`). Research notes are in `out/research/` (not committed, claims not re-checked). Choices left open are listed under each step.
- Long on purpose (S28), one reason per group: `write_snapshot`, `read_snapshot` and `lmio.read_snapshot` follow the file format top to bottom; `MapRenderer::upload` and `draw_pass` and `TerrainRenderer::draw` are straight-line GL setup; `accumulate_drainage` and `diffuse_hillslope` each follow one written definition; `main` in `check_routing.py` reads against the headers.
- Kept (S28): `Drainage::upstream_cells` (the drainage definition's count, read by tests); no shared settings struct for `run`/`advance` and no shared same-grid helper (no need yet; the copies compare different things); `check_step.py` repeats `check_routing.py`'s fill-to-drainage calls; test files each read files their own way.
- Not done, if wanted: the worker keeps extra copies of the world (a new map carries two); diffusion's full copy of the heights (8 bytes a cell, 2 GiB at 16384², every step) could be a two-row buffer (bit identical in a throwaway benchmark), and a byte mask for fixed cells gained about 8 % there; the "stored config not used" list could come from the schema; the study runs one case at a time (about 55 min) and repeats its 176 one-step probes on every analysis.
- S29, speed and memory not done: the three working fields are allocated every step (a workspace kept by `run` saved about 0.1 s a step at 4096²); `after_uplift` could be recomputed from the layers instead of stored (134 MB at 4096², at some cost in time).
- S29, for a buffer step: `StepReport` and `RunResult` copy `ErosionReport` field by field; `check_erosion_overflow` (`evolution.cpp`) repeats the F and G of `erosion.cpp`; erosion's `h_up` is `ground + rise`, and building it as the layers' sum would simplify one rounding term but change last bits; the two rise loops of `evolution.cpp` (S29) now both go through `CellRise` (S31). `settings_section` and `run` are now 61 lines, `diffuse_hillslope` 63.
- S29: a step refused at the pass limit late in a long `lmcli run` saves nothing, and the message does not name the step or time.
- S31, speed and memory left by `/simplify` (16384² figures are the review's estimates): the unchanging uplift map is converted and uploaded to the GPU with every picture, and copied with every `World` (2 GiB a copy; a shared pointer, as `MapData::water`, would do both); `squared_distance_to` runs on one thread (twice per Generate with a fade, 0.8 s each at 4096² in a throwaway benchmark) and `make_uplift_factor` holds about 6.5 GiB while it runs.
- S31, for a buffer step: `with_fade_keys` (`io/config.cpp`) splices the two keys into old config text, and another new key would need its own splice; which texture an overlay needs is written in `draw_pass` and `overlay_available`; the map's grid refusal in a step comes from building `CellRise`; the "no uplift map" sentence is written in `lmcli` and `map_data.cpp`. Long functions that grew: `upload` 100, `draw_pass` 82, `find_lake_groups` 67, `settings_section` 63.
- S34, speed and memory left by `/simplify` (not measured): `Geology::offset_m` (8 bytes a cell) is copied with every `World`; the app builds a double field of factors on the UI thread for every picture, though the overlay needs only hard or not; a step holds doubles for a two-valued factor; `check_geology` scans the offsets twice in an eroding step; the hardness texture is R32F where R8 would do.
- S34, long for a buffer step: `MapRenderer::upload` 119 lines and `draw_pass` 97, `settings_section` 73, `format_config` 72, `erode_and_deposit` 71, `parse_config` 70, `check_step_amounts` 62, `probe_section` 61; `apps/landmotun/controls.cpp` is 662 lines and `check_step.py` over 900. Which texture an overlay needs is still written in `draw_pass` and `overlay_available`; `TerrainRenderer::draw` is 86 lines and `Reference::shade` 73.
- S32 and S33, for a buffer step: `parse_stored_config` (`io/config.cpp`) holds splices into old config text (`[delta]`, the fade keys, the sediment's `k` and `g`, and since S34 `[geology]`); another new key would need one more.
- S32 review: `fill_lakes` still allocates after a step has begun to change the world (the delta stage does not), so a `bad_alloc` there would leave it half stepped (not seen).
- S32, long for a buffer step: `fill_fan` in `check_step.py` 108 lines (new, follows FILL and DEPOSITS top to bottom), `diffuse_hillslope` 75, `settings_section` 69, `run` 68, `format_config` 61; `check_step.py` is 829 lines (651 before).
- S32, left by `/simplify`: the ledger's extra rounding term in `apply_deltas` could become a sum of the sizes of all output terms in `run`; `RiverMouths::add` is a binary search per creep contact into the sea (not measured); the fans' list of queued cells could go; `Sea` in `test_deltas.cpp` could be built on `flat_world`; the ledger test of `test_deltas.cpp` takes 9 s in debug.
- 3D shading check, left by `/simplify`: `shading_check.cpp` makes its own water values and river link bytes, without SHALLOW LAKES (`render/map_view.cpp`), so a scene with a lake under 0.5 m would fail the check although no shader is wrong (its scenes keep lakes at 1 m or more). Moving `drawn_water` and the receiver-to-link-byte step into `core/view3d` would remove both copies. Its camera set-up repeats `TerrainRenderer::draw` on purpose. `Reference::shade` is 67 lines and follows `terrain.frag`'s `main`.
