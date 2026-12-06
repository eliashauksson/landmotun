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
- Two layers cost time and memory also at `g = 0`: about 10 to 14 % more time per `lmcli run` (512² and 4096²), 19 % more peak memory in `lmcli` at 4096² and 2 % in the app (S29; numbers in `docs/studies/s29-measurements.md`).
- Deposition (`g > 0`) costs several passes a step (about 4 to 11 on average at g = 0.1 to 2, and a step 12× slower at g = 1 than at g = 0 at 4096²). A large `g` with a long step is refused at the pass limit. Convergence is not proven for the form used, so it rests on the cases tried (S29; numbers in `docs/studies/s29-measurements.md`).
- The passes' tolerance is looser than `U * dt` alone would make it where the first pass moves heights by more than that: 0.11 mm on the first step, up to 0.75 m after 300 kyr at `g = 0.1`, against a tolerance of 1e-8 (S29, `PASSES` in `sim/erosion.hpp`; other maps and settings were not compared; details in `docs/studies/s29-measurements.md`).
- A water surface can give rock back to a shore cell that erosion brought below it within the step; the ledger counts it as an input (S26).

## Conventions

Moved to `docs/conventions.md` (grouped by area: frozen definitions and routing; stepping, erosion and the ledger; config and snapshots; the app and its thread; rendering; build and tooling). Read the groups the step touches.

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
