# S64 plan: the values set again, sinking ground and a moving sea on by default

Planned by: Claude Opus 5.6, 2026-12-28
Estimated time: building about 35 minutes, with the cloud's checks; then on the laptop the study's runs, about 3 hours in the background, and timings, pictures, documents and reviews, about 2 hours 30 minutes (S57: 30 minutes, 2 hours 30 minutes and 1 hour 30 minutes, without timings of steps and new maps). The user's look is not counted
Approved by user: 2026-12-28, with the values 7.0e-10, 2.8e-10 and 4.2e-5, and the hollows inland fixed in a step of their own before S65
Checked before approval: by a fresh reader, 2026-12-28: `--smoke` fails with the new default without step 3 (tried: it did); a target that a 50 m map misses (tried: it does, What was tried, 6); the timing's world, the old stage of the values' study, the look page's pictures and a sturdier step test

## Goal

New worlds have ground that sinks and a sea that falls and rises, with one set of values that meets M4f's check. No rule of the simulation changes, no config key, no file format. The step: `IMPLEMENTATION.md`, "S64: The values set again, both on by default".

What to weigh before approving:

- **Every seed gives another world than before.** A copy of the old default file still gives the old ones bit for bit, and saved worlds go on as they are.
- **In soft rock the valley floors widen twice as fast as in any measured valley.** The soft rate becomes 7.0e-10 a year; fits to real valleys give 1.2e-10 to 3.4e-10. The hard rate, 2.8e-10, stays inside. Rivers cut about twice as fast while the sea falls, and a floor narrows with that, so rates inside the range leave seed 1 with too few wide floors (25.9 %).
- **The alternative is closer to the measurements, but loses the difference between the rocks:** 5.0e-10 and 3.4e-10 with `k_sediment` 3.9e-5 also passes on all three seeds, seed 1 just (30.8 % where 30 are asked, one world each). Its floors are about as wide in hard rock as in soft: medians of 88 and 90 m on seed 1, 101 and 103 m on seed 2 (seed 3 keeps a difference, 77 and 101 m), against 83 and 116 m, 93 and 124 m with the values above. Floors that are narrow in hard rock were the user's choice (2026-12-21) and M4e's goal, so I recommend the values above.
- **Straight rivers (part 2) lie at their limit of 5 % on seeds 2 and 3,** with either set: 4.5 to 5.4 % and 3.9 to 5.1 % with the recommended one, in four worlds each that differ by a hair (What was tried, 2). The exact values pass, but two of those eight worlds don't. Most of it comes from the size of the cells: 0.7 % at 50 m on seed 1, 18 to 25 % at 200 m.
- **The values were set on seeds 1 to 3, and two of four other seeds miss a part** (What was tried, 10). Seeds 4 and 5 pass everything. Seed 7 has too few rivers that could braid (11.9 %, 15 asked). Seed 6 has a large hollow inland, which now sinks for ever and stays a lake with crescent-shaped shores and straight rivers around it (10.6 %, at most 5). About one map in ten has such a hollow. Both become known limits; the hollow needs a rule of its own (Out of scope).
- **A step takes longer on the largest map:** 12 % at 4096² by S62's measurement, more than the tenth from which M4f's rules ask you. S64 measures it again with the final values.
- **A new map with many small cells takes longer.** The smoothing under the sinking costs more the smaller the cells. With 4096² cells a new map took 11.5 s instead of 4.1 on the default 51.2 km and 52 s instead of 4 on 10 km (here in the cloud, four cores, nothing beside it, twice each; the laptop took 15.1 s on 51.2 km in S61). The app stays usable meanwhile; only quitting waits.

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

All in the cloud with `main`'s program (2fb7f93). Scripts, cases and every world's figures are in `docs/plans/s64-trial/`; `trial.py` makes and measures the worlds with `study_sea.py`'s own code, `show.py`, `table.py` and `chance.py` print the tables, `land.txt` and `long.md` have the figures of 6 and 8. S63a's three worlds came out with the laptop's figures, so the two computers agree. The worlds themselves aren't kept.

**1. M4f's check** (1024² cells of 100 m, 1000 yr, `sinking_share` 0.5, a fall of 120 m). Seeds 1 / 2 / 3, **bold** misses. Part 3 of M4e is the mean over all worlds and times with enough dried lake (their number in brackets). The last column is of the floors that part 1 counts.

| Soft / hard rate, `k_sediment` | Sea, % of that at 97 kyr | Part 1, 30 to 60 | Part 2, at most 5 | Part 3, at most 5 | Part 4, at least 15 | Median floor in soft and hard rock, m |
|---|---|---|---|---|---|---|
| 3.4 / 3.4, 4.2 | 95 to 98, 101 to 103, not run | **25.9** / 42.3 / not run | 3.15 / 4.69 / not run | 2.3 (12) | **13.8** / 16.4 / not run | 67 and 86 / 95 and 96 / not run |
| 5.0 / 3.4, 3.9 | 95 to 98, 101 to 102, 101 to 102 | 30.8 / 55.3 / 38.3 | 3.47 / 4.89 / 4.95 | 3.4 (12) | 17.8 / 23.8 / 19.5 | 90 and 88 / 103 and 101 / 101 and 77 |
| 5.5 / 3.4, 4.0 | 95 to 98, 101 to 102, not run | 31.5 / **60.6** / not run | 3.51 / 4.54 / not run | 2.6 (11) | 16.8 / 23.0 / not run | 96 and 86 / 117 and 102 / not run |
| 6.0 / 2.4, 3.75 | 94 to 98, 101 to 102, 100 to 102 | **24.5** / 46.1 / 43.6 | 3.87 / **5.15** / 4.18 | 3.8 (12) | 19.2 / 23.9 / 20.8 | 91 and 76 / 115 and 85 / 106 and 83 |
| **7.0 / 2.8, 4.2: new** | 95 to 98, 101 to 103, 101 to 102 | 39.0 / 55.1 / 48.9 | 3.44 / 4.77 / 3.87 | 3.3 (12) | 16.6 / 21.2 / 16.7 | 116 and 83 / 124 and 93 / 107 and 81 |
| 7.5 / 3.0, 4.1 | 95 to 98, 101 to 103, not run | 44.2 / 59.4 / not run | 3.49 / **5.74** / not run | 3.7 (11) | 16.3 / 22.5 / not run | 109 and 86 / 117 and 108 / not run |
| 9.0 / 3.6, 3.75 | 95 to 98, 101 to 102, 100 to 102 | 49.1 / **75.1** / **67.0** | 3.82 / **6.50** / 4.34 | 4.2 (12) | 20.1 / 25.3 / 24.7 | 126 and 92 / 140 and 111 / 125 and 101 |
| 9.0 / 3.6, 4.5 | 96 to 98, 101 to 103, 101 to 103 | 50.6 / **74.5** / **63.1** | 3.58 / 4.36 / 4.75 | 2.7 (11) | **14.0** / 18.2 / 15.6 | 125 and 97 / 135 and 105 / 123 and 101 |

**2. How much is chance.** The new values again with `k` at 1.5e-5 and changed by +0.1, -0.1 and +0.2 %, which changes no river that anyone would notice but every world in detail:

| Seed | Part 1 | Part 2 | Part 4 |
|---|---|---|---|
| 1 | 39.0 / 36.6 / 34.8 / 31.3 | 3.44 / 3.81 / 3.19 / 3.66 | 16.6 / 15.3 / 15.9 / 16.1 |
| 2 | 55.1 / 56.5 / 55.7 / 54.0 | 4.77 / 4.83 / 4.52 / **5.37** | 21.2 / 21.0 / 20.6 / 21.7 |
| 3 | 48.9 / 53.6 / 50.5 / 56.6 | 3.87 / **5.09** / 4.71 / 4.71 | 16.7 / 16.6 / 17.0 / 17.1 |

Parts 1 and 4 hold in all twelve worlds, on seed 1 with little room (31.3 at the least in part 1, 15.3 in part 4). Part 2 holds on seed 1 and lies at the limit on seeds 2 and 3, where two of eight worlds are over it. No set tried lies clearly below it. A difference of 3 points in part 1 or half a point in part 2 between two sets says nothing. `study_sea.py` judges the exact values, which pass.

**3. Floors inside the published range.** With both rates at the top of the fits, 3.4e-10, seed 1 misses part 1 (25.9 %) and part 4 (13.8 %; table 1, `k_sediment` 4.2e-5). Averaging the cutting rate over a whole cycle instead of 10 000 years (`floor_mean_yr` 100 000, `mean100.patch`; today's values otherwise) doesn't help either: 8.0 and 7.4 % on seeds 1 and 2, and part 4 falls to 11.8 and 12.1 %. The rivers cut about twice as fast in a cycle with a falling sea, not only for a moment of it.

**4. Rougher deltas** (`roughness` 5 in place of 3), since the straight rivers run on the shelf that the sea has left: part 2 stays (4.76 and 3.45 % on seeds 2 and 3), and the ponds double, from 12.6 to 26.6 and from 9.2 to 19.7 for every 100 km of coast. Dropped.

**5. Where part 2 comes from.** Read every 10 kyr and not only every 50, the straight share is 1.8 to 3.6 % at high sea and 6.3 to 7.6 % while the sea is 75 to 120 m down (at 50 to 80 kyr of the cycle), with the exact new values. The mean over all 31 moments is 4.10, 5.21 and 4.52 % on seeds 1, 2 and 3. So part 2 as the check reads it (four moments at high sea, three at mid-fall) is met, and a mean over the whole cycle would miss on seed 2 by a little. The study says so.

**6. Real land** (AF2's targets as S57 measures them, 51.2 km, 2 Myr, 1000 yr). Seeds 1 / 2 / 3; S57's figures are those of its study, with a fixed sea and no sinking.

| Measure | Target at 200 m, 100 m | New, 200 m | New, 100 m | S57, 100 m |
|---|---|---|---|---|
| a. Cutting against the steady rate, class furthest from 1 | within 10 % | 1.044 / 1.071 / 1.026 | 1.064 / 1.092 / 1.033 | 1.027 / 1.024 / 1.009 |
| b. River steepness `ksn` | 29.7 to 48.1, 32.4 to 45.0 | 40.7 / 41.0 / 42.2 | 39.6 / 40.4 / 41.3 | 38.7 / 32.6 / 32.5 |
| c. Hillsides, median slope | at most 0.303, 0.416 | **0.399 / 0.410 / 0.425** | 0.371 / 0.385 / 0.396 | 0.361 / 0.343 / 0.350 |
| d. Mean height (m) | 251 to 1047, 251 to 1048 | 290 / 279 / 305 | 299 / 285 / 315 | 326 / 281 / 289 |
| d. Relief (m) | 641 to 2739, 653 to 2771 | 926 / 886 / 885 | 973 / 921 / 938 | 1027 / 943 / 967 |

Everything is met at 100 m, (a) on seed 2 just (1.092, at most 1.10). At 50 m, where there is no real land to compare with, seed 2 misses (a): 1.120 in rivers of 30 to 100 km² (S57: 1.017). Why isn't known. At 200 m only the hillsides miss, by 32 / 35 / 40 % (S57: 25 / 18 / 22 %), and they give way first. No towers, and what the rivers carry out is 0.966 to 1.012 of the uplift. `study_values.py` calls a run outside 0.97 to 1.03 "not steady", so it says that of seed 2 at 200 m.

**7. Other cells and steps** (reported, not judged). With the new values, in %:

| World | Part 1 | Part 2 | Part 3 | Part 4 |
|---|---|---|---|---|
| Seed 1, 100 m, 1000 yr | 39.0 | 3.4 | 2.5 | 16.6 |
| Seed 1, 50 m | 41.1 | 0.7 | 0.4 | 14.2 |
| Seeds 1 / 2 / 3, 200 m | 57.4 / 64.9 / 58.2 | 18.0 / 22.1 / 24.9 | 18.1 / 20.9 / no pairs | 16.0 / 20.1 / 16.8 |
| Seed 1, steps of 500 yr | 44.1 | 5.7 | 4.3 | 16.2 |
| Seed 1, steps of 5000 yr | 42.3 | 3.3 | 1.6 | 13.3 |

S57's worlds behaved alike (part 2: 0.8 % at 50 m, 18.0 % at 200 m, 5.5 % at 500 yr). New is that part 1 no longer falls at 5000 yr (27.7 % in S57), and that ponds at the coast rise there, from 12 to 42 for every 100 km. The sea passes in all of them (95 to 103 %).

**8. 2 Myr** (seed 1, 100 m). At high sea the sea covers 41.2 % at 497 kyr, 40.3 % at 997 kyr and 40.0 % at 1997 kyr, 92 to 95 % of the 43.2 % at 97 kyr, and it stands still from about 1200 kyr on. Part 1 swings between 28.5 and 51.2 %, part 4 between 16 and 24 %. The ledger closes (0.002 of its limit). The sea floor where no sediment arrives sinks on, from -941 to -1598 m.

**9. Second definitions and tests.** One step of the new default on 256² cells of 100 m, after 40 and 150 kyr (sea at -60 and -76.5 m), equals `check_step.py` bit for bit, with valley floors, marshes, slides and both rocks in it. All 973 tests ran with the new values in place of the default (release): two fail, those of Steps, 2.

**10. Four more seeds** (asked for by the user, 2026-12-28), that no value was set on; as in 1:

| Seed, values | Sea, % of that at 97 kyr | Part 1 | Part 2 | Part 3 (pairs) | Part 4 | Largest hollow at the start, % of the map |
|---|---|---|---|---|---|---|
| 4, new | 92 to 97 | 51.8 | 4.74 | 3.4 (1) | 16.6 | under 1 |
| 5, new | 101 to 103 | 49.0 | 4.13 | 1.3 (5) | 21.2 | under 1 |
| 6, new | 101 to 105 | **100** (30 cells) | **10.64** | **7.6** (7) | 17.3 | 8.0 |
| 7, new | 100 | 57.1 | 4.85 | 1.6 (4) | **11.9** | under 1 |
| 6, 5.0 / 3.4, 3.9 | 102 to 105 | **100** (42 cells) | **8.62** | **7.0** (7) | 21.8 | |
| 7, 5.0 / 3.4, 3.9 | 100 | 41.9 | **5.27** | 4.0 (4) | **13.7** | |
| 6, today's default | **29 to 80** | 59.7 | **5.14** | **7.4** (7) | 23.3 | |
| 7, today's default | **28 to 77** | 54.2 | 3.12 | 3.9 (3) | 21.3 | |

The sea lasts on all four. **Seed 6** starts with 841 km² inland that lie below 0 m, down to -701 m, and that no sea reaches. Today rivers fill such a hollow and drain it. Where the ground sinks (`sim/uplift.hpp` looks at heights only and not at what is sea; `docs/models/uplift.md` says so), it sinks on, and at 500 kyr holds 280 km² of lakes, up to 255 m deep. Of the river cells on sinking low ground 22.7 % run straight there, 5.1 % elsewhere on the map (seed 2: 0.5 and 5.5 %). Part 1 means nothing on it, as it finds only 30 cells to count (184 to 396 on the others). **Seed 7** has no such hollow; both sets miss part 4 on it, and today's default doesn't. The new values lower part 4 on every seed (21.4 / 25.3 / 19.1 % in S57 on seeds 1 to 3).

**How common the hollows are** (`hollows.py`, seeds 1 to 60, 256² cells, the start only): one of more than 3 % of the map on 7 seeds with a map of 102.4 km (6, 8, 60, 52, 36, 42, 11) and on 4 with 51.2 km (52, 59, 26, 57). The default map (seed 1) has none.

### Alternatives dropped

- **Floors twice as fast, `k_sediment` as today** (the draft's start): seed 1 misses part 1, seed 2 part 2.
- **Floors three times as fast:** 75 % on seed 2 in part 1.
- **5.0e-10 and 3.4e-10:** passes, but floors no longer differ between the rocks (Goal). 5.5e-10 and 3.4e-10 is too much on seed 2 (60.6 %).
- **`k_sediment` 4.5e-5:** seed 1 falls to 14.0 % in part 4.
- **A longer mean of the cutting rate** (`floor_mean_yr`), rougher deltas: above.
- **A smaller fall of the sea or slower sinking:** the user's choices of 2026-12-25, not searched.

## Steps

The cloud does 1 to 7, the laptop the rest.

1. **`configs/default.toml`:** the five values. Claude writes the comments: `k_sediment` and both floor rates were set in S64 (`docs/studies/s64-values.md`), `k` in S57; the soft rate is twice the fastest fit to a measured valley, because rivers cut faster where the sea falls and a floor narrows with that, and the hard rate lies inside the fits; "0: nothing sinks" and "`fall_m = 0`: the sea stays" stay as what 0 means, no longer as the default.
2. **Existing tests that hold today's values:**
   - `tests/test_config.cpp`, "config: the shipped default.toml loads": the five values, without the remarks "nothing sinks" and "it stays at 0".
   - `tests/test_process_settings.cpp`, "the two valley floor rates are both 0 or both above 0": the rate that comes back from the default is 2.8e-10 in line 124 and 7e-10 in line 126.
3. **`apps/landmotun/smoke_colour_checks.cpp` and `smoke_bar_checks.cpp`:** `--smoke` starts from the default and takes its sea to be fixed in two checks. `check_water` compares the legend's start with the sea's lowest level (-120 m where the world's sea moves, else 0 m), in all three places that say "0 m". `check_sea_in_bar` makes its own map with a fixed sea first (64² cells, `fall_m` 0 on the New map page), then the one with 120 m as today. The trial's change is `docs/plans/s64-trial/smoke.patch`; with it all 111 checks of `--smoke` pass here with the new default.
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
   - `IMPLEMENTATION.md` (S64 as built, M4f's check table), `PLAN.md` (decision log), `STATUS.md` (Known limits: seeds 6 and 7; Open questions: the hollows; Next action: the rule for hollows, then S65), `HISTORY.md`.
11. **Pictures:** all in `docs/images/` that show a world, as its README says, from the new default at 500 kyr; `new-map.jpg` too, whose rows show the new values. `flying.jpg` belongs to S49d if that is merged later. First look that the world holds no tower.

## The look

After steps 1 to 6: one page, `out/s64/look.html`, made on the laptop by the hand-over's `run` block (`docs/plans/s64-trial/look.sh`, which Claude writes with the hand-over; no changed program needed): the default map (seed 1, 512², 500 kyr) with today's and with the new values at the same places and scale, the new one also at the lowest sea (480 kyr), and a valley floor close up, all from `lmcli detail` (2D, shaded and coloured, with finer ground); and table 1 as a small chart. The app can't save such pictures by itself, so 3D is looked at in the app: the `open` block starts it, and the user loads the two worlds under Files. The question: is this the new default? Then the user plays a new map through one fall and rise.

## Numerics

- No rule changes, so stability and the ledger rest on S53 to S63a. `k` stays below `k_sediment`, which the passes with a gravel cover need to be sure to settle.
- The steady steepness follows `1 + g k_r / k_s` over `k_r`: 1.357 instead of 1.4 in soft rock, 3 % less steep; in hard rock 1.179 instead of 1.2, 2 % less.
- The largest residual of the ledger in the trial's worlds is 0.057 of its limit (steps of 5000 yr), 0.036 in steps of 1000 yr.

## Tests

1. **`test_config.cpp`** holds the five new values. Expected values: this plan. Seen to fail before step 1 is done.
2. **New in `ctest`: one step of the default itself against `check_step.py`.** From `configs/default.toml`, read at configure time as `check-64.toml` is, with `width_m = 25600.0` and `nx = ny = 256` (100 m cells): a run of 110 000 years, one step of 1000 yr from it, then `check_step.py` with `--expect-load --expect-moved-sea --expect-floors --expect-marsh --expect-hard-rock --expect-soft-rock --expect-slides --expect-gravel --expect-lake-fan --expect-handover-creep --expect-sinking-outlet`. Expected: bit for bit equal, by the second definition. Seen in the trial (release, about 9 s; about 50 s in `debug`, scaled from 5 steps), and there the step has with those values 75 cells lowered by slides, 22 that a floor covers and the river cuts, 10 fans in lakes, 10 dry outlet cells that sink and 6 marsh cells. The tests are written out (`add_test`), as `add_step_check_from` calls every case "check-64" and `add_check_run` runs 20 000 years; their names say "the default".
   What it is for: no case has all rules of the default at once while the sea moves, and a later change of the default is checked by itself. The flags guard that: broken on purpose, each caught by its flag, by a default with `fall_m = 0.0`, with `gravel_scale_m = 0.0` and with `sinking_share = 0.0` (the first seen in the trial). One break of a rule: marshes that take the sea at 0 m instead of the step's level (`sim/marshes.cpp`), in the C++ alone. Changing a value in the config between the run and the step breaks nothing, as `check_step.py` reads the step's values from the snapshot (tried).
3. **`test_process_settings.cpp`**: the rates that come back from the default. Broken by leaving the old ones.
4. **Must not change:** the pinned hashes, every case of `check_step.py` on `check-64`, the ledger tests, `check_studies.py`.

## Done when

1. `debug`, `release` and `tsan` pass in full; `--smoke` and `--check-shading` pass in the cloud and on the laptop with the new default.
2. The new default gives the trial's worlds: `study_sea.py` prints the row "**new**" of table 1, with its verdicts.
3. `study_values.py --stage s64`: at 200 and 100 m, what misses AF2's targets is only what may give way. Target (a) at 50 m has no real land beside it and is reported (1.120 on seed 2, at most 1.10). Anything else goes to the user before the documents are written.
4. The ledger closes in every run, the one to 2 Myr too, and the sea there stays within 80 to 120 % of that at 97 kyr.
5. The user has looked and has chosen the set.
6. The times are measured, and the user has accepted a step that is more than a tenth longer and the longest wait for a new map.

## Risks

- **Part 2 on seeds 2 and 3 can tip** with any later change to the simulation. S65 and S47a then have to look at it before blaming their own change.
- **One bay can decide part 1 of M4f's check** (`STATUS.md`, Open questions, S60). It has not in any of the trial's worlds.
- **Other seeds can miss parts of the check,** as 6 and 7 do. The study's text has their table from the trial (10), named as not judged.
- **50 m cells and steps of 5000 yr** are reported and not judged, as in S57.
- **S49d runs beside this step.** Both change `README.md`, `settings_help.cpp` and the records. S49d is merged first; then `main` is merged into this branch before the documents are written, and `--frame-times` is measured after that.

## Out of scope

- **A rule for hollows inland,** such as that ground which starts below 0 m, but which no sea reaches, doesn't sink. Not tried. That is 8.4 % of the map on seed 6 and 0.0 to 0.5 % on seeds 1 to 5 and 7, so their worlds would change little, but M4f's check has to run again (about 7 minutes in the cloud). Letting all ground inland stay would touch about 7 % of the map on seeds 1 to 3, on which the values were set. It changes S61's rule and its second definition, so it is a step of its own. S64 puts it into `STATUS.md`, Known limits and Open questions, with seed 6 as its test. The user decided on 2026-12-28 that this step comes after S64 and before S65; it gets its own plan.
- Any change to a rule, a new key, a search of `k`, `g`, creep, the landslide slopes, the gravel scale, the belt, `kept_share` or the sea's curve.
- Judging part 2 over the whole cycle: that changes the check, which is the user's to decide (S65).
- S47a's and M4c's start conditions (S65).
- 50 m cells on seeds 2 and 3, which the draft names: 44 GB and over an hour for figures that nothing judges. Seed 1 has them.

## Execute notes

**2026-12-28, steps 1 to 6 (cloud).** Built by the `executor` in 17 minutes. Its deviations and what was found:

- **Help texts (step 6).** "Its default is the lowest fitted rate" describes the text from before: 2.8e-10 is not the lowest fit, so the hard rate's text says that the default lies inside the measured range. The soft rate's text says why its default lies above it. Both get their final wording at the finish.
- **Broken on purpose, all caught:** the old default file against `test_config.cpp` (4 checks) and `test_process_settings.cpp` (2 lines); the default with `fall_m`, `gravel_scale_m` or `sinking_share` 0 against `check_step.py`, each by its flag; marshes that take the sea at 0 m (218 cells differ); the old smoke checks with the new default (two); in the app, colours that start at 0 m and a bar that shows a fixed sea. The other eight flags of the step test were not broken.
- **The step test** holds what the plan counted: 75 cells lowered by slides, 22 floor cells that the river cuts, 10 fans in lakes, 10 outlets that sink, 6 marsh cells. In `debug` the run takes 35 s, the step and its check 6 s.
- **`--smoke` can't run twice at once in one checkout,** as both runs write to `out/smoke`.
- **The study (step 8) has moved to the finish:** the user chooses the set first, so the hand-over's `run` block makes only the look page. The session that finishes the step starts the study in the background, with the commands in the hand-over.
- `docs/studies/s57-values.md` says how to get the default it was run with (step 5).

Checks in the cloud: `debug`, `release` and `tsan` pass in full (976 tests; the one for huge pages is skipped here). `--smoke` (111 checks) and `--check-shading` pass with the new default. The second definitions run in `ctest`, the new step test included. `look.sh` ran as the laptop will run it, and its worlds have the same bits as the trial's.

**2026-12-29, steps 7 and 9 to 11 (laptop).** The user has seen the new default and finds it good.

- **Timings.** At 4096², alone on the computer: a step at 60 kyr takes 5.12 s against 3.50 (46 % longer, not the 12 % expected), nearly all of it erosion. It is a costly moment, with the sea at -90 m in a young world: at 1024² the first cycle is 6 % longer and the second 12 % shorter. A new map takes 10.7 s against 3.0 on 51.2 km and 63 s against 3.0 on 10 km. The user did not accept these waits, so the speed-up below followed. Scripts and output: `out/s64/timing` on the laptop.
- **Speed-up** (THE BLOCK in `src/sim/uplift.hpp`, `src/sim/river_stack.hpp`), on the laptop, medians of three in turn, while other programs used about one core, 4096² cells:

  | | S64 before | S64 after | S57's default, program before | S57's default, program after |
  |---|---|---|---|---|
  | New map, 51.2 km | 12.6 s | 3.2 s | not run again | 3.5 s |
  | New map, 10 km | 68.8 s (one run) | 2.5 s | not run again | 3.2 s |
  | Step at 60 kyr (lowest) | 6.06 s (5.98) | 4.62 s (4.14) | 4.43 s (4.10) | 3.60 s (3.51) |
  | Its erosion (lowest) | 3.18 s (3.17) | 1.65 s (1.53) | 1.63 s (1.46) | 1.12 s (1.01) |
  | Peak memory of `lmcli run` | 3.62 GiB | 3.62 GiB | 3.57 GiB | 3.57 GiB |

  At 1024², one run each, a step of the first and second cycle takes 0.217 and 0.213 s before, 0.200 and 0.196 s after, and 0.200 and 0.214 s with S57's default and the program after. Scripts and output: `out/s64/timing2` on the laptop.
- **Reviews of the speed-up:** `/code-review medium`, Codex and the `reviewer`; `HISTORY.md` has what they found. Then `debug`, `release` and `tsan` again from a clean checkout of 251403f, in the cloud (1012 tests).
- **Pictures** of a moving world (`--frame-times`, S63's world of 1024²): still views as in S63, at most 21.7 ms at low sea and 15.1 at high sea. In flight 95 % of the frames take at most 17 to 43 ms.
- **Two reviews** (Codex, `reviewer`) found no fault in the program code. Fixed: a bit case with a fixed sea in `speed_compare.py`, the legend's check with water off, several statements in the documents. All eleven `--expect` flags of the step test have now been seen to fail, each with its own rule off, while the step still matched.
- **The figures of `study_values.py`** are of the end of a high sea; its docstring and the study say so.
- **The full study** (cloud) gave the trial's figures: `docs/plans/s64-results/`. New: steps of 5000 yr fit real land worse than with S57's default (1.75 times the steady cutting in rivers of 30 to 100 km² at 100 m, 1.26 before). It is in the study, `known-limits.md` and the model card.
- **Tests** from a clean checkout of d621e09, the last commit that changes code: `debug`, `release` and `tsan` pass (997 tests; the one for huge pages is skipped in `debug` and `tsan`). The first run caught one mistake: Codex's text for the soft rate had lost the closing sentence that every such text has. `--smoke` and `--check-shading` pass too.

## Hand-over

**Round 1, 2026-12-28.** The new default is built: sinking ground, a sea that falls by 120 m, and the values the user approved. The `run` block makes a page with the old and the new default side by side. It takes about 3 minutes and 40 MB.

```bash run
docs/plans/s64-trial/look.sh
```

```bash open
xdg-open out/s64/look.html > /dev/null 2>&1 &
exec build/release/bin/landmotun
```

**What to look at.**

1. The page `out/s64/look.html`: is this the new default? Does the sea have the right size, and do the valley floors look natural?
2. In the app: the two worlds of the page, `out/s64/look-page/new-500.lmsnap` and `old-500.lmsnap`, load under Files. Look at the coast and a valley in 3D.
3. In the app: a new map as it comes, played for 100,000 years. The sea falls for 80,000 years, rises in 10,000 and stays high for 10,000. Is that nice to watch?

**Known, and not part of this step:** straight rivers on the dry sea floor at low sea; on about one map in ten a large hollow inland that keeps sinking (seed 6 at 102.4 km), which gets its own step before S65.

**Still open, for the session that finishes:** steps 8 to 11. The study, both in the background, about 3 hours and 57 GB; `long.sh` needs the first one's world of seed 1:

```bash
~/.claude/tools/heavy.sh tools/.venv/bin/python -I tools/python/study_sea.py --spread --out out/s64/study --jobs 2
~/.claude/tools/heavy.sh tools/.venv/bin/python -I tools/python/study_values.py --stage s64 --config configs/default.toml --out out/s64/values --jobs 2
```

Expected: table 1's row "new" exactly, and table 6. Then `docs/plans/s64-trial/long.sh` with that world's folder. After it the timings (step 9), whose results the user has to accept if a step takes more than a tenth longer, then documents, pictures and reviews. The rule for hollows is planned after the merge, before S65.
