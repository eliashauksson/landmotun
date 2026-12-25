# S57 plan: The values set again

Planned by: Opus 5.6, 2026-12-24
Estimated time: building about 30 minutes; the study's runs about two and a half hours, in the background (two at a time on one core each); pictures, documents, checks and reviews about an hour and a half; the user's look not counted (S56: 45 minutes and about an hour, with a study of 24 minutes)
Approved by user: 2026-12-24

## Goal
The rules of S53 to S56 (the hillsides' rock in the rivers' load, fans in lakes, gravel on river beds, valley floors) are switched on in `configs/default.toml`, with values that meet all four parts of M4e's check and keep the land near real land. No rule of the simulation changes. The step: `IMPLEMENTATION.md`, "S57: The values set again".

What to weigh before approving:
- **Every seed gives another world than before.** A copy of the old default file still gives the old ones.
- **A step takes about 55 % longer** on the largest map (9.7 s instead of 6.2 s at 4096² with the processor at half its clock).
- **Two targets are still missed,** both of which may give way: river steepness at 100 m cells on seeds 2 and 3 (32.2 and 30.9, where real land starts at 32.4; the default until now has 29.0 and 27.2), and hillsides at 200 m cells on all three seeds, as with the default until now.

## Decided at the start (user, 2026-12-24)
- **Part 2 leaves out river cells under water of 0.5 m or more.** The views draw such water as a lake, so the line is never seen. On seed 3 96 % of those cells lie on straight reaches and they alone made it miss. Rivers through shallower water still count, since they show.
- **Part 2 is a mean over time, as part 3 is:** for each seed the mean of the shares every 50 kyr from 200 to 500 kyr, at most 5 % on each seed. Within one world the share moves by up to several points from one moment to the next. It is not only softer: S56's values pass at 500 kyr (4.3, 3.6, 4.7 %) and miss on seed 3 as a mean (5.1 %).
- **What gives way first:** hillsides at 200 m cells, then river steepness and mean height. M4e's four parts come before both.

## The values

| Key | Default until now | S56's runs | New default |
|---|---|---|---|
| `[erosion] k` | 1.25e-5 | 1.875e-5 | **1.5e-5** |
| `k_sediment` | 2.5e-5 | 3.75e-5 | 3.75e-5 |
| `g`, `g_sediment` | 0 | 1 | 1 |
| `gravel_scale_m` | 0 | 1 | 1 |
| `[delta] lake_topset_slope` | 0 | 0.001 | 0.001 |
| `[valley_floors] soft_rate_per_yr` | 0 | 3.4e-10 | **3.0e-10** |
| `hard_rate_per_yr` | 0 | 1.2e-10 | 1.2e-10 |
| `belt_depths` | 321 | 321 | 321 |

Everything else stays: `channel_area_m2 = 50000`, creep's `D = 0.4`, `hard_k_factor = 0.5`, the landslide slopes, `kept_share = 0.5`, `roughness = 3`. `soft_rate_per_yr = 3.0e-10` lies inside the fitted range of the paper (1.2 to 3.4e-10), a little below its upper end.

## Conventions touched
- **Config keys:** no new one. Values change in `configs/default.toml` only; `configs/check-64.toml` keeps every rule off, and the `ctest` cases of S53 to S56 turn them on there. One of them ("valley floors, landslides and creep, lake fans") already has all of them on at once, so no case is added.
- **"0 is off, the default"** in the entries on gravel, valley floors and lake fans of `docs/conventions.md` becomes wrong.
- **The entry "The defaults of `k`, `k_sediment`, ... were set together"** gets the new rules' values and S57's targets beside AF2's.
- **Bits:** no code of the simulation changes. Pinned hashes stay. A world made with the old values, given in a config of its own, stays bit for bit the same.
- Not touched: frozen definitions, rules that exist twice, the snapshot version, the second definitions in Python, constants copied into Python.

## What was tried first
Scripts and tables in `out/s57/` (not committed), with the program of `main`.

**1. M4e's check** (1024², 100 m cells, 1000 yr steps, 500 kyr, seeds 1 / 2 / 3), parts 2 and 3 as means over 200 to 500 kyr. Bold misses.

| | Asked | S56's values | `k` 1.5, `k_sediment` 3.0 | `k` 1.5, `k_sediment` 3.75 | **New default** (the same, soft rate 3.0e-10) |
|---|---|---|---|---|---|
| Part 1, % | 30 to 60, each | 51.9 / 57.7 / 45.0 | 48.8 / **63.6** / 42.9 | 48.7 / **62.6** / 50.9 | 48.8 / 57.6 / 46.7 |
| Part 2, % | at most 5, each | 4.2 / 3.2 / **5.1** | **5.4** / 4.0 / 4.7 | 3.4 / 3.7 / 3.7 | 3.2 / 4.0 / 3.7 |
| ... at 500 kyr alone | | 4.3 / 3.6 / 4.7 | 6.4 / 4.3 / 9.3 | 4.7 / 4.4 / 6.0 | 3.7 / 3.7 / 5.0 |
| Part 3, % | at most 5, all pairs | 4.6 (17 pairs) | **5.5** (17) | 3.4 (16) | 3.1 (13) |
| Part 4, % | at least 15, each | 26.4 / 30.0 / 23.4 | 30.3 / 33.2 / 27.9 | 22.4 / 26.8 / 20.1 | 21.4 / 25.3 / 19.1 |
| Median gravel over the braiding line, m | | 0.35 / 0.42 / 0.40 | 0.35 / 0.41 / 0.38 | 0.28 / 0.33 / 0.31 | 0.28 / 0.33 / 0.31 |

(`k` in 1e-5.) Slower erosion of rock alone makes the hills steeper and leaves the plains, which are sediment, as they were. Slowing both makes the rivers on low ground straighter.

**2. The land at 1 Myr** (51.2 km map, AF2's targets b, c and d; soft rate still 3.4e-10), seeds 1 / 2 / 3:

| | Real land | Default until now | S56's values | `k` 1.5, `k_sediment` 3.75 |
|---|---|---|---|---|
| `ksn`, 200 m cells | 29.7 to 48.1 | 37.2 / 29.8 / **29.1** | 35.2 / **29.1** / **28.1** | 40.1 / 32.7 / 31.8 |
| `ksn`, 100 m cells | 32.4 to 45.0 | 35.4 / **29.0** / **27.2** | not run | 39.7 / **32.2** / **30.9** |
| Mean height, 200 m cells, m | 251 to 1048 | 305 / **246** / 251 | 284 / **248** / **245** | 320 / 275 / 274 |
| Hillslope median, 200 m cells | at most 0.303 | **0.355 / 0.319 / 0.341** | **0.350 / 0.332 / 0.331** | **0.366 / 0.342 / 0.347** |
| Hillslope median, 100 m cells | at most 0.416 | 0.346 / 0.316 / 0.327 | not run | 0.350 / 0.331 / 0.331 |

So the new values miss `ksn` at 100 m on seeds 2 and 3, by less than the default until now, and the hillslope median at 200 m on every seed, as the default until now does. The mean height rises by 3.6 to 4.1 % from 200 to 100 m cells (at most 9 % asked).

**3. AF2's target (a) needs a new form.** It asked for `K A^m S / U` within 10 % of 1. With a load and a gravel cover a steady river has to cut more than its uplift, and that figure is 1.4. From THE GRAVEL COVER in a steady state it is `1 + g k_r / k_s`, with `k_r` the `k` of the cell's rock. Divided by that, rivers of 0.1 to 10 km² stand at 1.01 to 1.05 (100 m cells, 5000 yr steps, 2 Myr, seeds 1 and 3); those of 10 to 100 km² at 1.12 to 1.26, as large rivers did at 5000 yr steps in AF2 (1.21).

**4. Long runs** (51.2 km map, 200 m cells, 1000 yr steps, 5 Myr, soft rate 3.0e-10), seeds 1 / 2 / 3: target (a) in its new form is 0.96 to 1.04 for rivers of 0.1 to 100 km², `ksn` 39.7 / 36.4 / 32.5, mean height 303 / 300 / 288 m, hillslope median **0.382 / 0.387 / 0.372**. No tower in any segment, and the rock ledger closes (at most 0.0022 of its limit).

**5. Time and memory** at 4096² (two steps from S56's evolved world, mains, the processor held to half its clock): 6.2 and 6.3 s a step with the default until now, 9.7 s with the new one, so **about 55 % longer**. Another run of the new one took 14.4 s; why is not known. Peak memory 3.59 GiB, 3.25 before. A snapshot is 268 MB larger at 4096². The parts of this were accepted step by step (S53 to S56); this is their sum.

**6. An open question of S56 closed:** part 1 takes the river's width where the stored floor is narrower. That changes 1 cell of 1176, 1 of 863 and none of 478 on seeds 1, 2 and 3, and no figure.

Dropped: `hard_k_factor = 0.4`, which hardly moves `ksn` (36.8 / 28.7 / 27.9 at S56's `k`, 200 m cells, 1 Myr); `k = 1.6e-5` with `k_sediment = 3.2e-5` (`ksn` 32.3 and 31.1 on seeds 2 and 3 at 100 m; its M4e check was not run, as slowing both is what hurts part 2). Not tried: creep and the landslide slopes, since hillsides may give way and AF2 searched them; `g` other than 1; other gravel scales, lake slopes and belts, which the user chose or which come from publications.

## Steps
1. **`configs/default.toml`:** the values above. Its comments say today what 0 means and that rules are off; they are to say what the defaults are and that 0 switches a rule off, that `k`, `k_sediment` and the soft rate were set in S57 (`docs/studies/s57-values.md`), and that the soft rate lies inside the fitted range. Claude writes these comments.
2. **`tests/test_config.cpp`,** "config: the shipped default.toml loads": the new values.
3. **`tools/python/study_valleys.py`:**
   - Part 2 as decided. `measure_world` keeps for every one of `TIMES_KYR` the straight share of the river cells on low ground that are not in the class `lake >= 0.5 m` (`NOT_DRAWN`, `straight_on`). `check_rows` takes each world's mean and judges each. A world whose times are all without river cells gives no verdict.
   - "Beside it" gets two rows: part 2 at 500 kyr alone, and with all river cells, as it was judged until S56. The row without any river cell under water stays.
   - `RULES` and `--rules` go, since the default now is what they made. The docstring says how to repeat an older study: with `--config` and the default of its time from git, edited as that study's text says.
4. **`tools/python/accuracy_cells.py` and `study_values.py`:**
   - A function `steady_cut(erosion, k_rock)` in `accuracy_cells.py`: `1 + g k_r / k_s` with `gravel_scale_m` above 0 and `g` above 0, else 1. `cut` is divided by it. So nothing changes for a config without gravel, and AF2's tables stay as they are. With gravel on it refuses a config where `g` and `g_sediment` differ, since the formula holds for one `g`.
   - `study_values.py` gets the stage `s57` (its `Values` set `k` and `k_sediment`; the other new values come from the config): the new values at 200, 100 and 50 m cells on seeds 1, 2 and 3 to 2 Myr; to 5 Myr at 200 m on the three seeds and at 100 m on seed 1; and at steps of 500 and 5000 yr at 200 and 100 m on seed 1 to 2 Myr. It is run with `--config configs/default.toml --out out/s57/values`. The docstring says so, and gives the new form of target (a).
5. **`tools/python/study_coast.py`:** its docstring says that it needs the default from before S57 as `--config`, since the program it compares with does not know the new rules.
6. **Texts in the app and `lmcli`:** `src/io/settings_help.cpp` where it speaks of the default erosion values or of a rule as off. Codex words them.
7. **The look** (below), then the study:
   `study_valleys.py --spread --out out/s57/study` and `study_values.py --stage s57`, both with `--jobs 2` and `--lmcli out/s57/scripts/lmcli-1core.sh`, which keeps each run on one core. The laptop stopped at the first trial, when two runs used all cores.
8. **Documents** (Codex): `docs/studies/s57-values.md`, new; the model cards `stream-power.md`, `sediment.md` and `valley-floors.md` (defaults, valid range, "off by default until S57"); `docs/conventions.md` (above); `README.md` (features now on by default, the study, limits, times and memory, roadmap); one sentence each in the studies of S53 to S56 on how to repeat them without `--rules`; `IMPLEMENTATION.md` (the check's table and the rules of M4e, S57's entry, the verification table); `PLAN.md` (decision log: the two changes to part 2, the order of the targets, the values; the check in §4).
9. **Pictures:** all eight in `docs/images/`, as its README says, from the new default at 500 kyr. First look that the world holds no tower.

## Numerics
- No rule changes, so stability and the ledger rest on S53 to S56. `k` stays below `k_sediment`, which the passes with a gravel cover need to be sure to settle.
- The steady steepness against the default until now, from the formula in 3 above: 1.4 / 1.5e-5 against 1 / 1.25e-5 in soft rock, 17 % steeper; in hard rock 1.2 / 0.75e-5 against 1 / 0.625e-5, the same.
- `check_step.py` needs nothing new.

## Tests
- `check_valleys.py` (in `ctest`), **part 2 is a mean over times:** made-up worlds whose shares differ over time, one whose mean passes and whose last moment misses, and the other way round. Broken by taking the last moment.
- The same script, **drawn lakes do not count and shallow water does:** a made-up map with straight river cells under 0.4 m and under 0.6 m of water. Broken by counting all, and by leaving out all water.
- The same script, **`steady_cut`:** 1.4 in soft rock and 1.2 in hard rock at the new values, 1 without gravel and 1 at `g = 0`. Broken by leaving out the rock's factor.
- `test_config.cpp`'s check of the shipped values fails until step 2 is done; that is seen once.
- Existing tests that must not change: all of `check_step.py`'s cases, the pinned hashes, the ledger tests. `test_parallel.cpp` steps a small map with the default's processes and asks for a full lake: it has 146 lake-steps that end full with the new values, 144 with the old.

## The look
After steps 1 to 6 and their tests, before the study: one page, `out/s57/look.html`, with the default map (seed 1, 500 kyr) before and after, 2D and 3D, at the same places and scale, and the key figures. The question: is this the new default? Then the user opens the new world in the app.

## Done when
1. `study_valleys.py --spread --out out/s57/study` prints "pass" for all four parts, with the figures of the last column of table 1. The three worlds equal the trial's in every field (`out/s57/check/k1.5-h0.5-d0.4-ks2.5-soft3/`), since program and values are the same.
2. `study_values.py --stage s57`: at steps of 1000 yr, targets (a), in its new form, and (d) are met at 200 and 100 m cells, and (b) at 200 m on each seed; what misses is only what may give way. Steps of 500 and 5000 yr and 50 m cells are reported beside them. A miss elsewhere goes to the user before the documents are written.
3. The rock ledger closes in every segment of every run.
4. `ctest` passes in the `debug`, `release` and `tsan` presets, and `landmotun --smoke` passes with the new default.
5. The user has looked and has chosen the set.
6. Three timings each of a 4096² step with the old and the new default, taken in turn on a quiet machine.

## Risks
- **50 m cells** were not tried with these values. AF2's smallest rivers already cut 8 to 13 % too little there. If (a) is missed only there, it is recorded as a known limit, as AF2's was.
- **Steps of 5000 yr** give narrower floors: 28.8 % in part 1 with S56's values, and probably less now. That is reported and not judged, since the check is at 1000 yr.
- **The margins are small** in places: part 1 on seed 2 (57.6 of 60) and part 2 on seed 2 (4.0 of 5). A later change to the simulation can tip them.
- **The laptop can stop under load.** Runs go on where they stopped; empty files under `out/s57/` are deleted first.
- **Users' configs:** a copy of the old default still works and keeps the old values.

## Out of scope
- Any change to a rule, a new key, or a search of creep, landslide slopes, `g`, gravel scale or belt.
- Drawing floors and gravel in 3D (S58).
- Rivers that merge on plains; the bay of seed 3 that closes.
- Pinning runs to cores in the study scripts themselves: it made small runs faster and spares the laptop, and goes into `STATUS.md` Open questions.
- `study_coast.py`'s handling of a blank line in `[valley_floors]`.

## Execute notes
- **A test the plan did not name** (2026-12-24): "settings help ranges match parse_config" puts each key's limits into the default config. With gravel on, `k_sediment = 0` alone is refused, rightly. Its helper `probed()` now switches gravel off for that key, as it already changes both floor rates together. The help of `k_sediment` says so.
- `targets()` in `study_values.py` judges only the cell sizes that were run: the 5 Myr runs of seeds 2 and 3 have 200 m only.
- `tools/python/landform.py` said "`U / K`, 100 m, for the default config", which was out of date since AF2. It now gives 93 m, with the gravel cover counted.
- The user looked at the page and chose the set (2026-12-24).
