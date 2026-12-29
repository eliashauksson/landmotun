**Draft, not approved.** It can't be approved for building yet: S49d, S64 and the step on hollows come first ("What has to wait").

# S65 plan: the review that ends M4f

Planned by: Claude Opus 5.6 (the effort was not recorded), 2026-12-29, from `main` at 2fb7f93, `step/s49d-flight-mechanics` at 10e66d9 and `step/s64-values` at bcd01e2
Estimated time (guess, from S59's actual times): finishing this plan 30 minutes; building 45 minutes; measurements 30 minutes, or about 1 h 15 min if M4f's check has to run again; checks and reviews 2 hours; one sitting of about 25 minutes for the user
Approved by user: not yet; its scope was agreed on 2026-12-29, the final approval comes once the three steps are merged
Checked before approval: by a fresh reader with only the plan and the code, 2026-12-29: 14 points, all of them changed the plan. The largest: a planned test had the wrong expected value, moved drawing code had no check, and the crossings were of another moment than the study's. The final version needs a second check

"(guess)" marks what was not looked up or measured. "Trial" means the figures of S64's trial in the cloud (`step/s64-values:docs/plans/s64-trial/`), which are not the final ones.

## Goal

Close M4f, ground that sinks and a sea level that changes (`IMPLEMENTATION.md`, S65): its check written down part by part, the start conditions of S47a (braided beds) and M4c (meanders) measured on the new worlds, every entry of "Not yet checked" closed, the code tidied without changing a world, and the later fixes and repeated findings of S59 to the step on hollows looked at. Then the user reviews the milestone, `main` is tagged `m4f`, and S47a is next. No feature.

## What has to wait

| Before S65 | Where it stands (2026-12-29) | What S65 can't do without it |
|---|---|---|
| **S49d**, flight mechanics | Round 2 built, waits for the user's flight. S64's plan has it merged first | The sizes of the flight's files, its entries in "Not yet checked", the flight parts of the user's sitting, frame times |
| **S64**, the values and the new default | Built, waits for the user's look. Then study (about 3 hours), timings, documents, reviews | M4f's check with the shipped default, real land, times, what the user accepts of the 12 % longer step |
| **The rule for hollows inland that sink for ever** (decided by the user, 2026-12-28) | No plan, no branch, no number | The final worlds. It changes S61's rule, and 0.0 to 0.5 % of the map lies in such hollows on seeds 1 to 5 and 7 (8.4 % on seed 6), so M4f's check has to run again after it |

**These parts don't wait** and could be done now, if the user wants: the later fixes of S59 to S63a, the repeated findings, plan drift up to S63a, Conventions on ground, sea and marshes, and the refactors 1 and 2. I recommend waiting all the same: S64 and the step on hollows edit the same documents, and S65 would have to read them twice.

**What S65 needs from the step on hollows:** a run of `study_sea.py` on its finished program, seeds 1 to 3, with worlds kept in `out/`, seed 6 beside them, and the default map (512², seed 1) with snapshots at 480 and 500 kyr. With that S65 makes no large world of its own. This belongs into that step's plan.

## Conventions touched

- **Frozen definitions, config keys, file formats, snapshot versions (2 and 3), pinned results:** none.
- **Second definitions:** none changes.
- **Rules that exist twice:** none added. Step 5 looks at whether a copy can go.
- **Conventions, documents:** entries shortened (Steps, 6).

## Approach

### M4f's check: what exists and what is missing

Asked on seeds 1, 2 and 3 at 100 m cells and steps of 1000 yr.

| Part | Evidence so far (trial, seeds 1 / 2 / 3) | Missing |
|---|---|---|
| 1. The sea lasts: 80 to 120 % of its share at 97 kyr | 95 to 98, 101 to 103, 101 to 102 %; over 2 Myr on seed 1 it stays at 92 to 95 % | The final program |
| 2. M4e's 1, wide floors, 30 to 60 % | 39.0 / 55.1 / 48.9 | The final program |
| 2. M4e's 2, straight rivers, at most 5 % | 3.44 / 4.77 / 3.87. **At its limit:** with `k` changed by 0.1 or 0.2 %, two of eight worlds of seeds 2 and 3 are over it | The final program. **Any change of the ground's rule can tip it** |
| 2. M4e's 3, dried lakes, at most 5 % | 3.3, mean of 12 pairs | The final program |
| 2. M4e's 4, braiding, at least 15 % | 16.6 / 21.2 / 16.7 | The final program |
| 3. The ledger closes, `check_step.py` matches | Largest residual 0.036 of its limit at 1000 yr. `ctest` runs the second definition, on S64's branch also on the default itself | The final program; a case of `check_step.py` with a hollow inland |

Also to be written down, neither pass nor fail:
- **Seeds the values were not set on** (trial): 4 and 5 pass everything; 7 misses part 4 (11.9 %); 6 misses parts 1 to 3 of M4e because of its hollow. Seed 6 is the test of the step on hollows.
- **S63a's own target,** at most 15 ponds for every 100 km of coast at 497 kyr: 12.4 / 12.6 / 9.2 (trial). It is asked at 100 m and 1000 yr only: 22 at 50 m, 42 with steps of 5000 yr, and 12 to 19 between 500 kyr and 2 Myr.
- **Beside Marlborough** (reported, not asked): crook 1.51 / 1.41 / 1.36 against 3.01, arms of the sea 1 / 0 / 0 against 7. The coast is about as smooth as before M4f, as the draft said.

### The other things that S65 has to check

| What | Evidence that exists | Missing |
|---|---|---|
| **S47a's start condition** (steep enough, on gravel, with room, in more than a handful of places) | Trial at 500 kyr: room as stored 16.6 / 21.2 / 16.7 % of the river cells from 10 km², room on the ground 0.4 to 0.6 %. At the lowest sea (480 kyr) as stored 28.2 / 36.6 / 32.6 %. So, as at S59, it is met by the stored floor and not by the ground | The table of reaches (how many from 1 and 3 km, the longest), whose scripts are only on the laptop (`out/s59/braid_start.py`, `braid_room.py`); the default map; the moment at which it is judged (Decide, 3) |
| **M4c's start condition** (rivers on plains merge) | Trial: 3.76 / 3.49 / 3.57 crossings per 10 km at 500 kyr, 3.54 / 2.86 / 4.08 at 497; real plains 1.0 to 1.9. **Not met,** nor on seeds 4 to 7 (2.4 to 4.1) | The final worlds, at 500 kyr as at S52 and S57 (`study_valleys.py`'s measure; `study_sea.py` prints 497 kyr) |
| **"With sinking and fall at 0 every bit stays"** | Shown at S61, S62 and S63a against the program before each | One comparison over the whole milestone (Done when, 3) |
| **"A step more than a tenth longer goes to the user"** | 12 % at 4096² (S62) | S64's timing with the final values, and the user's answer |
| **Tested at two cell sizes, at 500 and 5000 yr** | Sea level and marshes: seen in `test_sea_level.cpp` and `test_marshes.cpp` | The same reading for `test_uplift.cpp` and for the hollows' rule |
| **The user has seen every visible part** | S63 and S63a, both with gaps (next section) | The sitting |

### "Not yet checked", sorted

As on `main` today. S49d, S64 and the step on hollows will add entries and may close some.

**For the user, one sitting of about 25 minutes** (guess), in the app with the final default:
1. Play a new map through a whole cycle of the sea, first in 2D, then in 3D (S63: not said whether both were seen). S64's look asks for nearly the same; if it was done there in 2D and 3D, this goes.
2. Low over a coast while the sea rises, with finer ground (S63).
3. The coast of a sinking plain at 497 kyr, with marshes (S63a: the look probably ended too early).
4. A flight over a 4096² world and one over a coast while the sea is at another level than 0 (S49c). S49d's try may cover them.
5. In a flight, switch to another window and back: does the plane wait (S49c)? `--smoke` can't take the focus away without a change to the program, as `flight_view.cpp` asks SDL for it directly.
6. The drainage area in 3D from afar on a 4096² map, while the view turns: does it flicker (UI 1 to 8)?

**For Claude:**
- Marshes at 50 m and over more than 500 kyr (S63a): the trial has figures for both, above. Close it with S64's study.
- The rounding term where only marshes keep something (S63a): a test of `add_output_rounding`'s condition (Tests, 1).
- A page or a new map that ends a flight (S49c): a check in `--smoke`, unless S49d has one by then (Tests, 2).
- A flight without room for finer ground on the GPU (S49c): stays a known limit, as the check exists.
- Frame times since S63's clean-up: S64 measures them.

**Known limits, as nobody here can check them:** another graphics card or screen, a display with another scale, another keyboard layout.

### What reading the code found

Since tag `m4e`, 19,400 lines of `src`, `apps`, `shaders` and `tools` were added and 2,900 removed, more than half of it by the UI refactor (guess).

- **Files over 600 lines** (S59 left none but a test script): `smoke_flight_checks.cpp` 785 (on S49d's branch), `settings_help.cpp` 664, `shading_scenes.cpp` 647, `view3d.cpp` 640, `shading_reference.cpp` 627, `view3d.hpp` 605, `detail/ground.cpp` 604.
- **Functions over 60 lines:** 42 on `main`, 38 at `m4e`, by a script that reads the indentation. New or much longer: `Smoke::check_sea_in_bar` 83 (89 on S64's branch), `Reference::shade` 200 (136), `parse_stored_config` 84 (63), `check_layers` 82. S49d's branch adds `check_fly_tilt` 73 and `steer_with` 65.
- **Duplication:** in `test_sea_level.cpp`, `moving_config` is `sinking_config` of `test_worlds.hpp` with a moving sea, and `every_process` is `with_every_process` with other sediment and gravel values.
- **Dead code:** `study_coast.py`'s part `bits` calls `without_share`, which no longer exists. It can't have run since S54, and `speed_compare.py bits` does its work today. By a count of names, no function in the headers of `src` and `apps` is unused.
- **Documents:** `STATUS.md` is back at 16,400 words (12,730 after S59), `docs/conventions.md` has 9,000.

### Plan drift found so far

- `PLAN.md`'s log has the seventh step, S63a, but not the eighth, the hollows.
- The speed of sinking follows the uplift rate (the user, S61). The draft had left that open, and no row in the log names it.
- The soft rock's floors widen at 7.0e-10 a year, twice as fast as any measured valley (S64, approved by the user). The log needs a row.
- The hollows take back a part of "the pattern asks only for heights" (S61).
- Not looked at yet: S49d and S64 as merged.

### What came back

- **Weak tests, in nearly every step.** Codex found tests that could miss a mistake in S60 (3), S61 (3), S62 (3), S63 (7), S49c (3) and S63a (3), and at least 19 more in S59 and the UI refactor, although rules are broken on purpose and a fresh reader is asked for exactly this. S65 reads them, sorts them by kind (NaN that compares as equal is one) and proposes a test helper or a line for the `executor`. What it will be is open.
- **Every other finding that held up** since S59 is read too, as the skill `buffer-step` asks. Only the weak tests were counted for this draft.
- **The `reviewer` reports that the records are missing** in S59 to S63a, each time, because they are written after it. One sentence in its instructions ends that; they aren't in this repository but in the workflow's own.
- **Checks that took a fixed sea for granted:** two of `--smoke` failed with S64's default. S64 repairs them.
- **Later fixes:** 16 steps on `main` have the line "Fixes needed after merge" open (S59, S60, UI 1 to UI 8 with 4a and 4b, S61, S62, S63, S49c, S63a), and one entry on the workflow. Candidates from reading: S61 (hollows, found at S64) and S63 (`--smoke`'s two checks, fixed in S64).

### What was tried

Nothing was built or run. The figures come from the two branches, the records, and scripts that count lines and names. The claim that this plan depends on most is that the worlds of the step on hollows can serve as the final ones, as S57's did for S59. "Done when", 2 checks it.

### Alternatives dropped

- **Measuring M4f's check again in S65 in any case:** about 45 minutes and 50 GB (S64's estimate) for the same bits.
- **Splitting `settings_help.cpp` and `Reference::shade`:** the first is nearly all texts, the second is `terrain.frag` line by line, long on purpose (`STATUS.md`).

## Decide at the start (the user)

1. **Straight rivers over a whole cycle.** The check reads part 2 at seven moments and passes. Over all 31 moments seed 2 has 5.21 % (4.10 and 4.52 on seeds 1 and 3). Recommended: keep the check as it was set and write the other figure under Known limits.
2. **Does a bay that land closes still count as sea?** (`STATUS.md`, S60.) Recommended: no change, as no trial world needs it. If part 1 fails on the final worlds, look there first.
3. **At which moment are S47a's beds judged?** Recommended: at high sea, 500 kyr, where most of M4e's check is read and the condition is hardest, with the lowest sea beside it.
4. **Which refactors** (Steps, 1 to 4). Recommended: all four.

## Steps

By the `executor`: 1 to 4, bit for bit, and the new tests. The rest by Claude.

1. **`tests/test_sea_level.cpp`:** `moving_config` becomes `sinking_config()` with `config.sea = ice_age`, `every_process` becomes `with_every_process(g)` with its two own values. No expected value changes.
2. **`tools/python/study_coast.py`:** the part `bits` goes, with what only it uses, and its line in the docstring. `as_before` stays, as other parts and `check_studies.py` use it.
3. **Files over 600 lines,** by moves only: `smoke_flight_checks.cpp` in two (start, steering and tilt; screen, crash, edge and small window), `view3d.hpp` and `.cpp` (the camera's part, THE EYE and THE PICK, into files of their own), `shading_scenes.cpp` and `detail/ground.cpp` if a clean cut exists (guess; to be read at the plan's final version). `shading_reference.cpp` and `settings_help.cpp` stay, with the reason.
4. **`Smoke::check_sea_in_bar`** and what else is new over 60 lines and is not one definition from top to bottom: split into functions.
5. **Rules that exist twice:** go through the list in `docs/conventions.md` and say for each what holds the copies together. New since `m4e` are the sea's curve (`lmio.py`), the broad pattern (`check_uplift_map.py`) and the marshes with their two constants (`step_fills.py`).
6. **Documents.**
   - `IMPLEMENTATION.md`: M4f's table gets a column with the final figures, met or not met with the reason; S47a and M4c their paragraph; S65 done.
   - `PLAN.md`: the rows under "Plan drift", and one "M4f as built, what was accepted".
   - `HISTORY.md`: the open lines of later fixes, and S65's entry.
   - `STATUS.md`: "Not yet checked" empty or with reasons; "Current step" without the finished steps' paragraphs, whose lasting rules first need a place; each open question read once. What goes is listed in `out/s65/dropped-questions.md`.
   - `docs/conventions.md`: entries on uplift, sea, marshes, flying and the app shrink to the rule and its place.
   - `README.md` by the skill `write-docs`: the roadmap.
7. **Start conditions** on the final worlds: crossings from the study's table; S59's two scripts for the reaches, on the default map and seeds 1 to 3, at 500 and at 480 kyr.
8. **What came back:** the findings since S59 read and sorted, the remedy chosen with the user, the `reviewer`'s sentence proposed for the workflow's repository.
9. **The hand-over** for the user's sitting, with worlds and places to open ("Two places" of the skill `step`).
10. **After approval:** merge, tag `m4f` on the merge commit, push both. Then S47a's plan session. The skill `buffer-step` has the next milestone drafted here; S47a stands before it (the user, 2026-12-25), so the rock milestone is drafted after S47a.

## Numerics

Nothing changes. Every world, snapshot and config text keeps its bits.

## Tests

1. **New: `add_output_rounding` where only marshes keep something.** The world of `test_marshes.cpp` in which the deltas keep 0 and marshes form. It asserts `StepReport::rounding_m3` itself, as the term is too small for the ledger's residual to show it. Expected value from ITS LIMIT (`sim/evolution.hpp`): 4 times the unit roundoff times the sum of the six absolute volumes, plus the other contributions to the limit in that step, by hand. Broken by dropping the marshes from the condition.
2. **New, if S49d has none: a page and a new map end a flight** (`--smoke`). Expected: no plane is drawn and the orbit camera is back in the next frames, as after `Esc`. Broken by taking each out.
3. **What the weak tests ask for,** once they are read.
4. **Must not change:** pinned hashes, all cases of `check_step.py`, the expected values in `test_sea_level.cpp`.

## Done when

1. `debug`, `release` and `tsan` pass in full; `--smoke` and `--check-shading` pass in the cloud and on the laptop.
2. M4f's table is filled from worlds of the final simulation: the last `lmcli` makes seed 1 again to 100 kyr with the same bits as the kept world, and `study_sea.py`, started on the kept worlds, prints the table again (guess: 5 minutes together). If the bits differ, the worlds are made again.
3. Against `main` from before S65: `speed_compare.py bits` gives all cases the same, and, as step 3 moves drawing code that it doesn't reach, `lmcli tile` gives the same bytes at places inland and on the coast, and the README's views the same pictures, as at S63.
   For the whole milestone: S57's default map (512², seed 1), without sinking and with a fixed sea, to 100 kyr with the program of tag `m4e` and with the last one. All fields that both save are the same. `speed_compare.py` can't compare across new keys, so this needs a small script. 100 kyr was chosen so that floors and fans in lakes act (guess; the script checks it).
4. No source file over 600 lines but those named with a reason.
5. "Not yet checked" is empty or gives a reason for each entry; no open line "Fixes needed after merge" up to the step on hollows.
6. The user has done the sitting and decided the four points.
7. `python3 tools/python/check_docs.py` passes. `/simplify`, `/code-review high`, Codex and the `reviewer` have run, and their findings are dealt with.

## Risks

- **Part 2 of M4e's check tips over 5 %** after the step on hollows, by chance alone. Then the user decides between accepting it, with the spread of S64's trial as the reason, and setting the values again. S65 doesn't search values.
- **S59's scripts expect a fixed sea** (guess: likely, as they are older than S62). Then they are adapted first, and checked on S59's table.
- **The final worlds are gone** when S65 starts, since the clean-up keeps only the last finished step's. They are the last step's, but its plan should name them.
- **Much of this plan is about code that will still change.** File sizes, "Not yet checked" and drift are read again when the three steps are merged.

## Out of scope

- Any change to the simulation, the values, the check's limits or the 3D view, whatever the look finds.
- The rule for hollows, building S47a, drafting the rock milestone.
- Valleys wide enough for the sea to flood; rivers that merge on plains; the speed ideas in Open questions.
