**Draft, not approved.** The set of values below isn't settled: worlds that differ from it by 0.1 or 0.2 % in `k` miss part 2 on seeds 2 and 3, and a set closer to the measured valleys (soft rate 5.0e-10, hard rate 3.4e-10, `k_sediment` 3.9e-5) is being tried. Marks like @C1@ stand for figures of runs that are still going.

# S64 plan: the values set again, sinking ground and a moving sea on by default

Planned by: Claude Opus 5.6, 2026-12-28
Estimated time: building about 35 minutes, with the cloud's checks; then on the laptop the study's runs, about 3 hours in the background, and timings, pictures, documents and reviews, about 2 hours 30 minutes (S57: 30 minutes, 2 hours 30 minutes and 1 hour 30 minutes, without timings of steps and new maps). The user's look is not counted
Approved by user: -
Checked before approval: @READER@

## Goal

New worlds have ground that sinks and a sea that falls and rises, with one set of values that meets M4f's check. No rule of the simulation changes, no config key, no file format. The step: `IMPLEMENTATION.md`, "S64: The values set again, both on by default".

What to weigh before approving:

- **Every seed gives another world than before.** A copy of the old default file still gives the old ones bit for bit, and saved worlds go on as they are.
- **In soft rock the valley floors widen twice as fast as in any measured valley.** The soft rate becomes 7.0e-10 a year; fits to real valleys give 1.2e-10 to 3.4e-10. The hard rate, 2.8e-10, stays inside. @TOPSHORT@
- **Part 2, straight rivers, lies at its limit of 5 % on seeds 2 and 3:** 4.5 to 5.4 % and 3.9 to 5.1 % in worlds that differ by a hair (What was tried, 2), so the pass of the exact values is partly chance.
- **A step takes longer on the largest map:** 12 % at 4096² by S62's measurement, more than the tenth from which M4f's rules ask you. S64 measures it again with the final values.
- **A new map can take minutes in the worst case.** The smoothing under the sinking costs more the smaller the cells. With 4096² cells it adds about 10 s on the default 51.2 km (S61, laptop) and 4 s on 102.4 km, but on 10 km a new map took 177 s instead of 15 s here (a cloud machine with four cores, busy with other runs). The app stays usable meanwhile; only quitting waits.

## The values

| Key | Today | New |
|---|---|---|
| `[uplift] sinking_share` | 0 | **0.5** |
| `[sea] fall_m` | 0 | **120** |
| `[valley_floors] soft_rate_per_yr` | 3.0e-10 | **7.0e-10** |
| `[valley_floors] hard_rate_per_yr` | 1.2e-10 | **2.8e-10** |
| `[erosion] k_sediment` | 3.75e-5 | **4.2e-5** |

Everything else stays, `k = 1.5e-5` and the other three numbers of `[sea]` (80, 10 and 10 kyr) too. The first two were decided for M4f (the user, 2026-12-25). The two floor rates keep their ratio of 2.5.

## Conventions touched

- **Config keys:** no new one. Values change in `configs/default.toml` only. `configs/check-64.toml` keeps everything off.
- **"The defaults of `k`, `k_sediment` and `soft_rate_per_yr`"** (`docs/conventions.md`, "Checking the defaults"): S64 beside S57. "With `sinking_share` 0, the default" in the entry on the uplift map becomes wrong.
- **Snapshot version:** not changed. But a new world's sea moves now, so what the app and `lmcli` save by default is version 3, which programs from before S62 refuse.
- **Second definitions:** not changed. `ctest` gets a case that runs them on the default itself (Tests, 2).
- **Bits:** no code of the simulation changes, so the pinned hashes stay.
- **Not touched:** frozen definitions, rules that exist twice, constants copied into Python.

## Approach

**One set for all three seeds, judged at 100 m cells and steps of 1000 yr** as M4f's check says. What gives way first is S57's order (the user, 2026-12-24): hillsides at 200 m cells, then river steepness and mean height; M4e's four parts and M4f's sea come before all of them.

**Why three values and not one.** Faster floors alone (the draft's idea) meet part 1 only from about 2.2 times today's rates on, as seed 1 needs, and leave part 2 on seed 2 above 5 %. Sediment that rivers cut faster makes them run less straight, but leaves less gravel, which part 4 needs. So the rates decide part 1 and `k_sediment` balances parts 2 and 4.

### What was tried

All in the cloud with `main`'s program (2fb7f93). Scripts, cases and every world's figures are in `docs/plans/s64-trial/`; `trial.py` makes and measures the worlds with `study_sea.py`'s own code, `show.py` prints the tables. S63a's three worlds came out with the laptop's figures, so the two computers agree. The worlds themselves aren't kept.

**1. M4f's check** (1024² cells of 100 m, 1000 yr, `sinking_share` 0.5, a fall of 120 m). Seeds 1 / 2 / 3, **bold** misses. Part 3 of M4e is the mean over all worlds and times with enough dried lake.

| Soft / hard rate, `k_sediment` | Sea, % of that at 97 kyr | Part 1, 30 to 60 | Part 2, at most 5 | Part 3, at most 5 | Part 4, at least 15 |
|---|---|---|---|---|---|
| 6.0 / 2.4, 3.75 | 94 to 98, 101 to 102, 100 to 102 | **24.5** / 46.1 / 43.6 | 3.87 / **5.15** / 4.18 | 3.8 (12) | 19.2 / 23.9 / 20.8 |
| **7.0 / 2.8, 4.2: new** | 95 to 98, 101 to 103, 101 to 102 | 39.0 / 55.1 / 48.9 | 3.44 / 4.77 / 3.87 | 3.3 (12) | 16.6 / 21.2 / 16.7 |
| 7.5 / 3.0, 4.1 | 95 to 98, 101 to 103, not run | 44.2 / 59.4 / not run | 3.49 / **5.74** / not run | 3.7 (11) | 16.3 / 22.5 / not run |
| 9.0 / 3.6, 3.75 | 95 to 98, 101 to 102, 100 to 102 | 49.1 / **75.1** / **67.0** | 3.82 / **6.50** / 4.34 | 4.2 (12) | 20.1 / 25.3 / 24.7 |
| 9.0 / 3.6, 4.5 | 96 to 98, 101 to 103, 101 to 103 | 50.6 / **74.5** / **63.1** | 3.58 / 4.36 / 4.75 | 2.7 (11) | **14.0** / 18.2 / 15.6 |

**2. How much is chance.** The new values again with `k` changed by 0.1 or 0.2 %, which changes no river that anyone would notice but every world in detail:

| World | Part 1 | Part 2 | Part 4 |
|---|---|---|---|
| Seed 2: `k` 1.5e-5 / 1.5015e-5 / 1.4985e-5 / 1.503e-5 | 55.1 / 56.5 / 55.7 / @C1@ | 4.77 / 4.83 / 4.52 / @C2@ | 21.2 / 21.0 / 20.6 / @C4@ |
| Seed 1: `k` 1.5e-5 / 1.5015e-5 | 39.0 / @A1@ | 3.44 / @A2@ | 16.6 / @A4@ |
| Seed 3: `k` 1.5e-5 / 1.5015e-5 | 48.9 / @B1@ | 3.87 / @B2@ | 16.7 / @B4@ |

@CHANCESAYS@

**3. Floors inside the published range.** @TOP@ Averaging the cutting rate over a whole cycle instead of 10 000 years (`floor_mean_yr` 100 000, `mean100.patch`; today's values otherwise) doesn't help either: 8.0 and 7.4 % on seeds 1 and 2, and part 4 falls to 11.8 and 12.1 %. The rivers cut about twice as fast in a cycle with a falling sea, not only for a moment of it.

**4. Rougher deltas** (`roughness` 5 in place of 3), since the straight rivers run on the shelf that the sea has left: part 2 stays (4.76 and 3.45 % on seeds 2 and 3), and the ponds double, from 12.6 to 26.6 and from 9.2 to 19.7 for every 100 km of coast. Dropped.

**5. Where part 2 comes from.** Read every 10 kyr and not only every 50, the straight share is 1.8 to 3.6 % at high sea and 6.3 to 7.6 % while the sea is 75 to 120 m down (at 50 to 80 kyr of the cycle), with the new values. The mean over all 31 moments is 4.10, 5.21 and 4.52 % on seeds 1, 2 and 3. So part 2 as the check reads it (four moments at high sea, three at mid-fall) is met, and a mean over the whole cycle would miss on seed 2 by a little. The study says so.

**6. Real land** (AF2's targets as S57 measures them, 51.2 km, 2 Myr, 1000 yr). Seeds 1 / 2 / 3; S57's figures are those of its study, with a fixed sea and no sinking.

| Measure | Target at 200 m, 100 m | New, 200 m | New, 100 m | S57, 100 m |
|---|---|---|---|---|
| a. Cutting against the steady rate, class furthest from 1 | within 10 % | 1.044 / 1.071 / 1.026 | 1.064 / 1.092 / 1.033 | 1.027 / 1.024 / 1.009 |
| b. River steepness `ksn` | 29.7 to 48.1, 32.4 to 45.0 | 40.7 / 41.0 / 42.2 | 39.6 / 40.4 / 41.3 | 38.7 / 32.6 / 32.5 |
| c. Hillsides, median slope | at most 0.303, 0.416 | **0.399 / 0.410 / 0.425** | 0.371 / 0.385 / 0.396 | 0.361 / 0.343 / 0.350 |
| d. Mean height (m) | 251 to 1047, 251 to 1048 | 290 / 279 / 305 | 299 / 285 / 315 | 326 / 281 / 289 |
| d. Relief (m) | 641 to 2739, 653 to 2771 | 926 / 886 / 885 | 973 / 921 / 938 | 1027 / 943 / 967 |

Everything is met at 100 m. At 200 m only the hillsides miss, by 32 / 35 / 40 % (S57: 25 / 18 / 22 %), and they give way first. No towers, and what the rivers carry out is 0.966 to 1.012 of the uplift. `study_values.py` calls a run outside 0.97 to 1.03 "not steady", so it says that of seed 2 at 200 m.

**7. Other cells and steps** (reported, not judged). @SPREAD@

**8. 2 Myr** (seed 1, 100 m). @LONG@

**9. Second definitions and tests.** One step of the new default on 256² cells of 100 m, after 40 and 150 kyr (sea at -60 and -76.5 m), equals `check_step.py` bit for bit, with valley floors, marshes, slides and both rocks in it. All 973 tests ran with the new values in place of the default (release): two fail, those of Steps, 2.

### Alternatives dropped

- **Floors twice as fast, `k_sediment` as today** (the draft's start): seed 1 misses part 1, seed 2 part 2.
- **Floors three times as fast:** 75 % on seed 2 in part 1.
- **`k_sediment` 4.5e-5:** seed 1 falls to 14.0 % in part 4.
- **A longer mean of the cutting rate** (`floor_mean_yr`), rougher deltas: above.
- **A smaller fall of the sea or slower sinking:** the user's choices of 2026-12-25, not searched.

## Steps

The cloud does 1 to 7, the laptop the rest.

1. **`configs/default.toml`:** the five values. Claude writes the comments: `k_sediment` and both floor rates were set in S64 (`docs/studies/s64-values.md`), `k` in S57; the soft rate is twice the fastest fit to a measured valley, because rivers cut faster where the sea falls and a floor narrows with that, and the hard rate lies inside the fits; "0: nothing sinks" and "`fall_m = 0`: the sea stays" stay as what 0 means, no longer as the default.
2. **Existing tests that hold today's values:**
   - `tests/test_config.cpp`, "config: the shipped default.toml loads": the five values, without the remarks "nothing sinks" and "it stays at 0".
   - `tests/test_process_settings.cpp`, "the two valley floor rates are both 0 or both above 0": the rate that comes back from the default is 2.8e-10 in line 124 and 7e-10 in line 126.
3. **`apps/landmotun/smoke_colour_checks.cpp` and `smoke_bar_checks.cpp`:** `--smoke` starts from the default and takes its sea to be fixed in two checks. `check_water` compares the legend's start with the sea's lowest level (-120 m where the world's sea moves, else 0 m), in all three places that say "0 m". `check_sea_in_bar` makes its own map with a fixed sea first (64² cells, `fall_m` 0 on the New map page), then the one with 120 m as today. The trial's change is `docs/plans/s64-trial/smoke.patch`; with it @SMOKE@
4. **`tests/CMakeLists.txt`:** Tests, 2.
5. **`tools/python/study_values.py`:** the stage `s64`, the runs of `s57` with `Values(0.4, "0.8", k=1.5, softer=2.8)`; `runs_of` serves both from one branch. The docstring names it, with `--config configs/default.toml --out out/s64/values`. The stage `s57` now needs the default from before this step, so the docstring and the first lines of `docs/studies/s57-values.md` give its file, `git show 2fb7f93:configs/default.toml`, also for `study_valleys.py`. `check_studies.py` makes its configs without a change.
6. **`src/io/settings_help.cpp`:** the texts of `soft_rate_per_yr` and `hard_rate_per_yr` name today's defaults; the first says that measured valleys give 1.2e-10 to 3.4e-10, the second that its default is the lowest fitted rate. Simple text now; the final wording is made at the finish.
7. **The hand-over,** then the user looks (The look).
8. **The study** on the laptop, by the hand-over's `run` block: `study_sea.py --spread --out out/s64/study --jobs 2` (about 45 minutes, 50 GB), `study_values.py --stage s64 --config configs/default.toml --out out/s64/values --jobs 2` (about 1 h 30 min, 5.3 GB), the run to 2 Myr (`docs/plans/s64-trial/long.sh`, about 25 minutes, 2 GB).
9. **Timings** on the laptop, alone on the computer: a step at 4096² with the old and the new default, three pairs in turn, two steps each, on the map of `out/s62/n4096.toml`: each default first makes its own world of 60 kyr (sea at -90 m and falling, about 10 minutes each). S62's `n4096-moving.lmsnap` isn't used, as its uplift map is from before the sinking; `--frame-times` from `out/s63/worlds/n1024-k180.lmsnap`, for which `out/s63/frame-times.patch` goes on a throwaway worktree of the branch, as in S63's plan; a new map at 4096² on 51.2 km and on 10 km. S61's finished program took 15.1 s on 51.2 km, 10.2 more than without sinking.
10. **Documents** at the finish:
   - New: `docs/studies/s64-values.md` (tables, how to run it, what was tried, what remains unknown).
   - Model cards: `valley-floors.md` (values, and that they lie outside the fits), `stream-power.md` (`k_sediment`; "off by default" of sinking and marshes; the sea on the default map), `sea-level.md`, `uplift.md` (defaults, "off by default"), `sediment.md` (today's defaults).
   - `docs/conventions.md` (above). `README.md`: features on by default, the overlays' text ("Nothing sinks here"), `[sea]` and `[uplift]` in Configuration, how to get old worlds back (the commit before this step), Accuracy and limits, times, the study, the roadmap.
   - `IMPLEMENTATION.md` (S64 as built, M4f's check table), `PLAN.md` (decision log), `STATUS.md` (Known limits, Next action: S65), `HISTORY.md`.
11. **Pictures:** all in `docs/images/` that show a world, as its README says, from the new default at 500 kyr; `new-map.jpg` too, whose rows show the new values. `flying.jpg` belongs to S49d if that is merged later. First look that the world holds no tower.

## The look

After steps 1 to 6: one page, `out/s64/look.html`, made on the laptop by the hand-over's `run` block (`docs/plans/s64-trial/look.sh`, no changed program needed): the default map (seed 1, 512², 500 kyr) with today's and with the new values at the same places and scale, the new one also at the lowest sea (480 kyr), and a valley floor close up, all from `lmcli detail` (2D, shaded and coloured, with finer ground); and table 1 as a small chart. The app can't save such pictures by itself, so 3D is looked at in the app: the `open` block starts it, and the user loads the two worlds under Files. The question: is this the new default? Then the user plays a new map through one fall and rise.

## Numerics

- No rule changes, so stability and the ledger rest on S53 to S63a. `k` stays below `k_sediment`, which the passes with a gravel cover need to be sure to settle.
- The steady steepness follows `1 + g k_r / k_s` over `k_r`: 1.357 instead of 1.4 in soft rock, 3 % less steep; in hard rock 1.179 instead of 1.2, 2 % less.
- The largest residual of the ledger in the trial's worlds is 0.036 of its limit.

## Tests

1. **`test_config.cpp`** holds the five new values. Expected values: this plan. Seen to fail before step 1 is done.
2. **New in `ctest`: one step of the default itself against `check_step.py`.** From `configs/default.toml`, read at configure time as `check-64.toml` is, with `width_m = 25600.0` and `nx = ny = 256` (100 m cells): a run of 110 000 years, one step of 1000 yr from it, then `check_step.py` with `--expect-load --expect-moved-sea --expect-floors --expect-marsh --expect-hard-rock --expect-soft-rock --expect-slides --expect-gravel --expect-lake-fan --expect-handover-creep --expect-sinking-outlet`. Expected: bit for bit equal, by the second definition. Seen in the trial (release, about 9 s; about 50 s in `debug`, scaled from 5 steps), and there the step has @T2@. The tests are written out (`add_test`), as `add_step_check_from` calls every case "check-64" and `add_check_run` runs 20 000 years; their names say "the default".
   What it is for: no case has all rules of the default at once while the sea moves, and a later change of the default is checked by itself. The flags guard that: broken on purpose, each caught by its flag, by a default with `fall_m = 0.0`, with `gravel_scale_m = 0.0` and with `sinking_share = 0.0` (the first seen in the trial). One break of a rule: marshes that take the sea at 0 m instead of the step's level (`sim/marshes.cpp`), in the C++ alone. Changing a value in the config between the run and the step breaks nothing, as `check_step.py` reads the step's values from the snapshot (tried).
3. **`test_process_settings.cpp`**: the rates that come back from the default. Broken by leaving the old ones.
4. **Must not change:** the pinned hashes, every case of `check_step.py` on `check-64`, the ledger tests, `check_studies.py`.

## Done when

1. `debug`, `release` and `tsan` pass in full; `--smoke` and `--check-shading` pass in the cloud and on the laptop with the new default.
2. The new default gives the trial's worlds: `study_sea.py` prints the row "**new**" of table 1, with its verdicts.
3. `study_values.py --stage s64`: at 200 and 100 m, what misses AF2's targets is only what may give way. Target (a) at 50 m has no real land beside it and is reported (@LAND50@). Anything else goes to the user before the documents are written.
4. The ledger closes in every run, the one to 2 Myr too, and the sea there stays within 80 to 120 % of that at 97 kyr.
5. The user has looked and has chosen the set.
6. The times are measured, and the user has accepted a step that is more than a tenth longer and the longest wait for a new map.

## Risks

- **Part 2 on seeds 2 and 3 can tip** with any later change to the simulation. S65 and S47a then have to look at it before blaming their own change.
- **One bay can decide part 1 of M4f's check** (`STATUS.md`, Open questions, S60). It has not in any of the trial's worlds.
- **50 m cells and steps of 5000 yr** are reported and not judged, as in S57.
- **S49d runs beside this step.** Both change `README.md`, `settings_help.cpp` and the records. S49d is merged first; then `main` is merged into this branch before the documents are written, and `--frame-times` is measured after that.

## Out of scope

- Any change to a rule, a new key, a search of `k`, `g`, creep, the landslide slopes, the gravel scale, the belt, `kept_share` or the sea's curve.
- Judging part 2 over the whole cycle: that changes the check, which is the user's to decide (S65).
- S47a's and M4c's start conditions (S65).
- 50 m cells on seeds 2 and 3, which the draft names: 44 GB and over an hour for figures that nothing judges. Seed 1 has them.

## Execute notes

## Hand-over
