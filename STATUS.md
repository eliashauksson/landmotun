# Status

Read this first after a break. Claude updates it at the end of every step. Step numbers refer to the entries in `HISTORY.md`, the full record of each step.

## Current step

The accuracy review (between S46e and speed step 2) is under way on the branch `docs/accuracy-review`: session 1 of 3 is done (2026-12-15), and `docs/studies/accuracy-review.md` says where it stands. S46e (river widths, accurate and scenic), the eighth step of M4d, is done and merged. M4b is complete (tag `m4b`), though rivers on plains still do not merge. E1 and M0 to M4 are complete.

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
- S37: buffer step and M4 review. Four bit-for-bit refactors (`sim/run.cpp`, `settings_controls.cpp`, `check_step.py` in five files, `drawn_water` once), every Not-yet-checked entry closed, Conventions merged, E1 drafted. 475 tests. Approved 2026-12-09; `m4` tagged.
- E1a: interface review. `advance` and `run` take one `Processes` struct; `docs/engine-api.md` says which client calls what and what is stable; results unchanged. 475 tests. Approved 2026-12-09.
- E1b: a script drives a world. `tools/python/drive_world.py` through `lmcli` and snapshot files, matching one run bit for bit; `lmcli run --command` changes uplift and rain. 476 tests. Approved 2026-12-10. Closes E1.
- M4b and M4c planned (2026-12-10, documents only): rivers and hillslopes, then meanders, before M5; S38 to S49 drafted in `IMPLEMENTATION.md`, starting with a research step. Approved 2026-12-10.
- S38: research for M4b and M4c (`docs/research/m4b-m4c-methods.md`): no method found that is shown to merge rivers on plains; S39 to S42 changed, meander proposals left for S44. Documents only. Approved 2026-12-10.
- S39: measured rivers on low ground and hillslopes (`docs/studies/s39-plains.md`). The side-by-side, straight rivers are on delta ground (former sea); filled lake beds are a small part. Python and documents only. 476 tests. Approved 2026-12-10.
- S41: two experiments on the straight rivers (`docs/studies/s41-experiments.md`): roughness on the delta surface helps at every time step, deposition on land does not; neither merges rivers. Roughness is built in S41b. Python and documents only. 476 tests. Approved 2026-12-10.
- S41b: rough delta surfaces (`[delta] roughness`, 3 by default, ROUGHNESS in `sim/deltas.hpp`): fans settle unevenly, so rivers on former sea floor run less straight; they do not merge. 483 tests. Approved 2026-12-10.
- S42: hillslopes brought near real ones by config values alone (`k`, `k_sediment`, `hard_k_factor`, creep `D`; `docs/studies/s42-hillslopes.md`). 487 tests. Approved 2026-12-11.
- S43: M4's measurements rerun on the default config (`docs/studies/s43-study.md`): slopes nearer real, but results depend on the time step and cell size again, mainly through S42's creep and hard-rock values. 487 tests. Approved 2026-12-11.
- M4d planned (2026-12-11, documents only): zoom into detail, made from the simulated world, after M4c and before M5; real simulation at fine scale only in a local window (M8). Approved 2026-12-11.
- S44: buffer and M4b review. M4b closed with unmerged rivers and the time-step dependence as known limits; M4c waits; M4d's steps (S45 to S51) drafted and approved; a test holds the constants copied into Python. 489 tests. Closes M4b. Approved 2026-12-11.
- Model workflow (between S44 and S45): a step is planned in one session (Fable) and built in another (Opus), with the plan in `docs/plans/sNN-plan.md`; the rules are in `model-workflow.md`, `IMPLEMENTATION.md` ("How every session runs") and `CLAUDE.md`. A one-month trial on the Max plan. Documents only. 489 tests. Approved 2026-12-13.
- M4d draft revised (between S44 and S45, documents only): after a review of S45 to S51, shores are S46b and trees and plants S49b (9 steps); new rules for all steps (levels agree or show a stand-in, what is drawn during a run, a switch that turns detail off, budgets measured in every step); S45 gains the camera's closest distance and the depth range. 489 tests. Approved 2026-12-13.
- S45 split and planned (between S44 and S45, documents only): the depth range, the closer camera and the frame times are S45, the patches that get finer near the camera S45b (10 steps); S45's "Decide at the start" choices are made and written under both in `IMPLEMENTATION.md`. 489 tests. Approved 2026-12-13.
- S45: the 3D view has reversed float depth with no far plane, in its own framebuffer (`lm::SceneTarget`); the camera comes as close as 2 cells and the 2D map zooms to 256 pixels per cell; `landmotun --frame-times` measures the 3D view. 490 tests. Approved 2026-12-13.
- S45b: the 3D ground is drawn in patches that get finer towards the camera, down to every cell, with vertices that slide between levels so that there are no seams (`core/terrain_lod.hpp`). 503 tests. Approved 2026-12-14.
- S46 split and planned (between S45b and S46, documents only): the seed, the detail library and its tests are S46, drawing it S46a (M4d has 11 steps); S46's "Decide at the start" choices are made and written under both in `IMPLEMENTATION.md`. 503 tests. Approved 2026-12-14.
- S46: the world keeps its seed (two snapshot scalars); `lm_detail` makes ground finer than a cell from the world, the seed and the place (`detail/ground.hpp`), as points and as tiles of 33 x 33 vertices, with each cell's height as its mean away from water; `lmcli tile` and `lmcli detail` write it. 531 tests. Approved 2026-12-14.
- S46a: the 3D view draws the ground finer than a cell near the camera, level by level from tiles on the GPU (`detail/tile_cache.hpp`, FRAME), down to points 0.78 m apart on 100 m cells; a switch draws the cells alone, as a playing run does; the camera comes to 50 m and stays above the ground. 544 tests. Approved 2026-12-14.
- M4d: three steps added after the user tried S46a (between S46a and S46c, documents only): S46c, detail that stays; S46d, detail while a run plays; S47b, gullies on the hillsides. M4d has 14 steps. 544 tests. Approved 2026-12-14.
- M4d: S46e added after the user tried S46a (documents only): the painted rivers in 3D get a width and a colour from their discharge, in an accurate and a scenic look; S47 uses its width law. It comes before S47 and needs none of S46b to S46d. M4d has 15 steps. 544 tests. Approved 2026-12-14.
- M4d: speed step 2 added at the user's request (documents only), between S46e and S47: faster runs, with results bit for bit as before. 544 tests (not run again). Approved 2026-12-14.
- M4d: an accuracy review added at the user's request (documents only), between S46e and speed step 2: how accurate the simulation is, where corners were cut, and which to fix; fixes that change numerics come before speed step 2. 544 tests (not run again). Approved 2026-12-14.
- S46c: a missing tile makes only its own place coarser, and the rest of the view keeps its detail (`core/terrain_lod.hpp`, HELD BACK and FORCED; `detail/tile_cache.hpp`, FRAME); the tiles above a drawn one are kept, and the coarsest missing ones are made first. 48 tiles a frame stays, the user's choice. 553 tests. Approved 2026-12-14.
- S46b: shores on the finer ground (SHORES in `detail/ground.hpp`): water is level and ends where the refined ground meets it, at most half a cell from the wet cells; the ground is held to the water level only where it would break that, and every other cell keeps its height as mean, beside water too. 562 tests. Approved 2026-12-14.
- S46d: a playing run is drawn with detail: the worker makes each picture's tiles from the picture's own map, and the app shows both in the same frame (`session/sim_thread.hpp`, DETAIL and RARER; `detail/tile_cache.hpp`, FILLED). It costs rarer pictures, never coarser ground. `--frame-times` also plays the map. 569 tests. Approved 2026-12-14.
- S46e: rivers in 3D are as wide and as dark as their discharge says (`w = 7.2 Q^0.5`; WIDTH LAW and PAINT in `core/view3d.hpp`), in two looks chosen in the 3D panel: accurate, true widths that fade out from afar, and scenic, with which the app starts, up to 10 times wider from afar and at least a line of 1.5 to 3 px. 578 tests. Approved 2026-12-15.

## Not yet checked

By eye in the app (S45), with a 4096² map (100 m cells):

- 3D at the closest zoom and a low angle: far ground neither flickers nor shows stripes.
- 3D while the window is resized: the picture follows.
- 2D at the closest zoom near the map's far corner: cell edges are sharp.

By eye in the app (S45b), 3D with a 4096² map:

- No cracks, flicker or jumps in the ground while panning, orbiting and zooming.
- Shores and rivers do not jump where the detail changes.
- A run plays as before.

By eye in the app (S46a), release, 3D with detail on, at 512² and 4096²:

- 50 m from a hillside, a valley floor, sediment and a shore: no cracks or flicker while panning, orbiting and zooming.
- The switch; the eye stays above the ground.

By eye in the app (S46e), release, 3D, at 512² and 4096²:

- A river followed down past a confluence in both looks, from afar and close up, and during a run. The line's widths, the ends of the size scale and the two blues are constants to adjust then.
- The scenic look while zooming from afar to close up: a river should widen on screen all the way in, and how much wider than the accurate look it is from afar (the square-root factor; `docs/plans/s46e-plan.md`, Execute notes).
- A wide scenic river in a valley, at a middle distance: whether its edge jumps along the triangles of the slopes (`docs/plans/s46e-plan.md`, Execute notes, Review).

## Known limits

- While the snapshot field's match list is open it covers the export folder field and **Export**, so a click there takes an entry. The `zenity` fallback of **Browse...** has not been tried: this desktop answers with its own dialog (file picker, S44).
- The snapshot field reads its folder on the UI thread when the typed text changes, so a folder with very many files or a hung network mount would stall the app (file picker, not measured).
- Results depend on cell size and are not converged at 200, 100 or 50 m: mean height at 1 Myr 336, 438 and 564 m, channels steeper on finer cells. Longer time steps give lower land (500 to 5000 yr: -4.9 % at 200 m, -6.4 % at 100 m at `g = 0`; about -7 % at `g = 1`). Only 1000 yr was run at 50 m, and the runs are not steady at 1 Myr (S43, `docs/studies/s43-study.md`). No step above 5000 yr was run since S27, where 10 000 yr at 100 m or finer gave clearly different maps (one material, older values).
- `landmotun --smoke` sees only that the app's paths run and the views match the view functions, not how anything looks; it does not click the panel's buttons (their `*_action` functions are called); not run on X11 (smoke run; by design, S37).
- `landmotun --check-shading` has been run only on this machine's Intel Iris Xe with Mesa; no other GPU or driver is at hand (3D shading check, S37).
- The landslide sweep limit (`max_landslide_sweeps`, 10 000) was never reached: seeds 1 to 5 needed at most 1 sweep a step, and no test reaches it, so its left-over report is unexercised (S35, S37).
- The time-step step's `dt` comparison is one map, one seed and one set of rates, and how much of the g = 1 difference that remains comes from the held coefficient is not known (time-step step, S37). A 500 kyr default run in the app looks much the same as the README's pictures (S37).
- Lake cells never erode: under uplift, a lake whose spill erodes faster than uplift raises it disappears, because the lake bed rises and the spill does not (S23).
- Where a lake fills, its bed is a flat at the spill level, and creep and uplift leave pits of millimetres to decimetres in it, which the next fill finds as lakes and fills again, one step on and one off. The water routing across the flat follows them: on a 32 kyr default map, the flow direction of a former lake cell changed in 3.8 of 6 steps, against 0.05 elsewhere, so the river below a vanished lake switches course fast. The 2D and 3D views draw no lake shallower than 0.5 m (`core/view3d.hpp`); the routing is not changed. S32 left it as it is (decided 2026-12-07): the deltas act only in the sea (S30).
- Newton makes the erosion stage about 4× slower at n = 2; for n < 1, cells with a large G bisect (S24).
- The snapshot reader (Load, `lmcli`) holds the whole file while filling the fields, so its peak memory is about twice the file size; since S19 a file at 4096² is 671 MB (S7, S19).
- After `lmcli run --from`, the saved config text is the run's config: its `[terrain]`, `[climate]` and `[uplift]` need not describe the world, and the app's panel shows them after Load (S22).
- The 3D view's drawing limits: ground further away shows every 2nd, 4th, ... cell (level L every 2^L-th) and not an average, against M4d's rule that levels agree, so it aliases and small features can appear on the way in (S45b, by choice); its distance takes the ground as lying within the map's range of heights, so a peak close under the eye can be a level coarser than its true distance would give (S45b); the eye stays 2 m above the ground under it (S46a), but ground between the eye and the target can hide the target; water sloping on coast triangles (below level 0 only within one quad of the shore, S46b), haze never reaching 100 %, thin and shimmering far river lines, river gaps at diagonal lake steps (S13 to S15, S19).
- The widths of the 3D view's rivers (S46e; WIDTH LAW and PAINT in `core/view3d.hpp`, sources in `docs/research/s46e-river-width.md`):
  - The law's coefficient was read only as other papers quote it. Real rivers scatter by about a factor of 2 around the law, and below about 1 m³/s, where most of our rivers are, no source that was read fits it. The width is the water's at mean flow, not the channel's.
  - The accurate look draws rivers thinner than a pixel as a faint tint, by the share of the pixel they cover, so from afar most of them cannot be seen (the user's choice).
  - No river is drawn wider than 3.6 cells. In the scenic look from afar that is reached at 25 m³/s on 100 m cells, and at 0.25 on 10 m cells, where nearly every river is then equally wide.
  - Rivers below 0.03 m³/s share the scenic look's thinnest line and the lightest blue, those above 1000 m³/s the widest and the darkest.
  - A line's width and colour step at every cell. It is painted on the ground, so a wide one also covers the foot of the valley's sides and narrower rivers beside it, and it follows D8's directions (until S47). Side-by-side rivers on delta plains show more in the scenic look.
- 3D frame times at 4096² (S45b, `landmotun --frame-times`, release, Intel Iris Xe, 1920 x 1200, drawing only, on battery; median ms of 100 frames, the middle of three runs interleaved between builds), for a quad of q pixels at the end of its level's range. q = 2 is used (`lod_quad_pixels`; kept by the user, 2026-12-14, though the whole map then shows every 16th cell and not every 4th, so that the smallest islands are lost); the target is 16.7 ms.

  | Camera | S45's mesh | q = 1 | q = 2 | q = 3 | q = 4 | patches at q = 2 |
  |---|---|---|---|---|---|---|
  | whole map | 11.3 | 10.2 | 5.7 | 4.1 | 3.3 | 64 |
  | halfway | 6.8 | 11.6 | 7.1 | 5.6 | 4.1 | 89 |
  | closest, from above | 5.8 | 6.7 | 6.6 | 4.7 | 4.2 | 4 |
  | closest, low | 6.1 | 11.6 | 7.2 | 5.5 | 5.2 | 734 |
  | closest, low, diagonal | 6.4 | 13.2 | 6.5 | 5.4 | 4.9 | 985 |

  At 1024² with q = 2: 4.4, 4.9, 4.2, 4.4 and 4.7 ms (the last one 5.0 to 7.4 in four later runs), against 6.9, 5.2, 4.1, 4.0 and 4.0 with S45's mesh. Slowest single frame at q = 2: 11.2 ms. Two more runs of q = 1 after the last change gave 13.3 ms at worst. Near patches are drawn first: without that, the low cameras took up to 12.9 ms looking south or west and 6.5 to 7.2 looking north (the five cameras look north); with it, 5.9 to 7.2 in every direction. The figures move with the GPU's clock: the same 4 patches took 3.9 to 6.6 ms.
- The ground finer than a cell (S46, `detail/ground.hpp`):
  - A cell held to the water level beside it (HELD, S46b) is not the mean of its detail, and can show a straight sill along the line between two cell centres. On the default map at level -5, shore cells held and how far their means are off (rms, most): new 16.6 %, 0.03 and 0.6 m; after 100 kyr 9.5 %, 0.11 and 1.1 m; after 990 kyr 68 %, 28 and 45 m. Wet cells beside land: 2.5 %, 0.02 and 0.1 m; 10.3 %, 0.94 and 6.4 m; 68 %, 62 and 131 m. The last is above the plan's quarter and accepted (user, 2026-12-14): the water left then is the map's outermost ring, outlet cells a median of 446 m below the sea beside land that deltas filled. `shore_slope` and `shore_least_depth_m` have no source.
  - The curved pieces do not pass through the cells' heights at their centres: on the default map after 990 kyr (cells with only land in their 5 x 5) the surface there is 3.7 m off rms and 53 m at worst. They deepen valley floors below the river bed the solver has, and 1.9 % of those cells go more than 0.5 m below all 25 cells around, by 21 m at worst (S47).
  - Sharing the slope at cell borders leaves a soft lighter band along some borders on the steepest valley walls.
  - The octaves of 50 and 25 m are tied to the cell grid: the 50 m one has full gradients only at cell centres.
  - A tile's vertices only sample the surface, so their mean nears the cell's height: on 100 m cells with random heights within 50 m of 0, off by at most 6.1, 1.3, 0.32, 0.078, 0.020, 0.005 and 0.001 m at levels -1 to -7.
  - No value of the roughness has a source (S50).
- Drawing the finer ground (S46a, S46c):
  - A run makes all of a picture's tiles again, so close up its pictures come less often (RARER, `session/sim_thread.hpp`) and the window stands still longer for each. Closest low camera, `--frame-times`, release, detail on against off (S46d; tables in `docs/plans/s46d-plan.md`, Execute notes):

    | Map | Steps a s | Pictures a s | Stall for a picture |
    |---|---|---|---|
    | 512², on mains | 8.4, 15.6 | 3.0, 15.6 | 0.10, 0.013 s |
    | 512², on battery | 5.3 to 6.1, 9.6 to 10.2 | 1.5 to 1.7, 9.6 to 10.2 | 0.13 to 0.14, 0.015 to 0.017 s |
    | 4096², on battery | 0.12, 0.12 to 0.13 | 0.10, 0.12 | 0.95, 0.80 s |

    From afar it costs nothing measurable. A picture brings the tiles just outside the view too (the margin; kept by the user, 2026-12-14): without them 1.8 to 1.9 pictures a second against 1.6, but 2.5 ms more for every frame between. Where the camera moves while a picture is made, ground new to the view is coarser at first.
  - A view that needs more than 4096 tiles would lose its finest levels. None is known: the most at 1920 x 1200 was 2631, with the tiles above the drawn ones (S46c); a larger window needs more.
  - Measured with `--frame-times` (release, Intel Iris Xe, 1920 x 1200; tables in `docs/plans/s46a-plan.md`, Execute notes): the slowest camera takes 11 to 12 ms at 1024² and 13 to 14 ms at 4096², up to 0.8 ms more with S46c than before it (run in turn, on battery; `docs/plans/s46c-plan.md`, Execute notes). At 48 tiles a frame, the user's choice (2026-12-14, again after S46c) over S46's budget of 4 ms, a frame spends 9 to 10 ms on them (median; slowest 16), so one that makes tiles takes about 20 ms, and the finest level takes up to 55 frames after a jump (1.1 s).
  - In quick turns and zooms the ground that comes into view is coarser until its tiles are made, and so is some ground beside it (LOCAL, `core/terrain_lod.hpp`). In a low close view, share of the wanted patches drawn coarser (mean over 90 frames at 1024² and 4096², counted in patches and not pixels) and by how many levels: turning up to 1 degree a frame none; 2 degrees 24 and 19 %, by 1.5; 4 degrees 61 and 49 %, by 2.4; zooming from 4 km to 50 m 16 and 14 %, by 1.3 (S46c).
  - The tile textures take 142.7 MB of graphics memory.
- The 3D camera holds its target height during a run, so a zoomed-in camera can end up under rising ground until a pan or Home; the first pan after a run moves the view up or down to the ground at once. No test covers the app's seating of the target (S25).
- Quitting waits for the step, picture or new map in progress (a few seconds at 4096² while playing). The upload stays on the UI thread and stalls the window (about 0.77 s at 4096² since M4). At 4096² a run shows a picture every 9.4 s (S43; step 4.9 s, copy 0.39, water 4.02, upload 0.79; peak 4.56 GiB). At S37 it was every 7.6 s (5 to 6 s before M4's map features, 17 s before the speed step; step 3.5 s, copy 0.37, water 3.66, upload 0.77), with a peak memory of 4.85 GiB (3.0 before M4): the picture and the worker share the water. Scaled to 16384², the app would need about 78 GiB (an estimate), far more than this machine has; the app at 16384² has not been tried (S37, S43).
- Play and Step are refused if any panel section is invalid, also one the run does not use (S25).
- What rivers, creep and slides bring to an outlet cell is gone; the ground under a lake or the sea does not diffuse, and creep from a lake's or the sea's surface onto a shore counts as diffusion input, not taken from the lake or the deltas (S26, S29, S30, S32).
- Only what a delta fan puts on the outlet cells leaves the map, counted above a floor no deeper than the cell the fan reached each from (`sim/deltas.hpp`, FILL), and nothing for ground beyond: 0.1 % of the fans' volume on the default map over 100 kyr, 0.5 % over 500 kyr (S34, S41b), so the sea fills (S32; the user chose this after seeing 65 % lost by stopping the whole fan and 46 % with the edge cells' own depth).
- A fan in a pocket that only outlet cells lead out of has no height limit (highest seen 57 m on a 256² run, before the inside floor; not measured since).
- Delta land rises by the uplift map's factor of its cell, made from the starting coast; straight-line distance gives islands no shadow (S32).
- Two layers cost time and memory also at `g = 0`: about 10 to 14 % more time per `lmcli run` (512² and 4096²), 19 % more peak memory in `lmcli` at 4096² and 2 % in the app (S29; numbers in `docs/studies/s29-measurements.md`).
- Deposition (`g > 0`) costs several passes a step (about 4 to 11 on average at g = 0.1 to 2, and at 4096² the erosion stage is 12× slower at g = 1 than at g = 0). A large `g` with a long step is refused at the pass limit. Convergence is not proven for the form used, so it rests on the cases tried (S29; numbers in `docs/studies/s29-measurements.md`).
- The passes' tolerance is looser than `U * dt` alone would make it where the first pass moves heights by more than that: 0.11 mm on the first step, up to 0.75 m after 300 kyr at `g = 0.1`, against a tolerance of 1e-8 (S29, `PASSES` in `sim/erosion.hpp`; other maps and settings were not compared; details in `docs/studies/s29-measurements.md`).
- A water surface can give rock back to a shore cell that erosion brought below it within the step; the ledger counts it as an input (S26).
- The lag case (a river mouth left below a lake level raised by uplift) has never been built: at n = 1 with one K it cannot occur, and at n != 1 nothing was tried (S23, S24; check-up).
- `check_step.py`'s clamp and `z_up <= b` branches are reached by no run: five more runs on `check-64` (k up to 3e-2, n = 0.5, 1 and 2, g up to 2, uplift up to 0.02 m/yr, one step after 30) hit neither and matched bit for bit. Only the C++ tests cover them (S24; check-up).
- Not measured: how much of diffusion's input comes from dry outlet cells and how much from water surfaces (S26), and whether a negative flux ever occurs, so its allowance and the shallow pit it could leave (NEGATIVE FLUX, `sim/erosion.hpp`) are unexercised (S29). Neither has a counter in the code; no run of S29 or the check-up showed a negative flux. A 1024² run at g = 1 since did: lowest flux -0.00037 m before steps were split and -0.0011 m after (time-step step).
- 16384² on the command line (release, S37): `generate --save` takes 3:53 with an 18.0 GiB peak (8.6 GB snapshot, measured; 4096² scaled by 16 predicted 18.7). Loading it and running a step would peak at about 45 GiB (an estimate from 2.79 GiB at 4096²; not run: this machine has 31 GB and no swap). It fitted before M4 (26.4 GB at the check-up). `lmcli run` at 4096² in 5 default steps (generate included) peaks at 2.91 GiB in 39 s, against 1.78 GiB in 28.6 s before the uplift map; by feature: uplift map +0.15 GiB and +3 s, deltas +0.10 and +2 s, rock layers +0.33 and +2 s, landslides +0.7 and +2.5 s (one run each, S37).
- Steps shorter than 1000 yr (check-up): at 1024², 200 kyr of the default map at dt = 250 yr takes 4× as long as at 1000 yr and matches it closely (mean height 80.73 vs 80.62 m, rms difference 2.0 m of a 290 m spread, up to 168 m at a few cells, where a river may have moved). One seed and one set of rates; S27's runs are not steady at 1 Myr.
- Each cell takes its `g` from the sediment on it at the start of the step, so a step that cuts through a cover keeps it to its end; `k` follows the material within a step. The 1 m of full cover (for `g`) and the default `k_sediment = 2·k` have no source (S33).
- A split step is two or more implicit steps, so it cuts further than one of the same length would with one material; where F is large a cell under a harder cover can end slightly below a bare one. What a step deposits is not part of the column it splits through, so on a bare cell it is cut at the rock's `k` (time-step step).
- With deposition, one long step can be further from many short ones than before steps were split: in a five-cell channel with a 0.2 m cover at g = 1, the error was 0.2 to 1.7 times the drop in three of four settings (0.1 to 0.24 before), while at g = 0 it is 0.004 to 0.05 (0.12 to 0.32 before). Whole maps at g = 1 with the default materials depend far less on `dt` than before (time-step step).
- With deposition, a cell's split is made once a step from its first solve's receiver height and without deposition, so it can miss or overshoot a boundary: from 500 to 5000 yr exported rock at g = 1 differs by 11 % (256²) and 15 % (512²) (S43; 11 and 26 % at M4). Some settings at g = 2 that converged before are refused, and the reverse (time-step step, `docs/studies/time-step.md`).
- Rock is hard or soft only, in layers of our own making with no faults, and rivers cut each at its own `k` within a step. The `[geology]` defaults have no source for this map; `hard_k_factor = 0.5` was set with `k` and creep against real hillslopes (S42).
- Landslides: every cell over its limit fails in every step, with no trigger. The limits have no source for this map. A cell keeps the rock limit it starts the step with, so a slide that exposes softer rock can leave it too steep until the next step. Slopes under lakes and the sea are not limited. Debris is dropped by a share per cell, so how far it runs depends on cell size, and the same slopes do less on coarser cells (almost nothing at 200 m). Excess left at the sweep limit stays for later steps (S35).
- The S27 study script runs with landslides off, to stay comparable (S35).
- The other study scripts take their settings from `configs/default.toml`, now with rough deltas, so a rerun does not repeat the numbers of studies before S41b; `study_deposition.py` refuses such a config (S41b).
- The delta roughness offsets are the same on every map of the same size (from the cell index alone; user, 2026-12-10). The size of the offsets has no source, and part of the drop in the straight share may be the cell-sized noise itself (S41b).
- Export no longer writes `bedrock.pgm`; one left from an earlier export stays in the folder, out of date (S33).
- The paths where the GPU cannot make the lake, water, drainage, river link or sediment texture (S16, S19, S33) have never run: this machine's GPU always can, and no test forces the failure. Moved here by the check-up.
- The S27 slope-area plot (`out/s27/slope-area.png`, not committed) was not looked at by the user; the user chose to skip it (check-up).

- The uplift map is made once from the starting coast and nothing sinks, so the sea floor rises where the factor is above 0 and coasts move out: the default map's sea falls from 33.8 % to 13.9 % at 500 kyr and 10.0 % at 1 Myr (S31, one material). With deltas and rock layers it is 20 % at 100 kyr and 0.6 % at 500 kyr (S34). With landslides too and 1000 yr steps (time-step step): 5.0 % at 500 kyr and 0.2 % at 1 Myr (21, 4.6 and 0.15 % at 100, 500 kyr and 1 Myr with rough deltas, S41b). With S42's values: 17, 0.18 and 0.15 %.
- On delta plains, rivers run side by side. Rough deltas (S41b) break up most long straight lines (100 m, 1 Myr, seeds 1 to 3: 5, 17 and 21 % of low-ground river cells on straight reaches; at M4 15, 19 and 31 %), but do not merge rivers: 2.8 to 3.6 crossings per 10 km against 1.0 to 1.9 real (S43). Before them, the straight-reach share was the clearest measure (15 to 31 %, 5 % off low ground). The comparison is limited: real trunks enter their squares from outside, 30 to 87 % of the real low-ground river cells are on filled ground, and our low ground is a small sample (S39, `docs/studies/s39-plains.md`).
- Hillslopes are near real ones at 100 and 200 m only because `k`, creep and `hard_k_factor` were set so (S42, `docs/studies/s42-hillslopes.md`); other cell sizes were not measured, and channels are still steeper than real at 100 m (`ksn` 50 to 64 against 32 to 45). Filled depressions are far fewer than on real land (S36).

## Conventions

Moved to `docs/conventions.md` (grouped by area: frozen definitions and routing; stepping, erosion and the ledger; config and snapshots; the app and its thread; rendering; build and tooling). Read the groups the step touches.

## Next action

Session 2 of the accuracy review (Fable, `xhigh`, on the branch `docs/accuracy-review`): read `docs/studies/accuracy-review.md`, "For sessions 2 and 3". Its runs are in `out/accuracy/` (`run.log`, `tables.md` once all 64 cases have run; if they stopped, the command under "How to run it" goes on where they were). Then session 3, speed step 2 and S47. M5 follows M4d. M4c, meanders, waits until rivers on plains merge (`PLAN.md`, decision log, 2026-12-11).

## Open questions

- S46e, left by `/simplify`: in `terrain.frag`, a segment further from the pixel than the reach could return before its square root, `log` and `pow`, with the same picture; not measured, and left because the plan leaves speed-ups of the search out. With the 3 px line the frame times are within the target, the closest pose by 0.4 ms; if a later step needs the time, try it first. `settings_controls.cpp` now holds the view's scale rows too, to keep `controls.cpp` under 600 lines: a view-controls file of its own is a buffer-step choice.
- S46d, ways to shorten what a picture with detail costs, found by `/simplify` and not tried; the gains are estimates: copying a picture's tiles to the GPU takes about 90 ms at 512² and 135 to 165 at 4096², two calls a tile on one thread, and a filled cache hands out its slots in order, so whole rows of the texture could be packed on all threads and copied at once; the lowest and highest ground are searched for twice a picture on one thread, some 45 ms each at 4096² (`height_range`; for speed step 2); the tiles are freed on the UI thread, in the frame that already stands still.
- S46b, left by `/simplify`, for a buffer step: the cells' mesh has moved out of the surface and could be a class of its own (only level -1's next level, `cells_point` and the shading reference read it); whether a cell is HELD is found by comparing `at()` with `free_ground()`, in `lmcli` and the tests, which works the free ground out twice. Long: `cmd_detail` 81 lines, `Reference::shade` 124; `tests/test_detail.cpp` 798 lines and `tests/test_detail_tile.cpp` 701.
- Time step and cell size (S43; kept as a known limit, user, S44; figures in Known limits): the cause is mainly S42's `D = 0.2` (with 0.01, +0.3 % at 100 m), partly `hard_k_factor = 0.5`, not `k` or roughness. The mechanism is not shown, and no fix is placed in a step (`docs/studies/s43-study.md`).
- Rivers on plains do not merge (kept as a known limit, user, S43 and S44; figures in Known limits). M4b's check asked for it and M4c waits on it. No step covers it, nor the straight reaches left in wide filled bays; river-fed fills (S41's method 2) are the likely candidate. S42's values raised the straight share at 200 m on all three seeds (5, 11 and 17 to 9, 20 and 19 %; `docs/studies/s42-hillslopes.md`).
- S46a: the test "python: drive_world.py on check-64" starts `lmcli` itself, without `setarch`, so `ctest --preset tsan` fails on it ("unexpected memory mapping") while `setarch -R ctest --preset tsan` passes. Its `--lmcli` could be given the launcher that the other tests get.
- S44: a `tools/tsan.supp`, loaded as `tools/lsan.supp` is, could silence the two system-library warnings (`docs/conventions.md`, `tsan` preset) so that an exit code of 66 means something again; not tried, and the Mesa one is not proven false.
- S41: with smooth deltas (`roughness = 0`), straight river reaches on former sea floor depend strongly on the time step (39, 23, 15 and 20 % of low-ground river cells at 100, 500, 1000 and 5000 yr; 100 m, 1 Myr), though mean height does not. Rough deltas (S41b) bring them to 6.2, 9.2, 7.7 and 10.3 %. The cause was not established (`docs/studies/s41-experiments.md`).
- S39: the real-land measures cannot see drainage that enters a square from outside, and our maps have hardly any low ground that is not delta. S41 and S43 compare under the same limits unless larger real squares or a basin cut out whole are used.
- S39: very flat real plains (slope near 0.0005) could not be measured from the Copernicus surface model: forest, or a few metres of noise, turns a quarter of a square into filled depressions. Bare-earth data (USGS 3DEP, US only) was needed.
- S38, not obtained: the 1981 and 1984 meander papers and Roering et al. 1999 were not obtained (C35, C42).
- S38, found while checking: our landslide runout (`sim/landslides.hpp`, RUNOUT) cites HyLands, which differs: it uses `L = dx` on flooded slopes, takes `Sc` from a friction angle and does not say which downhill slope `S` is (C55). Not looked at further.
- Asked by the user (S38): lakes and sea fill up and disappear, since sediment stays and nothing makes new room. Possible later addition, not placed in a milestone: let the uplift map go negative so parts of the map sink. Glaciers (M7b) would make new basins. Sea-level change and sinking under a delta's weight are already listed as later sediment work with no step (`IMPLEMENTATION.md`, Later milestones).
- S36, found by the comparison: real land has far more closed depressions than our maps; the cause is not known, nor is what the odd rounded patches in some hillshades are, and the regions were not checked for dams or mines. Research, not a check.
- S30, structure left for a buffer step (`/simplify`): capture sits inside FLUX and diffusion takes a nullable `LakeGroups*`; `LakeGroups` mixes layout with working space; a `LakeReport` struct would replace four parallel accumulators and the excess creep now folded into `diffusion_out_m3`; diffusion-only steps now route (a lake-free step could skip it); `find_lake_groups` allocates every step; `fill_lakes` 77 and `find_lake_groups` 66 lines; `least_sediment` and `total_sediment` could move to `tests/test_worlds.hpp`.
- S30, the exit nudge (`exit_nudge_ulps`) came from a review argument; no test distinguishes it (40 steps of terrain found no persistent rounding-deep lake with it off).
- S30, the `ctest` case "creep on two layers gives the ground M3 gave" compares only the steps before a pit forms (one step).
- The flat-bed flicker (Known limits) is still open after S32; if it is fixed, look again at the 0.5 m drawing cutoff (`core/view3d.hpp`, `min_drawn_depth_m`).
- S35, not built: creep still rounds bare rock and wears cliffs down; no random or triggered slides; no limit that depends on a face's height or cohesion; no debris flows.
- S35, speed and memory left by `/simplify` (estimates): `LandslideSpace` (41 bytes a cell) is made and zeroed in every step, outside the stage's timer (about 10 % of a 4096² run and 0.7 GiB of peak); it could borrow `step.surface` and `step.space` (256 MiB), leave untouched pages unzeroed, or be kept by `run`; `stable_height` could take the least neighbour per distance before adding.
- S35, structure left for a buffer step: debris shares the lakes' `creep` sum, so debris that overfills a lake is counted in `diffusion_out_m3` (with S30's entry above); `StepReport` copies `LandslideReport` field by field (kept at E1a: internal to `lm_sim`).

- Time-step step, left: split `g` as `k` is (not needed at the default g = 0); count what a step deposits as sediment in the column; a split that follows the passes while still converging; landslides keep the rock limit of the step's start.
- Waiting for the user: the repository is private and has no licence file; `README.md` names none. Choose a licence before sharing it (README work, 2026-12-05).
- Further speed (speed step, 1024²): the two floods are the floor (about 0.13 s of a 0.23 s step, side by side). Erosion, drainage counts and diffusion run on one thread (about 0.07 s of the step); threading them bit for bit would need their ledger terms buffered and summed in order. A GPU (float32 on the Iris Xe) or other changes that alter results were ruled out for that step (user, 2026-12-04); the GPU decision stays at G1.
- Speed and memory left over (speed step): lake depth, drainage area and discharge are stored though they could be computed again exactly (about 0.25 GiB at 4096² per copy of the water, estimated); the app holds several copies of the world, and diffusion a full working copy where two rows would do (a few hundred MiB, estimated; better looked at in or after M4, which adds sediment); Export at 4096² takes about 10 s in `lmcli generate`, mostly writing the PNGs, one after another; the first step after Generate or Load computes its water again.
- Deltas and moving coasts (asked for by the user, 2026-12-03) are M4 (`IMPLEMENTATION.md`; decisions in `PLAN.md`). Research notes are in `out/research/` (not committed, claims not re-checked). Choices left open are listed under each step.
- Kept (S28): `Drainage::upstream_cells` (the drainage definition's count, read by tests); no shared same-grid helper (no need yet; the copies compare different things); `check_step.py` repeats `check_routing.py`'s fill-to-drainage calls; test files each read files their own way.
- Not done, if wanted: the worker keeps extra copies of the world (a new map carries two); diffusion's full copy of the heights (8 bytes a cell, 2 GiB at 16384², every step) could be a two-row buffer (bit identical in a throwaway benchmark), and a byte mask for fixed cells gained about 8 % there; the "stored config not used" list could come from the schema; the study runs one case at a time (about 55 min) and repeats its 176 one-step probes on every analysis.
- S29, speed and memory not done: the three working fields are allocated every step (a workspace kept by `run` saved about 0.1 s a step at 4096²); `after_uplift` could be recomputed from the layers instead of stored (134 MB at 4096², at some cost in time).
- S29, for a buffer step (the report copies and the repeated F and G were kept at E1a): `StepReport` and `RunResult` copy `ErosionReport` field by field (`add_step` in `sim/run.cpp` is where `RunResult` is filled); `check_erosion_overflow` (`evolution.cpp`) repeats the F and G of `erosion.cpp`; erosion's `h_up` is `ground + rise`, and building it as the layers' sum would simplify one rounding term but change last bits; the two rise loops of `evolution.cpp` (S29) now both go through `CellRise` (S31).
- S29: a step refused at the pass limit late in a long `lmcli run` saves nothing, and the message does not name the step or time (left at E1a, which changes no behaviour).
- S31, speed and memory left by `/simplify` (16384² figures are the review's estimates): the unchanging uplift map is converted and uploaded to the GPU with every picture, and copied with every `World` (2 GiB a copy; a shared pointer, as `MapData::water`, would do both); `squared_distance_to` runs on one thread (twice per Generate with a fade, 0.8 s each at 4096² in a throwaway benchmark) and `make_uplift_factor` holds about 6.5 GiB while it runs.
- S31, for a buffer step: which texture an overlay needs is written in `draw_pass` and `overlay_available`; the map's grid refusal in a step comes from building `CellRise`; the "no uplift map" sentence is written in `lmcli` and `map_data.cpp`.
- S34, speed and memory left by `/simplify` (not measured): `Geology::offset_m` (8 bytes a cell) is copied with every `World`; the app builds a double field of factors on the UI thread for every picture, though the overlay needs only hard or not; a step holds doubles for a two-valued factor; `check_geology` scans the offsets twice in an eroding step; the hardness texture is R32F where R8 would do.
- S31 to S33, kept at E1a (`docs/engine-api.md`): `parse_stored_config` (`io/config.cpp`) holds splices into old config text (`[delta]`, the fade keys, the sediment's `k` and `g`, `[geology]` since S34 and `[landslides]` since S35); another new key would need one more (`with_keys`).
- S32 review: `fill_lakes` still allocates after a step has begun to change the world (the delta stage does not), so a `bad_alloc` there would leave it half stepped (not seen).
- S32, left by `/simplify`: the ledger's extra rounding term in `apply_deltas` could become a sum of the sizes of all output terms in `run`; `RiverMouths::add` is a binary search per creep contact into the sea (not measured); the fans' list of queued cells could go; `Sea` in `test_deltas.cpp` could be built on `flat_world`; the ledger test of `test_deltas.cpp` takes 9 s in debug.
- 3D shading check: its camera set-up repeats `TerrainRenderer::draw` on purpose. `Reference::shade` is 73 lines and follows `terrain.frag`'s `main`.
- Long at S37, left, with one reason per group (S37 split `run` into `sim/run.cpp`, the settings rows into `settings_controls.cpp` and `check_step.py` into five files, and found `settings_section` and `run` short): `read_snapshot` 136, `write_snapshot` 82 and `lmio.read_snapshot` 113 follow the file format top to bottom; `MapRenderer::upload` 119, `draw_pass` 97 and `TerrainRenderer::draw` 88 are straight-line GL setup; `erode_and_deposit` 75, `run_pass` 71, `accumulate_drainage` 63, `diffuse_hillslope` 68, `fill_lakes` 76 (with `find_lake_groups` 67, S30's entry above), `fill_fan` 110 (`step_fills.py`), `cell_height` 67 and `read_case` 72 each follow one written definition; `parse_config` 78 and `format_config` 76 have one line a key; `Reference::shade` 73 follows `terrain.frag`'s `main`; `check_step_amounts` 66, `probe_section` 61 and `check_routing.main` 88 read against the headers; `parse_word` 98 follows the TOML number grammar (re-measured at S44; M4b made no new long function). Files over 500 lines at S44, none over 600: `controls.cpp` 578, `io/config.cpp` 568, `shading_check.cpp` 562, `smoke_checks.cpp` 553, `render/map_view.cpp` 538, `io/toml_subset.cpp` 526, `landform.py` 520, `lmcli/main.cpp` 506.
- S37, not done: `number` in `sim/run.cpp` and in `io/settings_help.cpp` format a double with different precision (15 digits against `%g`); one helper in `lm_core` with the precision as a parameter would serve both. `input_width` lives in `settings_controls.hpp` only because the panel's widths had no other home; a small panel-style header could hold it and `error_colour`.
- `mesh_slopes` (S46, `core/view3d.hpp`) divides the slopes back out of `mesh_normal`'s unit normal. Horn's slopes first, with the normal made from them, would be more natural, and would take `std::hypot`, the only maths library call, off the path of the detail's values. It changes the last bits of `patch_vertex`'s slopes and of detail, so it was left; cheapest before S46a draws this ground.
