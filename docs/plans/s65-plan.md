# S65 plan: the review that ends M4f

Planned by Claude Opus 5.6, 2026-12-29, on `main` at 78cae41 (S49d, S64 and S64a merged). It replaces the longer draft of that morning (`git show 564ff6d:docs/plans/s65-plan.md`), whose scope the user agreed to.
Approved by the user: 2026-12-29, with all three choices as recommended.
Time (guess): cloud about 1 h 30 min, laptop about 1 h 30 min, the user about 25 minutes in the app.

## Goal

Close M4f, ground that sinks and a sea that moves (`IMPLEMENTATION.md`, S65): say part by part whether its check is met, measure whether S47a (braided beds) and M4c (meanders) can start, leave nothing unexamined under "Not yet checked", and tidy the code without changing a world. Then the tag `m4f`. The user sees no new feature.

## Choices for the user

1. **Straight rivers while the sea is low.** The check reads them at seven moments and passes: 3.6, 4.9 and 4.5 % on seeds 1, 2 and 3, at most 5 asked. Read every 10 kyr over whole cycles, the mean is 4.4, 5.8 and 5.1 % (4.1, 5.2 and 4.5 before S64a). **Recommended:** keep the check as it was set and write this down as a known limit. The other way, a check over whole cycles, would mean setting values again.
2. **When S47a's beds are judged.** **Recommended:** at high sea (500 kyr), the hardest moment and the one M4e's check uses, with the lowest sea beside it.
3. **The tidying** listed under Approach, 4. **Recommended:** all of it.

## Approach

**1. The check** (102.4 km, 100 m cells, 1000 yr). Nothing in the simulation has changed since S64a, so its worlds and figures count and aren't made again.

| Part | Asked | Seeds 1 / 2 / 3 | |
|---|---|---|---|
| Sea at each later high sea, of its share at 97 kyr | 80 to 120 % | 95 to 98 / 101 to 103 / 101 to 102 | met |
| M4e 1, wide valley floors | 30 to 60 % | 31.4 / 53.7 / 49.0 | met, seed 1 just |
| M4e 2, straight rivers | at most 5 % | 3.6 / 4.9 / 4.5 | met, seed 2 just |
| M4e 3, the same on dried lakes | at most 5 % | 3.1 over all | met |
| M4e 4, could braid | at least 15 % | 16.7 / 21.1 / 16.2 | met |
| Ledger closes, `check_step.py` matches | | residual at most 0.033 of its limit; in `ctest` | met |

Written beside it: other seeds miss parts (6, 7, 8, 52; `docs/known-limits.md`); the default map of 51.2 km keeps 77 % of its sea at 497 kyr, but the check doesn't judge that size.

**2. Start conditions,** from S64a's trial, to be confirmed on the worlds in `out/s64a/`:
- **M4c: not met.** 3.4, 3.5 and 3.2 rivers cross every 10 km of plain at 500 kyr; real plains have 1.0 to 1.9.
- **S47a: as at S59.** With room as the simulation stores it, 16 to 21 % of the larger rivers' cells qualify (29 to 37 % at the lowest sea); with room on the ground itself 0.4 to 0.5 %. Missing: how many reaches of 1 and 3 km that makes, by S59's scripts (`out/s59/`), which may have to learn that the sea moves (guess).

**3. "Not yet checked".**
- **The user, one sitting:** a whole cycle of the sea in 2D and in 3D; low over a coast while the sea rises, with finer ground; the coast of a sinking plain at 497 kyr; the filled hollow of seed 6 in 3D; a flight over a 4096² world and over a coast at low sea, and switching to another window in flight; whether the drainage area flickers from afar at 4096².
- **Claude:** the app's memory and pictures a second at 4096², and a step there after 100 kyr; `check_uplift_map.py` at 4096²; tests 1 and 2 below.
- **Closed by S64's study:** marshes at 50 m cells and over 2 Myr.
- **Known limits:** another graphics card, screen, display scale or keyboard layout; no room for finer ground on the GPU.

**4. Tidying, bit for bit.**
- `test_sea_level.cpp`: its two helpers use those of `test_worlds.hpp`.
- `study_coast.py`: the part `bits` goes. It calls a function that is gone since S54.
- `erosion.cpp` (612 lines), `detail/ground.cpp` (604) and `shading_scenes.cpp` (646): a part moves to a file of its own if a clean cut exists.
- `check_sea_in_bar` (89 lines) and `erode_and_deposit` (107, 12 more since S64) are split if they read better for it. `settings_help.cpp` and `shading_reference.cpp` stay long, with the reason.
- `/simplify` over what S60 to S64a built.
- **Not `view3d.hpp` and `.cpp` (609 and 645) nor `smoke_flight_checks.cpp` (796):** S49e and S49f are changing them. They are split here only if both are merged by then; else it stays in `docs/open-questions.md`.

**5. One reading** of `docs/known-limits.md`, `docs/open-questions.md`, `docs/step-notes.md`, conventions and `PLAN.md`'s decisions; what no longer holds goes. Known already: the log lacks that the speed of sinking follows the uplift rate (the user, S61).

**6. What the reviews found** since S59, and the open lines "Fixes needed after merge" in `HISTORY.md`. One pattern stands out: Codex found tests that could miss a mistake in nearly every step (22 in S60 to S63a with S49c, more since). S65 sorts them by kind and proposes one remedy.

**What was tried** (cloud, 2026-12-29): the claim behind "off by default, every bit stays", which no step had checked over the whole milestone. The programs of tag `m4e` and of 78cae41 made S57's default map (512², seeds 1 and 2) to 100 kyr, with sinking and the sea's fall at 0 in the new one. All 12 fields are the same bit for bit, valley floors among them. Two programs, four runs, 16 seconds.

**Conventions, formats, pinned results that change:** none.

## Tests

1. **`add_output_rounding` where only marshes keep something** (`src/sim/evolution.cpp`): `StepReport::rounding_m3` itself, expected from ITS LIMIT (`sim/evolution.hpp`), worked out by hand. Broken by leaving the marshes out of the condition.
2. **A page and a new map end a flight** (`--smoke`): the plane is gone and the orbit camera back, as after `Esc`. Broken by taking each out. If S49e or S49f is merged first, it is written on top of them.

## Done when

1. `debug`, `release` and `tsan` pass from a clean checkout; `--smoke` and `--check-shading` pass on the laptop.
2. `speed_compare.py bits` gives every case the same as `main` before S65. Where drawing code moved, `lmcli tile` gives the same bytes inland and at the coast, and the README's views the same pictures.
3. The table above stands in `IMPLEMENTATION.md`, with S47a's and M4c's figures.
4. "Not yet checked" is empty, or each entry has a reason.
5. The user has done the sitting. Codex, the `reviewer` and `/code-review high` have run.

## Out of scope

- Any change to the simulation, its values, the check's limits or the look, whatever turns up: that goes to the user or into `docs/open-questions.md`.
- Whether a bay that land closes counts as sea (S60): no world needs it now, so it stays an open question.
- A draft of the next milestone, which the skill `step` asks for: S47a comes first and is drafted. The rock milestone is drafted after it.

## Execute notes

Cloud, 2026-12-29.

- **Tests:** 1019, passing in `debug`, `release` and `tsan` (the one for huge pages skips itself in two of them). `--smoke` (114 checks) and `--check-shading` pass on the software renderer. The first `--smoke` on the final code ran beside `tsan` and the picture check and stopped at "steering in flight: not done after 60 s"; alone it passed. With S49f taken in, all of it again: 1024 tests in the three presets, the window checks and the picture check pass.
- **Bit for bit:** `speed_compare.py bits` against the program from before S65, 18 of 18 cases the same. `lmcli detail` at levels -1 and -4 writes the same files but for the version line; a tile takes as long as before the split of `ground.cpp`. The README's pictures are compared on the laptop.
- **Both new tests** were seen to fail: with the marshes left out of the condition, and with the end of the flight taken out for a page and for a new map.
- **`check_uplift_map.py` at 4096²** ran here and not on the laptop: the same bit for bit with cells of 100 m (391 475 hollow cells held) and of 12.5 m (smoothed in blocks of 4), 1.7 GiB, up to 2.5 minutes. The entry is closed.
- **S47a's reaches:** S59's scripts are on the laptop only, so `s65-trial/braid_reaches.py` counts them anew. On S57's default map at 500 kyr, made again here, it gives S59's row exactly (20.4 % and 0.8 %; 43 reaches from 1 km, 8 from 3 km, the longest 10.3 km).
- **Tidying:** `solve_slope_exponent`, `source.cpp`, `scene_parts.*` and `shading_fine_scenes.cpp` are files of their own. `/simplify`'s four readers brought one function for a world's water (`water_of`) in place of four copies, one Python class for a cell's neighbours, and simpler loops. What was left stands in `docs/open-questions.md`, S65.
- **Left long:** `check_sea_in_bar`, as it waits from phase to phase and a cut would hide the order. S49f and S49e were merged meanwhile, so `view3d.*` and the flight checks are split too: `core/river_lines.*` and `smoke_steering_checks.cpp`.
- **"Fixes needed after merge"** in `HISTORY.md` is filled in for every step since S59. Later steps had to put right S61 (slow new maps, hollows), S62 (slow steps at low sea) and S63 (two window checks that assumed a fixed sea); S65 adds a missing test for S63a and S49c. No world had to be given up.

- **Measured on the laptop** (`docs/plans/s65-results/`): S47a's reaches (`IMPLEMENTATION.md`, S65), steps and the app at 4096² (`docs/known-limits.md`). The app was measured on a new map, not on the world of 160 kyr, as `--frame-times` opens no saved world. Two small servers of another project ran beside it. `--smoke` (114 checks) and `--check-shading` pass on the graphics card, started by hand: the script's first try gave `run_hidden.py` a folder in place of a linked `out/`, which can't work, and it printed the failure but ended with 0.

- **Reviews in the cloud,** 2026-12-29, on 6db7271: the `reviewer` and `/code-review high` found no fault in the program. Fixed: a step time that counted the fill twice, three statements on S47a's reaches that didn't hold for the default map, the split that had waited for S49e, and `measure.sh`, which ended with 0 when a check had failed. Codex's review waits for the laptop. The split came after these two reviews; it moves code and changes none.

- **The window check of the jet** failed once in a cloud run, 2026-12-29, and passed in the others. The app was right: the check measured the jet's red paint with its fin, which is one pixel wide there and only just red enough. It now goes by the wing tips; seen to fail with the eye 6 m over the line of sight instead of 4.2.

- **S64's fixes after its reviews** (251403f) were read in the cloud, 2026-12-29: nothing found. By Claude alone, as the reviewers' diff didn't show them.

- **The user's look,** 2026-12-31, all six points: 1 the rise is believable, but there are many straight rivers at the start; 2 small blue pixels flicker while the sea rises; 3 alright; 4 too many small ponds, where one bigger lake would be expected; 5 no flicker seen, as a step takes many seconds, looks alright; 6 flying is good and smooth. Pictures: `docs/plans/s65-results/look/`. The causes of 1, 2 and 4 were found on the same worlds in the cloud, by switching off one rule at a time, and are in `docs/known-limits.md`.

- **On the laptop,** 2026-12-31, on 600cb08: Codex's review found no fault in the program and four small things, all fixed: the check that a page and a new map end a flight now compares with the last frame in the air and asks that no ground ahead is wanted any more; the marshes' rounding is also tested where deltas keep something; one comment named the wrong file. Both window checks pass (ad2afd8, the same program). Nine window pictures of the default map at 500 kyr are byte for byte those of `main` (b7537b6); `flying`, `new-map`, `worlds` and the card of `app-3d` weren't compared. The review needs a worktree whose `out` is a folder, not a link.

**What the reviews found since S59.** Faults in the program were few and small. Tests that could miss a mistake were found in nearly every step, mostly by Codex, though every rule had been broken once and caught. They are of six kinds:

| Kind | Example |
|---|---|
| Inputs that are alike, so a mix-up doesn't show | S62: the sea rises and stays high for equally long; S49c: the ground of the cells and the finest ground were equal where the flight began; S64: every lake starts at -7, never at +7 |
| A combination missing that new worlds have | S61: sinking ground with rock layers, and with valley floors; S64: a bit case with a fixed sea |
| A comparison that lets NaN pass | S61, and S63a's `largest_difference` |
| Only a total or an end is compared | S49c: a plane with one part inside out |
| It was so before the action already | UI 3: the 2D button's place |
| The test never ran | S61: a name typed wrong; S63a: a comma in the name |

Breaking a rule shows that a test sees the plain mistake, not the likely one. **Proposed remedy, for the user at the finish:** in `CLAUDE.md`, "See each new test fail once with its rule broken" becomes "See each new test run and fail once with its rule broken in the least visible way (two inputs swapped, one sign, one part), with inputs that all differ and the default's other processes on." One sentence for another, no new step.

## Hand-over

**Round 1, 2026-12-29. The `run` block has run;** what is left is the user's look. Open the app with the `open` block by hand, since `try.sh` would measure again after any new commit. The review's cloud part is built. The `run` block measures; it takes about 30 minutes (guess) and 3 GB in `out/s65/`, keeps the graphics card busy for about 5 minutes of them, and opens a window for that. The laptop shouldn't be in use for anything heavy meanwhile. Expected: `braid.txt` gives 16 to 21 % for the three seeds at 500 kyr and 29 to 37 % at 480; a step takes about 5 s (4.6 at 60 kyr in S64); both window checks say OK.

```bash run
docs/plans/s65-trial/measure.sh
```

```bash open
docs/plans/s65-trial/look.sh
[ -z "${MEASURE_ONLY:-}" ] || exit 0   # the measuring runs first, the user looks later
exec build/release/bin/landmotun
```

**What to look at,** about 25 minutes. The worlds are in `out/s65/look/`; on the page Worlds, type that path or use Browse.

1. **`1-sea-lowest`** (default map, 480 kyr), in 3D: go low over the coast, finer ground on, and play 20,000 years. The sea rises by 120 m in the first 10,000. Does the coast move in a believable way, and is the land that comes and goes free of holes and flicker?
2. The same world in 2D: play on for a whole cycle, 100,000 years. Anything odd on the way?
3. **`2-sinking-plain`** (102 km, high sea), in 3D: the coast of the flat land. Are the ponds and islands alright?
4. **`3-filled-hollow`** (seed 6), in 3D: the large flat plain inland. You judged it from a picture. Is it alright from the ground too?
5. **`4-largest`** (4096², the sea at -90 m): turn the map from afar in 3D with the drainage area as the ground's colour. Does it flicker so that it bothers you?
6. The same world, natural colours: fly over the mountains and over the coast. While flying, switch to another window and back. Does the plane wait, and is it smooth enough? It is the new plane, which you have seen in a picture only.

**Known, and not part of this step:** straight rivers on the dry sea floor while the sea is low.

**Still open, for "finish s65":** the README's pictures compared with the program before; the remedy above; Codex, the `reviewer` and `/code-review high`; then the records, the merge and the tag `m4f`.
