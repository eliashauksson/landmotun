# M4d check-up plan: close the built part of M4d

Planned by: Fable, 2026-12-20 (plan session; the effort was not read in the session)
Approved by user: 2026-12-20

Branch: `step/m4d-checkup`. The step has no number and no entry in `IMPLEMENTATION.md` yet; the execute session adds one (Changes).

## Goal

M4d was paused after S47c (2026-12-20, `PLAN.md`, decision log) and its study and buffer step (S50, S51) wait with the rest. So 17 by-eye entries of S45 to S47c sit unexamined under "Not yet checked", 19 history entries still say "Fixes needed after merge: (filled in later)", and one source file is over 600 lines. The user chose (2026-12-20) to close the built part with a short buffer step before the large-scale work starts: one plan session (this one) and one execute session. It is not S51: no tag, no study, no model card, and the detail definition stays unfrozen.

## Conventions touched

- Frozen definitions, config keys, snapshot version: none.
- Rules that exist twice: none changed.
- Python second definitions: `check_routing.py`, one line of its docstring, no code.
- Groups of `docs/conventions.md`: Rendering (the detail entry, the `--check-shading` entry) and Build, tests and tooling (the `tsan` preset, tests that write files).

## Approach

What the plan session found by reading and measuring (nothing was built; `wc`, `git`, a function counter and the trial at the end of this section were run):

**Not yet checked: 17 entries, all by eye in the app.** One is deleted, 16 go to the user in three sittings. The execute session writes the checklist (what to open, where to look, what counts as good) before the user starts, and records each result in `HISTORY.md`. Anything broken is listed, not fixed: the user decides what becomes a fix and what goes to Known limits or Open questions (as in the check-up of S29/S30).

| Sitting | World | Entries |
|---|---|---|
| 1, paused | a new 4096² map, release, 3D, detail on | S45: far ground at the closest zoom and a low angle; resizing the window; 2D cell edges at the far corner. S45b: no cracks, flicker or jumps. S46a: 50 m from hillside, valley floor, sediment and shore; the switch and the eye above the ground. S46g: a coast and a lake shore. S47: small lakes in steep valleys, no dry bar. S47c: zooming in from afar over a mountain range |
| 2, playing | the default map at 512², through its first 100 kyr | S45b: a run plays as before. S46g: delta fronts close up; zooming in on a front. S47 and S47c: close to a river, how the channel and the ground beside it move where the routing changes |
| 3, rivers | `out/s47/w1024.lmsnap` (501 kyr) and the default map at 1024², 208 kyr (made again with `lmcli run`) | S46e: a river past a confluence in both looks; the scenic look while zooming in; a wide scenic river's edge on valley sides. S47: side-by-side rivers on the dried-up lake, each with a channel |

Deleted: S45b's "shores and rivers do not jump where the detail changes". Shores were rebuilt in S46b, S46f and S46g and rivers in S47; S46g's and S47c's zoom entries (sittings 1 and 2) look at the same thing.

**Complexity.** Non-test source files over 600 lines: one, `apps/lmcli/detail_command.cpp` (628). Functions over 60 lines in code changed since `m4b`: `TerrainRenderer::draw` 149, `Reference::shade` 126, `MapRenderer::upload` 113, `draw_pass` 104, `check_detail_during_run` 77, `FlowLinks::FlowLinks` 74, `flood` 73, `cmd_detail` 72, `fine_scene` 68, `water_` (shading reference) 69, `make_tile` 64, and the simulation's long ones already listed at S37. Three refactors are proposed, all bit for bit:

1. Move the figures of `lmcli detail` (the structs and functions of lines 37 to 524) to `apps/lmcli/detail_figures.hpp` and `.cpp`. `detail_command.cpp` keeps `cmd_tile` and `cmd_detail`, about 140 lines; the new file has about 500.
2. Move `DetailSource`, `detail_source`, `SourceCell`, `source_cell` and `SourceWindow` (`detail/ground.hpp`, lines 329 to 415) to `detail/source.hpp`. Today `ground.hpp` includes `channels.hpp` and `channels.cpp` includes `ground.hpp` only for these.
3. Two small leftovers: `check_routing.py`'s docstring says "the queue of flow.hpp" (it is in `sim/neighbours.hpp` since speed 2b); the two `drive_world.py` tests start `lmcli` without the `tsan` preset's `setarch` launcher (`CMAKE_CROSSCOMPILING_EMULATOR`, `CMakePresets.json`), so `ctest --preset tsan` fails on them.

Left long on purpose, with the reasons `STATUS.md` already gives (straight-line GL set-up; follows `terrain.frag`; follows one written definition). The other refactors noted "for a buffer step" (AF1's struct in `fixed_cells.hpp`, the cells' mesh as a class, a view-controls file, `any_neighbour`, S29 to S35's) stay in Open questions for the buffer step of the milestone that next changes that code.

**Rules that exist twice.** By reading Conventions and the open questions, not the code: every copy made since `m4b` has a check (`--check-shading` for `tile_vertex`, the slide, THE CUT and the paint; `test_shader_copies.cpp`; `test_python_copies.cpp`). No copy can go, and no new test is proposed.

**Conventions.** Three changes: the entry "What `--check-shading` covers" is the longest in the file and its list of scenes is in no header (`shading_check.hpp` has 33 lines and none of it), so the list moves to that header and the entry keeps the rule and a pointer; the detail entry's "not frozen during M4d" becomes "not frozen while M4d is paused (S51 decides)"; the two entries on tests that write files (`LM_TEST_TMP_DIR`; 8 tests at once) become one.

**Open questions.** Some entries are out of date: `tests/test_detail.cpp` has no crease check any more and 923 lines, not 989; `cmd_detail` is 72 lines; `mesh_slopes` is "cheapest before S46a". The execute session measures again and corrects or removes them, and removes "M4d is paused without its study and buffer step".

**Plan drift**, to record in one new row of `PLAN.md`'s decision log, "M4d as paused: what was accepted against its rules and budgets". All of it is in Known limits already, none in the log:
- Levels: the rule says a coarser level shows the average of the finer ones; levels above 0 show every 2^L-th cell (S45b, by choice).
- Budgets: 1 ms a tile (1.00 to 1.16 ms at level -1 since S47c); 4 ms of tiles a frame (9 to 10 ms at 48 tiles, the user's choice); 16.7 ms a frame (up to 20.8 ms in the scenic look at 4096²).
- D10's picture once a second at 1024² holds from afar; close up with detail it is 0.98 a second since S47c. D10's row gets that sentence.

**Later fixes.** Each of the 19 lines from S45 to S47c gets "none" or the step that fixed something it built, from `git log m4b..main` and the later entries. Known so far, to be checked against the entries: S46a (S46c, S46d), S46 (S47c replaced its curved pieces), S46b (S46f, S46g), AF2 (AF3's towers), AF3 (S46g's drawn mounds), S47 (S47c; the 1 km cut).

**Tried.** The sizes above were measured before approval. The check the refactors rest on, the same `lmcli detail` text and files before and after, was tried right after it (the command writes files, and plan mode is read-only): two runs of `main`'s release build, `lmcli detail out/speed2/worlds/n1024-500kyr/config.toml --from out/s47/w1024.lmsnap --level L --cells 440 500 479 539 --out D` at L = -1 and -5, and `lmcli tile ... --level -3 --x 110 --y 125 --out F`. `diff -r` of the two (`out/m4d-checkup/trial/a` and `b`, not committed) shows only the "wrote <path>" lines and the line "time per tile"; `ground.pgm`, `ground.toml`, both PNGs and the tile's file are the same byte for byte. So the comparison sees a changed bit and nothing else. The execute session still saves its own baseline from `main` before it changes anything.

## Changes

- `apps/lmcli/detail_figures.hpp`, `.cpp` (new), `detail_command.cpp`, `apps/lmcli/CMakeLists.txt`: refactor 1.
- `src/detail/source.hpp` (new), `ground.hpp`, `channels.cpp`, and the includes of whoever needs only the source: refactor 2.
- `tools/python/check_routing.py` (docstring), `tests/CMakeLists.txt` (the launcher for the two `drive_world.py` tests): refactor 3.
- `apps/landmotun/shading_check.hpp`, `docs/conventions.md`: the Conventions changes.
- `PLAN.md`: the row and D10's sentence. `IMPLEMENTATION.md`: a short entry "M4d check-up (between S47c and the large-scale work)". `HISTORY.md`: the 19 lines, the by-eye results, this step's entry. `STATUS.md`: Not yet checked, Known limits, Open questions, Done, Next action (the plan session for valley floors and plains).

## Numerics

None change. Detail's values, tiles and `lmcli detail`'s figures must keep every bit; the simulation is not touched.

## Tests

No new test. All 654 must pass unchanged.

## Done when

1. Before any change: `lmcli detail` on `out/s47/w1024.lmsnap` at levels -1, -3 and -5 (the trial's commands, Approach, with level -3 added) and one `lmcli tile`, text and files kept under `out/m4d-checkup/before/`.
2. `echo '{}' | .claude/hooks/test-on-stop.sh` passes with 654 tests.
3. The same commands as 1 into `after/`: `diff -r` shows only the "wrote <path>" lines and the line "time per tile" (as in the trial, Approach).
4. `wc -l apps/lmcli/*.cpp src/detail/*`: none over 600.
5. `ctest --preset tsan` passes without `setarch` around it.
6. `landmotun --check-shading` and `--smoke` (release, through `run_beside.py`) pass.
7. `STATUS.md`'s "Not yet checked" is empty, or each entry left has its reason; the summary says how many were closed, moved and deleted, and every finding.
8. Checks 1 to 8 of `CLAUDE.md`: `/simplify` and `/code-review high` on the step's diff (a buffer step); README and pictures not affected.

## Risks

- A by-eye check finds something broken. It is listed and the user decides; it is not fixed in this step.
- The user's three sittings take longer than the step: entries not looked at move to Known limits with that reason, by the user's word only.
- The launcher fix changes how the Python test finds `lmcli`: if `drive_world.py` cannot take a command of several words, leave the tests as they are and keep the open question.

## Out of scope

S50's study and model card, the tag `m4d`, freezing the detail definition, any fix to what the looks find, speed ideas, the other refactors in Open questions, and the model trial's comparison (`model-workflow.md`, "Trial and decision").

## Execute notes

Execute session: Opus 5.5, 2026-12-20. The plan was followed; small differences:

- **Baseline:** the plan's box of cells (440 500 to 479 539) has no water, so it prints nothing of the shore figures that refactor 1 moves. A second box was added before any change: `out/s47c/shore250k.lmsnap`, cells 370 200 to 409 239, levels -2 and -4 (`out/m4d-checkup/figures.sh`).
- **What differs before and after:** besides the two lines the plan names, the first line of each `ground.toml`, which carries the program's git version ("-dirty" with changes not committed). Pictures, heights and all other lines are the same.
- **Refactor 1:** `detail_figures.hpp` has one function, `print_detail_figures`. `DetailWorld` and the tile timing stay in `detail_command.cpp`, since `cmd_tile` and `cmd_detail` use them. It has 163 lines, the new file 493.
- **Refactor 2:** `source.hpp` holds the declarations only. The functions stay in `ground.cpp`, beside the surface that calls them for every point: there is no link-time optimisation.
- **Refactor 3:** `drive_world.py` did not need to take a command of several words. The launcher stands in front of Python in `tests/CMakeLists.txt`, and what Python starts inherits it.
- **The list of what each shading scene catches** went to `shading_scenes.hpp`, beside the scenes, not to `shading_check.hpp` (found by `/simplify`).
- **Not yet checked** had 18 entries, not 17: 17 go to the user and one is deleted.
- **Later fixes:** the 1 km cut is not counted as a fix of S47. The wall it hides comes from edge cells that never rise, which is older.
- **Sitting 1** (user, 2026-12-20, a new 4096² map, paused): items 1 to 9 of the checklist good, answered as one.
- **Sitting 2** (user, 2026-12-20, the default 512² map, playing to about 100 kyr): items 10 to 14 good, answered as one. S45b's "a run plays as before" was listed for a 4096² map and was looked at on this one, as the plan has it.
- **Sitting 3** (user, 2026-12-20, 1024² at 501 and 208 kyr): items 15 to 18 good, answered as one. S46e's entries named 512² and 4096²; they were looked at on this map, as the plan has it.
