# Speed 2c plan: river walks across river trees, then the app

Planned by: Fable, effort high (the saved setting; not read back), 2026-12-17
Approved by user: 2026-12-17

## Goal

The third of speed step 2's three steps (`IMPLEMENTATION.md`, M4d, "Speed step 2" and "Speed 2c"). Erosion, the hand-over and drainage take about 1.6 s of a 5.9 s step at 4096², on one thread: each walks the routing stack, forwards or backwards. A root's river tree is one contiguous piece of the stack and no tree reads another, so the walks can run one piece of the stack per task. The ledger's sums keep their bits: the tasks store the terms and one thread adds them in today's order. Then the app is measured, and the whole of speed step 2 is written up.

Up to two execute sessions: (1) commits 1 and 2 below, ending with `ctest` green, `bits` the same and a commit; (2) commit 3, the app's figures, the documents and checks 1 to 8. It starts from the `main` that has speed 2a and 2b; if either is not merged, stop and say so.

## Decided, 2026-12-17 (plan session)

The choices of the three steps together are in `docs/plans/speed2a-plan.md`, "Decided": same bits (snapshots, reports but their timing block, error texts); peak memory at most 10 % above `main`'s; `g = 1` measured, not a target; a 4096² default step on a new map in at most 2.7 s after this step. For this step:

1. **Its figure:** "erosion", "handover" and "drainage" together take at most 0.5 of what they take after 2b in `new-4096`, and at most 0.65 in `evolved-4096`.
2. **Whole trees only.** A tree is never cut into pieces. On an evolved map the largest tree limits the gain to about 3 times; that is accepted.
3. **Commit 3 is dropped if it gains under 10 % of "erosion" plus "handover"** or cannot be made exact; the step then ends with commits 1 and 2.
4. **RARER is measured, not changed.** A change to how often a picture is made is the user's choice at the review.

## What the plan session measured

- **Stage times** (release, mains, `lmcli run`, per step): at 4096² new, erosion 0.83 to 0.88 s, handover 0.46 to 0.49, drainage 0.23 to 0.24. With `g = 1` at 1024², erosion takes 0.145 s a step against 0.046 (7.3 passes). On the AF2 world of 1024² after 500 kyr: erosion 0.073, handover 0.054, drainage 0.011 s a step. Huge pages (2a) did not change erosion or the hand-over, and took a quarter off drainage.
- **What the stages are made of** (read from the code, not timed apart): erosion at `g = 0` is one loop over the cells, one pass forwards over the stack (`run_pass`, with a `std::pow` for each river cell), one flux walk backwards (`account`) and one loop over the cells with three compensated sums. The hand-over is a zero-fill, one flux walk backwards (`pass_down`) and a loop over the roots. Drainage is one walk backwards (whole numbers) and one loop over the cells with compensated sums. 2a's timers do not split these; the first task below does, with temporary timers.
- **River trees** (Python, receivers of worlds piped from `lmcli ... --routing`, roots found by following receivers):

  | World | Trees of more than one cell | Largest four, % of the map | Cells draining more than 16 384 cells |
  |---|---|---|---|
  | new default map, 1024² at 100 m | 11 329 | 2.8, 2.1, 1.5, 1.3 | 0.012 % |
  | AF2 world after 500 kyr and one more step, 1024² at 50 m | 4 038 | 31.6, 19.2, 13.0, 5.9 | 0.39 % |

  So on a new map four cores can share the walks evenly, and on the evolved one a walk takes at least 0.32 of its serial time. Cutting inside trees would leave under 0.4 % of the cells to one thread, at the cost of a second, serial phase in every walk; decision 2 leaves it out.
- **Skipping hillside cells in the walks** (`STATUS.md`, Open questions, AF1) is not exact as it stands: a hillside cell that drains into a river cell passes on 0, but FLUX still adds half the spacing of that river cell's sum to the rounding limit (by reading; not run). Not done here.

Expected, from these: the two walks and the pass about 3 times faster, the serial loops as they are; erosion, hand-over and drainage together from about 1.6 s to 0.6 to 0.8 s at 4096².

**The target of 2.7 s.** Adding up the plan session's estimates for a new 4096² map after all three steps gives 2.7 to 3.1 s (floods and "order" 1.2 to 1.4, erosion, hand-over and drainage 0.6 to 0.8, the rest 0.9), and less on evolved land, where the floods gain more. So 2.7 s is at the good end for a new map. If it is missed, the summary says by how much and where the time is; this step does not go beyond its scope to reach it.

## Conventions touched

`docs/conventions.md`:

- **Parallel code** (`src/core/parallel.hpp`): its first rule says the chunks depend on the count and grain only. Here they also depend on the routing, never on the number of threads; the header says so. Its third rule (no sum built up across chunks) is kept by storing terms and adding them in one thread. The tsan preset is run.
- **The routing definition is frozen** (`src/sim/flow.hpp`): the stack is not changed. `FlowRouting` gains `stack_cuts`, which follows from the stack.
- **The drainage definition is frozen** (`src/sim/drainage.hpp`): counts, area and discharge in the same order of operations per cell; the water ledger's sums in the same order.
- **The river rules** (`src/sim/erosion.hpp`: FLUX, ONE PASS, PASSES, ROUNDING), **PASSING DOWN** and its ROUNDING (`src/sim/channels.hpp`), **lakes** (`src/sim/lakes.hpp`, river capture inside FLUX): every value and every sum as today. **`n = 1` stays bit for bit.**
- **The rock ledger** (`sim/evolution.hpp`, ITS LIMIT): the rounding limit is a plain sum in walk order; it keeps that order.
- **Water handed to a step** and `MapData::water` (`src/session/map_data.cpp`, `show_water`): the kept water keeps `stack_cuts` (it frees only the surface and the donors).
- **Python second definitions:** `check_step.py` and `check_routing.py` are not edited and must pass. They compare heights and fields, not the ledger's sums; `speed_compare.py bits` and the tests below hold those.
- **Not touched:** the floods, diffusion, landslides, lakes' filling, deltas, uplift, config keys, the snapshot format, shaders. In the app nothing but measurements.

## Approach

### Pieces of the stack

`order_stack` (`src/sim/flow.cpp`) pushes each root's whole tree in turn. It records the cuts as it goes:

```cpp
// In FlowRouting: where pieces of the stack start, and the stack's size last:
// stack_cuts[i] .. stack_cuts[i + 1] is piece i, a whole number of trees and,
// but for the last, at least cells_per_task cells. Empty: the stack is one piece.
std::vector<std::uint32_t> stack_cuts;
```

Before a root's tree is pushed, if the stack has grown by `cells_per_task` (16 384, `core/parallel.hpp`) or more since the last cut, its size is a new cut; the first cut is 0 and the last the stack's size. A tree larger than that is one piece. A helper in `sim/flow.hpp` gives the number of pieces and the range of piece `i` for any routing, with or without cuts (tests build routings by hand: `tests/test_lakes.cpp`, `tests/test_drainage.cpp`).

Why pieces are independent, to go into `flow.hpp` under STACK: a cell's receiver is in its own tree; a lake group's exit is the receiver of all the group's last lake cells (`sim/lakes.hpp`), so a group, its exit and all its donors lie in one tree. A walk of a piece therefore reads and writes only its own cells' values and its own groups' entries.

### Commit 1: the pass and the passes' flux walk

`src/sim/erosion.cpp`, `src/sim/flux_walk.hpp`.

- `detail::walk_flux` takes a range of stack positions and walks it backwards; it no longer zero-fills `q_in` and `lakes.pending`, which its callers do once before all pieces (`q_in` in a plain parallel loop). Called with the whole stack it is today's walk.
- `run_pass` walks one piece forwards and returns that piece's `Pass`. `run_passes` runs the pieces with `parallel_for(pieces, 1, ...)`, keeps one `Pass` a piece in a vector, and combines them in piece order: `change_m` by `std::max`, `finite` by and, the four counts by adding. None of these depends on the order.
- `accumulate_flux` with the empty `each` (the passes with deposition) runs the pieces the same way.
- `account`'s walk and `pass_down` still walk the whole stack in one thread in this commit.

What each cell computes is untouched: `split_step`, `equivalent_coefficient`, the held coefficient, Newton, the clamps. `p.h[c]`, `p.held[c]` and `p.q_in[r]` are written by the piece that owns the cell.

### Commit 2: drainage

`src/sim/drainage.cpp`, `accumulate_drainage`.

- The counts: each piece walks its part of the stack backwards (`count[receiver[k]] += count[k]`), pieces in parallel. Whole numbers.
- Area and discharge: one plain `parallel_for` over the cells, each cell as today (`area = count * cell_m2`, `discharge = area * rain_m_per_s`).
- The water ledger: one serial loop over the cells in index order with exactly today's adds: `inputs.add(rain_m_per_s * cell_m2)` for every cell, and at a root `outputs.add(discharge[k])` and the add into `to_sea` or `off_edges`.

### Commit 3: the two walks that feed the ledger

`account` (`src/sim/erosion.cpp`) and `pass_down` (`src/sim/channels.cpp`) add a term to a plain `double` at every step of the walk, and `pass_down` adds what each lake took to a compensated sum. A plain sum depends on its order, so:

- Each piece's walk appends its terms to a list of its own, in the order it meets them: for `account`, `half_spacing(out) + half_spacing(sum)` at each call of `each`; for `pass_down`, `half_spacing(left)` from `room`, `half_spacing(river)` from `took`, then the `each` term, each as its own entry, exactly the values added today. `pass_down` also appends each `taken` to a second list.
- After all pieces: one thread goes through the pieces from the last to the first, and through each list from its start, and adds every entry to the sum, starting from the value the sum has today before the walk (0 in `account`, `hand_over.rounding_m` in `pass_down`). That is today's order: the walk goes backwards through the stack, so through the pieces backwards, and through each piece in the order its list was written. `lake_m` gets the `taken` entries the same way.
- `lowest_flux_m` is a minimum: one per piece, combined after.
- `lakes.river[g]` is written by the piece that owns group `g`, as in commit 1.

The lists hold at most one entry a cell plus three an exit: 8 bytes a cell (128 MiB at 4096²), reserved a piece at a time and freed after the adds. If peak memory then passes the 10 %, leave out entries that are exactly `0.0` (adding `+0.0` to a sum that is never negative changes nothing; `half_spacing(0.0)` is `0.0`, which a test must hold) and say so.

`account`'s loop over the cells (three compensated sums and a rounding sum in index order) and `pass_down`'s loop over the roots stay serial.

### The app, and the write-up

In the second session, after commit 3 (or the decision to drop it):

1. `speed_compare.py times` with `out/speed2/main/lmcli` as old: the whole of speed step 2.
2. `python3 tools/python/run_beside.py build/release/bin/landmotun --frame-times --config <1024² and 4096² configs>`, three runs each, as 2a did for `main` (`out/speed2/main/frame-times-*.txt`). Compare the table "a run, until 12 pictures": steps and pictures a second and the stall, detail on and off, and the frame times of the fixed cameras, which must not be worse. Peak memory of a `--frame-times` run at 4096², old and new (`/usr/bin/time -v` around the app itself, not around `run_beside.py`).
3. Documents: `STATUS.md` (Known limits: the picture every 9.4 s at 4096², the app's peak memory, the `lmcli run` figures at 4096², "Further speed" and the leads this step settles or leaves; Next action: S46f), `README.md` (the figures it gives for speed, and `speed_compare.py` under Development), `docs/models/` where a card gives times, `docs/conventions.md`.
4. `HISTORY.md` on approval: the times before and after for 2a, 2b and 2c and together, both builds run in turn, and peak memory.

## Changes

| File | Change |
|---|---|
| `src/sim/flow.hpp`, `src/sim/flow.cpp` | `stack_cuts`, the helper for pieces, the note under STACK |
| `src/sim/flux_walk.hpp` | the walk of a range; in commit 3 the callbacks write to a piece's lists |
| `src/sim/erosion.cpp` | `run_pass`, `run_passes`, `accumulate_flux`, `account` |
| `src/sim/channels.cpp` | `pass_down` |
| `src/sim/drainage.cpp` | `accumulate_drainage` |
| `src/sim/erosion.hpp`, `src/sim/channels.hpp`, `src/sim/drainage.hpp` | one sentence each: the walk runs a piece at a time, and the sums are added in the walk's order |
| `src/core/parallel.hpp` | the first rule's wording |
| `tests/test_parallel.cpp`, `tests/test_flow.cpp`, `tests/test_channels.cpp`, `tests/test_drainage.cpp` | below |
| `docs/conventions.md`, `STATUS.md`, `README.md`, `docs/engine-api.md` if it describes `FlowRouting` | as above |

`run_pass` is 71 lines today and `accumulate_drainage` 63; neither should grow: the piece's range comes in as a parameter. `erosion.cpp` is at 426 lines.

## Numerics

- Units and formulas are untouched. Each cell's new height, flux and count is computed from the same inputs by the same expressions; only the order in which independent cells are visited changes, and no value depends on that.
- Every floating-point sum keeps its order: `q_in[r]` gets its donors' fluxes in the order of the walk within its piece, which is today's; a group's `pending` likewise; the rounding sums and `lake_m` through the lists; the compensated sums of `account`, `pass_down`'s roots and drainage in their serial loops.
- Must stay bit for bit: the world after any step, `StepReport` and `RunResult` in every field, the water ledger, the printed report, with 1, 2, 3 and 8 threads, at `n` = 1, 2 and 0.5, with `g` 0 and above 0, with the channel area 0 and above 0, with and without lakes.
- `check_step.py` reaches the heights of all these on `check-64` (64 x 64: one piece), so it proves the walk of a range but not several pieces. The 300 x 217 world of the thread test and `speed_compare.py bits` (512² and 1024²: up to 16 and 64 pieces) do.

## Tests

- **`tests/test_flow.cpp`:** on a routed 300 x 217 map, `stack_cuts` starts at 0, ends at the stack's size and rises; every cut is at a root (the cell there is its own receiver); every piece but the last has at least `cells_per_task` cells; every cell's receiver is in the cell's piece. A hand-built routing with no cuts is one piece of the whole stack. The test helper `same(FlowRouting, FlowRouting)` (`tests/test_parallel.cpp`) compares the cuts too.
- **`tests/test_parallel.cpp`, "threads do not change results":** run it in four variants: `g` and `g_sediment` 0 and 0.5, `channel_area_m2` 0 and 50 000 (the map there has 300 x 217 cells of `check-64`'s size; choose the area so that both kinds of cell exist, and require that). Compare the worlds with `check_same` and every field of `RunResult` that is a sum, a count, a minimum or the limit, exactly, between 1 and 2, 3, 8 threads. Add the water: `Drainage` of `ground_water` in every field and both ledger sums.
- **One piece against many:** the same step on the same world with the routing's cuts removed (so one piece, today's serial order through the new code) and with them: worlds and reports equal in every bit. Do it through `erode_and_deposit`, `pass_down` and `accumulate_drainage` directly, which take the routing as an argument.
- **A serial walk written in the test** (`tests/test_channels.cpp`): FLUX with `handed` as source, with the lakes' capture and the rounding terms as `sim/channels.hpp` states them, in a plain loop over the whole stack; compared with `pass_down`'s `q`, `PassedDown` and `lakes.river` on a routed 300 x 217 world that has lakes whose exits take handed rock (require at least one). This is the check of commit 3's order that does not go through the new code.
- **`half_spacing(0.0) == 0.0`** in `tests/test_ledger.cpp`, if entries of 0 are left out.
- Break each of these once and see a test fail: combine the pieces' rounding lists first to last; let two pieces share a `Pass`; start a piece one cell late. Say so in the summary.
- The existing cases of `test_deposition.cpp`, `test_channels.cpp`, `test_lakes.cpp`, `test_drainage.cpp` and `test_evolution.cpp` pass unchanged, with their pinned hashes and ledger values.
- tsan: `cmake --preset tsan && cmake --build --preset tsan && setarch -R ctest --preset tsan`, and `setarch -R python3 tools/python/run_beside.py build/tsan/bin/landmotun --smoke` (the worker steps with the pool while the UI uploads): only the two known findings in system libraries.

## Done when

```
echo '{}' | .claude/hooks/test-on-stop.sh
cmake --build --preset release && ctest --preset release
setarch -R ctest --preset tsan
tools/.venv/bin/python tools/python/speed_compare.py bits  --old out/speed2/main/lmcli --new build/release/bin/lmcli
tools/.venv/bin/python tools/python/speed_compare.py times --old out/speed2/2b/lmcli   --new build/release/bin/lmcli
tools/.venv/bin/python tools/python/speed_compare.py times --old out/speed2/main/lmcli --new build/release/bin/lmcli
python3 tools/python/run_beside.py build/release/bin/landmotun --smoke        # debug and release
python3 tools/python/run_beside.py build/release/bin/landmotun --frame-times --config <each of the two configs>
```

- Before the first change, copy the release `lmcli` and `landmotun` of this step's start to `out/speed2/2b/`.
- `bits`: every case "same", after each of the three commits.
- `times` against 2b's: erosion, handover and drainage together at most 0.5 of 2b's in `new-4096` and at most 0.65 in `evolved-4096`; `deposition-1024`'s erosion reported.
- `times` against `main`'s: `new-4096` at most 2.7 s a step (the wall time of `new-4096`'s 5 steps less that of `new-4096-one`'s 1 step, over 4), or the summary says by how much it is missed and which stages hold the time. Peak memory at most 10 % above `main`'s in every case and in the app at 4096².
- The app's table, old and new, in the summary.
- Checks 1 to 8 of `CLAUDE.md`; the review is `/code-review high`.

## Risks

- **A sum out of order** is the likeliest fault, and it shows only in the last digits of the ledger's lines. `bits` after every commit, the serial walk in the test and the one-piece comparison are the three guards. If `bits` differs only in the "rounding limit" line, the lists are added in the wrong order; do not loosen `bits`.
- **A group across two pieces.** The plan rests on a lake group lying in one tree. The test "every cell's receiver is in the cell's piece" holds the trees; add a debug assertion in the walk that a group's exit and the cell that adds to its `pending` are in the range being walked.
- **False sharing and small pieces.** Pieces are at least 16 384 cells, so tasks are coarse. If `new-4096` gains less than twice on the walks, look at the pool's wait for the largest piece before anything else.
- **The evolved map's large trees** hold the gain near 3 times there; that is decision 2, not a fault.
- **Memory of the lists** (commit 3): 128 MiB at 4096² at most, about 4 % of `lmcli`'s peak; with 2b's lists and 2a's rounding to 2 MiB it must stay within 10 % of `main`'s. Measured by `times`.
- **The app does not gain in proportion:** a picture also costs the copy of the world (0.39 s at 4096² at S43) and its upload on the UI thread (0.79 s), which this step does not touch. Report the picture's parts (`Picture::step_s`, `copy_s`, `water_s`, `detail_s`) old and new; shortening the copy or the upload is a later step's.
- **Two sessions:** if the first ends before commit 2, the second starts from the last commit whose `bits` was the same; nothing half-done is kept.

## Out of scope

- Cutting trees into pieces; any second phase for trunks.
- The serial loops with compensated sums (`account`'s cells, uplift, layers, diffusion, drainage's ledger), and any change to how a sum is defined.
- Skipping hillside cells in a walk; a byte per cell for river, hillside or level.
- The floods, `list_donors`, `order_stack` beyond recording the cuts, landslides, lakes, deltas.
- The picture's copy, the upload, sharing the uplift map between copies of a world, RARER.
- Refactors of long functions and the structure leads in `STATUS.md`, Open questions.

## Execute notes

Executed 2026-12-17 in one session, against the `main` that has 2b. What differs from the plan:

**A piece's flux walk and its pass run in one task**, where the plan has two separate runs over the pieces. A tree's flux depends on nothing outside the tree, so the results are the same.

**The lists of terms are one buffer, made before the world changes.** Built as planned, each piece had its own growing list. `/code-review high` found two faults in that: `pass_down` then took memory after uplift, erosion and creep had changed the world, so running out of it would have left a step half done, which `evolution.cpp` promises cannot happen; and each piece reserved room for every lake of the map. `detail::WalkTerms` (`sim/walk_terms.hpp`) is now one buffer of the exact size with a run for each piece, and a step makes the hand-over's (`PassingSpace`) right after the erosion's passes, before anything changes. For the size, `LakeGroups` has a new field, `first_at`: where in the stack each group starts.

**`bits` does not guard the order of the terms**, though Risks says it does. With the lists added first to last, all 16 cases were still "same", and so were all tests as first written. The terms are powers of two, so a sum of terms of like size is exact in any order, and the report prints the limit with few digits. Two tests now use values of many magnitudes and fail when the order is wrong: "erosion adds up what it reports in the order of one walk" and "passing down is the walk of its rules, term for term". What the lakes took is a compensated sum, which came out the same in both orders, so no test holds its order; only the code does.

Broken on purpose, all repeated on the final code in release, each caught by at least one test: two pieces sharing a `Pass`; every piece but the first starting one cell late (four tests fail in debug; in release the test program crashes and then hangs); terms added first to last; the lakes' room left out of the buffer's runs (the test program crashes; a debug build has an assertion for it); the lowest flux taken from the first piece only.

After `/simplify`: `detail::WalkTerms` is in `sim/walk_terms.hpp`, with a `Writer` for each piece that asserts its room; the erosion frees the held coefficients before it accounts; the large map of "a step over pieces of the stack…" runs one variant, not four.

**Times**, final code, release, mains, medians of three, both builds in turn, new over old. The laptop's pace changes by a fifth within a day (2b's step: 3.26 to 3.29 s in single runs in the morning, 3.89 s here), so compare only within a pair.

| | over 2b | over `main` from before 2a |
|---|---|---|
| a step at 4096², new map | 3.89 → 3.09 s, 0.795 | 5.54 → 2.95 s, 0.532 |
| new-4096, 5 steps, wall | 0.835 | 0.582 |
| evolved-4096, 5 steps, wall | 0.779 | 0.530 |
| evolved-1024, 20 steps, wall | 0.745 | 0.603 |
| deposition-1024, 10 steps, wall | 0.730 | 0.645 |
| erosion, new-4096 / evolved-4096 | 0.381 / 0.467 | 0.381 / 0.455 |
| hand-over | 0.306 / 0.413 | 0.293 / 0.399 |
| drainage | 0.719 / 0.604 | 0.549 / 0.494 |
| the three together | 0.40 / 0.46 (asked: 0.5 / 0.65) | 0.38 / 0.44 |
| peak memory, largest of the cases | 1.046 | 1.048 |

**The target of 2.7 s a step is missed** in this run, by 0.25 s against `main` and 0.39 s against 2b; two single runs the same morning gave 2.55 and 2.61 s. What holds the time: the floods 0.9 s side by side, "setup" 0.39, erosion 0.33, order 0.26, diffusion 0.26, deltas 0.15, hand-over 0.14, drainage 0.13, landslides 0.11.

**The app** (`--frame-times`, three runs of `main` and of 2c in turn, medians):

| | `main` | 2c |
|---|---|---|
| 4096², detail off: steps and pictures a second | 0.18, 0.17 | 0.32, 0.32 |
| 4096², closest, low, detail on | 0.17, 0.15 | 0.29, 0.29 |
| 4096², the window stands still for a picture, detail off / closest, low, on | 0.51 / 0.61 s | 0.40 / 0.49 s |
| 4096², peak memory | 6.36 GiB | 6.54 GiB (1.028) |
| 1024², detail off: steps and pictures a second | 4.0, 4.0 | 5.6, 5.6 |
| 1024², closest, low, detail on | 2.8, 1.7 | 3.7, 1.9 |
| 1024², the window stands still, closest, low, on | 0.110 s | 0.120 s |

The rows with detail on at 4096² and 1024² are also the measurement of RARER, which was not changed. Of a picture's parts at 4096², the upload went from 0.48 to 0.36 s and the detail of the closest, low camera from 0.195 to 0.191 s; the step, the copy and the water were not measured apart, since `--frame-times` does not print them and `--smoke` plays a small map of its own.

The fixed cameras' frame times at 4096² with detail on are the same within 2 %. The faster ones (detail off, and the whole map at 1024²) scatter between runs of one program, by up to 2.5 ms, and the differences between the two programs go both ways and stay within that. Not looked into: why the picture at 1024² low over the ground stands still 10 ms longer.

**The second definitions by hand**: `check_step.py` on the default settings at 300 × 217 (4 pieces) after 100 kyr, with `g = 0`, with `g = 0.5`, and with `n = 2` and `g = 0.5`, and `check_routing.py` on the same map, new and evolved: all match bit for bit. `check-64` has one piece.
