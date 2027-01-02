# Terrain sandbox: planning document

Status: **decisions made 2026-11-30.** The step-by-step plan is in `IMPLEMENTATION.md`, and progress is in `STATUS.md`.

How to use it: **the decision log below is authoritative.** §1 and §2 keep the original options and recommendations as the reasoning record, so where they differ from the log, the log wins. §4 and §5 are updated to match the log.

## Decision log

| # | Decided | Notes |
|---|---|---|
| D1 | Scale-aware modules, **regional first** | |
| D2 | **Own general engine**, **terrain first** | Differs from the recommendation (library only). Engine parts are pulled out of working code, with clean boundaries between simulation, graphics and app. Rigid bodies, audio, assets and so on come later. |
| D3 | Accuracy targets **per process** | Water, sediment and snow must always balance |
| D4 | **C++20**, with Python for analysis | |
| D5 | **Layered heightfield**, square grid | No caves or overhangs in the terrain |
| D6 | Multi-rate scheduler with a **climate summary** | Starts as uniform rain. Through M3 all processes share one time step (diffusion takes substeps); no scheduler yet |
| D7 | Flow routing now; **live-water method chosen at M8** | Test local-inertial first |
| D8 | **CPU first**, GPU-ready data layout | GPU compute interface chosen at G1 |
| D9 | 2D map, then **basic 3D view right after M1**; **SDL3**; **OpenGL 4.6** for drawing; Dear ImGui for controls | |
| D10 | **Mixed precision**, SI units, square cells | Targets: develop at 512², mainly 2048², stretch 4096². UI at 30 fps or more; geological mode updates the picture at least once a second at 1024². Picture once a second at 1024²: met, default settings over 51.2 km at 1024 cells (dx = 50 m), release: mean 0.80 s (S25) and 0.90 s with hillslope diffusion (S28). Since S47c it holds from afar only: close up, with the ground between the cells, it is 0.98 pictures a second (512²: 1.05 to 1.17). The other targets are not measured. A numeric target for live water is set at M8. |
| D11 | **Per-edge settings** | Fixed-height outlets first |
| D12 | **Command queue** | |
| D13 | **Write all simulation and engine code**, including noise, FFT and physics | Differs from the recommendation (more is self-written). Borrowed: SDL3, system tools and plumbing (UI, image output, tests, OpenGL function loading). Research tools may be used to check results. |
| D14 | **Own versioned snapshot format**, text settings, 16-bit heightmap export | |
| D15 | **CMake with FetchContent** | The other D15 practices (git, tests, inspector, timers, restart notes) are assumed unless you say otherwise |
| Hardware | This laptop now; **a faster GPU is possible later** | Avoid anything Intel-specific. Only this laptop is tested for now. |

### Later decisions

| Date | Decided | Notes |
|---|---|---|
| 2026-12-04 | M4: **uplift comes from a map that fades offshore** | Replaces "uplift everywhere", chosen earlier the same day: by uplift alone the default map's sea inside the edges would shrink from a third of the map to 2 % in 500 kyr. Until S31, base level is not uplifted (M3). |
| 2026-12-04 | M4: sediment reaching an outlet cell on the map edge **leaves the map** | Counted in the rock ledger |
| 2026-12-08 | 3D view: **vertical exaggeration starts at 2×** | Replaces 1× (S14). 1× is still true scale, and any other value is still shown on screen. |
| 2026-12-08 | M4: **the time-step dependence is fixed in its own step before S37** | Found by S36: with rock layers and softer sediment, results change strongly with `dt`. Fixed before `m4` is tagged. |
| 2026-12-08 | **Glaciers are in scope** (M7b): how they grow and melt, and how they shape the rock | Wished by the user. Replaces "not in your vision" (§3.6). |
| 2026-12-08 | **Better rivers on flatter ground** are wished for | Too many rivers run side by side instead of merging into bigger ones, and they are too straight with odd angles. No milestone or method chosen yet (§4). |
| 2026-12-09 | E1: scripts reach the library through **`lmcli` and snapshot files**; no C interface or binding library | D4 and D13: no new dependency or second surface to keep up, and files carried everything E1's check needs. The rock ledger reaches a script as printed text. Look again when a script needs to edit the ground (M5) or to step too often for a process per call. |
| 2026-12-10 | **M4b, rivers and hillslopes, comes before M5**: rivers on plains merge into a few large ones, and hillslopes come closer to real ones | Replaces "no milestone or method chosen yet" for better rivers on flatter ground (2026-12-08). Seen by the user mostly after a run, once lakes have dried out and large sediment plains have formed. Likely cause, to be confirmed first: by default (`g = 0`) rivers never deposit on land, so the plains are filled lakes (flat, crossed by ε paths) and delta cones (crossed radially). The hillslope part answers S36 (1.2 to 2.6 times too steep). |
| 2026-12-10 | **M4c, meanders, comes right after M4b**, with a **centreline** for large rivers and no live water | Replaces "visible meandering waits for M9" (§4) and M9's dependence on M8 for meanders. The user wants rivers on plains to merge into one large river that winds "like a snake". At 50 to 200 m cells only large rivers can show bends, so a line with its own points (Howard & Knutson 1984) carries them, not the grid. M9 keeps bank erosion and wandering with live water at the local scale. |
| 2026-12-10 | **Delta surfaces get a small roughness** (a fixed offset per cell; S41b) | S41's experiments: it keeps rivers on former sea floor from running straight, at every time step. Deposition on land by default depended on the step and put more rivers side by side. It does not make rivers merge; that is still open. |
| 2026-12-11 | **Zooming in shows derived detail**, down to rocks and plants; **real simulation at fine scale only in a local window** (M8) | Wished by the user. The simulated grid stays the truth: finer tiles are made on demand from the seed, the world and the tile's place, are not stored, and keep each cell's mean height. Bounds D1: option D (nested simulated grids) stays out of scope. Real-time steps exist only in the window; the coarse world keeps steps of years. |
| 2026-12-11 | **M4d, zoom into detail, comes after M4c** and before M5 | So that river channels can follow M4c's centreline from the start |
| 2026-12-11 | **M4b is closed though rivers on plains do not merge; M4c waits; M4d goes next**, then M5 (S44) | Hillslopes, the comparison with real land and the ledger meet M4b's check; fewer rivers side by side does not (2.8 to 3.6 crossings per 10 km against 1.0 to 1.9 real; S43). M4c's start condition is not met. Replaces "M4d comes after M4c" above and "right after M4b" for M4c: M4d's channels follow the grid's drainage, without a centreline. |
| 2026-12-11 | **Dependence on the time step and cell size is a known limit**, not fixed at S44 | It returned mainly with S42's creep `D = 0.2`, which was set so that hillslopes match real ones, and the mechanism is not shown (`docs/studies/s43-study.md`). |
| 2026-12-13 | **Big picture: one world from planet to a 100 × 100 m patch, at any time speed** (§4.1) | Wished by the user as a long-term direction. Changes no milestone or its order. |
| 2026-12-14 | **The 3D view gets two looks, an accurate and a scenic one**, starting with rivers: realistic widths in the accurate look, wider ones in the scenic (S46e) | Wished by the user. Today all rivers are drawn equally wide, so one does not show that it grows where others join it, and true widths are under a pixel with the whole map in view. A look changes the picture, never the world. What else differs between the looks is open. |
| 2026-12-15 | **D3: strict convergence is asked of each process on its own test case; the whole model gets a stated target** (channels cut their uplift within 5 % at every cell size; a halving of the cells changes the mean height by less than seeds differ). Rates against published figures count as validation; rock layers, lake filling and deltas, and uplift and edges get rows | Accuracy review (`docs/studies/accuracy-review.md`): the equations as built have no answer that finer cells approach, so the old wording could not be met. Replaces "convergence under grid refinement" in level 1 |
| 2026-12-15 | **Rivers and hillsides go on separate cells**, split at a channel area, and what creep and slides bring to a river cell joins the river's load (hand-over, as in TTLEM); then `k`, creep, `hard_k_factor` and the slide limits are set again. Two steps before speed step 2 (AF1, AF2) | The review's largest finding: once steady the mean height grows 39 and 56 % with each halving of the cells and channels cut 1.3 to 2.9 times their uplift, because hillside rock is laid on the rivers' beds and the river law acts on every cell. Replaces "dependence on the time step and cell size is a known limit" (2026-12-11). Chosen over Hergarten's factor on `K`, whose own test leaves channels 1.6 to 2.0 times too steep |
| 2026-12-15 | **A share of what reaches a river mouth leaves the map** (AF3, after AF2) | The fans keep all but 0.5 % and the sea is full after 0.4 to 0.8 Myr; real coasts keep a quarter to four fifths near the mouth. Replaces the user's choice at S32 for the default map; a share of 1 gives that rule. The sea still fills, later |
| 2026-12-15 | **The other shortcuts of the accuracy review are accepted or wait**: the time step is measured again with AF1; `g = 0` with the plains problem; `n = 1` and rain until M6; new lake basins until M7b; sea level, sinking and sediment under the sea with the later sediment work and M10 | Each moves the result by less than the split, or has no method with a source at this map size (`docs/studies/accuracy-review.md`, "The ranking") |
| 2026-12-16 | **The defaults: rivers and hillsides on separate cells from 50 000 m², and creep `D = 0.4 m²/yr`** (before: off, and 0.2); `k`, `k_sediment`, `hard_k_factor` and the slide limits stay | AF2 (`docs/studies/af2-values.md`): of 39 sets and six candidates this one ranks first. No set met every target at 5 Myr. This one is too steep on hillslopes at 200 m on all three seeds (median 1.4 times the real range's top, 1.2 allowed); on seeds 2 and 3 its `ksn` is also just below the real range, and its smallest rivers cut 12 to 13 % too little at 50 m (10 % allowed), which was found after the choice. The whole model's target (D3) keeps its 5 % and is recorded as not met, and D3 now says how it is measured (user). The height half is met (at most 3.6 % with a halving, 200 to 25 m), the channel half is not (within 5 % for rivers of 1 to 30 km² down to 50 m; the smallest 8 to 13 % low at 50 m; large ones far off at 25 m). `D` is further above the published values than before |
| 2026-12-16 | **The sea keeps half of what reaches a river mouth** (`[delta] kept_share = 0.5`), creep and debris from the shore included; **a fan with no sea left to spread to ends at its flat top**, at every share, and the rest leaves the map | AF3 (`docs/studies/af3-coast.md`). Half is the top of the range for fast ranges of weak rock and the bottom of the range for other coasts. The shut-in rule needs no height in metres and does not depend on the cell size; it ends the towers and sand mounds at the map's edge. For the default map this reverses S32's choice that the sea keeps everything; a share of 1 gives that back, but for shut-in fans |
| 2026-12-19 | **A river cell's height is its bed:** between the cells the valley's bottom is moved to it along a smoothed river line, and cells near a channel no longer keep their mean (S47) | S47's plan session (`docs/plans/s47-plan.md`): with every cell's height as its mean, the ground lies a median of 3.2 m and up to 49 m below the simulated bed along the rivers and rises downstream on 40 % of the line, since a river cell holds part of both valley sides. Rivers and hillsides are on separate cells since AF1, so a river cell's height is the river's. Replaces "refined ground keeps each cell's mean" for those cells: 12 % of land cells move by over 5 cm, river cells by 3 m on average (18 %, 4 m rms, as built: the valley now rises evenly from the bed to the free ground within a cell, 2026-12-20) |
| 2026-12-19 | **A river's water in 3D is the painted line,** on the smoothed river line, at every distance and in both looks; **braided gravel beds become a step of their own** (S47a) | Channels are shallow for their width (1.3 m and 7 cm at 1 km²), so close up a river is mostly its water's ribbon, and with one painted line nothing hands over on the way in. The beds need their sources read and S47's valley bottoms seen first |
| 2026-12-20 | **The ground between the cells follows the flow directions and no longer keeps the cells' mean** (S47c): where water collects it runs straight from cell to cell along the flow, elsewhere it is rounded | Decided by the user after S47's look and a prototype of four surfaces (`docs/plans/s47c-plan.md`). With every cell's height as its mean, a valley along the cells' diagonal has a pit at every river cell and a saddle between two, 42 to 55 m a cell in deep valleys, and only a surface that knows where the valley runs removes them. Replaces "refined ground keeps each cell's mean" for every cell: in a deep valley the means end 8 m rms off the cells (3 m before), while the ground at the cells' centres is nearer to them (5 m rms, 7 before). The simulated cells are untouched |
| 2026-12-20 | **Braided gravel beds (S47a) wait until the simulation makes river reaches that are steep enough to braid, lie on gravel and have room;** S47b goes next | Decided by the user at S47a's plan session, which measured the default map (1024², 100 m, 208 and 501 kyr; river cells from 10 km²) before designing a bed. The rivers with 20 m of room or more (20 %) are on former sea floor and filled lakes and too flat: 0 to 2 % are over Leopold & Wolman's line. The rivers over the line (23 to 61 %, by what is taken as bankfull flow: 1 to 20 times the mean) have 3 m of room in the median and bare rock under 98 to 99.5 % of them. Both hold for 0.7 and 1.4 % of the cells, and a bed over 20 m wide for 59 and 101 cells of the map. A bed made up in the steep valleys would cut 4.5 to 10 m into their sides and lay gravel where the simulation has rock. `g = 1` deposits next to nothing since AF1. Replaces "right after S47" for S47a (2026-12-19); the step keeps its draft (`IMPLEMENTATION.md`) |
| 2026-12-20 | **The large scale comes first.** M4d pauses after S47c, and the simulation in steps of about 1000 years is worked on in this order: (1) rivers that build valley floors and plains; (2) ground that sinks, and a sea level that changes; (3) more kinds of rock, faults and granite bodies; (4) climate, then snow and glaciers (M6, M7, M7b) | Decided by the user. A terrain is to be developed in large steps first and then run on in smaller steps until its details are simulated (§4.1), so the model with large steps should be good before finer ones are built on it. M4d's detail is made up from the simulated world and can only be as good as that world: S47a found no place for a braided bed. What is left of M4d (S47b, S48, S49, S49b, S49c, S50, S51) stands in for what a finer simulation would make, and waits; what is built (the finer ground, shores, channels) stays, and M8 needs it. Smaller time steps alone add no detail: on 100 m cells 250 yr gives nearly the map of 1000 yr (check-up, AF2). Finer simulation needs finer cells and stays in a local window (2026-12-11). (1) starts with research and measurement, since M4b found no method that merges rivers on plains; M4c and S47a wait on it. Each of the four is drafted in a plan session of its own when its turn comes. Nothing was measured for this decision. M5, G1 and the UI refactor are not placed by it. Replaces "S47b goes next" (2026-12-20), "M4d goes next, then M5" (2026-12-11) and the rock steps' place "between S47 and S47b" (asked 2026-12-19) |
| 2026-12-20 | **M4d as paused: what was accepted against its rules and budgets.** (1) Levels 0 and coarser show every 2^L-th cell, not the average of the finer ones. (2) A level -1 tile takes 1.00 to 1.16 ms, over the budget of 1 ms. (3) The tiles of a frame take 9 to 10 ms, 48 of them, over the budget of 4 ms. (4) The scenic look takes up to 20.8 ms a frame at 4096², over the target of 16.7 ms. (5) Close up, a run at 1024² shows 0.98 pictures a second, not one (D10) | Recorded by the M4d check-up, which compared what was built with this log. Each was the user's choice at its step (S45b; S47c; S46a and S46c; S47; S47c) and is in `STATUS.md`, Known limits, with its figures; none was in this log. M4d's 30 frames a second holds, but for the standstill at each new picture of a run (0.1 s at 512²). S51 decides what of it stays when M4d goes on |
| 2026-12-21 | **The first large-scale milestone is M4e, rivers that build valley floors and plains** (8 steps, S52 to S59). Its check has four parts, on the default config at 102.4 km and 100 m cells, seeds 1, 2 and 3 at 500 kyr: 30 to 60 % of the floors under rivers of 100 to 300 km² are 100 m wide or more; at most 5 % of the river cells on low ground lie on a dead straight reach of 1 km or more; the same share at most 5 % on average on dried lakes; at least 15 % of the river cells from 10 km² have the slope, the room and 0.3 m of gravel to braid | Each part was settled by the user on figures from today's program, two trials and real land (`docs/research/valley-floors.md`; the table in `IMPLEMENTATION.md`, M4e). Today: 1 to 3 %, 11 to 16 %, 17 % and next to none. Three of the steps (the rivers' load, lakes, gravel) rest on ideas not shown to work here: each is tried in the program first, and if it misses, the user decides before anything is built. No way to the 5 % is known yet. Crossings per 10 km are reported and are no check, as S39 found them the weaker measure |
| 2026-12-21 | **M4e's methods.** The hillsides' rock counts in the rivers' load; lakes fill from their inlets; a thin cover of gravel that rock is cut under (after SPACE); a floor width per river cell (Turowski et al. 2024), wide in soft rock and narrow in hard rock. **The routing definition stays as it is** | Chosen by the user after two trials. Roughness of kilometres on delta land did not work: the same long straight lines. A floor width per river did, and the user chose that the rock decides it over wide floors everywhere (45 to 59 % of floors from 100 m, against 97 to 100 % and 8 to 51 % on real land). That hard rock gets the narrow end is an assumption. Left out: converging routing on flats, and thick valley fills like the *Genesis* cover's, which need sinking ground, a changing sea level, landslide dams or glaciers. The new rules stay off by default until the values are set again (S57); from then on the same seed gives another world |
| 2026-12-21 | **What M4e's check counts.** From S56 on, which stores a floor's width, that width decides part 1 (floors of 100 m or more) and part 4's floor of four water widths; the width read from the ground is printed beside it. Until then the ground stands in: the measured floor for part 1, and for part 4 ground that stays within 1 m of the bed for two water widths on the narrower side. Gravel is the sediment thickness as the cell stores it, 0.3 m or more | Decided by the user at S52. The ground shows no floor much narrower than a cell: at 100 m cells one that reads 100 m is really 150 to 200 m wide (`docs/studies/s52-valleys.md`). The 15 % of part 4 was judged by the trial's widths by the law. Gravel gathered on the floor would double the figure when the cells get twice as large |
| 2026-12-24 | **S57 defaults** selected by the user from before/after maps. Retain S56’s `g = g_sediment = 1`, gravel scale 1 m, lake slope 0.001, hard rate 1.2e-10/yr and belt 321 depths. [S57 trials](docs/studies/s57-values.md) gave `k=1.5e-5`, `k_sediment=3.75e-5` (as in S56) and soft rate 3.0e-10/yr | Allow 200 m hillslope agreement to give way first, then river steepness and mean height, preserving M4e. For part 2 require ≤5 % per seed averaged every 50 kyr from 200 to 500 kyr because straightness fluctuates. Exclude depths ≥0.5 m because lakes hide rivers, especially in seed 3’s closing bay |
| 2026-12-25 | **New workflow.** Claude writes plans, records and commit messages. Codex writes the README, research, studies, the texts around pictures and interface text, in one run for each step, and reviews a step once. `.claude/` (stop hook, settings, skills) is in git, and `development-workflow.md` is back in a shorter form. | Codex used up its limit too fast, twice during S57: plans and records took more than half of what it spent on writing, and the reviews are worth more. This replaces the choice of 2026-12-24 that Codex writes everything people read. |
| 2026-12-25 | **How valley floors look in 3D (S58).** The river's line stays and the floor is moved sideways around it, by slow noise of the place. Gravel lies on it in patches. No 2D overlay of the floor's width. | Chosen by the user on a look page. A river in the middle of its floor looked like a road, and a floor in one tint looked paved. The probe already prints the width. Accepted with the step: a coarsest close-up tile of 1.36 ms in valleys (budget 1 ms), and a gravel tint that can jump by a cell where the tiles begin. |
| 2026-12-25 | **M4e as built: what was accepted.** (1) Its check is met at 100 m cells and steps of 1000 yr only; on seed 1 it misses at 200 m cells and at steps of 500 and 5000 yr. (2) Part 2 is a mean over 200 to 500 kyr without cells under 0.5 m of water or more, not the share at 500 kyr as in the row of 2026-12-21. (3) A 4096² step takes 10.3 s, 59 % longer than with the default before. (4) Rivers on plains still run side by side, so M4c waits. (5) Floors are more even along a river than real ones. (6) The median hillslope on 200 m cells is 18 to 25 % over the real range | Recorded by S59, which compared what was built with this log. Each was the user's choice at its step (S55 to S57) and is in `STATUS.md`, Known limits, with its figures |
| 2026-12-25 | **Braided gravel beds (S47a) come right after the milestone on ground that sinks and a changing sea level,** before more kinds of rock | Decided by the user at S59, on `out/s59/look.html` and the figures under S47a in `IMPLEMENTATION.md`. Slope, gravel and room hold for 19 to 25 % of the larger river cells with the floor's width that the simulation stores, and for about 1 % with the room on the ground itself. Sinking ground changes how valleys fill and where gravel lies, so beds built before it would have to be set again. Not chosen: S47a as the next step, and waiting with no date until the ground itself has room. This replaces the condition of 2026-12-20 |
| 2026-12-25 | **The second large-scale milestone is M4f, ground that sinks and a sea level that changes** (6 steps, S60 to S65). Low ground and the sea floor sink by up to 0.5 mm a year in a broad pattern, the starting ground smoothed over 6 km; the map's edge sinks with it. The sea falls by 120 m and rises again every 100 kyr, with 10 kyr at its highest. Both are on by default at the end. Its check: at each high sea the sea has 80 to 120 % of its share at 97 kyr, on seeds 1, 2 and 3, and M4e's four parts still hold. The coast is measured beside the Marlborough Sounds and only reported | Each point was settled by the user on trials with a throwaway patch (`IMPLEMENTATION.md`, M4f). Sinking alone keeps most of the sea but still loses some (39 % of the map at 100 kyr, 31 % at 500), and only a changing sea level moves the coast and uncovers plains. Left out: a pattern that follows the coast (the same coast comes back at every high sea), 1 mm a year (the sea gets deeper without end), hills that sink (no long bays either, since our valleys are too narrow, and the sea grows), and asking for a coast like the real one |
| 2026-12-25 | **The app's new arrangement (UI refactor, UI 1 to UI 8).** A bar at the bottom, control groups in fixed places over the land, one panel at a time, H to hide them, and pages of their own for a new map and the saved worlds. The pace (years a second) and the step size (years a step) are two settings. Process values can be changed while a world runs. | Chosen by the user feature by feature, each on a mockup over a picture of the app; `docs/plans/ui-refactor-draft.md` has the 13 decisions. The simulation, `lmcli`, configs and snapshots stay as they are. M5 waits for UI 8. |
| 2026-12-26 | **What the rock milestone must do** (the third large-scale milestone; its name, check and steps come after M4f). About five kinds of rock with their own properties; the rock is known at every point and depth and erodes by its kind; land that shows its rock (cliffs and flat tops, long ridges, valleys along faults, granite massifs). The seed picks the kind of rock country, and the user can change it for a new map. A cut in the app shows the layers below a line drawn on the map. Faults are old ones only: they shift and weaken the rock before the run starts | Settled with the user one question at a time, before the research (`docs/research/rock-kinds.md`). Not chosen: faults that move during a run, which become a later piece of their own. Left out: caves and overhangs. Since the seed picks the country, checks on seeds 1 to 3 must name theirs. How the rock is computed and every value stay open |
| 2026-12-26 | **Rain acts on both cutting and deposition in M6**, as in the paper behind our river law (Yuan et al. 2019) and as approved with M4's defaults | Chosen by the user after the research (`docs/research/climate.md`, sections 3, 6.1 and 8), for the stronger rain shadow and to stay with the paper. Claude had recommended rain on cutting only, which ran in every trial. The price: in strong rain shadows the river solver does not settle at steps of 1000 yr, so M6 first needs shorter steps or a new solver. Tried the same day: steps of 500 yr fail too, but a gentler solver (the arriving sediment moves half of the way in each pass) ran every world that had failed to 500 kyr (section 6.1) |
| 2026-12-26 | **Ground sinks in proportion to the uplift rate (S61):** `sinking_share` 0.5 means half as fast as the hills rise, 0.5 mm a year with the default, and a new rate in the panel changes both | Decided by the user during S61, in place of a speed of its own in M4f's draft (2026-12-25) |
| 2026-12-26 | **M6 has a main wind with an adjustable spread** | Chosen by the user as recommended (`docs/research/climate.md`, sections 2, 6.2 and 8). One steady wind gives the clearest shadow but leaves about a fifth of the land without rain before a lower limit; with the spread at its narrowest it is still there. Left out: winds from all sides alike as a setting of its own |
| 2026-12-26 | **The share of rain that falls evenly is a setting, and its default is fitted to Puerto Rico's rain gauges** | Chosen by the user as recommended (`docs/research/climate.md`, sections 2, 7 and 8). No source gives the share for hills like ours. Half even gives about 2.8 between the wettest and driest twentieth of the land, Puerto Rico's gauges 3.4, so a share near half is expected; the fit is made when M6 is built |
| 2026-12-26 | **Mountains raise the total rain in M6**, they do not only move it. The rain setting is then the rain without mountains | Chosen by the user, for being closer to nature. Claude had recommended scaling to a fixed mean, since the rain model keeps no water budget. On S57's worlds at 500 kyr land then gets 1.28 to 1.45 times the setting if all rain follows west winds, 1.14 to 1.23 times if half is even (`docs/research/climate.md`, section 8). The size rests on values no source settles, so it is fitted together with the even share |
| 2026-12-26 | **M6 has temperature and evaporation, as yearly means,** and the default rain rises so that rivers carry about as much water as today | Chosen by the user as recommended (`docs/research/climate.md`, sections 4 and 8). At 1 m of rain and 10 °C only 0.41 m runs off at sea level. Lakes lose at most what reaches them; falling lake levels wait. Evaporation makes rain shadows drier, down to about a fifth of the mean runoff with half of the rain even, so the river solver must settle there first |
| 2026-12-26 | **The climate follows the sea-level cycle, as M6's last step,** with settings for the cooling and for the rain, and it can be switched off | Chosen by the user as recommended (`docs/research/climate.md`, sections 5 and 8). Everything before it is built and checked with a steady climate, so that the rain shadow and the ice ages can be told apart. A falling sea makes rivers cut faster and a drier climate slower, so M4f's checks are measured again with the cycle on |
| 2026-12-26 | **What M6 must pass:** rain on a ridge with a known answer; rain over real mountains against rain gauges; the same hills under opposite winds, where more rain must give gentler rivers. This replaces "rain shadows visibly reshape valleys" | Chosen by the user as recommended (`docs/research/climate.md`, sections 6.3, 7 and 8). In the trials the valleys look nearly the same from above. The even share is fitted to Puerto Rico's gauges, so the test takes other places: Oregon (weak shadow) and Santa Lucia, California (strong). The limits come from new trials with the choices above |
| 2026-12-26 | **M4f gets a seventh step, S63a, for the coast of plains that sink** (`IMPLEMENTATION.md`), before S64 switches the sinking on | On S61's world the user found the coast a bit weird. It has 39 small ponds for every 100 km of coast, 2 without sinking, and trial worlds with a changing sea still have 13 to 36 at high sea. Not chosen: working on it inside S61, since a rule for how rivers leave their sediment is a step of its own, and leaving it as a known limit |
| 2026-12-26 | **Marshes keep the coast of plains that sink closed (S63a):** in each step the mud that the deltas let go raises low ground by what it sank, to at most 0.5 m above the sea (`sim/marshes.hpp`). At most 15 ponds for every 100 km of coast are asked at high sea. No setting of its own | Chosen by the user after the trial. The drafted rule, sand that spills to the cells beside a river, hardly helped, since about half of the plain has no river (13.2 ponds became 12.5 on seed 1 at 200 m cells). The drafted target of 5 was reached by no rule that was tried; the Marlborough Sounds have 11. Not chosen: smoother fans, which make fewer islands but leave 18 to 29 ponds, and marshes that grow faster than the ground sinks, one more number without a source (`docs/plans/s63a-plan.md`) |
| 2026-12-26 | **M11, moving weather and clouds, is planned** and no longer an optional step | Decided by the user. It keeps its row in §4: check, rough size and what it depends on. It comes after the planet (M10b, next entry), and its method (§3.5) is chosen in its own plan session. The risk stays: believable moving storms are much harder than believable climate (§5), so M6 comes first |
| 2026-12-26 | **The planet becomes a milestone, M10b,** after glaciers (M7b) and before moving weather (M11). It is a coarse globe above the flat maps; the maps themselves do not become a sphere | Wished by the user (first 2026-12-13, §4.1), placed as Claude recommended. After M7b, since a planet needs rock kinds, climate and glaciers, which are easier to build and check on a flat map. Before M11, since most weather on a small map comes from outside, and a globe can supply it. M8, M9 and M10 can come before or after it. Not a sphere throughout: 4096² cells spread over an Earth-sized planet are about 5.5 km wide, too coarse for our hillslopes and valley floors, and routing and erosion assume square cells on a flat grid. It starts with a research step. Open: the grid on the sphere, the planet's size, and how regions pass water and sediment to each other and to the globe, which reopens D1 (no nested grids) |
| 2026-12-26 | **Flying through the land (S49c) is built now, beside M4f,** and not after the rocks and trees of M4d. Better flight mechanics (yaw, roll and pitch, researched from flight simulators, no fixed limit to the angle up and down) become a step of their own, S49d, whose place in the order is open | Asked for by the user. It needs only what is built and touches no simulation code, so it could be built in parallel. M4d stays paused, and S50 still measures the flight with rocks and trees in view |
| 2026-12-28 | **Steps are planned and built in cloud sessions and finished on the laptop.** The user tries each step there with `tools/try.sh`, changes are made in the cloud, then review, final build and merge follow on the laptop. Small work may be merged from the cloud too. S49d is the first trial | Asked for by the user. The cloud has no graphics card, no Codex and no `out/`, and the largest studies (45 GB) can't be moved, so the laptop makes the large worlds. Not chosen: reviews in the cloud before the user's trial (Codex is missing, and the code still changes), a laptop part that starts by itself (timings need a quiet computer), moving worlds through a storage service |
| 2026-12-28 | **How the plane flies (S49d).** Real lift, drag and weight, but no full simulator with moments. The keys move a stick, the stick turns the nose, and let go, the nose stays where it is. The horizon tilts with the plane, without a switch. It stalls and does not spin. `Q` and `E` are the rudder, the up and down arrows the motor. Without a key bank, climb and motor stay as they are | Decided by the user, 2026-12-26 to 28, the steering in the air among three ways ("I like 2 the most"). The first round, where the keys asked for a load, felt "a bit off". Not chosen: a plain simulator's stick without help, which in the trial sank 555 m in 40 s of a turn without a key. Loops and rolls may take 42 ms in 95 % of the frames, level flight and turns 33, as drawing faster is not part of the step |
| 2026-12-29 | **New worlds have sinking ground and a sea that falls and rises (S64).** With it the soft valley floors widen by 7.0e-10 a year, the hard ones by 2.8e-10, and `k_sediment` is 4.2e-5. M4f's check is met on seeds 1 to 3. | The user chose the set on 2026-12-28 and judged the new worlds good on 2026-12-29. The soft rate is about twice the highest fit to a real valley; the set closer to the measurements would lose the difference between soft and hard rock. The user did not accept the longer waits at 4096², so the smoothing of a new map and the rivers' passes were made faster before the merge. |
| 2026-12-29 | **A smaller workflow.** Two sizes of work, direct or a step. Claude builds a step itself from a plan of about a page. A step gets two reviews, Codex and the `reviewer`; `/simplify` and `/code-review high` run in buffer steps. Codex keeps the review at the end and the texts for readers. The user approves plan and merge and looks at what is visible. | The user asked Claude to judge which instructions it needs. From S58 to S63a (16 steps) `/code-review` found three faults that held up, two of them also found by Codex, while Codex and the `reviewer` found something in nearly every step. The old files are in `git show 2fb7f93:development-workflow.md`. |
| 2026-12-29 | **Hollows inland don't sink (S64a).** Ground that starts at or below 0 m, but isn't sea, gets an uplift factor of at least 0, so that rivers fill it to a flat plain. It has no setting | Chosen by the user among the rules that were tried, and judged alright on seed 6. It empties the large hollows and changes the least: at most 0.041 % of the cells on seeds 1 to 3. Not chosen: a hollow counted as 0 m before the smoothing, which takes sinking away from the sea nearby; holding whole areas without sea, which misses many hollows; leaving it as a known limit |
| 2026-12-29 | **M4f's check stands as it was set (S65).** Rivers that run straight are 3.6, 4.9 and 4.5 % at its seven moments and pass; over whole cycles of the sea they are 4.4, 5.8 and 5.1 %, and that is a known limit | Chosen by the user as recommended. A check over whole cycles would mean setting the values again |
| 2026-12-29 | **S47a's gravel beds are judged at high sea,** 500 kyr, with the lowest sea beside it | Chosen by the user as recommended: the hardest moment, since the flat lower rivers are drowned then, and the one that M4e's check uses |
| 2026-12-29 | **3D models are Blender scripts that Claude writes (S49f).** `models/<name>.py` becomes `models/<name>.model` with `tools/model.sh`; the app reads that file. The camera flies 30 m behind the plane, not 52. Only models have smooth edges, not the land. | Chosen by the user over modelling by hand and ready-made models. Smooth edges for the whole picture took up to twice as long on the laptop, and every limit was missed. |
| 2026-12-29 | **A second plane, a fighter jet (S49e).** It starts at 900 km/h, is chosen by a picture beside "Fly" or with `1` and `2`, and flies by the same rule and keys. `S` pulls and `W` pushes 12 g, and it can't be pulled into a stall. In both planes `W` pushes as hard as `S` pulls, so a reverse loop can be flown, and flights start higher: 450 m, the jet 1,500 m. | Decided by the user, who flew four rounds: turns and `W` were slow at first, choosing by words "feels weird". They also asked for the jet to run faster on 4096² maps before the merge; the 3D view now looks for rivers only where one is near, with the same picture. |
| 2026-12-31 | **New tests must catch the least visible mistake,** not only the plain one (`CLAUDE.md`, Always) | Chosen by the user as recommended. Gaps in tests were what the reviews found most from S59 to S64a, though every rule had been broken once and caught |
| 2026-12-31 | **The ponds beside rivers get a small step of their own right after S65,** before S47a | Chosen by the user as recommended, after the look at S65's worlds: small blue pixels that come and go while the sea rises. Rivers fill their beds and the ground beside them stays behind. A buffer step doesn't change the simulation, so S65 finishes without it |
| 2027-01-01 | **Speed step 3 comes before S47a, in four parts:** 3a faster steps with the same land, 3b fewer passes in the rivers' erosion, which changes the land a little, 3c the app's waits, 3d drawing in 3D | Asked for by the user, computing steps first. They chose 3a and 3b after an analysis of where the time goes and approved the plan (`docs/plans/speed3-plan.md`). Each part is merged on its own |
| 2027-01-02 | **The passes of the rivers' erosion are corrected where a load swings (speed step 3b),** though worlds come out a little otherwise | Chosen by the user as recommended, knowing that the plan's test of the land was missed by a little. Steps at 4096² take 8 to 9 % less, each nearer to the exact one |
| 2027-01-01 | **Every milestone ends with a speed step,** an in-depth performance optimization, right before its buffer step (skill `step`, "Speed step"). The land stays the same bit for bit, unless the user chooses otherwise | Asked for by the user, after speed step 3. Before the buffer step, so that the review that ends the milestone also covers the faster code |
| 2027-01-01 | **Deltas also fill low land behind them, but only while the sea rises (S65a).** The few ponds that are left are accepted for now, a known limit without a step | Chosen by the user as recommended, from trials: raising the ground beside rivers changed nothing, and the same rule while the sea stands makes more ponds. Up to 346 ponds became up to 66 on the default map |

---

## 0. Starting point

### From your answers

| Topic | What you said | How I read it |
|---|---|---|
| Experience | Comfortable with C++; also C and Python; choose the best language regardless | I assume no Rust and no GPU/shader experience. Languages are judged on merit, with learning cost listed as one factor. |
| Priority | Correct simulation first, also visually pleasing | Verification and physical units matter from day one. Visuals must not dictate the physics. |
| Map scale | User's choice, small to large | The hardest requirement here. See D1. |
| Use | Interaction style unsure; should work as a physics/game engine for other things | "Engine" has two very different meanings. See D2. |

### Your machine (checked)

| Part | Finding | Consequence |
|---|---|---|
| CPU | i7-1165G7, 4 cores / 8 threads, AVX2 and AVX-512 | Multithreaded SIMD code is a serious option, not just a fallback. |
| RAM | 31 GiB, no swap | 4096² cells × 20 float32 fields ≈ 1.3 GB. 8192² ≈ 5.4 GB. Memory is not the first limit. |
| GPU | Intel Iris Xe (integrated), Mesa, Vulkan 1.4 | No CUDA. It shares memory bandwidth with the CPU. |
| GPU doubles | Vulkan reports `shaderFloat64 = false` | Plan on GPU compute being float32 or lower. See D10. |
| Software renderer | `llvmpipe` is also installed | GPU code can silently run on the CPU. Always log the device name at startup. |
| Tools | gcc 13.3 and Python 3.12. CMake, Rust, Godot, Julia and glslc were not found on PATH | apt offers cmake, GLFW and glslc. The apt query showed no SDL3 or raylib package. |

The original analysis assumed this laptop was the only target. See the hardware row in the decision log.

### Two facts that shape everything

**1. One process model does not cover every map scale.** On a 2048-cell-wide map:

| Map width | Cell size | A 20 m wide river is | Natural description of rivers | Weather on the map |
|---|---|---|---|---|
| 2 km | 1 m | 20 cells | Flowing water with depth and velocity | Mostly imposed from outside; terrain shelters and funnels wind |
| 20 km | 10 m | 2 cells | Awkward middle ground | Some orographic (mountain-forced) effects |
| 200 km | 100 m | 1/5 cell | A line carrying discharge; width is sub-grid | Rain shadows are central |
| 1000 km | 500 m | 1/25 cell | As above | Also latitude gradients and Coriolis; tectonics and crustal flexure matter more |

The boundaries between rows are gradual, and my cell-size limits later in this document are rules of thumb.

**2. Explicit water simulation cannot reach geological time.** A shallow-water solver is limited by the CFL condition, roughly `dt ≲ dx / (|u| + √(gh))`. With 2 m cells and 10 m of water, dt is about 0.1 s, so 1000 years takes about 3×10¹¹ steps. Even at an optimistic 30 steps/s that is about 300 years of computing. Long-term erosion needs a different formulation (quasi-steady water, time averaging or acceleration), not just faster code.

---

## 1. Summary of recommendations

| # | Decision | Recommendation |
|---|---|---|
| D1 | Handling "any map scale" | Scale-aware process modules; build the **regional** regime first |
| D2 | What "engine" means | A headless simulation **library**; the sandbox is its first client. Not a general game engine |
| D3 | Accuracy vs plausibility | Set per process; conservation and verification tests are mandatory |
| D4 | Language | **C++20** core, **Python** for analysis and plots |
| D5 | World representation | **Layered heightfield** on a square grid |
| D6 | Time-scale architecture | Multi-rate scheduler plus a **climate-statistics** interface between fast and slow processes |
| D7 | Water model | Flow routing for long time scales; a shallow-water solver later for live water |
| D8 | CPU vs GPU | CPU first with GPU-friendly data layout; port measured hot spots later (OpenGL 4.6 compute) |
| D9 | Visualisation | 2D shaded map first, then your own 3D heightfield view (SDL3 or GLFW, OpenGL, Dear ImGui) |
| D10 | Numerics | SI units, uniform square cells, **double** for slowly changing elevation on the CPU |
| D11 | Map edges and forcing | Boundary conditions are explicit, per-edge settings |
| D12 | Interaction | All changes go through a command queue; watching and poking share one path |
| D13 | Build vs borrow | Write the core processes; borrow infrastructure; use research codes as references |
| D14 | Saves and reproducibility | Versioned binary snapshots plus a human-readable text config |
| D15 | Tooling | CMake, a small test framework, git, field inspector from the start |
| D16 | Deltas and moving coasts (M4, added 2026-12-03 at the user's request) | Rivers deposit into the sea as fans that build new land; lakes fill to their spill level; both are in the ledger. Built in S32 and S33; choices are in `IMPLEMENTATION.md` and `docs/models/sediment.md`. M4 ran 9 steps plus the added ones against 6 to 10 sessions planned |

---

## 2. Decisions

### D1. How to handle user-selectable map scale

This is the most consequential decision. It affects D3, D6, D7, D8 and the roadmap order.

The grid has a limited cell budget (say 512² to 4096²). The user picks the map width, and cell size follows. From 2 km to 500+ km is a range of at least 250× in cell size.

| Option | For | Against |
|---|---|---|
| **A. One universal model**, parameters retuned per scale | Least code; one pipeline | Not correct at most scales. A 100 m cell cannot represent a meander or a beach, and a droplet or pipe model has no sound meaning there. Conflicts with your first priority. |
| **B. Scale-aware modules, regional first.** Each process declares the cell sizes and time steps it is valid for; build ~25–200 m cells first | Honest. Mountains, river networks and lakes come early. The main solver is implicit, cheap and testable against analytic solutions. Rain shadows and snow fit naturally. | No visible flowing water, meanders or beaches until much later. Early interaction is "change forcing and fast-forward". |
| **C. Scale-aware modules, local first** (~1–5 m cells) | Live water is immediately fun to watch and poke. Meanders and beaches become possible. | Needs a robust shallow-water solver early, probably a GPU early. Landscape evolution is limited by fact 2. Mountain ranges and weather barely fit on the map. |
| **D. Multi-resolution / nested grids** (coarse region with fine windows) | The real answer to "both at once" | Very hard: conservation across interfaces, two process models that must agree, much bookkeeping. Likely to stall a solo project. |

**Recommendation: B.** It fits "correct first", gets vision items 1 and part of 2 working with the least numerical risk, and each early milestone is satisfying. Architect so a local module set can be added later: all quantities in physical units, no hard-coded cell size, and each process stating its valid range. When someone picks an unsupported scale, the program should **say so** and not silently produce nonsense. Treat D as out of scope.

What this means for "small to large": early versions will accept any size, but only the regional range is claimed to be physically meaningful. Small maps become properly supported when the local modules arrive (M8–M9).

**Choose C instead** if seeing and pushing water around is what will keep you coming back.

### D2. What "an engine to use for other things" means

I did not want to guess silently, so please confirm this one.

| Option | For | Against |
|---|---|---|
| **A. Simulation library**: no graphics or UI dependencies, clean API (create world, step, apply edit, read fields, save). The sandbox app and a command-line runner are clients. | Small extra cost. Good design anyway: testable, scriptable, fast to iterate on. | The API will change a lot early on. Other users get terrain and environment, not a game framework. |
| **B. A, plus stable C interface and Python bindings** | Usable from most languages. Python is a real second client that exposes API mistakes. | Interface and packaging upkeep. Too early at the start. |
| **C. Built as a plugin for an existing game engine** (e.g. Godot via GDExtension) | Games get rendering, input, audio and physics for free | Ties data types and lifecycle to the host; harder headless testing; engine version churn |
| **D. Your own general physics/game engine** (rigid bodies, assets, audio, scripting and so on) | Total control | A multi-year project of its own that competes with the terrain work. Mature engines and physics libraries exist. |

**Recommendation: A now, B once the API settles (after about M4), C only when a concrete game needs it.** I recommend against D. Don't design for imagined users. Let Python scripts, then any real second project, drive API changes. If you may ever share or sell this, check the licence of every dependency before adding it.

### D3. Physical accuracy vs visual plausibility

"Correct" needs a definition, because geomorphology has no exact ground truth. The erosion laws are empirical, and coefficients such as rock erodibility vary over orders of magnitude. Three separate levels:

1. **Verification:** the code solves its equations correctly (analytic solutions, conservation, and convergence of each process on its own test case as cells and steps shrink). This is achievable and should be strict.
2. **Validation:** the results have statistics like real landscapes (slope–area relation, Hack's law for river length, drainage density, hypsometry, realistic annual precipitation), and rates and time spans like published ones where such statistics cannot judge (how fast rock leaves the land, lakes and the sea fill, deltas grow). This is achievable in part.
3. **Prediction** of a specific real place. Out of scope.

| Option | For | Against |
|---|---|---|
| **A. Plausibility first** (graphics-style methods, tune by eye) | Fast visible results, robust | No way to tell bugs from features; parameters have no units; contradicts your priority |
| **B. Per-process fidelity levels** with mandatory conservation | Effort goes where it shows in the result; every shortcut is written down | Needs discipline and a short "model card" per process |
| **C. Research-grade everywhere** | Most defensible | Not feasible solo, particularly weather and coasts |

**Recommendation: B.** Proposed targets:

| Process | Target | Verify against | Acceptable shortcut |
|---|---|---|---|
| Initial terrain | Plausibility | Visual check, spectra | Noise is not physics. Erosion supplies the physics. |
| Flow routing, lakes | Exact on the grid | Hand-made cases, water balance | Grid direction bias, reduced with multi-direction routing |
| River incision | Established empirical law, verified numerics | Steady-state slope–area; knickpoint speed | Sub-grid channel width |
| Hillslopes, collapse | Mass-conserving; slope limits | Diffusion analytic solutions | No geotechnical failure mechanics |
| Live water | Conserving, stable, correct waves | Lake at rest, dam break, oscillating bowl | 2D depth-averaged only |
| Precipitation | Right pattern and magnitude | Single-ridge analytic/published cases | Not a weather-forecast model |
| Snow | Water-equivalent conserved | Constant-temperature melt cases | Temperature-index melt |
| Coasts | Qualitative trends | One-line shoreline diffusion case | Heavily parameterised waves |
| Clouds as visuals | Plausibility | — | Anything that looks right |
| Rock layers | Plausibility, like the initial terrain | The steady slope on each rock; bookkeeping tests | A picture of the world, not a geological history |
| Lake filling, deltas | Rules that keep the volume; rates within published ranges | Volume tests; rates against published figures | No transport under water, one grain size, nothing sinks |
| Uplift, map edges | A stated rule | The ledger | No faults or bending of the crust; a map has edges |

**The whole model** (added 2026-12-15, accuracy review, `docs/studies/accuracy-review.md`). Level 1 is asked of each process on its own test case. Put together, the equations need not have an answer that finer cells approach, and those of M3 to M4b did not: the river law acted on every cell, and hillside rock was laid on the rivers' beds (AF1 ended both). The target for the whole: at a steady state channels cut their uplift within 5 % at every cell size, and a halving of the cells between 200 and 25 m changes the mean height by less than seeds differ (9 to 21 %).

How it is measured (user, 2026-12-16): the mean of cut over uplift of the river cells in each class of drainage area from 0.1 to 100 km² (classes of 20 cells or more), and the mean height, both averaged over the second half of a run to 5 Myr. One class outside 5 % at one cell size or seed means not met.

- At the review: not met (channels 1.3 to 2.9 times their uplift, +39 and +56 % with each halving).
- Since AF2 (`docs/studies/af2-values.md`): **the mean height meets it** (at most 3.6 % with a halving, where seeds differ by 8 to 12 %), and **the channels do not.** Rivers of 1 to 30 km² are within 5 % from 200 to 50 m on three seeds. The smallest (0.1 to 0.3 km²) are 8 to 13 % low at 50 m, and the largest (30 to 100 km²) up to 6 % high. At 25 m, run to 2 Myr only, rivers above 10 km² are 17 to 60 % high.

Until it is met, every result is stated with its cell size, and a study states the change with each halving at a steady state.

Rules in all cases: **water, sediment and snow water-equivalent are tracked in a ledger** (initial + sources − sinks = current, within tolerance), and any intentionally non-physical feature (acceleration factors, brushes, clamps) is visible in the ledger or log.

### D4. Programming language and ecosystem

Wanted: fast grid loops, tree and graph algorithms, GPU access, graphics and UI libraries, embeddable in other projects, easy to resume after a break.

| Option | For | Against |
|---|---|---|
| **A. C++20** | You know it. Strong performance and SIMD, OpenMP. Direct access to OpenGL, Vulkan, SDL and Dear ImGui. Easy to embed in other engines. Related code exists (e.g. fastscapelib). | CMake and dependency friction; memory-safety bugs; needs a self-imposed simple style |
| **B. Rust** | Excellent build and package tool (a real help after breaks). Memory safety; easy safe parallelism (rayon); wgpu is a strong GPU layer. | New language in 1–2 h sessions. The borrow checker is awkward for some graph and in-place grid code. Fewer geomorphology references. |
| **C. Julia** | Excellent for numerics and experiments; one language from prototype to fast code; GPU array tooling | Weak fit for a standalone app and embeddable library. GPU support on Intel under graphics APIs is a poor match for rendering integration. Compile latency. |
| **D. Python + Numba or Taichi** | Fastest experimentation; NumPy and Matplotlib built in. Taichi can target Vulkan. | Graph-heavy routines are constrained; embedding in other projects is awkward. Upstream Taichi's latest release is 1.7.4 (31 July 2025), and the commit page I fetched showed nothing newer than July 2025, so I would not build on it. A community fork, taichi-forge, lists 2026 releases on PyPI; I haven't assessed it. |

Plain C gives up too much convenience for this size of project. Zig is interesting but still pre-1.0 as far as I know.

**Recommendation: A, with Python beside it** for plotting, parameter studies and cross-checks, at first by reading exported files (no bindings needed). Even ignoring what you know, C++ is strong for an embeddable engine. **Rust is a close and legitimate second.** Its tooling would serve your stop-and-start rhythm better; pick it if learning it is itself appealing, accepting slower early milestones.

If choosing C++: use a restrained style (plain structs, free functions, `std::vector`/`std::span`, few templates), warnings on, and sanitizers in debug builds.

### D5. World representation

| Option | For | Against |
|---|---|---|
| **A. Single heightfield** (one elevation per cell) | Simplest, fastest; most literature | Cannot distinguish rock from loose sediment, so no realistic hardness, deposition history or soil |
| **B. Layered heightfield (2.5D)**: a fixed set of fields: bedrock height, sediment/regolith thickness, water, snow, ice; rock properties per cell | Nearly as cheap as A. Separates materials that erode differently. Natural mass ledger. GPU-friendly arrays. | No overhangs, caves or arches. Detailed stratigraphy needs extra machinery (e.g. hardness as a function of x, y, z). |
| **C. Voxels / 3D grid** (possibly sparse) | Overhangs, caves, 3D geology | Memory and work grow by a large factor (one more dimension). Fine vertical resolution is costly. Erosion on voxel surfaces is blocky and much less studied. |
| **D. Irregular mesh / TIN** (Delaunay/Voronoi cells) | Less grid direction bias; adaptive resolution; used in research codes such as CHILD | Neighbour lookup and remeshing complexity; poor GPU and SIMD fit; harder editing and rendering |

**Recommendation: B**, stored as separate contiguous arrays per field (structure of arrays), with a **square grid**. Hexagonal grids reduce some direction bias but complicate rendering, stencils and file exchange. Sea-cliff undercutting can be a parameter (a notch depth) without needing real overhangs.

Choose C or a hybrid (heightfield plus local 3D patches) **only if caves or overhangs are essential**. They are not in your vision. Changing later is close to a rewrite.

Atmosphere fields can live on a separate, coarser 2D grid. A 3D atmosphere is a later question (§3.5).

### D6. Simulation architecture: coexisting time scales

Indicative scales. Actual values depend strongly on cell size and climate.

| Process | Natural time step | Time for visible change |
|---|---|---|
| Surface water waves (live) | 0.01–10 s | seconds to hours |
| Dynamic weather | seconds to minutes | hours to days |
| Snow accumulation and melt | hours to a day | weeks to seasons |
| Floods, bank collapse, storm waves | seconds to hours (events) | single events |
| Meander migration | months to years | decades to centuries |
| River incision, hillslopes, landscape response | years to thousands of years | 10³–10⁶ years |

Cost example for weather: with 1 km cells and 30 m/s wind, dt is about 30 s, or about 10⁶ steps per year. Running that continuously through 10 000 years of erosion is hopeless.

| Option | For | Against |
|---|---|---|
| **A. One global time step** | Trivial and consistent | The fastest process sets the cost. Rules out long evolution. |
| **B. Multi-rate operator splitting**: each process has its own step; a scheduler sub-cycles them | Standard, modular; testable one process at a time | Splitting errors and coupling order matter. Alone, it still can't bridge seconds to millennia. |
| **C. Two loops with a statistical interface**: the fast loop (weather, snow) simulates representative periods and produces a **climate summary** (precipitation, temperature, runoff and melt distributions, wind and wave energy). The slow loop (erosion) uses that summary and refreshes it when terrain has changed enough. | Bridges the gap honestly. Fast and slow models can be developed or swapped independently. Starts simple: the first "summary" is just uniform rain. | Needs choices about what to summarise and when to refresh. Individual storms don't shape the long-run landscape directly. |
| **D. Morphological acceleration factor**: simulate real fast dynamics, multiply bed change by N | Keeps visible water and events; used in coastal and river modelling | Only valid while terrain change per step stays small compared with the flow. Practical N is nowhere near what geological time needs, and large N distorts event behaviour. |

**Recommendation: C, implemented with B's scheduler**, with D available only inside the local live mode and always labelled in the UI.

Important subtlety: **erosion is nonlinear, so average rain does not give average erosion.** With erosion thresholds, rare floods can do much of the work. The climate summary should therefore allow a *distribution* (e.g. a few discharge classes with their frequencies), even if version 1 stores one value.

Design consequences, whatever you pick:
- A process is a unit that declares which fields it reads and writes, its stable or accurate time step, and its valid cell-size range.
- Processes exchange conserved quantities as **fluxes or volumes**, so the ledger can check every handover.
- The user sees two modes: **Live** (seconds to days, water and weather visible) and **Geological** (years to millennia, time-lapse). Switching requires defined state hand-over: what happens to standing water, snow and suspended sediment.

### D7. Water model

Often treated as a detail, but it determines which erosion methods are available.

| Option | For | Against |
|---|---|---|
| **A. Flow routing** (each cell passes discharge downhill; lakes from depression handling) | Steady-state water in one pass over the grid. No CFL limit. Foundation for long-term erosion. | No waves, momentum or flood timing. No meandering physics. |
| **B. Virtual pipe model** (Mei et al. 2007 lineage) | Easy, GPU-friendly, looks good, many tutorials | Drops momentum advection, so it is not the full shallow-water equations. Needs stabilising limiters; weak for fast, shallow, steep flow. |
| **C. Local-inertial scheme** (Bates et al. 2010) | Nearly as simple as B, with a clear derivation and wide use in flood modelling | Also drops advective acceleration; best for subcritical flow; can oscillate at low friction |
| **D. Finite-volume shallow water** (e.g. hydrostatic reconstruction or Kurganov–Petrova) | Most faithful: conserving, handles jumps and wet/dry fronts | Most complex and costly; careful boundaries and friction treatment needed |

**Recommendation:** **A** for the regional regime and geological mode (needed whichever way D1 goes). For live water, start the spike with **C**, since your priority is correctness, and move to **D** if tests show C's missing advection matters. This choice can wait until M8. B is fine as a throwaway prototype.

Droplet (particle) erosion deserves a mention: it is popular, quick and pretty, but its parameters usually lack physical units and its results depend on resolution and droplet count. I would not use it in the core.

### D8. CPU vs GPU

Rough expectation, **not measured**: for simple grid kernels, memory bandwidth is likely to be the limit, and the integrated GPU shares it with the CPU. A GPU port might give a small multiple over good multithreaded SIMD code, not the 50× seen with discrete cards. It could still be worth it, especially for compute-heavy kernels and for feeding the renderer. The G1 benchmark in §4 exists to replace this guess with numbers.

| Option | For | Against |
|---|---|---|
| **A. CPU only** (threads and SIMD) | Easiest debugging and testing; doubles available; handles graph algorithms well | May cap live-water map size |
| **B. CPU first, GPU-ready layout, port measured hot spots later** | Correct reference versions exist before porting; GPU effort is spent only where it pays | Ported kernels exist twice and must be kept in agreement |
| **C. GPU first** | Highest ceiling for stencil kernels; data already on the GPU for rendering | Slow debugging while you're also learning; float32; flow routing and implicit erosion are hard to parallelise |
| **D. Planned permanent hybrid** from the start | Each algorithm on its natural hardware | Synchronisation and data ownership complexity before there is anything to show |

**Recommendation: B.** It will probably *become* a hybrid: stencil work (live water, thermal, atmosphere) on the GPU; flow routing, depression handling and implicit stream-power solves on the CPU. GPU flow routing is an active research topic (look up "FastFlow", Jain et al. 2024, verify), not a starter task. Shared memory should make hybrid transfers cheaper than on a discrete card, but synchronisation still costs.

GPU programming interface (decide at G1, not now):

| Interface | For | Against |
|---|---|---|
| **OpenGL 4.6 compute** | Simplest route to compute plus rendering; lots of learning material | Older design; weak portability to macOS |
| **SDL3 GPU API** | Modern and cross-platform, much simpler than Vulkan | Newer, less material; shader compile step; SDL3 would be built from source here |
| **WebGPU** (wgpu-native or Dawn) | Modern, portable; first choice if using Rust (wgpu) | From C++, the headers and implementations are still settling |
| **Raw Vulkan** | Full control | Very large amount of boilerplate and synchronisation detail |

**Current lean: OpenGL 4.6 compute.** The simulation library (D2) must define its own compute boundary so graphics types don't leak into its API.

### D9. Rendering and visualisation

| Option | For | Against |
|---|---|---|
| **A. Offline output only** (PNG from C++, Matplotlib, optional Blender renders) | Nearly free; excellent for verification | Not a sandbox; slow feedback |
| **B. 2D map view**: hillshade, colour ramps, overlays, cell probe | Cheap; often the *best* way to debug; remains useful forever | Less immersive |
| **C. Your own 3D heightfield view** with a thin library | Full control, direct access to simulation data, visually satisfying | You write camera, lighting, water and level of detail |
| **D. Game engine (Godot)** | Good visuals and UI with little graphics code | Data copies and glue through GDExtension; engine concepts shape the app; harder GPU data sharing |

**Recommendation: B first (with PNG export from A), then C.** Don't pick D just for the viewer. Revisit it if D2 turns into a Godot game.

Libraries for B and C in C++:
- **SDL3** or **GLFW** for window and input. GLFW is in apt and minimal. SDL3 offers more and keeps the SDL GPU route open. I lean slightly to SDL3, fetched and built by CMake.
- **Dear ImGui** (plus **ImPlot**) for sliders, inspectors and graphs.
- **raylib** is a faster start for simple 3D. Its compute-shader support needs a non-default OpenGL 4.3 build (verify).

For large maps: a 4096² heightfield is about 33 million triangles at full detail, so the 3D view will need level of detail (start with plain downsampling; later chunked or clipmap LOD). Visual quality comes mostly from lighting, shadows, water shading, haze and colouring by slope, material, moisture and snow, not from more physics.

### D10. Numerics: precision, grid, units

**Precision matters here.** Between 2048 and 4096 m, float32 values are spaced about **0.24 mm** apart. Eroding 1 mm/yr with a 0.01 yr step is a 0.01 mm change, which **rounds away to nothing**.

| Option | For | Against |
|---|---|---|
| **A. float32 everywhere** | Fast, compact, GPU-native | Loses small increments as above |
| **B. double for bedrock and sediment on the CPU; float32 for fast fields** | Safe where it matters; modest cost | Conversions; GPU kernels can't update the doubles directly |
| **C. float32 with offsets or accumulators** (reference level plus delta, compensated sums, or fixed point) | Works on this GPU | More complex and easy to get wrong |

**Recommendation: B.** If slow processes ever move to the GPU, use C there: accumulate small changes and apply them in batches.

Related defaults:
- **SI units** internally, with time stored in seconds as double and shown as years or days.
- **Uniform square cells**, cell size always an explicit parameter.
- **Grid size independent of map width**, within memory and speed limits. Suggested sizes: 512² for development, 2048² as the main target, 4096² as a stretch goal.
- **Interactive** needs a number. Proposed: UI at 30 fps or more at all times; geological mode updates the picture at least once a second at 1024²; live water is faster than real time at a stated size. Please adjust.

Very rough scaling: explicit shallow-water cost for a fixed area grows about as 1/dx³ (halving cell size costs about 8×). Explicit diffusion needs `dt ≤ dx²/(4D)`.

### D11. Map edges and external forcing

A finite map must say where water, sediment, wind and moisture come from and go. This shapes results as much as the physics does.

| Option | For | Against |
|---|---|---|
| **A. Island** (sea on all sides) | Clean boundaries; natural base level; coasts for later | Every map is an island; air still needs inflow conditions |
| **B. Configurable per edge**: fixed base level, closed, open outflow, inflow river, sea | Covers valleys, coasts and islands; flexible for reuse | More cases to test |
| **C. Periodic (wrapping)** | Great for noise, FFT methods and atmosphere tests | Water on a sloped terrain has nowhere natural to leave |

**Recommendation: design the interface for B, implement A-like fixed base level first**, and use C only in tests and specific solvers (FFT methods need padding to avoid wrap-around). Sea level, **uplift rate maps** (essential for believable long-term mountains), prevailing wind, incoming moisture and base temperature are all explicit forcing inputs.

### D12. Interaction model

| Option | For | Against |
|---|---|---|
| **A. Configure and run** | Simplest; fully reproducible | Not much of a sandbox |
| **B. Live editing** that writes directly into simulation arrays | Quick to add | Races with the simulation; breaks reproducibility and the ledger |
| **C. Command queue**: every edit (raise, add water, change rain or uplift) is a timestamped command applied between steps | Serves watching and poking; edits can be saved and replayed; this is also the game-engine API | Slightly more design up front |

**Recommendation: C.** It lets you postpone "watch or poke?". Run the simulation on a separate thread from the UI once steps get slow, with the UI reading snapshots.

### D13. Build vs borrow

| Option | For | Against |
|---|---|---|
| **A. Write everything** | Deepest understanding, no licence worries | Time goes into solved problems |
| **B. Write the simulation core; borrow infrastructure** (UI, windowing, images, FFT, tests, config) **and use research codes as references** | Effort goes where the interest is; independent cross-checks | You reimplement some existing algorithms |
| **C. Build on a landscape-evolution library** (e.g. fastscapelib) | Strong long-term erosion quickly | Their data model and scope shape yours; less learning; check licence and maintenance |

**Recommendation: B.** Candidates: PocketFFT or FFTW (check FFTW's GPL licence), stb_image_write, FastNoiseLite or your own noise. For comparison, **Landlab** (Python) and **fastscapelib** are valuable reference implementations. **SWASHES** is a collection of analytic shallow-water test cases.

### D14. Saves, configuration and reproducibility

| Option | For | Against |
|---|---|---|
| **A. Own versioned binary snapshots** plus text config (TOML or JSON) | Simple, few dependencies, easy to read from NumPy | You maintain the format and any migrations |
| **B. HDF5 or NetCDF** | Self-describing; scientific tool support | Heavy dependency |
| **C. Images only** (16-bit heightmaps) | Opens anywhere | Loses precision and most state. Fine as an export, not a save. |

**Recommendation: A**, with 16-bit PNG/RAW heightmap export. A snapshot holds all state: fields, time, random-generator state, and forcing. The config records parameters with units, seed and program version.

Reproducibility target: **same binary, same machine, same inputs, same result**, which is a big debugging aid. Don't promise bit-identical results across CPU and GPU or different compilers. Parallel sums need a fixed order, and fused or fast-math operations can change results (avoid `-ffast-math`). Test across backends with tolerances.

### D15. Tooling, testing and debugging

| Option | For | Against |
|---|---|---|
| **A. CMake with FetchContent** (C++) | Common, no extra tool; pinned versions | Verbose; slow first build |
| **B. CMake with vcpkg or Conan** | Real package management | Another system to maintain |
| **C. Meson** | Cleaner build language | Less common among graphics libraries |

**Recommendation: A** (if Rust, Cargo settles this).

Also recommended from the start:
- **git**. The folder is not a repository yet. Commit a working state at the end of each session.
- **Tests:** Catch2 or doctest. Small physics tests run in seconds; slow convergence studies run separately.
- **Golden runs:** a few fixed seeds with summary statistics and images, to catch unintended changes.
- **Inspection:** view any field as a map, probe a cell, single-step, show min/max, NaN and negative-depth checks, and the mass ledger. This probably matters more than any other tool.
- **Profiling:** per-process timers built in; `perf` for deeper work; RenderDoc or apitrace for GPU work later.
- **Restart notes:** `STATUS.md` (where I am, next step), `DECISIONS.md` (what and why), one short model card per process (equations, units, valid range, tests, references).

---

## 3. Algorithm landscape

N is the number of cells. Costs are per step or pass unless noted, and ignore constant factors, which often matter more.

**About references:** ✓ means I confirmed the paper exists by web search today (title, authors or venue; I did not review the full texts). All others are from my background knowledge, so check them before relying on details. **(verify)** marks ones I am less sure of.

DOIs for some checked papers: Schott 2023 `10.1145/3592787`; Cordonnier 2018 (snow) `10.1111/cgf.13379`; Cordonnier 2023 (glaciers) `10.1145/3592422`; Paris 2023 `10.1145/3618350`; Tzathas 2024 `10.1111/cgf.15033`; Yuan 2019 `10.1029/2018JF004867`.

A good survey to start with: Galin et al., "A Review of Digital Terrain Modeling", *Computer Graphics Forum*, 2019.

### 3.1 Terrain generation

| Approach | Idea | Cost | Strengths / limits | References |
|---|---|---|---|---|
| Fractal noise (fBm, ridged, domain warping) | Sum octaves of gradient noise | O(N·octaves), parallel | Fast, controllable; no drainage logic, lakes and pits are arbitrary | Perlin 1985, 2002; Musgrave et al. 1989; Ebert et al., *Texturing & Modeling* |
| Midpoint displacement | Recursive subdivision | O(N) | Simple; visible artefacts | Fournier, Fussell & Carpenter 1982 |
| Spectral synthesis | Shape random spectrum, inverse FFT | O(N log N) | Exact spectral slope, familiar to an EE; statistically uniform | Voss; Saupe in *The Science of Fractal Images*, 1988 |
| River-network-first | Grow a drainage graph, then fit terrain | Depends on graph | Consistent rivers by construction; less physical | Génevaux et al. 2013 |
| Uplift + stream-power erosion | Mountains as balance of uplift and incision | O(N) to O(N log N) per step | Realistic ranges and networks from physics; the best fit for regional scale | Cordonnier et al. 2016; ✓ Schott et al. 2023 |
| Analytical stream-power solutions | Compute eroded shape from analytic solutions, iterated | Multigrid iteration | Very fast; steady-model assumptions | ✓ Tzathas et al. 2024 |
| Example-based / machine learning | Learn from real elevation data | Training or inference | Realistic look; weak physical guarantees | Guérin et al. 2017 |
| Real elevation data | Import DEMs | I/O | Excellent test input and validation reference | e.g. SRTM, Copernicus DEM |

Suggested path: fBm for starting roughness, then uplift plus erosion.

### 3.2 Drainage: flow routing and lakes

| Approach | Cost | Notes | References |
|---|---|---|---|
| D8 (steepest of 8 neighbours) | O(N) plus ordering | Simple, forms a tree, shows grid bias | O'Callaghan & Mark 1984 |
| Multiple flow direction, D∞ | O(N) plus ordering | Spreads flow; better on hillslopes; not a simple tree, which affects implicit solvers | Freeman 1991; Quinn et al. 1991; Tarboton 1997 |
| Priority-flood depression filling | About O(N log N) for floating point | Robust and short | Barnes, Lehman & Mulla 2014 |
| Graph-based depression routing | Near-linear | Routes through pits; designed for landscape evolution | ✓ Cordonnier, Bovy & Braun 2019 |
| Depression hierarchy, Fill–Spill–Merge | Mostly depends on depressions and water volume | Handles **lakes that don't overflow** (dry climates) | Barnes et al. 2020, 2021 |

Filling every depression gives lakes that are always full. Real lake levels need a water balance: inflow against evaporation and overflow.

### 3.3 Erosion: hillslopes, rivers, collapse

**Long-term river erosion**

| Approach | Idea | Cost / stability | References |
|---|---|---|---|
| Stream power law, explicit | `∂z/∂t = U − K·A^m·S^n` (A drainage area, S slope) | O(N); step limited by CFL | Howard 1994; Whipple & Tucker 1999 |
| Stream power, implicit (FastScape) | Solve down-to-up along the drainage tree | O(N), stable at large steps (n = 1 is a direct solve; otherwise iterate per cell) | Braun & Willett 2013 |
| With sediment deposition | Erosion minus deposition from sediment flux | O(N) per iteration | Davy & Lague 2009; ✓ Yuan et al. 2019 |
| Transport-limited / capacity-based | River carries at most a capacity; bed change from flux divergence (Exner) | Often diffusion-like step limits | Meyer-Peter & Müller 1948; Engelund & Hansen 1967 |

Caveat: **stable is not the same as accurate.** The implicit scheme is first order. With large steps it smears sharp knickpoints (numerical diffusion, as in backward Euler on an advection equation). See Campforts & Govers 2015, and Campforts et al. 2017 (TTLEM).

**Hydraulic erosion with simulated water (fine scale)**

| Approach | Cost | Notes | References |
|---|---|---|---|
| Droplet / particle | O(droplets × path length) | Pretty and quick; weak physical meaning | Beyer 2015 thesis (popular in hobby projects) |
| Pipe model + sediment capacity | O(N), CFL-limited | GPU classic; the capacity formula is graphics-oriented, not a calibrated sediment law | O'Brien & Hodgins 1995; Mei et al. 2007; Št'ava et al. 2008 |
| Shallow water + sediment transport (morphodynamics) | O(N), CFL-limited | Most defensible; needs grain size and bed layers | CAESAR-Lisflood (Coulthard et al. 2013) |
| SPH or 3D fluids | Very high | Not suitable for maps | Krištof et al. 2009 |

**Hillslopes and collapse (thermal erosion)**

| Approach | Cost / stability | Notes | References |
|---|---|---|---|
| Linear diffusion (soil creep) | Explicit `dt ≤ dx²/(4D)`; implicit or multigrid avoids this | Rounded hilltops | Culling 1960 |
| Nonlinear diffusion toward a critical slope | Needs care near the critical slope | Physically motivated | Roering et al. 1999 |
| Talus-angle relaxation | O(N) per sweep; large collapses need many sweeps | Simple; must be symmetric and conserving, or it creates grid patterns | Musgrave et al. 1989 |
| Event-based landslides with runout | Depends on events | Better collapse behaviour; more parameters | SHALSTAB for failure potential: Montgomery & Dietrich 1994 |

A talus angle measured on a real slope can't be applied unchanged to 100 m cells, which average away steep faces. The threshold depends on resolution.

### 3.4 River course changes and coasts

**Rivers changing course.** Three different things:

| Phenomenon | Scale needed | Approach | References |
|---|---|---|---|
| Drainage capture and divide migration | Regional | Emerges from stream power with uneven uplift or rock strength; D8 can make it jumpy | Braun & Willett 2013; Whipple et al. 2017 (verify) |
| Meandering | Sub-grid vector channel, or width of several cells | (a) Centreline migration from curvature, producing oxbows; (b) lateral erosion on the grid; (c) resolved 2D morphodynamics with bank erosion | Ikeda, Parker & Sawai 1981; Howard & Knutson 1984; Coulthard & Van De Wiel 2006; Langston & Tucker 2018; ✓ Paris et al. 2023 |
| Braiding, avulsion, fans and deltas | Resolved or cellular | Flow splitting plus deposition | Murray & Paola 1994; Slingerland & Smith 2004 |

A centreline model costs about O(channel points) plus neighbour searches. The difficulty is keeping the line and the grid consistent (floodplain, cut-offs, tributary junctions).

**Coastal erosion**

| Approach | Cost | Notes | References |
|---|---|---|---|
| Wave exposure from fetch or ray angles, retreat rate by rock strength | About O(coast cells × directions × ray length) | Practical first version; headlands and coves need care | Anderson, Densmore & Ellis 1999 for cliff retreat and marine terraces (verify) |
| One-line shoreline model | O(coast points) | Sediment moves alongshore; analytic diffusion case; unstable at high wave angles, which creates capes and spits and needs special treatment | Pelnard-Considère 1956; CERC formula (*Shore Protection Manual*); Ashton, Murray & Arnoult 2001 |
| Cross-shore profile (beach and cliff platform) | O(profiles) | Gives beach and platform shape | Dean's equilibrium profile 1977, 1991; Walkden & Hall 2005 (SCAPE) |
| Spectral or phase-resolving waves with morphodynamics | Very high | Reference only | Booij et al. 1999 (SWAN); Roelvink et al. 2009 (XBeach) |

### 3.5 Weather

| Approach | Gives | Cost | Notes | References |
|---|---|---|---|---|
| Parametric climate: lapse rate, latitude and season, prescribed wind | Temperature fields | O(N) | The necessary first layer | Energy-balance ideas: Budyko 1969; Sellers 1969 |
| Upslope or moisture-advection rain model | Simple rain shadows | O(N) per sweep | Easy; tuning-heavy | Roe 2005 review |
| **Linear orographic precipitation** | Realistic mountain rain patterns | O(N log N), a few FFTs | A transfer function in 2D wavenumber space, very natural with a signals background. Assumes uniform incoming flow and linear airflow; weak for very tall or blocking terrain. | Smith & Barstad 2004 |
| Mass-consistent diagnostic wind | Terrain-adjusted wind | Elliptic solve | Useful for local wind and snow drift | WindNinja (Forthofer et al.) |
| 2D / few-layer dynamic atmosphere with moisture | Moving weather systems | O(N × solver iterations), CFL or semi-Lagrangian | A "toy atmosphere". Making fronts and storms emerge is not automatic. | Stam 1999 (the solver is diffusive and not conserving as is) |
| 3D grid atmosphere with cloud microphysics | Convective clouds | O(Nx·Ny·Nz × iterations) | Visually impressive, expensive, hard to tune | Kessler 1969; Harris et al. 2003; Hädrich et al. 2020 (Stormscapes) |
| Stochastic weather generator | Storm sequences with chosen statistics | Very cheap | Excellent for driving snow and floods without simulating the atmosphere | Richardson 1981; rain pulses in Tucker & Bras 2000 |

Evaporation can start as a temperature-based formula, or Priestley–Taylor 1972 with a radiation estimate.

Suggested ladder: parametric → linear orographic → stochastic variability → dynamic atmosphere (M11; planned since 2026-12-26, optional before).

### 3.6 Snow

| Piece | Approaches | Cost | References |
|---|---|---|---|
| Rain or snow | Temperature threshold or blended range | O(N) | standard hydrology |
| Melt | **Degree-day** (temperature index); with a radiation term for sun-facing slopes; full energy balance | O(N) (shading adds more) | Hock 2003 review; SNOW-17 (Anderson) |
| Snowpack state | Single water-equivalent field; add density or cold content; multilayer | O(N) | Anderson 1976 |
| Avalanches and sliding | Slope-threshold redistribution | Like thermal erosion | Bernhardt & Schulz 2010 (SnowSlide); ✓ Cordonnier et al. 2018 |
| Wind drift | Transport by the wind field | O(N) per step plus wind | Liston & Sturm 1998 (SnowTran-3D) |
| Glaciers (M7b) | Shallow-ice flow and glacial erosion | Stiff, diffusion-like; costly | ✓ Cordonnier et al. 2023 |

### 3.7 Later: biomes and vegetation
Start with a lookup from temperature and precipitation (Whittaker or Köppen style). Later add plant competition and feedback on erosion and moisture (Deussen et al. 1998; Cordonnier et al. 2017). Leave room for per-cell vegetation cover that changes erodibility.

---

## 4. Draft roadmap

Session counts are **rough guesses** for 1–2 h sessions and could easily double for the harder items. Each session ends with a building, passing, committed state. Each milestone will later be split into one-session steps.

The order follows the decision log: regional first, terrain before general engine work, and an early 3D view (M1b).

| M | Milestone: what you can use when done | Done when | Sessions | Depends on |
|---|---|---|---|---|
| **M0** | **Walking skeleton:** one command builds, tests and runs; writes an image | Clean build from scratch; one test; `STATUS.md` | 2–3 | D4, D15 |
| **M1** | **Terrain generator** with a 2D shaded view, probe, seeds, save/load, heightmap export | Same seed gives same map; map width and cell count selectable; snapshot round-trips | 4–7 | D5, D9, D10, D14 |
| **M1b** | **Basic 3D view:** the generated terrain with a camera and lighting, no editing; downsample large maps | Orbit and zoom the terrain from M1; the 2D view still works | 3–6 | D9 |
| **M2** | **Rivers and lakes on static terrain:** depression handling, flow routing, drainage area, overlays | Hand-made cases pass; water balances; no unexplained sinks; timed at 512²–4096² | 4–6 | Boundaries (D11) |
| **M3** | **Landscape evolution:** uplift + stream power + hillslope diffusion, time-lapse | Steady-state slope–area and knickpoint tests pass; time-step and resolution study written down | 6–10 | D1, D3, D6, D7, D12 |
| **M4** | **Materials and sediment:** bedrock and sediment layers, slope collapse, deposition, rock hardness, ledger | Sediment conserved; fans or filled basins appear; collapse test is not grid-patterned | 6–10 | D5 |
| **E1** | **Engine check:** tidy the library API; drive it from a Python script | A script creates, runs, edits and reads a world without the app | 2–4 | D2 |
| **M4b** | **Rivers and hillslopes:** research into how others simulate them first; rivers on plains merge into a few large ones; hillslopes closer to real ones | Measured against real land before and after; fewer rivers side by side on plains; hillslope slopes within a number set at the start; ledger closes | 6–8 | M4, S36 |
| **M4d** | **Zoom into detail:** every simulated cell drawn up close, then finer ground, river channels, surface materials, rocks, trees and plants, all derived from the simulated world | Every cell seen up close at 4096²; refined ground follows the cells and their flow directions (a plane stays a plane, it stays within the heights around, streams run straight between the cells' heights; the cells' mean is not kept since S47c); the same seed gives the same detail with no seams; 30 frames a second or more (D10) | 7 or more | M4b, D9 |
| **M4e** | **Rivers that build valley floors and plains:** floors that are wide in weak rock and narrow in hard rock, gravel on the river bed, plains and dried lakes without dead straight rivers | On seeds 1, 2 and 3: 30 to 60 % of the floors under rivers of 100 to 300 km² are 100 m wide or more (by the stored width, from S56 on); the share of river cells draining ≥10 km² on straight reaches ≥1 km (every 50 kyr from 200 to 500 kyr) averages ≤5 % per seed on low ground (water <0.5 m) and ≤5 % across qualifying dried lake pairs; at least 15 % of the river cells from 10 km² could braid; ledger closes | 8 or more | M4b, AF1 to AF3 |
| **M4f** | **Ground that sinks, and a sea level that changes:** seas that last beside rising land, coasts and plains that move with the sea level | On seeds 1, 2 and 3: at each high sea from 197 to 497 kyr the sea has 80 to 120 % of its share at 97 kyr; M4e's four parts still hold; ledger closes. The coast is reported beside the Marlborough Sounds | 6 or more | M4e |
| **M4c** | **Meanders (waits for rivers that merge):** large rivers on plains wind, migrate and cut off oxbow lakes, as a centreline | Small bends grow as the linear theory says; sinuosity and bend wavelength against real rivers; ledger closes; the views draw the line | 5–8 | single large rivers on plains |
| **M5** | **Sandbox:** extend the 3D view; parameter panels, brushes, play/pause/speed | Edit while it runs; edits replay from a log | 6–12 | D9, D12 |
| **G1** | **Decision gate, benchmark:** one stencil kernel on scalar, SIMD+threads and GPU, timed alone **and in the whole program with simulation and drawing running together** | Measured table at three grid sizes, including frame rate and simulation speed together; GPU compute choice recorded | 2–4 | D8 |
| **M6** | **Climate v1:** temperature, wind, orographic precipitation feeding discharge | Single-ridge case checked; rain over real mountains checked against gauges; under opposite winds the same hills have gentler rivers where they get more rain; climate refresh rule works | 5–8 | D6, D11 |
| **M7** | **Seasons and snow:** accumulation, degree-day melt, meltwater runoff, simple avalanching | Snow ledger closes; seasonal snow line moves; melt reaches rivers | 4–8 | D6 |
| **M7b** | **Glaciers:** ice that grows, flows and melts; erosion of the rock beneath; moraines | Ice and rock ledgers close; a V-shaped valley becomes U-shaped; a warmer climate makes the ice retreat | not estimated | M6, M7 |
| **M8** | **Live water** in a local window of a large map, or on small maps: pour, rain, flood | Lake-at-rest, dam-break and bowl tests pass; stable over wet/dry fronts | 8–15 | D7, D8; local-scale support (D1); M4d's finer ground |
| **M9** | **Local erosion and wandering rivers:** sediment transport and bank erosion with live water, at the local scale; braiding and avulsion where water is resolved | Channels migrate; sediment ledger closes | 10–20+ | D1, D6, M8; M4c's centreline |
| **M10** | **Coasts:** wave exposure, cliff retreat, longshore transport | Headlands retreat and beaches form; one-line test passes | 8–15 | D11; regional or local variant |
| **M10b** | **Planet:** a coarse globe above the flat maps, with continents, plate movement, sea level and climate by latitude; a detailed region stays a flat map and takes its start from the globe | Not set; written in its plan session, after a research step | not estimated | the rock kinds milestone, M6, M7b; D1 looked at again |
| **M11** | **Dynamic weather and clouds** (planned since 2026-12-26, optional before; after M10b) | Moving cloud and rain fields consistent with the climate summary | 10–20+ | D6, D8, M10b |
| **M12+** | Biomes, vegetation, wildlife | — | open | — |

Flexibility:
- **After M5,** M6–M7 (climate and snow) and M8–M9 (live water) are fairly independent. Pick by interest.
- **Large scale first (2026-12-20, decision log).** M4d pauses after S47c. Next, in this order: rivers that build valley floors and plains; ground that sinks and a sea level that changes; more kinds of rock, faults and granite bodies; then M6, M7 and M7b. The first is M4e (2026-12-21), the second M4f (2026-12-25). The third has no row above yet: it gets its name, check and steps in its own plan session. M5, G1 and the UI refactor have no place in this order.
- **Natural stopping points** that would each be a satisfying project: M2 (map generator), M5 (erosion sandbox), M4d (a world to zoom into), M7 (living mountain landscape).

**General engine work (D2)** is **not yet scoped or included in the session counts.** E1 covers only the first review of the simulation's interface. Rigid bodies, audio, asset handling and other engine features each need their own milestone, added when you decide what the engine must do. Terrain comes first, and parts are pulled out of working code.

**Writing it yourself (D13):** the session counts were rough guesses made before this choice. Treat them as more likely to be too low, especially where you write your own FFT (needed by M6; check it against NumPy), noise and later physics.

**Rivers changing course:** drainage reorganisation came with M3–M4. Since 2026-12-10, meanders of large rivers on plains are M4c, at geological time steps and without live water; since 2026-12-11 it waits until rivers there merge. Bank erosion with resolved water stays at M9.

**Better rivers on flatter ground (wished 2026-12-08, placed 2026-12-10):** M4b was to make rivers on plains merge, and M4c to make them meander. M4b did not make them merge (S44, 2026-12-11), so both wishes are open. M4e (2026-12-21) takes up the straight lines; whether rivers then merge is measured at its end. Seen by the user: too many rivers that should merge into bigger ones, too straight, odd angles, mostly after a run on plains of filled lakes and deltas. Related: the flat-bed flicker (`STATUS.md`, Known limits), "Flats and depressions" and "Grid direction artefacts" (§5).

### 4.1 Big picture (long term)

Wished by the user (2026-12-13). A direction: nothing here has steps, and nothing is built for it ahead of time. Its globe is a milestone since 2026-12-26 (M10b).

**Goal.** Look at a whole planet and zoom fluently down to a patch of about 100 × 100 m with simulated water, vegetation and animals. A time control goes from 1× (real time) to many thousands of years a step. Zoom and time speed are chosen independently.

**Zoom decides what is drawn; the time step decides what is simulated.**
- Above a critical time step, individual plants and animals are replaced by **statistics**, which are then the simulation: for example how many trees can grow in the current environment. Water and sediment switch the same way, from live flow to averaged amounts.
- Going back to small steps fills in individuals again from the new statistics.
- Each kind of thing has its own critical step (for example animals at days or weeks, grass at about a season, trees at years or decades).

**What the switch needs.**
- Statistics rich enough to rebuild from: for plants, species and age mix, not only a count.
- After a short jump the same individuals are still there, changed only by what the statistics add or remove; the longer the jump, the fresher the fill.
- Check: a small patch run once with individuals and once with statistics over the same years ends with roughly the same totals.

**Levels and climate.**
- Planet: a coarse globe (grid on a sphere, continents, climate by latitude). Regions and patches take their starting state from the level above. An Earth-sized planet cannot be simulated everywhere at fine cells (about 510 million 1 km cells); a smaller planet is one way out.
- Biomes follow from temperature and precipitation (§3.7), not painted areas: rainforest, desert, snow and ice.

**Partly or not in the milestones yet:** animals and the two-way switch between individuals and statistics. Also sand dunes (wind moving sand), and lakes that never overflow with their salt flats (evaporation; Fill–Spill–Merge).

**Open, to decide when the work is close:**
- Do local changes persist, such as a dam after 1000 years, and do they reach the coarser levels?
- How finer levels hand water and sediment to each other. This reopens D1 (no nested grids) and the 2026-12-11 decision that fine detail is derived and not stored.

---

## 5. Risks and hard parts

| Risk | Why it is harder than it looks | Mitigation |
|---|---|---|
| **Resolution-dependent results** | Valley spacing, slope thresholds and flow concentration can change with cell size, so "the same world at higher resolution" looks different. Using physical units is necessary but not sufficient. | Run each process at two or three resolutions from M3; compare statistics; document valid ranges. See Pelletier 2010 on flow-routing resolution dependence. |
| **The "any scale" requirement** | Effectively two simulators sharing a data model | D1 = B; claim only tested ranges; defer nesting |
| **Mode and scale coupling** | Handing state between live and geological modes can create or destroy mass and give visible jumps | Define the hand-over and ledger checks before building live mode |
| **Shallow water stability** | Wet/dry fronts, thin films on steep slopes, stiff friction and waterfalls cause negative depths, oscillation and blow-ups | Use published well-balanced, positivity-preserving methods; analytic tests before erosion |
| **Water–sediment feedback** | Erosion changes flow, which changes erosion. Can cause checkerboards, one-cell trenches and runaway pits | Add one coupling at a time; limit bed change per step; refine dt to check |
| **Rivers that really change course** | Carving alone digs rivers in. Wandering needs bank erosion and deposition; on a grid, channels often follow cell axes | Choose which phenomenon you want (§3.4); consider a vector channel for meanders |
| **Grid direction artefacts** | 45° and 90° rivers, square cones, ridges aligned with axes | Rotation tests; distance-correct diagonals; multi-direction methods where appropriate |
| **Flats and depressions** | Easy case is short; ties, flats, nested and dry lakes are fiddly, and routing can dominate the run time | Test cases first; use published algorithms; profile at M2 |
| **Precision loss** | Small increments silently vanish; the ledger drifts | D10; ledger tolerances catch it |
| **Boundary artefacts** | Edges can dictate drainage; FFT methods wrap rain around the map | Padding; boundary tests; crop margins if needed |
| **Time-scale compression** | Acceleration or averaged climate can erase flood-driven behaviour | Compare accelerated and unaccelerated runs on short cases; keep forcing distributions |
| **Weather expectations** | Believable moving storms are much harder than believable *climate*. On small maps, most weather comes from outside. | Climate first; stochastic generator; dynamic atmosphere last, as M11 |
| **Snow that never melts** | Above the permanent snow line it grows without limit unless slides or glaciers move it | Avalanche redistribution; documented cap or sink in the ledger until glaciers (M7b) move it |
| **Coasts** | Wave refraction, sheltering and a moving, branching shoreline are hard on a grid; long-term validation is thin | Scope as qualitative; start with exposure and retreat |
| **Calibration and "does it look right?"** | Many interacting, weakly constrained parameters; correct code can still look dull | Dimensionally consistent presets; parameter sweeps in Python; compare with real DEMs |
| **GPU effort** | Little visibility when debugging, driver quirks, two code versions; limited speed-up on shared memory | Gate at G1; CPU version stays the reference |
| **3D rendering rabbit hole** | LOD, shadows and water shading can absorb months | Timebox visual work, also each step of M4d; keep the 2D view first-class |
| **Over-engineering the engine** | Plugin systems and abstract interfaces before two real processes exist | Extract interfaces from working code; E1 is the first API review |
| **General engine scope (D2)** | Rigid bodies, audio and assets are each large subjects and can crowd out the terrain work | Terrain first; add one engine feature at a time for a concrete use; give each its own milestone and stopping point |
| **Writing everything (D13)** | Self-written FFT, noise and physics need their own testing, and subtle errors look like simulation bugs | Test each part on its own first; compare with reference tools; write only what the next milestone needs |
| **Resuming after breaks** | Forgotten state and half-finished refactors | One-session steps, passing tests, `STATUS.md` with the next action, short-lived branches |

---

## 6. Next step and what is still open

**Next:** follow `IMPLEMENTATION.md`, starting with Step 0. It breaks M0, M1, M1b and M2 into one-session steps, each with a "done when" check. Later milestones stay coarse until they are close. Claude writes the code for each step, and you review it before it is merged.

**Deliberately deferred:**
- GPU compute interface: at G1.
- Live-water solver: at M8.
- What the general engine must do beyond terrain: when there is a concrete need.
