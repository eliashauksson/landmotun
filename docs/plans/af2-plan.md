# AF2 plan: the values set again

Planned by: Fable, effort high, 2026-12-15
Approved by user: 2026-12-15

## Goal

AF1 put rivers and hillsides on separate cells (`[erosion] channel_area_m2`), off by default. With it on, the default map comes near D3's target from 200 to 50 m (corrected in session 1, see Execute notes), and `ksn` is 33 at 100 m, inside the real 32 to 45. But `k`, creep's `D`, `hard_k_factor` and the slide limits are S42's, tuned with the old rule: hillslopes are now too steep (median 0.53 at 100 m and 0.59 at 200 m, against S42's targets of 0.42 and 0.30), and `D = 0.2` is above every published value. AF2 searches the values again with the rule on, the user chooses a set, and the rule becomes the default (`IMPLEMENTATION.md`, M4d, AF2).

It delivers a study (`docs/studies/af2-values.md`) of value sets with the rule on, against the real squares at 100 and 200 m and the cell-size ladder; new defaults in `configs/default.toml` with `channel_area_m2` above 0; with them the time-step ladder, sediment as hard as rock, three seeds, and cells from 200 to 25 m, held against D3's target for the whole model; the cards, Known limits, the README and its pictures brought up to date. No simulation code changes.

Two execute sessions, with the user's choice between them:
1. The study script, the search, the candidates, the study's draft. Ends with a commit and the tables, hillshades and snapshots for the user. No default has changed.
2. The chosen set's ladders, the new defaults, the documents, the pictures, checks 1 to 8.

## Decided by the user, 2026-12-15 (plan session)

1. **Order of the measures** when they pull apart: (a) D3's target; (b) `ksn` inside the real range; (c) S42's hillslope targets; (d) mean height and relief inside the real range; (e) among sets that meet all, the creep `D` nearest published values wins, so the slide limits carry the hillslopes where they can.
2. **Judged once steady:** search runs go to 2 Myr and are read there, with their balance; candidates and the chosen set go to 5 Myr. The 1 Myr figures stand beside both.
3. **Ranges.** `channel_area_m2` 50 000, 100 000, 200 000. `k` 1.0e-5 to 1.5e-5, with `k_sediment = 2 k`. `D` 0.01 to 0.4. `hard_k_factor` 0.35 to 0.7. Slide limits (sediment / soft / hard) from 0.6 / 0.8 / 1.5 down to 0.25 / 0.3 / 0.5. Not searched: `n`, `m`, `g`, uplift, rain, the layers' geometry, the deltas. A value outside the ranges needs the user's word.
4. **Machine time:** about 14 hours. Search up to 42 sets (about 4 h), up to 3 candidates (about 3 h), the chosen set's ladders with one run at 25 m to 2 Myr (about 6 h). Past 16 hours in all, stop and ask.
5. **`configs/check-64.toml` keeps its values;** its comment says that it does not follow the default.
6. **Two execute sessions,** as above.

The planner's, not asked: the write-up is a study of its own, `docs/studies/af2-values.md`, as S42's is; the hillslope targets are S42's, unchanged.

## Conventions touched

- **Config keys** (Config, snapshots and files): no new key. The default values change; `tests/test_config.cpp` ("the shipped default.toml loads") pins them; the help texts (`io/settings_help.cpp`), the cards' tables and the comments in `configs/default.toml` are hand copies.
- **"The defaults of `k`, `k_sediment`, creep `D` and `hard_k_factor` were set together"** (Build, tests and tooling): reworded for the new study and script, with the channel area and the slide limits.
- **"Rivers and hillsides on separate cells"** (Stepping): "0 is off and the default" becomes off only where a config says so.
- **Measures of a map** are defined once, in `landform.py`; real land is compared at equal cell size only.
- **Not touched:** frozen definitions, rules that exist twice or three times, the snapshot version, `check_step.py` and `check_routing.py`, shaders, every `src/sim` file.

## Approach

### The targets, in the user's order

For a set at one seed, from its runs at 200 and 100 m (candidates: 50 m too):

| | Target | From |
|---|---|---|
| a | D3, as changed by the user in session 1 (Execute notes): the mean of `K A^m S / U` is 0.90 to 1.10 in every class of drainage area from 0.1 to 100 km² that has 20 cells or more; a halving of the cells changes the mean height by less than 9 % (the least that seeds differed). Both averaged over the snapshots of the run's second half; whether the cut is within D3's 5 % is shown beside it. First: the median at the end, 0.95 to 1.05 | `accuracy_cells.measure` |
| b | `ksn` inside the real range at both sizes (32 to 45 at 100 m, 30 to 48 at 200 m) | `landform`, `real_ranges` |
| c | hillslope median at most 1.2 times the top of the real range, 95th percentile at most 1.3 times (0.416 and 0.907 at 100 m, 0.302 and 0.789 at 200 m) | as S42 |
| d | mean height and relief inside the real range | as S42 |
| e | lowest `D` | |

A set is ranked by the first target it misses, then by how far. A run whose balance is outside 0.97 to 1.03 is marked "not steady".

### The stages (search, seed 1, 256 and 512 cells, 1000 yr steps, 2 Myr)

Limit levels, named by the soft rock's: `s0.8` = 0.6 / 0.8 / 1.5 (today), `s0.6` = 0.45 / 0.6 / 1.0, `s0.45` = 0.35 / 0.45 / 0.7, `s0.3` = 0.25 / 0.3 / 0.5.

- **A, 20 sets:** `D` 0.01, 0.036, 0.1, 0.2, 0.4 with each limit level, at 50 000 m², `k = 1.25e-5`, `hard_k_factor = 0.5`. The set `D = 0.2`, `s0.8` is AF1's ladder: its mean height over time at 256 and 512 cells must equal `out/af1`'s up to 2 Myr, or stop.
- **B, 6 sets:** the 3 best of A at 100 000 and 200 000 m².
- **C, 8 sets:** the 2 best of A and B, each with one value changed: `k` 1.0e-5, `k` 1.5e-5, `hard_k_factor` 0.35, 0.7.
- **More, up to 8 sets** inside the ranges, where the tables point between tried values; each with a line of reason in the study.
- **Candidates, up to 3:** the best by the order; if their levers differ, the best with `D` at most 0.1 and the best with `D` 0.2 or more, so that the user sees both ways. Each on seeds 1, 2, 3 at 256 and 512 cells and on seed 1 at 1024, to 5 Myr.

If no set meets all targets, the candidates are the nearest by the order and the study says which target is missed: no code is built.

### After the choice (session 2)

The chosen set, seed 1 unless said, to 5 Myr: steps of 250, 500, 2000 and 5000 yr at 256 and 512 cells; `k_sediment = k` at 256, 512 and 1024; seeds 2 and 3 at 1024; and 2048 cells (25 m) to 2 Myr. If the user chooses a set that was not a candidate, it gets the candidates' runs first. Then the defaults change, and one check ties them to the study: `lmcli run configs/default.toml --years 500000` must give the fields of the chosen set's 512-cell run at 500 kyr bit for bit. That world is also the pictures' world.

### Why this shape

- **Slide limits and `D` first:** they are the two levers on hillslopes, which is where the rule's land is off; `k` and `hard_k_factor` mainly move `ksn`, mean height and relief, which are near their ranges already.
- **A fixed base text:** every run's config is `out/af2/base.toml` (a copy of `main`'s `configs/default.toml` at the step's start) with every searched key replaced, so the runs do not change when the default does, and `refuse_other_case` never sees a changed text.
- **Dropped:** a full grid (324 sets); judging at 1 Myr (still rising); a search at 50 m (5 times the time of 100 m).

## Changes

### Session 1

- `tools/python/study_values.py` (new). A run is (set, seed, cells, dt, years); a set is `channel_area_m2`, `k`, `k_sediment` (2 k unless given), `diffusivity_m2_per_yr`, `hard_k_factor` and the three slide limits. Stages are lists written into the script; B, C, More and the candidates are filled in after the stage before is read, as S42's `CANDIDATES` were. Options: `--stage`, `--out out/af2`, `--config out/af2/base.toml`, `--jobs 3`, `--lmcli`, `--dem out/s36/dem`. Names: `a50-k1.25-d0.2-h0.5-s0.8`, folder `<set>-seed1-n512-dt1000-2Myr`. Reuses, without copies:
  - `study_accuracy.simulate` and `measure` (segments, a refused run, `measures.json`), `study_runs` (`replace_key`, `segment_ledger`, `balance`, `table`, `cell`);
  - `accuracy_cells.measure` (cut over uplift by area, channel and hillside part, share of river cells);
  - `study_hillslopes.real_ranges`, `rivers_on_low_ground`, `seconds`; `landform`, `hillslopes_by_surface`; `compare_real_land.plot_hillshades`.
  - New in it: `landform` also at the 1 Myr snapshot (`t5` of a 2 Myr run, `t2` of a 5 Myr run); from each log, what was handed over by creep and by slides and the most settling sweeps in a step; the targets' marks and the ranking.
- `tools/python/landform.py`: `hillslopes_by_kind(path, channel_area_m2)`, beside `hillslopes_by_surface`: of the hillslope cells (under 1 km², not low ground), the share, median and 95th percentile of those below the channel area (hillside cells) and of those from it up (river cells). The header's list gains it.
- `docs/studies/af2-values.md` (new, draft): how to run, the targets and their order, a table per stage, the candidates on three seeds with the 50 m run, Claude's recommendation by the order.
- For the user: `out/af2/hillshades-512.png` (the candidates at 5 Myr, with today's default from `out/accuracy/default-n512-dt1000-5Myr` and AF1's from `out/af1`), and each candidate's snapshots at 500 kyr, 1 Myr and 5 Myr (`t1`, `t2`, `t10` of its 512-cell run) to load in the app.
- Commit on the step branch. `configs/` is not touched.

### Session 2

- `tools/python/study_values.py`: the chosen set's runs as one more stage.
- `configs/default.toml`: the chosen values, `channel_area_m2` above 0, and the comments that speak of them (the `[erosion]` header, the channel area, `[hillslope]`, `[landslides]`).
- `configs/check-64.toml`: the comment only (decision 5).
- `tests/test_config.cpp`: the pinned values of "the shipped default.toml loads".
- `src/io/settings_help.cpp`: the texts of `channel_area_m2` ("were set with it off"), `diffusivity_m2_per_yr` ("the default is larger") and the slide limits, where the new values make them wrong. `src/core/config.hpp`: comments only, if any names a default.
- `docs/studies/af2-values.md`: the choice, the chosen set's ladders, D3 met or not from 200 to 25 m, the values against the published ones (the review's "Against the sources"), limits.
- `docs/studies/accuracy-review.md`: one line each where it says AF2 will measure (ranks 2, 3 and 8; "AF1: the ladder"), pointing to the new study. `tools/python/study_accuracy.py`: its header says that `default` has the rule on since AF2.
- `docs/models/stream-power.md`, `docs/models/sediment.md`: the tables' defaults, "off by default", the figures with cell size and time step, what carries the hillsides now.
- `README.md`: Features (the rule is the default), Configuration, Accuracy and limits (the two entries on cell size and on the tuned values), Roadmap. Pictures retaken at 500 kyr of the new default: `hero-3d`, `app-3d`, `map-eroded`, `drainage-area`, `overlay-sediment`, `overlay-hardness` (`map-generated` and `overlay-uplift` do not change: check that they are the same). By `out/readme-s46e/pictures.patch`, extended for the 2D ones and kept in `out/af2/`; `docs/images/README.md` if the way changes.
- `docs/conventions.md`: the two entries named above.
- `PLAN.md` decision log (the values, and D3 as measured); `IMPLEMENTATION.md`, AF2 (Decided, Result); `STATUS.md` (Known limits: cell size, time step, values against the published ones, hillslopes, the AF1 entry, the study scripts' entry; Open questions: AF1's first entry closes) and `HISTORY.md` at approval.

## Numerics

- No rule changes; every run is `lmcli` of `main`'s code. With `channel_area_m2 = 0` and the old values a step is as before, bit for bit (nothing to show: no code changes).
- Units: the channel area in m², `D` in m²/yr, slide limits as height over distance, `k` in 1/yr at `m = 0.5`.
- Diffusion substeps are `ceil(4 D dt / dx²)`: with `D = 0.4` at 25 m and 1000 yr, 3; the 25 m run and the 5000 yr steps print theirs.
- The ledger must close within its limit in every segment of every run; the script stops on a segment that says otherwise.
- The Python second version is not changed. Check 2 by hand on the new default: `lmcli route` and one step of `lmcli run` at 128 cells after 50 kyr, then `check_step.py` (`docs/conventions.md`, the river rules' entry).

## Tests

- `ctest` as before; the only test that pins a default value is `tests/test_config.cpp`, "the shipped default.toml loads".
- No new C++ test. `study_values.py` and `hillslopes_by_kind` are study code, as `study_hillslopes.py` is.
- `landmotun --smoke`, debug and release, after the defaults change: the app starts from `configs/default.toml`.

## Done when

Session 1:
1. `cmake --build --preset release`; `mkdir -p out/af2 && git show main:configs/default.toml > out/af2/base.toml`.
2. `tools/.venv/bin/python -I tools/python/study_values.py --stage a` (then `b`, `c`, `more`, `candidates`), each in the background, each table read before the next stage's sets are written.
3. `docs/studies/af2-values.md` has the stages' tables and the candidates; the user has the hillshades and the snapshot paths.
4. `echo '{}' | .claude/hooks/test-on-stop.sh` passes; the script and the draft are committed.

Session 2:
5. `study_values.py --stage chosen`; the tables of the time step, `k_sediment = k`, the seeds and 200 to 25 m are in the study, each held against D3's target and against AF1's ladder.
6. The bit-for-bit check of the new default against the chosen set's run (a short Python comparison with `lmio.read_snapshot`).
7. `echo '{}' | .claude/hooks/test-on-stop.sh` passes, with the end of `build/debug/claude-stop-hook.log`; `landmotun --smoke` in debug and release; `check_step.py` by hand on the new default.
8. Twenty steps of `lmcli run` at 1024 cells, release, old default and new by turns: the time per step, for `HISTORY.md` and Known limits (speed step 2 starts from this `main`).
9. The pictures are retaken and looked at; the README, cards, Known limits, conventions and `PLAN.md` say the same values.
10. `/code-review medium` (no numerics change); `/simplify` only if `git diff main --shortstat` is over 500 lines.

## Risks

- **No set meets every target.** Likeliest at 200 m, where every hillside is one cell long and the target median is 0.30. Then the study says so, the candidates are the nearest, and the user chooses; the order keeps D3 and `ksn` first.
- **Low slide limits make slides the main carrier:** more sweeps and longer runs, and slides already cut twice as much with each halving. The table shows the sweeps, the stage time and the slides' share; a set that reaches the sweep limit or takes over 3 times today's time is marked, not dropped silently.
- **A matched hillslope is still a tuned one.** The real squares' erosion rates are not known, and a 100 m cell cannot hold a hillside of 90 to 230 m. The study states which lever bought the match, and what the published slopes over cells of that size are.
- **The D3 gate may fail on finer cells only.** The search sees one halving; the candidates' 50 m runs and the 25 m run show the rest. If the chosen set fails at 25 m, it is written down as not met there; no second search.
- **A lower `k` answers more slowly,** so its 2 Myr run may not be steady: marked, and candidates run to 5 Myr.
- **Disk:** about 26 GB in `out/af2/` (618 GB free). Never `/tmp`.
- **The pictures' patch** may not apply to today's `main.cpp`: mend it by hand, outside git.

## Out of scope

- Any change under `src/sim`, any new key, `n`, `g`, the uplift rate, the deltas, the sea's share (AF3), speed (speed step 2).
- `configs/check-64.toml`'s values and the `ctest` cases.
- Showing river and hillside cells in the app; tying the views' river threshold to the channel area.
- Deleting `out/accuracy/` and `out/af1/`: the user's, once AF2 is merged.
- Runs at 4096 cells.

## Execute notes

### Session 1 (Opus 5.5, advisor on, started 2026-12-15)

- **Before any change:** `main` had not moved; 606 of 606 tests passed; `out/af2/base.toml` is `main`'s `configs/default.toml`.
- **The script was checked on AF1's ladder first:** it reads 0.526 (hillslope median, 100 m), 33.1 (`ksn`) and 0.967 (cut over uplift) from `out/af1`, as published, and its limits from the real squares are the plan's (0.416 and 0.907 at 100 m, 0.303 and 0.789 at 200 m).
- **Found, outside this step: towers with the rule on.** A river mouth shut in beside the map's edge gets its river's load of a whole step on one cell. AF1's ladder holds two: 7.5 km high at 100 m (1 Myr) and 41.9 km at 50 m (4.5 Myr), in 2 of its 30 snapshots at 1000 yr steps. One step later slides have spread the first into a mound about 60 m high, so each lasts one step, but a picture or a saved world can catch it. The review's runs without creep had them too; its runs of the default had none from 200 m down, and one of 134 m at 400 m. The rule is in `sim/deltas.hpp` (Known limits, the mouth cell with no sea beside it), so nothing is changed here; AF3 changes what is laid at a mouth.
- **Because of it,** relief is measured without towers, and the tables count the snapshots that hold one. The study has its own test for a tower (against the median of the eight neighbours), since `accuracy_cells.py`'s, against all eight, missed a pair 6.5 km high. By it 24 of stage A's 400 snapshots hold one, the same rate as AF1's 2 of 30. (Corrected 2026-12-16: the first count, 71, took a threshold of 100 m, which also counts cells of steep sediment on 200 m cells and a low cell beside deep sea. It is 500 m now. One relief figure in the tables changed, the 6526 m at 1 Myr, now 1084 m; no target did.)
- **Stage time** includes the hand-over, which S42's `seconds` does not know. "Over 3 times today's time" is against the set with AF1's values at the same cells, run in stage A.
- **AF1's set again:** at 256 and 512 cells its fields at 1 and 2 Myr equal `out/af1`'s bit for bit. The two runs took 4.7 minutes side by side, less than the plan reckoned with.

**Stopped before stage B (2026-12-15): target (a) does not measure the sets.** The plan takes the median of cut over uplift by drainage area, at the run's last snapshot, within 0.95 to 1.05. On AF1's own ladder (nothing new was run) that median is in the band in every class at 5 Myr only. At each of the other snapshots from 1 to 4.5 Myr at least one class is outside it, at 200, 100 and 50 m:

| AF1's set, 0.1 to 0.3 km2 | 2 Myr | 3 | 4 | 4.5 | 5 Myr |
|---|---|---|---|---|---|
| 200 m, median | 0.92 | 0.92 | 0.99 | 0.96 | 1.01 |
| 100 m, median | 0.83 | 0.78 | 0.93 | 0.88 | 0.97 |
| 50 m, median | 0.73 | 0.71 | 0.83 | 0.77 | 0.98 |

- **Why:** in layered rock the cut is spread wide and differs by rock (AF1's study: about 1.0 on soft rock, 0.7 on hard), so the median moves with the share of hard rock at the surface, which goes from 0.37 to 0.59 as the layers pass. It is not a sign that the rule or a set of values is wrong, and it does not settle: the balance is 1.00 all the while.
- **The mean does what (a) is for.** A land whose height no longer changes cuts its uplift on average, not at the median. Mean of cut over uplift by the six classes, 0.1 to 100 km2, averaged over the six snapshots from 2.5 to 5 Myr:

| Cells | rule on (`out/af1`) | rule off (`out/accuracy`) |
|---|---|---|
| 200 m | 1.06, 1.01, 1.01, 1.03, 0.98, 1.01 | 1.16, 1.29, 1.33, 1.33, 1.32, 1.32 |
| 100 m | 1.00, 1.00, 1.02, 1.03, 0.96, 1.05 | 1.49, 1.80, 1.83, 1.87, 1.85, 1.72 |
| 50 m | 0.95, 0.99, 1.00, 1.01, 0.98, 1.04 | 2.05, 2.93, 3.19, 3.19, 2.93, 3.18 |

  One snapshot is not enough for the two largest classes (0.89 to 1.27 at 100 m, few trunk cells), so the average over snapshots matters too.
- **The mean height has the same trouble in small:** it moves by 4 to 6 % between snapshots from 2.5 to 5 Myr with the rule on, so its change with a halving is better taken from averages as well (315, 314 and 319 m, so -0.5 and +1.6 %).
- **It also touches what is written down.** "Meets D3's target from 200 to 50 m" (`STATUS.md`, `IMPLEMENTATION.md` AF1, `docs/studies/accuracy-review.md`, this plan's Goal) holds for the median at 5 Myr only. With the mean over time it holds at 100 and 50 m, and at 200 m but for one class at 1.06. D3's text in `PLAN.md` says "channels cut their uplift within 5 %" and not how that is taken.
- **What stays:** the script, `hillslopes_by_kind` and all of stage A, whose sets and runs do not depend on (a). Stage A was started after this was found; its ranking is not to be used before (a) is settled.
- **Decided by the user, 2026-12-15:** (a) becomes the mean of cut over uplift by class, averaged over the snapshots of the second half of the run (1.2 to 2 Myr in the search, 3 to 5 Myr for candidates), within 10 %; the mean height of (a) averaged the same way; the median at the end stays in the tables. D3's wording and its 5 % stay for now: each table says whether a set is within 5 % too, and session 2 takes up whether D3 needs rewording, with three seeds and the 50 m runs. AF1's set over 3 to 5 Myr: furthest from 1 are 1.052, 1.059 and 0.941 at 200, 100 and 50 m, so (a) is met and 5 % is not.
- **Expected:** (a) will part the sets less than before, so the choice rests mostly on (b) and (c). It is there to rule out a broken set.
- **The towers** are in `STATUS.md`, Open questions, and in AF3's "Watch out for".
- **Stage A, read 2026-12-16:** all 20 sets come out of (a) at 0.41 to 1.16 of its limit and all are inside (b) and (d), so (c) parts them, as expected. The limits set the slopes wherever slides carry the hillsides: the median stands at the soft rock's limit for `D` up to 0.1. Today's limits miss (c) at every `D`. `s0.3` meets it at every `D` but misses (a) by a little (0.884 to 0.899 in the rivers of 0.1 to 0.3 km2 at 100 m, 0.90 asked).
- **Stage B** is the three best by the order, all with `D = 0.4`. Two of the sets for More run with it, before C: `D = 0.01` with `s0.3` at 100 000 and 200 000 m2. By the order alone no set with published creep would have been tried at a larger area.
- **Stages B and the first two of More, read 2026-12-16:** `a100-k1.25-d0.01-h0.5-s0.3` meets all four targets, the first to do so. B's six sets are worse than their like at 50 000 m2: a larger area makes creep's hillsides longer and so steeper, and the rivers of 0.1 to 0.3 km2 cut 7 to 53 % over their uplift. At 200 000 m2 no set meets (a).
- **Stage C** takes the two best of all searched so far (the plan says of A and B): that set, and `a50-k1.25-d0.4-h0.5-s0.45`. Two more of More run beside it: limits between `s0.45` and `s0.3` (0.28 / 0.35 / 0.57) at `D = 0.4`, and the set that meets all with `D = 0.2`.
- **Stage C and the rest of More, read 2026-12-16:** no value of `k` or `hard_k_factor` other than today's is better. `k = 1.5e-5` and `hard_k_factor = 0.7` take `ksn` and the mean height below the real range; `k = 1.0e-5` and `hard_k_factor = 0.35` make the rivers of 0.1 to 1 km2 cut too little at `D = 0.01` (a = 1.31 and 1.98). The limits between (`s0.35`) miss (c) by 1 %. A fifth set of More, `a100-k1.25-d0.4-h0.5-s0.3`, was added after the rest were read, since its like at 50 000 m2 missed (a) by 1 % only. 5 of the 8 sets of More are used.
- **Candidates:** the three sets that meet all four targets at 2 Myr on seed 1 (none does at 5 Myr, see below), `a100-k1.25-h0.5-s0.3` with `D` 0.01, 0.2 and 0.4. By the order `D = 0.01` is first (the lowest `D`).
- **Machine time** up to the candidates: about 2 h 5 min of the 16 h.
- **Candidates, read 2026-12-16: none meets every target at 5 Myr.** (a) fails for all three: rivers of 0.3 to 1 km2 cut 0.875 to 0.903 of their uplift at 100 m on three seeds, and 0.858 at 50 m, so it gets worse with finer cells and hardly depends on `D`. Seeds 2 and 3 also leave (b), and the mean height is at the foot of the real range. The search at 2 Myr and seed 1 did not show it (0.923 to 0.929 there).
- **So the order points elsewhere, and session 1 stops here.** Sets that miss (c) alone rank above these three if they keep (a) at 5 Myr, and of those only AF1's (`a50-k1.25-d0.2-h0.5-s0.8`) has such runs. The plan allows three candidates and they are used; more are the user's to decide. The study recommends two, `a50-k1.25-d0.4-h0.5-s0.45` and `-s0.6` (about 2 h): the first is better by the order but may land at 0.90 at 50 m, the second has more room in (a).
- **Machine time** in session 1: about 5 h 5 min of the 16 h. Session 2's ladders are planned at about 6 h.
- **For session 2:** the relief, the `ksn` and the mean height of seeds 2 and 3 were never targets of the search; if (b) and (d) are to hold on three seeds, that is a change of the targets.
- **Decided by the user, 2026-12-16:** two more candidates, `a50-k1.25-d0.4-h0.5-s0.45` and `-s0.6`, with the same runs as the first three.
- **The two more, read 2026-12-16:** both miss (a) at 50 m on seed 1, in the rivers of 0.1 to 0.3 km2: 0.871 with `s0.45` and 0.893 with `s0.6` (0.90 asked; AF1's set 0.941). `s0.6` meets (a) at 200 and 100 m on three seeds, `s0.45` on seed 1 only. Both miss (c) at 200 m, by 11 and 18 %. The study recommends one more, `a50-k1.25-d0.4-h0.5-s0.8` (about 1 h); the user decides.
- **Machine time** so far: about 6 h 25 min of the 16 h.
- **Decided by the user, 2026-12-16:** a sixth and last candidate, `a50-k1.25-d0.4-h0.5-s0.8`.
- **The sixth, read 2026-12-16:** `a50-k1.25-d0.4-h0.5-s0.8` meets (a) at all three cell sizes (0.919 at 50 m), (b) and (d) on seed 1, and misses (c) at 200 m by 20 %. It is first by the order and the study recommends it. On seeds 2 and 3 it leaves (b), as every candidate does.
- **Machine time** in session 1: about 7 h 20 min of the 16 h. **Session 1 is done; the user chooses a set, then session 2.**

### Session 2 (Opus 5.5, advisor on, started 2026-12-16)

- **Decided by the user, 2026-12-16: the set is `a50-k1.25-d0.4-h0.5-s0.8`** (channel area 50 000 m2, `D = 0.4`, everything else as before).
- **Before any change:** `main` had not moved; 606 of 606 tests passed.
- **The runs** use a copy of the release `lmcli`, `out/af2/lmcli-af2`, so that later builds do not touch them. One run more than planned: 1024 cells to 2 Myr, so that the 25 m run has runs of the same length and snapshot times beside it at 50, 100 and 200 m.
- **The new default is the chosen set:** 500 kyr of `configs/default.toml` gives every field and scalar of the set's 512-cell run at 500 kyr, bit for bit.
- **Found 2026-12-16: the towers are frequent with the new default, not occasional.** Counted step by step (512 cells, 1000 yr, seed 1; a step whose highest ground is over 500 m above the usual top): 23 of 150 steps after 500 kyr, 22 of 150 after 2 Myr, 13 of the first 300; with the old default 0 of 150 after 500 kyr. They are 2.5 to 4.4 km high at first and 7 to 13 km later, and last 1 to 3 steps. The snapshots' share (49 of 420) already said as much; session 1 wrote "now and then".
  - The world at 500 kyr holds one (8834 m, one cell beside the south edge; the next highest ground is 966 m). It is the README's quick start and the world of its pictures. At 499 and 501 kyr there is none.
  - The 2D map with water shown and the 3D view colour the ground from sea level to the highest cell, so a playing run should change colour as a tower comes and goes (read from the code, not looked at in the app).
  - **Decided by the user, 2026-12-16: AF2 is finished and reviewed, but merges only together with AF3, which has to end the towers.** AF3's branch starts from this one. The README's pictures are retaken in AF3 alone, since AF3 changes the coast anyway.
- **The runs, read 2026-12-16** (`docs/studies/af2-values.md`, The chosen set): none refused, no sweep limit reached. Held against (a): met on seed 1 from 200 to 50 m; missed on seeds 2 and 3 at 50 m (0.879 and 0.872 in the rivers of 0.1 to 0.3 km2), which session 1 could not see, since 50 m was run on seed 1 only; missed at 25 m in rivers above 10 km2 (1.17 and 1.60), where 1 to 3 % of the cells are short steep steps. By the plan (Risks) it is written down as not met there, with no second search.
- **The steep steps at 25 m were looked into with a throwaway script:** the class's median stays at 0.95 to 1.17, and the mean falls from 1.80 at 1 Myr to 1.19 at 2 Myr. Not run on to 5 Myr.
- **Checks:** `ctest` 606 of 606 with the new default; `--smoke` 33 of 33 in release and debug (the debug run once stopped because the real pointer was in the window, and passed when repeated); `check_step.py` by hand on the new default, one step after 50 kyr, OK bit for bit. The plan's 128 cells on the default's width are 400 m cells, where every dry cell is a river cell and nothing is handed over (the step matched there too), so it was also run on a map 12.8 km wide, 100 m cells, with creep and debris handed over.
- **Cost:** 0.40 s a step at 1024 cells against 0.30 s with the old default (20 steps from 1 Myr of each, four times by turns, release, on mains).
- **An odd crash, once:** while counting towers, numpy's sort gave the index 129 for 8 values; three repeats ran clean with equal counts. 129 is 1 with one bit flipped, so the machine's memory is suspected, not the code. The tables were measured again because of it.
- **Review and cleanup, 2026-12-16:** `/code-review medium` found the towers (known, AF3) and that nothing warns when every dry cell is a river cell (the config's comment now says so; a warning is in `STATUS.md`, Open questions). `/simplify` removed five duplications from the study scripts; the tables of `chosen` and `candidates` are the same before and after, and `ctest` passed again, 606 of 606. Left: a faster `rock_factors` in `step_case.py`, which the step does not touch.
- **Decided by the user, 2026-12-16:** D3 keeps its 5 %, measured as (a) is, and is recorded as not met by the channels (`PLAN.md`, D3).
