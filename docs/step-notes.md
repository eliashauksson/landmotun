# What finished steps left for later ones

Newest first. Read the entries of the area you change. Moved out of `STATUS.md` on 2026-12-29.

**S63a, the coast of plains that sink, is done** (`docs/plans/s63a-plan.md`; MARSHES, `sim/marshes.hpp`; `docs/models/stream-power.md`, Marshes), the fifth of M4f's seven steps. In each step the mud that the deltas let go raises low ground with at least 1 m of sediment by what it sank, to at most 0.5 m above the sea. At high sea at 497 kyr 12.5, 12.3 and 10.5 ponds are left for every 100 km of coast on seeds 1, 2 and 3, where 36.8, 36.2 and 30.0 were (at most 15 asked). Where nothing sinks every world stays bit for bit; since S64 the default sinks. What the next steps need to know:
- There is no setting (the user, 2026-12-26): the rule is on wherever ground sinks and `kept_share` is below 1. Worlds of S61 and S62 with both go on with marshes.
- What marshes keep comes off the ledger's outputs (`marsh_m3`, "less: kept by marshes"). `delta_bypass_m3` stays the whole share that the sea lets go.
- Marshes prevent ponds and don't close them. The ponds that a rising sea leaves are filled by rivers and deltas within some 7000 years, so the coast is counted 7 kyr after the rise.
- A sea that stays fixed now shrinks faster: 27 % of the map on seed 1 at 500 kyr, 30.5 before. One that moves keeps its size.

**S49c, flying through the land, is done** (`docs/plans/s49c-plan.md`; THE FLIGHT and THE KEYS in `core/flight.hpp`), moved forward from M4d and built beside M4f. **Fly** or `F`, then a click on the land, starts a flight in a small plane 300 m above that place; `Esc` ends it. No simulation code, config key or file format changed, and the orbit camera's pictures are the same. What the next steps need to know:
- What draws takes THE EYE (`EyeView`, `core/view3d.hpp`), made from any camera, and has to work far outside the map.
- The keys alone fly the plane, and without a key bank, climb and motor stay as they are. After a crash it goes on above the place, at the height of a start (450 m, the jet 1,500, since S49e), and the edge of the map doesn't stop it (all the user, 2026-12-26).
- A run is paused by the start and held until the end (`RunState::held`), so no new picture moves the ground in flight. What plays a world in flight has to change that first.
- `--frame-times` has a table "in flight", and `--check-shading` sees the finer ground from the free camera too.
- S49d gave the plane pitch, roll and a rudder, loops, stalls and a horizon that tilts (`docs/plans/s49d-plan.md`; only the flight, its camera and the reserve of tiles changed). A `FreeCamera` now has three axes, and `TerrainRenderer::draw` takes the eye ahead, whose tiles are made in time.

**S63, the sea level in the views, is done** (`docs/plans/s63-plan.md`; `docs/models/sea-level.md`, How it is shown), the fourth of M4f's seven steps: the app, its pictures, `lmcli tile`, `detail` and `info` show the sea at its level of the moment, and the New map page has the four settings of `[sea]`. No simulation code, config key or snapshot field changed, and with a fixed sea every picture is the same. What the next steps need to know:
- The land stays and the sea moves (the user, 2026-12-26). Heights are counted from 0 m, and what draws takes the level of the water it draws, `DepressionFill::sea_level_m`, as a parameter without a default. Members that carry it (`DetailSource`, `DetailView`) are 0 if forgotten.
- The heights' colours start at `lowest_sea_level(world.sea)`, not at the level of the moment.
- `--check-shading` also compares every 3D scene with itself 60 m lower. A new rule that counts a height from 0 fails there.
- The bar has a second row below 80 font sizes of window width, and not 75, in a world whose sea moves.

**S62, the sea level in the simulation, is done** (`docs/plans/s62-plan.md`; `docs/models/sea-level.md`), the third of M4f's steps, on by default since S64. With `fall_m` of `[sea]` at 0 every world stays bit for bit. Else the sea falls from 0 m, rises, stays high and starts over (THE CURVE, `core/sea_level.hpp`). With 120 m in 80 kyr, 10 of rise and 10 of high sea, and `sinking_share` 0.5, seeds 1, 2 and 3 have 41, 50 and 55 % sea at 497 kyr. What the next steps need to know:
- The curve is part of the world (`World::sea`), and the level follows from it and the time: `sea_level_at(world.sea, world.time_s)`. Heights keep their meaning. A step takes the level at its end for everything (THE LEVEL OF A STEP, `sim/evolution.hpp`). Both are the user's choices (2026-12-26).
- A world whose sea moves is saved as version 3, which older programs refuse; all others stay version 2 (the user, 2026-12-26).
- `check_routing.py` and `check_step.py` read the level from the snapshot. Measures that compare two moments still hold only for a fixed sea.

**The UI refactor is done and merged** (UI 1 to UI 8, approved 2026-12-26; `docs/plans/ui-refactor-draft.md` has the 13 decisions, the steps and what came out differently). The app's one long panel is gone. In its place are a bar at the bottom (step, play, time, pace, step size), a button for each of the ground's colour, the processes, the worlds and the help, and pages of their own for a new map and the saved worlds. Process values, uplift and rain can be changed while a world plays. The rules are in `docs/conventions.md` (The app and the simulation thread). No simulation code, config key or snapshot field changed. What the next steps need to know:
- A new config key also needs its entry in `src/session/process_settings.cpp` or `src/session/new_map_settings.cpp`, which say its unit, slider and place, and its texts in `src/io/settings_help.cpp`.
- Everything on the picture has a fixed place (`apps/landmotun/places.*`), measured before it is drawn, and `--smoke` checks at the planned window sizes that nothing covers anything else.

**S61, ground that sinks, is done** (`docs/plans/s61-plan.md`), the second of M4f's steps, on by default since S64 (`sinking_share` 0.5). With `sinking_share` at 0 every world stays bit for bit. Above 0 the uplift map comes from the starting ground, smoothed over 6 km (THE BROAD PATTERN, `sim/uplift.hpp`; `docs/models/uplift.md`), and goes from -share to 1. With 0.5 on seed 1 (200 m cells, fixed sea) 30.5 % of the map was sea at 500 kyr, 27 % since S63a's marshes. What the next steps need to know:
- A dry cell of an outlet edge sinks where the map is below 0 and never rises. A lake's water moves with its exit, also where that is base level. What sinks is an output of the ledger with a line of its own.
- The speed of sinking follows the uplift rate, so it changes with it during a run (the user, 2026-12-26). Programs from before S61 refuse a world whose map goes below 0.
- `check_uplift_map.py` is the pattern's second version. Its weights need `math.exp`; numpy's `exp` differs in the last bit.
- The coast of sinking plains was ragged; S63a's marshes hold most of it closed (Known limits). `pond_measures` of `tools/python/landform_coast.py` counts the ponds.

**S60, measures and baseline, is done** (`docs/plans/s60-plan.md`), the first of M4f's seven steps. `tools/python/study_sea.py` gives M4f's check with pass or fail and the table beside the Marlborough Sounds; `--snapshots FILE...` measures single worlds without a verdict. No world changed. Today's program fails part 1 only: at 497 kyr 18, 26 and 34 % of the sea at 97 kyr is left on seeds 1, 2 and 3 (`docs/studies/s60-sea.md`). What the next steps need to know:
- High sea is read at 97, 197, ... 497 kyr, in side runs of 7 kyr from the snapshots of S57's worlds. A world with a changing sea level is measured in the same way.
- One bay can decide part 1 (Open questions, S60).
- A run whose ledger does not close stops the command without tables: that is part 3's "fail".
- The coast's measures are in `tools/python/landform_coast.py`, the valleys' in `landform_valleys.py`. Crook and arms are compared at equal cell sizes only.

**S59, the review that ends M4e, is done** (`docs/plans/s59-plan.md`): the code is tidied up without a change to any world, the open questions are sorted, and `main` is tagged `m4e`.

**M4e, rivers that build valley floors and plains, is built** (S52 to S59; `IMPLEMENTATION.md` has the check part by part, `docs/studies/s57-values.md` the figures). All four parts of its check are met with the default at 100 m cells and steps of 1000 yr, on seeds 1, 2 and 3. Closest to their limits are parts 1 and 2 on seed 2. What the next steps need to know:
- The rules of S53 to S56 are on by default since S57: `k = 1.5e-5`, `k_sediment = 3.75e-5`, `g = g_sediment = 1`, gravel at 1 m, `lake_topset_slope = 0.001`, valley floors at 3.0e-10 (soft rock) and 1.2e-10 (hard rock) with a belt of 321 depths. `git show 33a1ba7:configs/default.toml` is the default before that and still gives the old worlds bit for bit.
- A floor's width is a stored number. The ground shows it from about two cells of width on; at 100 m cells a floor that reads 100 m on the ground is really 150 to 200 m wide. The 3D view draws every floor between the cells (S58).
- Steps of 5000 yr give another world than steps of 1000 yr. So a new process is compared at 5000 yr with S52's column for it, not with the check.
- Gravel at `H*` = 1 m and the belt of 321 depths are the user's choices (2026-12-24).
- Rivers on plains still don't merge, so M4c, meanders, waits.
