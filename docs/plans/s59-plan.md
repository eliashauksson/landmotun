# S59 plan: the review that ends M4e

Planned by: Claude Opus 5.6 (the effort was not recorded), 2026-12-25
Estimated time: building 45 minutes, with the worlds of step 5 beside it; the measurements of step 6 about 30 minutes, alone; checks 1 hour 15 minutes; one sitting of about 10 minutes for the user
Approved by user: 2026-12-25
Checked before approval: 16 points, all 16 changed the plan

Branch `step/s59-m4e-review`, in a worktree of its own (`.claude/worktrees/s59`), because the UI refactor is being built in another one at the same time. `out/` means the main checkout's folder, `/home/eliash/Documents/landmotun/out/`, which git ignores.

## Goal

Close M4e (`IMPLEMENTATION.md`, S59): its check written down part by part, the start conditions of braided beds (S47a) and meanders (M4c) measured so that the user can decide, every entry of "Not yet checked" closed, three files brought under 600 lines, and one new test for a fault that came back three times. No feature, no change to any world. Then the tag `m4e`.

## Conventions touched

- **Frozen definitions, config keys, file formats, snapshot version (2), pinned results:** none.
- **Second definitions:** `check_step.py` is split over one more file. Its calculation stays as it is.
- **Config keys** (Conventions, Config): a new key no longer needs a line in `check_config`.
- **Rules that exist twice:** none added. One copy goes, the list of 37 numbers in `check_config`.
- **Conventions, other groups:** entries shortened (step 7). The group "The app and the simulation thread" is left alone, since `step/ui1-bar` changes it.

## Approach

### What was found by reading and measuring

**M4e's check** (`docs/studies/s57-values.md`; nothing in the simulation changed since). All four parts are met on seeds 1, 2 and 3: part 1 48.8, 57.6 and 46.7 % (30 to 60 asked); part 2 3.2, 4.0 and 3.7 % (at most 5); part 3 3.1 % over 13 pairs (at most 5); part 4 21.4, 25.3 and 19.1 % (at least 15). It is not measured again.

**S47a, braided beds: the start condition is met by the floor's width that the simulation stores, and not by the ground itself.** It asks for reaches that are steep enough, lie on sediment and have room, "in more than a handful of places on the default map", with the room measured on the ground (`IMPLEMENTATION.md`, S47a). Since S56 a floor's width is stored, because cells of 100 m show no floor much narrower than a cell, and the user chose at S52 that part 4 counts it. Both, on S57's worlds at 500 kyr (`out/s59/braid_start.py`, `braid_room.py`; river cells from 10 km²; a reach is a run of qualifying cells along a river):

| World | Slope, room and 0.3 m of gravel, room as stored | The same, room on the ground | Reaches from 1 km, as stored | From 3 km | Longest |
|---|---|---|---|---|---|
| default map (512², seed 1) | 20.4 % | 0.8 % | 43 | 8 | 10.3 km |
| 1024², seed 1 | 21.4 % | 1.0 % | 149 | 44 | 13.2 km |
| 1024², seed 2 | 25.3 % | 0.9 % | 140 | 69 | 16.2 km |
| 1024², seed 3 | 19.1 % | 0.8 % | 130 | 42 | 8.1 km |

At S47a's session slope and room on the ground held for 0.7 and 1.4 % of the cells (1024²), without gravel; the same today is 1.0 to 1.9 %. So what M4e changed is the gravel and the stored floor. 90 to 93 % of the qualifying cells have a floor narrower than a cell, about 40 m in the median and 5.6 to 5.9 times the water's width. A bed would lie on the floors that the 3D view draws between the cells since S58, not on ground that the simulation shapes.

A second reservation stays from S47a's session: this is Leopold & Wolman's line of 1957. By the later lines that were found (van den Berg at 20 and 40 mm, a stream power of 4 kW/m) 0 to 3 cells a map qualify, because the rivers are small (median bankfull flow 3.2 to 3.5 m³/s). Beds would be a choice of looks more than a prediction.

**M4c, meanders: the start condition is not met.** Rivers on plains still run side by side: 4.28, 4.17 and 3.32 crossings per 10 km, where real plains have 1.0 to 1.9. The largest river's share of a crossing, 65 to 71 %, is inside the real range (47 to 83 %) but was before M4e too.

**Not yet checked: three entries.** S58's look on other worlds is the user's (step 5). S58's three measurements at 4096² are Claude's (step 6). "How much time the faster checks save" gets S59 as its second figure and is closed.

**Complexity.** Three source files are over 600 lines: `src/sim/evolution.cpp` 696, `src/io/config.cpp` 630, `tools/python/check_step.py` 621. Steps 1 to 3 split them. Steps 1 and 2 also shorten `check_step_amounts` (84 lines) and `format_config` (85). The other functions over 60 lines stay, because each follows one written definition or format from top to bottom, or is a list: `read_snapshot` 136 and `write_snapshot` 82 (`io/snapshot.cpp`), `lmio.read_snapshot` 113, `fill_fan` 119, `one_step` 112, `read_case` 98, `parse_config` 98, `erode_and_deposit` 95, `check_routing.main` 88, `diffuse_hillslope` 86, `prepare_step` 77, `channel_parts` 76, `FlowLinks` 75, `flood` 74, `print_usage` 71, `cmd_detail` 70, `cell_height` 70, `find_lake_groups`, `Channels::at` and `accumulate_drainage` 69, `fill_lakes` 68, `print_processes` 67, `make_tile` 66, `parse_stored_config` and `check_stored` 63, `fill_lakes` (Python) 62, `measure` (`accuracy_cells.py`) 61. So do those of the app and the renderer, which the UI refactor or M4d will change: `TerrainRenderer::draw` 154, `Reference::shade` 136, `MapRenderer::upload` 126, `draw_pass` 106, `check_detail_during_run` 77, `probe_section` 63. No unused function was found in `src` or `apps` (by a script that counts names).

**What came back.** Of the findings since the last review (S52 to S58), one kind came up in three steps, each time found by a reviewer and not by a test: a study script broken by a step that changed the config. At S54 and S56 `study_coast.py` could not run its older program, and at S57 `speed_compare.py` lost a case because the new default had become equal to it. No test starts these scripts. Step 4 adds one.

**Also found:** the laptop stopped without a shutdown twice on 2026-12-25 (11:11 and 12:42). S52's open question, that `run_segments` rewrites a world's `config.toml` on every call and could leave it empty, is therefore closed here (step 4).

### What was tried

The new test, as a throwaway (`out/s59/check_studies_trial.py`, `old_scripts_trial.py`), 1 second long:
- The 155 configs tried, from six scripts, are made without an error and have the default's keys.
- With a made-up key added to the default, `as_before` lets it through, and the test sees it: the fault of S54 and S56.
- With the scripts from before S57 (commit `22d2dcd`) and today's default, the case "deposition" equals the default: the fault of S57. It would not have caught S57's other one, `study_stream_power.py`, which refused the default for a reason of its own.
- It also shows a fault that is still there: a blank line inside `[valley_floors]` makes `as_before` leave two keys behind (Codex's first point on S56, Open questions).

### Alternatives dropped

- **Measuring M4e's check again:** two hours of heavy runs on a laptop that stops under load, for a program whose worlds are the same bit for bit.
- **One table of all config keys** for schema, reading, writing and checking: fewer places for each key, but types, ranges and comments differ, and UI 2 is about to build a table of the 20 process values.
- **The double Newton loop** (S55, Open questions): it touches the river's solve for no gain today. It stays an open question.

## Steps

**1. `src/sim/step_checks.hpp` and `.cpp` (new), from `src/sim/evolution.cpp`.** Moved unchanged, into `namespace lm::detail`: `StepAmounts`, `check_landslides`, `check_floor_law`, `check_step_amounts`, `check_sediment`, `largest_height_after_uplift`, `check_erosion_overflow`. The header says that these are step 0 of `sim/evolution.hpp` and are for `evolution.cpp` alone. Two parts of `check_step_amounts` (84 lines) become functions beside `check_landslides`: `check_erosion_config(const ErosionConfig&)`, from `k` to `gravel_scale_m`, and `check_delta_config(const DeltaConfig&)`. Both are called where their lines stood, so the first error reported for a config with several stays the same. Add the files to `src/sim/CMakeLists.txt`. Expected: `evolution.cpp` about 530 lines, `check_step_amounts` under 50.

**2. `src/io/config.cpp`.**
- `with_keys`, `parse_stored_config` and `settings_from_snapshot` move unchanged to `src/io/stored_config.cpp` (new, in `src/io/CMakeLists.txt`). Their declarations stay in `io/config.hpp`.
- `format_config` writes through a small local class, `ConfigWriter`: `section(name)`, `number(key, double)`, `integer(key, ...)`, `text(key, ...)`. `number` throws `std::invalid_argument("[section] key must be finite")` for a value that is not finite; today `toml_float` throws the same type without the name. The text written stays the same byte for byte.
- `check_config` loses its list of 37 numbers. It checks the seed as today, then turns an `std::invalid_argument` from `format_config` into the `ConfigError` with source "settings", line 0 and that message. The messages stay the same. Only a config with a seed too large and a number not finite now names the seed and not the number.
- `io/config.hpp`: the comment on `format_config` says that the exception names the key.

Expected: about 500 lines.

**3. `tools/python/step_creep.py` (new), from `check_step.py`:** `diffuse` and `pass_down`, unchanged. The docstring's list of files gets the seventh. Expected: `check_step.py` about 550 lines.

**4. `tools/python/check_studies.py` (new), a test in `ctest`** ("python: check_studies.py", registered like `check_valleys.py`, but it needs no `lmcli`), and four small repairs.
- The test makes the checks 1 to 4 and 6 of "Tests" and prints one line for each. It shows that the scripts' configs can be made, not that the studies run: `study_deposition.py` and `study_stream_power.py` want an older default, as their docstrings say, and `study_deposition.py`, `study_plains.py` and `study_valleys.py` make their configs inside the functions that run them, so they are not in it.
- `as_before` (`study_coast.py`) removes `[valley_floors]` up to the next table header or the end of the text, blank lines and comments included.
- `run_segments` (`study_runs.py`) writes `config.toml` only if it is missing, to `config.toml.part` first, which is then renamed. So a stop of the computer leaves no empty file.
- `.gitignore`: `tools/.venv/` becomes `tools/.venv`, so that a link to the main checkout's environment in a worktree is ignored too.

**5. The look, for the user.** Claude makes three worlds with the release `lmcli`, one core each (a copy of `out/s57/scripts/lmcli-1core.sh` in `out/s59/` that runs this branch's `lmcli`; the original runs `out/s57/lmcli`), at most two at a time, into `out/s59/worlds/`, all to 500 kyr with the default but for: (a) 1024² cells of 25 m; (b) 256² cells of 400 m, where creep and landslides do nothing with the default channel area, as the page says; (c) uplift 0.003 m/yr on the default map. Seeds 2 and 3 are there (`out/s57/study/runs/n1024-s2/t50.lmsnap` and `-s3`). A look page (`out/s59/look.html`) has for each of the five worlds a view from afar and one valley close up. The question: do floors and gravel look right here too? Below it, on seed 1, the reaches where a braided bed could lie, for the S47a decision. Pictures by S58's throwaway camera change (`out/s58/look-camera.patch`), in a worktree under `out/s59/`, removed afterwards. What looks wrong is listed and not fixed: the user decides whether it becomes a step or a known limit.

**6. Measured by Claude,** on mains, one after another, nothing else heavy running (not the UI session's tests either), release: the frame times, the new pictures a second close up in a playing run, and the app's peak memory (`/usr/bin/time -v`).
- Program: S58's throwaway change (`out/s58/look-camera.patch`), in which `run_times` also runs on a loaded world (the patch skips it there).
- Worlds: `out/s56/quick/n4096-settled.lmsnap` (4096²; its floors are only 48 kyr old, 90 % of them under 66 m), and `out/s57/study/runs/n2048-s1/t50.lmsnap` (2048² cells of 50 m at 500 kyr, 90 % under 538 m), which has the wide floors.
- Each world with floors and without. "Without" is `LM_BARE`, which empties the stored widths, and a `--config` with both `[valley_floors]` rates at 0, so that the playing run makes none.
- Three runs of each in turn, and the median, since `--frame-times` at 4096² falls into one of two speeds (`STATUS.md`, S46g).
- The figures go into Known limits. Target 16.7 ms a frame; a miss is reported, not fixed.

**7. Documents.**
- `IMPLEMENTATION.md`: M4e's table gets a column "S57" with met or not met; S47a and M4c get the paragraph on their start condition, S47a with both ways to measure room; S59 is marked done.
- `PLAN.md`, decision log, two rows: the user's decision on S47a; and "M4e as built, what was accepted": the check holds at 100 m cells and 1000 yr only (misses at 200 m, 500 yr and 5000 yr on seed 1); a 4096² step takes 10.3 s where it took 6.5; rivers on plains still don't merge; floors are more even along a river than real ones (median ratio 1.2 over 5 km); hillsides at 200 m are too steep.
- `HISTORY.md`: the 14 open lines "Fixes needed after merge", from `git log a85c548..main` and the later entries; and S59's entry.
- `STATUS.md` (19,800 words, read at every session's start): "Current step" keeps M4e's end and what is next, and the paragraphs on S47c and older go, since `HISTORY.md` has them; "Done" (4,000 words) becomes a pointer to `HISTORY.md`, after a check that each of its entries is there. "Not yet checked" is empty or gives a reason. Each open question is read once: it stays if a coming step can take it up or the user has to decide; answered ones and ideas about code that has changed since go. What goes is listed, with its text, in `out/s59/dropped-questions.md`, and the summary names it. It stays in git's history.
- `docs/conventions.md`: the entries on gravel, floors, lakes, deltas, separate cells and the snapshot's config text shrink to the rule and a pointer to the header or test that has the detail. "Config keys" loses `check_config`. "They are not saved in snapshots" becomes: not in the world's state, though the snapshot's config text has them.
- Three outdated statements: `docs/models/stream-power.md` ("rain has no effect on it until M6": since S56 rain sets the river widths that floors start from), `docs/studies/af2-values.md` (the README's pictures are of 500 kyr, not 1 Myr), `docs/models/valley-floors.md` (add the two sources that S56's plan names in its line 132 and the card lacks, Turowski et al. 2024, Eq. 11, and 2025, Eq. 4).
- `README.md`, by the skill `write-docs`: the roadmap (M4e done, what comes next). No picture changes.

**8. After the user's approval:** merge, the annotated tag `m4e` on the merge commit, push both.

## Numerics

Nothing changes. Every world, snapshot and saved config text keeps its bits.

## Tests

New, each broken on purpose once and seen to fail:

| | Checks | Expected value and its source | Broken by |
|---|---|---|---|
| 1 | the configs that `study_accuracy` (all cases), `study_values` (all stages), `study_stream_power`, `study_sediment` (with `variant_config`), `study_hillslopes` (all variants) and `study_coast` (with a share) make from today's default | made without an error, and with exactly the default's tables and keys, which `lmcli` requires (Conventions, Config keys) | `kept_share` renamed in the text that they get |
| 2 | `study_coast.as_before` on the default, and on the default with a blank line and a comment inside `[valley_floors]` | exactly the 39 keys that commit `10b8b2c` knew, the program it runs; the list is written in the test, copied from `git show 10b8b2c:configs/default.toml` | `kept_share` taken out of `ADDED_SINCE`; the old pattern for `[valley_floors]` |
| 3 | `speed_compare.bit_cases`, with `make_world` replaced by a function that does nothing | only "default", "command" and "from-file" have the default's values, since they differ from it in their commands | "deposition" without `RULES_OFF`, as before S57 |
| 4 | the same | at least one case with `g = 0`, the solve without deposition | `g` left out of `RULES_OFF` |
| 5 | `test_config.cpp`: `format_config` with `erosion.k` not a number, and `delta.kept_share` infinite | `std::invalid_argument` with "[erosion] k must be finite" and "[delta] kept_share must be finite" (`io/config.hpp`) | the check in `ConfigWriter::number` taken out |
| 6 | `check_studies.py`: `run_segments` with 0 segments on a folder that holds `config.toml` and `t0.lmsnap` | the file's time of change stays; another config is still refused; in an empty folder the file is made and no `.part` is left | the unconditional write put back |

All 766 tests of today stay as they are, among them the 22 on "must be finite" and those on `advance`'s refusals.

## Done when

1. `debug`, `release` and `tsan`, one after the other, each built and tested in full: 768 tests (766, `check_studies.py` and the new case in `test_config.cpp`).
2. `speed_compare.py bits` between `main`'s `lmcli` and this one: all 17 cases the same.
3. `lmcli generate` with both config files writes the same resolved config text as `main`'s, but for the version line.
4. `git ls-files src apps shaders tools | xargs wc -l`: no source file over 600 lines but the test script `tools/codex-review-test.sh`.
5. `landmotun --smoke`, debug and release, through `run_beside.py`. `--check-shading` is not affected.
6. The user has seen the look page, and decided on S47a.
7. `STATUS.md`, "Not yet checked": empty, or a reason for each entry.
8. `python3 tools/python/check_docs.py` passes.
9. `/simplify`, `/code-review high`, Codex and the `reviewer` have run, and their findings are dealt with.

## Risks

- **The laptop stops under load.** One heavy job at a time from this session, started only when the UI session's tests are not running; `sync` after each world.
- **The UI refactor changes `STATUS.md`, `docs/conventions.md`, `PLAN.md`, `IMPLEMENTATION.md`, `README.md` and `tests/CMakeLists.txt` too.** Whichever branch merges second settles the conflicts; the code files don't overlap.
- **Shortening loses something.** No rule, limit or figure leaves `STATUS.md` or Conventions before the place that has it is found. Open questions that are dropped are listed (step 7).
- **The look finds floors that look wrong on 25 m cells,** where floors over 250 m are cut off at 10 cells. That is a known limit already.

## Out of scope

- Any change to the simulation, the values or the 3D view, whatever the look finds.
- Building S47a or drafting the next milestone (ground that sinks and a changing sea level). The draft comes after the tag, in a planning session of its own.
- Files of the app and the renderer.
- The speed ideas in Open questions.
- The comparison of the Max plan's trial (`model-workflow.md`).

## Execute notes

- **No run of the tests before the build:** the hook had recorded a pass for exactly this code (2026-12-25 11:33).
- **The laptop stopped a third time that day, at about 13:34,** during the release build, which `out/s59/turn.sh` held to half the processor. No source was lost: the code is the one that passed the 768 tests at 13:24. The release build and the comparisons were begun again.
- **The worlds of step 5** were made with `main`'s `lmcli` before the build was done (the same bits), in ten pieces of 50 kyr, so that a stop costs one piece.
- **The camera program** is built from an exported copy of the source (`out/s59/wt`), not from a worktree of its own: git isn't used outside this step's worktree.
- **`tools/python/check_docs.py`** changed in a comment, which gave `tools/.venv/` in `.gitignore` as its example. Not in the plan.
- **Step 6:** the playing run takes its values from `--config` and not from the loaded world, so each case has a config of its own (`out/s59/times/`): today's default at the world's size, and the same with both `[valley_floors]` rates at 0.
- **The look (step 5), 2026-12-25:** the user judged the five worlds right; nothing to list. The page also shows each close view without floors. The sand's comb-like edges on seeds 2 and 3 and on 25 m cells are the same without floors.
- **Steps 1 to 4 built** by the `executor`, 768 tests passed (13:24). Rules broken on purpose: ten, for tests 1 to 6, each caught. "Done when" 2 to 4 are met: `speed_compare.py bits` 17 of 17 the same, the configs the same but for the version line, no source file over 600 lines but `tools/codex-review-test.sh`.
- **Different from the plan in steps 1 to 4:**
  - `format_config` has 83 lines and had 85: one call for each key. `check_step_amounts` went from 84 to 39.
  - `run_segments` also calls `fsync` before it renames `config.toml.part`; no test checks that.
  - Test 1 makes 185 configs (155 in the trial), as it takes all cases of `study_sediment`. Test 4 asks for `g` and `g_sediment` both 0. Test 6 starts from a folder with a leftover `.part` and replaces `lmcli` by a function, since `run_segments` runs `route` even with 0 segments.
- **`lmcli-main`,** which the comparisons use, was built in S58's working folder on the commit of its plan. `git diff 13c1df4 main` shows no change in `src/sim` or in how configs are read and written since then.
- **`build/release` in the worktree is a leftover of the stop** (configured, no object files). Its deletion was refused, as the command built the path from a variable; the release build is in `out/s59/executor/build-release`.
- **`/simplify`** (four reviewers; no result changes). Done: `format_config` words the seed's refusal with its key, so `check_config` has neither a seed check nor a second `try`; `ConfigWriter` appends to the caller's text; `check_step_amounts` takes the `Processes` and makes all the config checks, landslides and floors too, in the same order, where three calls and a value set by the caller stood ("moved unchanged" no longer holds for its signature); the new C++ test uses Catch2's matcher, and the seed's test now reads the message too; an unused include gone; `check_studies.py` without a folder and a guard that did nothing. Left, in `STATUS.md`, Open questions: four points on the study scripts. Not taken: caching the 17 configs of `speed_compare.py` (10 ms), and moving `make_world` out of `bit_cases`, since the plan names the replaced function.
- **`/code-review high`:** no important issue.
- **Codex's review** (gpt-6.3-astra, six points). Four held up, in three fixes: `as_before` stops at the table's last key and keeps what stands before the next header, so its text is again that of the runs already made (the plan had asked for everything up to the header; the old pattern, which stopped at a blank line between the keys, stays gone), and an indented header ends the table too; the case without deposition must also have `k` above 0; test 6 also starts from a new folder. Test 2 now also checks that a comment before the next header stays. Nine rules broken on purpose after these fixes, each caught. Not taken: two callers of `run_segments` on one folder (no script does it, and they would already write over each other's `part.lmsnap`), and a case that someone takes out of `bit_cases` on purpose.
- **Step 6, run on 2026-12-25 from 14:09 to 16:04,** 12 runs. Two were set aside and made again because the UI refactor's session built or tested beside them. Medians in `STATUS.md`, Known limits; tables in `out/s59/times/`.
- **Step 6, one comparison added:** "with and without floors" compares worlds in S58's program, and so doesn't show what S58's drawing code itself costs. The program from before S58 (`13c1df4`) and S58's draw the same two worlds in turn, three times each, cameras only (`out/s59/compare_old.sh`). In the runs at the laptop's full speed (rounds 1 and 2 at 4096², round 1 at 2048²) S58's program takes at most 0.6 ms longer with detail on, 0.3 in the median (with detail off the frames of 2 to 5 ms vary by more than that); the later runs were slower for both programs and don't count. Between S47c and S58 the drawing code only moved between files, so the views over 16.7 ms come from the evolved world and not from S58.
- **Conventions:** the entry "Detail is the ground finer than a cell" shrank too, which step 7 doesn't name; its rules stand in `detail/ground.hpp`.
- **The `reviewer`:** no bug in the code; six findings on the documents. Five held up and are fixed: an answered question missing from the list of dropped ones, the frame time costs without "with detail on", the note on Conventions above, the entry on the snapshot's config text not shortened yet, and a wrong place given for one dropped question. The sixth, no S59 entry in `HISTORY.md`, is the order of the workflow: it is added after the approval, before the merge.
