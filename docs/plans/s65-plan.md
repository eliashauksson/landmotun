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
