# Speed 2a plan: measuring tools, huge pages and plain loops

Planned by: Fable, effort high (the saved setting; not read back), 2026-12-17
Approved by user: 2026-12-17

## Goal

The first of speed step 2's three steps (`IMPLEMENTATION.md`, M4d, "Speed step 2" and "Speed 2a"). It delivers what the other two need, the tools that prove a build gives `main`'s bits and that time two builds in turn, and it takes the gains that need no change to any rule: large blocks of memory on huge pages, and the plain per-cell loops that still run on one thread. Results stay bit for bit.

One execute session. Speed 2b (`docs/plans/speed2b-plan.md`) and 2c (`speed2c-plan.md`) follow, each compared with the `main` of the step before.

## Decided, 2026-12-17 (plan session)

By the user: as fast as the same bits allow; three steps, all planned in one session, each built, reviewed and merged on its own.

Proposed by the planner and approved with the plan:

1. **Target of the three steps together:** a default step at 4096² on a new map in `lmcli run` in at most 2.7 s (about 5.9 s today), and the app's time per picture down in the same proportion. 2a's share: at least 12 % off a 4096² step.
2. **Memory:** peak at most 10 % above `main`'s, in `lmcli` and in the app at 4096².
3. **Deposition:** `g = 1` runs are measured and must match bit for bit; they are not part of the target.
4. **Bit for bit means:** everything a snapshot holds but the name of the program that wrote it (the two builds are of different commits, and a snapshot carries `git describe` twice: as `program_version` and in the first line of its config text), so its grid, time, generator state, scalars, fields and the rest of the config text, each bit; the printed report line for line, but for its "time per stage" block and its "wrote" line; error texts and exit codes.
5. **Huge pages take the place of the draft's "keep working memory between steps".** They remove the same cost (below) and hold no memory. No workspace is kept between steps in 2a.

## What the plan session measured

Release `lmcli` built at cd460d3, whose simulation code is that of `main` (00129e9); i7-1165G7 (4 cores, 8 threads), mains, governor `powersave`; default config with the map's size changed, piped in, `--save /dev/null`. One run each unless said; runs differ by about 10 %. `perf` is not permitted on this machine (`perf_event_paranoid` is 4), so there is no profile by function.

A default step at 4096² (100 m cells, new map): 5 steps take 30.7 to 32.7 s and 1 step 9.5 s, so a step takes 5.8 to 6.1 s (generating the map takes 2.3 to 2.4 s of a run). Per step, from the stage timers of the 5-step runs:

| Stage | Seconds a step |
|---|---|
| fill, routing (side by side) | 2.0 to 2.1, 2.2 to 2.4 |
| erosion | 0.83 to 0.88 |
| handover | 0.46 to 0.49 |
| diffusion | 0.25 to 0.26 |
| drainage | 0.23 to 0.24 |
| deltas | 0.16 |
| landslides | 0.11 to 0.13 |
| uplift, layers | 0.06, 0.04 |
| in no timer | 1.1 to 1.4 |

- **What no timer covers:** with landslides off (`sediment_slope = 0`) 5 steps take 28.0 s, 4.7 s less than the run before it, of which the landslides' own timer accounts for 0.6 s. So `LandslideSpace` (41 bytes a cell, made and zeroed in `prepare_step`) costs about 0.8 s a step. The rest, about 0.3 s, is the other work of `prepare_step`: `World::elevation`, the zeroed `space`, the copy into `after_uplift`, the checks that scan a field, `find_river_cells`, `find_lake_groups`, `find_river_mouths`.
- **Fresh memory** (4096², 5 steps, the allocator set through `GLIBC_TUNABLES` only):

  | Setting | Wall, s | System, s | Page faults | Peak, GiB |
  |---|---|---|---|---|
  | as it is (twice) | 30.7, 32.0 | 4.1, 4.2 | 3.57, 3.56 million | 3.02, 2.96 |
  | `glibc.malloc.hugetlb=1` | 26.3 | 1.1 | 0.13 million | 2.97 |
  | `mmap_max=0`, no trimming | 27.4 | 1.2 | 1.06 million | 3.00 |
  | both | 26.5 | 0.4 | 0.01 million | 3.00 |

  With huge pages the floods' timers fell by about 10 % (9.0 and 9.9 s against 10.2 to 10.5 and 10.8 to 11.3) and drainage from 1.14–1.2 to 0.85; erosion and the hand-over did not change. `/sys/kernel/mm/transparent_hugepage/enabled` is `madvise` here, glibc is 2.39.
- **The floods are not held back by memory traffic:** `lmcli route` gives each about 110 ns a cell at 4096² and 77 to 88 ns at 512² to 2048², and held to one core (`taskset -c 0`) the pair takes as long as the two times added.
- **Other sizes, for the tool's cases:** 1024² new, 10 steps: 2.4 s, and 3.9 s with `g = 1` (erosion 1.45 s against 0.46; 7.3 passes a step). `out/af2/a50-k1.25-d0.4-h0.5-s0.8-seed1-n1024-dt1000-5Myr/t1.lmsnap` (1024², 50 m, 500 kyr), 10 steps with today's default: 3.8 s (floods 1.15, erosion 0.73, handover 0.54, landslides 0.49, 13.8 sweeps a step). The same run's 2048² world at 1 Myr, 5 steps: 12.9 s (floods 3.6, landslides 1.9, erosion 1.8, handover 1.5, diffusion 1.0).

## Conventions touched

`docs/conventions.md`:

- **Parallel code** (`src/core/parallel.hpp`, group "Stepping, erosion, sediment and the ledger"): new users of `parallel_for`. Its three rules hold as written; a maximum taken per chunk and combined after is added to the header as allowed, since it does not depend on the order. The tsan preset is run.
- **Build, tests and tooling:** a new source file linked into the three executables only in builds without a sanitizer; a new Python tool. Release flags are not changed.
- **The step rules** (`sim/evolution.hpp`): two new stage names in the timings, "setup" and "order". What a step does is not changed.
- **Not touched:** every frozen definition, every rule that exists twice or three times, config keys, the snapshot format, the Python second definitions, shaders, `lm_detail`, `lm_session`, `lm_render`.

## Approach

### 1. The baseline, before any change

1. On the step branch at its start, build release (`cmake --preset release && cmake --build --preset release`) and copy `build/release/bin/lmcli` and `build/release/bin/landmotun` to `out/speed2/main/` (`out/` is ignored by git; AF3 kept `out/af3/lmcli-before` the same way). Write the commit they were built from into `out/speed2/main/commit.txt`. If `main` has moved since this plan, they are built from the new `main`.
2. Make two evolved worlds with that `lmcli`, for timing: `out/speed2/worlds/n1024-500kyr.lmsnap` (default config at 1024 cells and 102 400 m, 500 steps, about 2 min) and `out/speed2/worlds/n4096-200kyr.lmsnap` (4096 cells and 409 600 m, 200 steps, about 20 min, 671 MB). The tool below writes them if they are missing.
3. Take `main`'s app figures for 2c: `python3 tools/python/run_beside.py out/speed2/main/landmotun --frame-times` with a config at 1024² and at 4096² (the default with `nx`, `ny` and `width_m` changed), and keep the output in `out/speed2/main/frame-times-1024.txt` and `-4096.txt`. The part that counts is the table "a run, until 12 pictures or ... s" (steps and pictures a second, detail on and off). `STATUS.md`, Open questions (S46g), says that a run at 4096² falls into one of two speeds and that a `timeout` around `run_beside.py` leaves the app running: run each config three times and keep all three.

### 2. `tools/python/speed_compare.py`

One script, standard library only, three commands. It never runs two `lmcli` at once.

- `speed_compare.py bits --old OLD --new NEW [--out out/speed2/bits]`: runs each case below with both programs, each into its own folder, and compares: the saved snapshots through `lmio.read_snapshot` (format version, grid, origin, time, generator state, the scalars' names, order and bits, the fields' names, order and bytes, and the config text without its first line; not `program_version`, and so not the files' bytes or checksums, which differ between two commits); standard output line for line after removing the "time per stage" block (from the line that starts with `time per stage` to the last indented line after it) and every line that starts with `wrote `; standard error and the exit code as they are. Prints one line a case and exits with 1 if any differs.

  | Case | What it runs |
  |---|---|
  | default | `run` of `configs/default.toml`, 20 steps, `--routing` |
  | evolved | 300 steps of the default at 256 cells with OLD (kept, the same input for both), then 20 more with each, `--routing` |
  | n2, n05 | `[erosion] n = 2.0` and `0.5`, 10 steps |
  | deposition | `g = 1.0` and `g_sediment = 1.0`, 10 steps |
  | one-rule | `channel_area_m2 = 0.0`, 10 steps |
  | rivers-only | `diffusivity_m2_per_yr = 0.0` and `sediment_slope = 0.0`, 10 steps |
  | closed | `west` and `north` closed, 10 steps |
  | large | 1024 cells, 5 steps |
  | command | the default, 10 steps, `--command 4000 uplift_m_per_yr 0.002 --command 6000 rain_m_per_yr 0.5` |
  | from-file | 10 steps saved, then `run --from` that file for 10 more |
  | route | `route` of the default with `--save` and `--routing`, and `route --heights` of the ground of the case "default"'s result |
  | refused-passes | `g = 10.0`, `g_sediment = 10.0`, `dt_yr = 100000.0`, 1 step: both must fail with the same text. If this does not reach the pass limit, raise `dt_yr` until OLD refuses, and keep that value. |
  | refused-substeps | `diffusivity_m2_per_yr = 1.0e6`, 1 step: both must fail with the same text. If the config reader refuses the value before the step does, lower it until the step refuses, and keep that value. |

  Configs are made in the script from `configs/default.toml` by replacing whole `key = value` lines, and it fails if a key to replace is not found once. The heights file for `route --heights` is written with `lmio.read_snapshot` (bedrock plus sediment, float64, south row first; `io/heights.hpp`).
- `speed_compare.py times --old OLD --new NEW [--repeats 3]`: for each case, OLD and NEW in turn, `--repeats` times; prints the median of each stage, of the wall time, of the peak memory and of the page faults, for old and new, and new over old. Wall time, peak (`ru_maxrss`) and faults (`ru_minflt`) come from `os.wait4` on the child. Cases: `new-4096` (5 steps) and `new-4096-one` (1 step; a step's time is the difference of the two over 4, which leaves out generating the map), `evolved-4096` (5 steps from `n4096-200kyr`), `evolved-1024` (20 steps from `n1024-500kyr`), `deposition-1024` (10 steps, `g = 1`). Saves go to `out/speed2/tmp/` and are removed after each run (not `/dev/null`, so that writing is as in use; not `/tmp`, which is in memory on this machine).
- `speed_compare.py worlds --old OLD`: makes the two evolved worlds if they are missing.

### 3. Timers

- **"setup":** everything of `prepare_step` (`src/sim/evolution.cpp`) that is not the water: one `ScopedTimer` from its start to just before `find_water`, and one from just after `find_water` to its end, both named "setup". `find_water` keeps its own stages. `run` (`src/sim/run.cpp`) adds times by name, so "setup" joins its list, first.
- **"order":** in `fill_and_route` (`src/sim/flow.cpp`) the time of `order_routing` (receivers, donors, stack) is taken apart from the flood's and appended as "order"; "routing" becomes the flood and `set_max_lift` only. `run`'s list gains "order" after "routing". `lmcli route` prints it too.
- `tests/test_evolution.cpp` (the case that ends with "Every stage was timed") requires every listed stage but "handover" to have taken time: keep it true, and add the two names where it or `test_channels.cpp` lists stages. `tools/python/study_hillslopes.py` adds up named stages for the studies' "seconds" (`seconds`, over `STAGES`), and "routing" now leaves out what "order" holds. Its `seconds` adds "order" where a log has that line and 0 where it has not: logs written before this step have none, and `printed_number` (`study_runs.py`) ends the script on a missing line, which is why "handover" is not in `STAGES` either. `STAGES` itself is not changed, nor `study_values.py`, which takes it by import and has a `STAGES` of its own for something else. "setup" stays out: those sums never held it.
- The header comments that list the stages (`sim/evolution.hpp` at `advance` and at `RunResult::timings`, `sim/flow.hpp` at `fill_and_route`, `sim/drainage.hpp` at `ground_water`) and `docs/models/flow-routing.md` (the `lmcli route` row) are updated.

### 4. Huge pages

New file `src/core/huge_pages.cpp`, about 50 lines with its comment, compiled into an object library `lm_huge_pages` that `lmcli`, `landmotun` and `lm_tests` link, and only `if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT LM_SANITIZE AND NOT LM_TSAN)`. It is not part of `lm_core`: a replaced `operator new` in a static library is linked only by chance.

```cpp
// HUGE PAGES. A block of huge_block_bytes or more starts on a huge_page_bytes
// boundary, is a whole number of them long, and asks the system for huge pages.
void* operator new(std::size_t size);
void operator delete(void* block) noexcept;
void operator delete(void* block, std::size_t) noexcept;
```

- `huge_page_bytes = 2 MiB`, `huge_block_bytes = 4 MiB`. A large block: `std::aligned_alloc(huge_page_bytes, size rounded up to a multiple of it)`, then `madvise(block, rounded, MADV_HUGEPAGE)`, whose failure is ignored (huge pages are a request). A small block: `std::malloc(size)`, with 1 byte for a size of 0. No memory: `throw std::bad_alloc()`. Both `delete`s call `std::free`, which takes blocks of either kind.
- The array forms, the `nothrow` forms and the `std::align_val_t` forms are not replaced: the standard library's array and `nothrow` forms call the ones above, and its aligned forms use `aligned_alloc` and `free` themselves.
- No container changes its type and nothing is kept between steps. Peak memory can rise by at most 2 MiB a large block.
- Why this and not an allocator on `Field2D` and the large vectors: it also reaches the floods' queue buckets, the lists and the vectors of `LandslideSpace` with no change of any type or signature. The allocator is the fallback: if the replacement clashes with a library, a preset or the app (run `--smoke`), put a `BigAllocator<T>` with the same two calls into `core/` and use it for `Field2D`'s storage, `FlowRouting`'s three vectors, `LandslideSpace`'s six and `PreparedStep::space`, and write that under "Execute notes".
- The README's install or limits section says in one sentence that on Linux large arrays ask for transparent huge pages, and that this helps where the system has them on `madvise` or `always`.

### 5. Plain loops

After 3 and 4 are in, measure a 4096² default step with the tool, and add temporary finer timers inside "setup", "erosion", "landslides" and "diffusion" to see each loop below. Thread a loop if it takes 2 % or more of the step's wall time; leave it and say so if not. Remove the temporary timers before the review.

A loop qualifies only if each cell's output depends on nothing another chunk writes and it builds no floating-point sum. Candidates, with what must hold:

- `World::elevation` (`src/sim/world.cpp`): `bedrock[k] + sediment[k]`. Also used for every picture.
- In `prepare_step` and `solve_erosion` (`src/sim/evolution.cpp`): the copy `step.after_uplift = step.surface` and the loop `h_up[k] += rise(k)`; `largest_height_after_uplift` and `check_sediment`, as one result per chunk (a maximum, a flag) in a vector indexed by chunk, combined in chunk order after. `check_sediment` must throw as today: `parallel_for` rethrows the exception of the lowest range, and the text has no cell in it.
- `apply_diffusion`'s first loop (`h[k] = bedrock[k] + sediment[k]`). Its second loop builds a rounding sum and stays serial.
- `erode_and_deposit`'s first loop (`src/sim/erosion.cpp`: `if stays(c) h[c] = h_up[c]`).
- The landslides' set-up in `Slides`' constructor (`src/sim/landslides.cpp`): `mark`, `value`, `cut` and `out` per cell in parallel, then the candidate list in a serial loop in index order, as today.
- `find_river_cells` (`src/sim/channels.cpp`): the byte per cell in parallel, the two counts per chunk and added in chunk order (whole numbers).
- `LandslideSpace`'s constructor zero-fills six vectors, four of which (`value`, `cut`, `out`, `mark`) the set-up then writes whole. Only if the zero-fill alone is 2 % or more with huge pages on: give those four no zero-fill (a small buffer type made with `std::make_unique_for_overwrite`), keep `target` and `total_weight` as they are, and add a test that a step after a step with slides gives the same result as on a fresh space.

`rock_k_factor`, `find_targets` and `find_receivers` are threaded already. Not candidates: `apply_uplift`, `layer_erosion`, `account`, the diffusion's sweep, `accumulate_drainage` (sums in cell order; drainage is 2c's), `find_lake_groups`, `find_river_mouths`, `fill_lakes`, `fill_deltas`.

## Changes

| File | Change |
|---|---|
| `tools/python/speed_compare.py` | new: `bits`, `times`, `worlds` |
| `src/core/huge_pages.cpp` | new: the replaced `operator new` and `delete`, with HUGE PAGES |
| `src/core/CMakeLists.txt`, `apps/lmcli/CMakeLists.txt`, `apps/landmotun/CMakeLists.txt`, `tests/CMakeLists.txt` | the object library, linked where the condition holds; `LM_HUGE_PAGES=1` as a compile definition of `lm_tests` then |
| `src/sim/evolution.cpp`, `src/sim/run.cpp`, `src/sim/flow.cpp` | "setup" and "order" |
| `src/sim/evolution.hpp`, `src/sim/flow.hpp`, `src/sim/drainage.hpp` | the stage lists in the comments |
| `src/core/parallel.hpp` | the rule on per-chunk results that do not depend on order |
| `src/sim/world.cpp`, `evolution.cpp`, `erosion.cpp`, `landslides.cpp`, `channels.cpp` | the loops that qualify |
| `tests/test_parallel.cpp`, `tests/test_evolution.cpp`, a new `tests/test_huge_pages.cpp` | below |
| `tools/python/study_hillslopes.py` | `seconds` adds "order" where a log has it |
| `docs/conventions.md`, `docs/models/flow-routing.md`, `README.md`, `docs/engine-api.md` if it lists stages | the new file's rule, the stages, the tool |

No new function is expected to pass 60 lines. `evolution.cpp` is at 543 lines.

## Numerics

Nothing numeric changes. Every threaded loop computes each cell with the expression it has today; a maximum and a whole-number count do not depend on the order they are combined in; no floating-point sum is moved. Alignment and page size do not reach any value. The check is `speed_compare.py bits` against `out/speed2/main/lmcli`, and `ctest` with its Python second definitions, which this step does not edit.

## Tests

- All 622 existing tests pass unchanged, but for the stage names in `tests/test_evolution.cpp` and `test_channels.cpp`.
- `tests/test_parallel.cpp`, "threads do not change results": already steps a 300 x 217 world with rock layers and landslides 3 times with 1, 2, 3 and 8 threads and compares the worlds. Add the run's ledger to the comparison (`rock.inputs`, `rock.outputs`, `rock_limit_m3`, the cell counts of `RunResult`), so that a count or a maximum combined wrongly shows. If `find_river_cells` is threaded, the config there needs `channel_area_m2` above 0. Break each newly threaded loop once (for instance let a chunk skip its last cell) and see the test fail; say so in the summary.
- `tests/test_huge_pages.cpp`: with `LM_HUGE_PAGES`, a `std::vector<double>` of 64 MiB has `data()` on a 2 MiB boundary and can be written and freed, and one of 1 MiB works; without it the case is skipped (`SKIP`).
- A case in `tests/test_evolution.cpp` or the existing timing case: "setup" is reported by a step that moves ground, and "order" by one that routes.
- tsan: `cmake --preset tsan && cmake --build --preset tsan && setarch -R ctest --preset tsan`.

## Done when

```
echo '{}' | .claude/hooks/test-on-stop.sh            # build and ctest, debug
cmake --build --preset release && ctest --preset release
setarch -R ctest --preset tsan
tools/.venv/bin/python tools/python/speed_compare.py bits  --old out/speed2/main/lmcli --new build/release/bin/lmcli
tools/.venv/bin/python tools/python/speed_compare.py times --old out/speed2/main/lmcli --new build/release/bin/lmcli
python3 tools/python/run_beside.py build/release/bin/landmotun --smoke      # debug and release
```

- `bits`: every case "same", exit code 0.
- `times`: a step of `new-4096` (its 5 steps less `new-4096-one`'s 1, over 4) at least 12 % shorter than old (15 to 20 % expected: about 0.9 s of 5.9); peak memory at most 10 % above old in every case; page faults of `new-4096` at least 10 times fewer. The table goes into the summary and `HISTORY.md`.
- `out/speed2/main/` holds the two programs, `commit.txt` and the six `--frame-times` outputs.
- The summary says, for each candidate loop, its share of the step and whether it was threaded, and what "setup" still takes.

## Risks

- **Huge pages are not granted** (the system has them on `never`, or memory is fragmented): then the faults do not fall. Check `/sys/kernel/mm/transparent_hugepage/enabled` and `AnonHugePages` in `/proc/<pid>/smaps_rollup` during a run. If the replacement gains less than `GLIBC_TUNABLES=glibc.malloc.hugetlb=1` does on the same build, find out why before going on (alignment, the threshold).
- **The replaced `operator new` and a sanitizer or library:** it is left out of sanitizer builds, so debug and tsan test the same code without it. Release `ctest`, `--smoke` and `--check-shading` are where a clash would show.
- **`madvise` stalls:** with `defrag` on `madvise` a fault may wait for a huge page. If the app's frame times (`--frame-times`, release) get worse than `main`'s, raise `huge_block_bytes` so that only fields of large maps qualify, and note it.
- **Noise:** times differ by about 10 % between runs on this laptop, more on battery. Old and new are run in turn, on mains, with the app closed, and medians of three are compared.
- **The 12 % is not reached:** write the table and what was tried under "Execute notes" and tell the user; do not add a kept workspace or touch the floods to make up for it.

## Out of scope

- A workspace kept between steps, or any pool of blocks.
- The floods, the donors and the stack (2b); the pass, the flux walks, the hand-over's walk and drainage (2c).
- Any ledger sum, and any loop that feeds one.
- The picture's copy, the upload, RARER, and anything in `lm_session`, `lm_render` or `lm_detail`.
- `-march`, link-time optimisation, float32, the GPU.
- Refactors of long functions (`STATUS.md`, Open questions) and the structure leads listed there.

## Execute notes

Executed 2026-12-17, against `main` at 0c7ef18. Two things differ from the plan.

**Large blocks are not aligned to 2 MiB.** Built as planned, the replaced `operator new` gained less than `glibc.malloc.hugetlb=1` does, which the plan's risks say to explain first. "uplift" took 1.2 to 1.5 s in 5 steps at 4096² against 0.24 to 0.29, and drainage and erosion were somewhat slower too. Variants preloaded under `main`'s `lmcli` (three runs each) showed why: `aligned_alloc` with `madvise` has the slow "uplift", and `malloc` with `madvise` on the whole huge pages inside the block has not. The likely cause is that arrays which all start at the same place of a huge page fall on the same sets of the cache; no cache counters were read (`perf` is not permitted here). So a block stays where `malloc` puts it. `aligned_alloc` without `madvise` did not have the slow "uplift", so it takes both. `tests/test_huge_pages.cpp` therefore checks the mapping's `hg` flag in `/proc/self/smaps` and not an address. In a run at 4096² with the final build, 2.64 of 2.79 GB resident lay on huge pages.

**No plain loop is threaded**, as none of the candidates takes 2 % of a step. Medians of three 5-step runs at 4096² with temporary timers, since removed; a step took 4.26 s on the new map and 6.12 s on the evolved one:

| Candidate | New map, ms | % | Evolved, ms | % |
|---|---|---|---|---|
| landslides' set-up (`Slides`' constructor) | 71 | 1.7 | 74 | 1.2 |
| `LandslideSpace`'s zero-fill | 58 | 1.4 | 58 | 1.0 |
| `erode_and_deposit`'s first loop | 37 | 0.9 | 38 | 0.6 |
| `find_river_cells` | 37 | 0.9 | 40 | 0.7 |
| `World::elevation` | 27 | 0.6 | 27 | 0.4 |
| `apply_diffusion`'s first loop | 20 | 0.5 | 21 | 0.3 |
| `largest_height_after_uplift` | 18 | 0.4 | 19 | 0.3 |
| copy into `after_uplift` | 16 | 0.4 | 16 | 0.3 |
| `h_up[k] += rise(k)` | 15 | 0.4 | 15 | 0.2 |
| `check_sediment` | 13 | 0.3 | 13 | 0.2 |

Together they are 7.3 % of a step on the new map and 5.2 % on the evolved one. So `parallel.hpp` gets no rule on per-chunk results, and there is no loop to break. What else "setup" holds: `find_lake_groups` 62 ms (95 evolved), `rock_k_factor` 50 (threaded already), `find_river_mouths` 44, the overflow check 17, the zeroed `space` 11, `check_step_amounts` 9. Outside the candidates, `account` in `erosion.cpp` is the largest serial part seen: 467 ms a step, 803 evolved (11 and 13 %).

Smaller: `speed_compare.py` needs the venv's numpy, through `lmio`, so it is not standard library only. The refusal cases refuse at the plan's values. The review found that no case of `bits` reached a settling sweep or a second substep, so it has two more, "sweeps" and "substeps", which stop the tool if a run does not get there: 16 cases.

After `/simplify`: `lm_huge_pages` is an INTERFACE library, always there and empty where the file does not apply, so a program names it without a condition. `run` stops on a stage that is not in its list, where it dropped the time without a word. `drive_world.py`, `study_coast.py` and `speed_compare.py` share `lmio.snapshot_differences`.

Results, final code against `main`, medians of three on mains:

| | old | new | new/old |
|---|---|---|---|
| a step at 4096², new map | 5.61 s | 4.82 s | 0.860 |
| new-4096, page faults | 3.56 million | 0.13 million | 0.036 |
| evolved-4096, wall | 38.1 s | 32.5 s | 0.854 |
| evolved-1024, wall | 6.55 s | 6.38 s | 0.975 |
| deposition-1024, wall | 3.23 s | 3.06 s | 0.946 |

Measured before `/simplify`, a step took 3.79 s against 4.48 (0.848); the laptop was faster then, so compare only within a pair. Peak memory is at most 1.2 % above `main`'s. "setup" takes 0.34 to 0.39 s a step at 4096² and "order" 0.23 to 0.32. The app at 4096² (`--frame-times`, three runs against five of `main`, two of each in turn): 0.18 to 0.20 steps a second against 0.13 to 0.17, and a peak of at most 6.54 GiB against 6.35. The frame times lie in `main`'s range, but for one camera in one of the three runs ("2 cells, from above", detail off: 3.63 ms against 1.67 to 2.38), which the other two did not repeat (1.71, 1.73). At 1024² (one run) nothing changed beyond the noise.
