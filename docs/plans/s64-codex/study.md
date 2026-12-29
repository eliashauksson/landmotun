# Task: write docs/studies/s64-values.md

A new file. Reader: someone who knows the project and wants to know why the default values are what they are, and how to repeat it. Model for form and length: docs/studies/s57-values.md. At most 1,400 words without tables. Use only the facts below. Write "the user" for whoever decided.

## Sections, in this order
1. How to run it  2. Finding  3. The check, seeds 1 to 3  4. Four more seeds  5. Real land  6. Other cells and steps  7. Two million years  8. How the set was found  9. The default map  10. Time and memory  11. What remains unknown

## Facts for "How to run it"
    cmake --build --preset release
    tools/.venv/bin/python -I tools/python/study_sea.py --spread --out out/s64/study --jobs 2
    tools/.venv/bin/python -I tools/python/study_values.py --stage s64 --config configs/default.toml --out out/s64/values --jobs 2
    docs/plans/s64-trial/long.sh out/s64/study/runs/n1024-s1 out/s64/long
- The first makes 50 GB and downloads elevation tiles of the Marlborough Sounds. It took 22 minutes in the cloud with four runs side by side on four cores. The second needs 5.3 GB and tiles (`--dem`, downloaded by `compare_real_land.py` if missing). The third continues seed 1 to 2 Myr and needs the first one's world.
- The default before this step: `git show 2fb7f93:configs/default.toml`.

## Facts for "Finding"
- New default: ground sinks (`sinking_share` 0 to 0.5) and the sea falls by 120 m in 80,000 years, rises in 10,000 and stays high for 10,000 (`fall_m` 0 to 120). `soft_rate_per_yr` 3.0e-10 to 7.0e-10, `hard_rate_per_yr` 1.2e-10 to 2.8e-10, `k_sediment` 3.75e-5 to 4.2e-5. All else as in S57. No rule of the simulation changed.
- All parts of M4f's check pass on seeds 1 to 3. The user accepted the new default on 2026-12-29 after seeing before and after maps and the app.
- The soft rate is twice the fastest fit to a measured valley (1.2e-10 to 3.4e-10); the hard rate lies inside the fits. Reason: rivers cut about twice as fast while the sea falls, and a floor narrows with that.

## Facts for "Real land" beyond the table
- `study_values.py` reads its snapshots 200 000 years apart or more, whole cycles of the sea. So all figures at 2 Myr, the means over the second half too, are of the end of a high sea. Rivers cut about twice as fast while the sea falls; that moment was not compared with real land.
- `study_values.py` counts 50 m cells for target (a), as in S57, so its table calls (a) missed on seed 2. For S64 the figure at 50 m is reported and not judged, as the plan said beforehand: there is no real land at that cell size.

## Facts for "The default map" (512 x 512 cells of 100 m, 51.2 km, seed 1; one run each; the check is defined at 102.4 km, not here)
Sea in % of the map at high sea:
| kyr | 97 | 197 | 297 | 397 | 497 | 697 | 997 |
|---|---|---|---|---|---|---|---|
| Before | 20.4 | 12.7 | 8.2 | 5.0 | 3.2 | 0.2 | 0.2 |
| New | 27.5 | 24.9 | 23.6 | 22.3 | 21.3 | 20.4 | 19.7 |
So here the sea still shrinks: at 497 kyr it has 77 % of its size at 97 kyr, under the 80 % that the check asks for at 102.4 km. A new map starts with 34 %.

## Facts for "Time and memory"
Laptop, 8 threads, on mains, nothing else running, clock limit 4700 MHz (the timings of S57 and S62 ran at 2350 MHz, so don't compare seconds with theirs).
- A new map with 4096 x 4096 cells, twice each: on 51.2 km 10.7 and 10.8 s, before 3.0 and 3.1; on 10 km 63.2 and 63.7 s, before 3.0 and 3.0. The smoothing under the sinking costs more the smaller the cells. It is paid once, when a map is made.
- A step of 1000 yr at 4096 x 4096 cells of 100 m, each default from its own world of 60 kyr, two steps a run, three pairs in turn: 5.12 s against 3.50 on average, 46 % longer. The runs of one default differ by at most 0.09 s. Nearly all of it is erosion, 2.66 s against 1.21. S62 had measured 12 %, right after a drop of the sea in one and the same world.
- That moment is a costly one: the sea has fallen for 60 kyr and stands at -90 m, in a young world. Over 200 kyr at 1024 x 1024 cells of 100 m (one run each, in turn, pieces of 10 kyr) a step of the new default is 3 to 10 % longer up to 40 kyr, 13 to 17 % longer from 40 to 80 kyr, and shorter from 80 kyr on, but for one piece that is 2 % longer. Mean of the first cycle: 6 % longer (0.201 s against 0.189); of the second: 12 % shorter (0.194 against 0.220).
- `lmcli run` peaks at 3.54 GiB for such a step at 4096 x 4096, before 3.51 (one run each): no real change. The app's memory was not measured.
- Not measured: a step at 4096 x 4096 later than 60 kyr. Why the difference is larger there than at 1024 x 1024 isn't known.

## The study's tables, from study_sea.py (use the check, the sea at each high and low sea, and the coast beside Marlborough)
### The check

| part | asked | n1024-s1 | n1024-s2 | n1024-s3 | result |
| --- | --- | --- | --- | --- | --- |
| 1. The sea at 197 to 497 kyr, % of that at 97 kyr | 80 to 120, each | 95.4 to 97.7 | 100.8 to 102.7 | 100.6 to 102.4 | pass |
| 2. M4e's part 1. Floors of 100 m or more, rivers of 100 to 300 km2, % | 30 to 60, each | 39.0 | 55.1 | 48.9 | pass |
| 2. M4e's part 2. Straight reaches on low ground, mean over times, % | at most 5, each | 3.4 | 4.8 | 3.9 | pass |
| 2. M4e's part 3. Straight reaches on dried lakes, mean over times, % | at most 5, mean of all pairs | 2.5 | 4.3 | - | pass: 3.3 % over 12 pairs |
| 2. M4e's part 4. Slope, room and gravel to braid, % | at least 15, each | 16.64 | 21.20 | 16.74 | pass |
| 3. The ledger's largest residual, share of its limit | at most 1, each | 0.036 | 0.012 | 0.010 | pass |

That check_step.py matches, the rest of part 3, is run by ctest.

### Beside Marlborough Sounds, at 497 kyr

| measure | n1024-s1 | n1024-s2 | n1024-s3 | Marlborough Sounds |
| --- | --- | --- | --- | --- |
| sea, % | 41.2 | 49.8 | 55.7 | 51.9 |
| crook | 1.51 | 1.41 | 1.36 | 3.01 |
| arms of the sea of 5 km or longer | 1 | 0 | 0 | 7 |
| longest arm, km | 6.6 | 1.7 | 1.5 | 43.3 |
| ponds of at most 1 km2 near the sea for every 100 km of coast | 12.4 | 12.6 | 9.2 | 11.0 |
| those with 0.5 m of water or more | 1.8 | 2.0 | 3.5 | 10.0 |
| islands of at most 1 km2 for every 100 km of coast | 14.1 | 12.7 | 8.7 | 2.3 |
| river cells from 10 km2 with slope and room to braid on the ground, % | 0.6 | 0.6 | 0.5 | 26.6 |
| crossings per 10 km of low ground | 3.54 | 2.86 | 4.08 | 3.68 |
| valley width 20 m above the river, m (open, %) | 300 (16) | 200 (15) | 200 (14) | 1000 (17) |
| valley width 40 m above the river, m (open, %) | 400 (20) | 400 (18) | 300 (17) | 1300 (22) |
| valley width 80 m above the river, m (open, %) | 700 (30) | 600 (26) | 600 (20) | 1600 (35) |

How it was made:

- marlborough, 512 cells: at least 48 samples a cell; shear up to 0.72 %; no tile (ocean): none
- marlborough, 1024 cells: at least 12 samples a cell; shear up to 0.72 %; no tile (ocean): none
- marlborough, 2048 cells: at least 2 samples a cell; shear up to 0.72 %; no tile (ocean): none

### Also reported

| measure | n1024-s1 | n1024-s2 | n1024-s3 |
| --- | --- | --- | --- |
| sea at 97 kyr (high sea), % | 43.2 | 48.5 | 54.4 |
| sea at 197 kyr (high sea), % | 42.3 | 48.9 | 54.7 |
| sea at 297 kyr (high sea), % | 41.8 | 49.4 | 55.0 |
| sea at 397 kyr (high sea), % | 41.5 | 49.8 | 55.3 |
| sea at 497 kyr (high sea), % | 41.2 | 49.8 | 55.7 |
| sea at 80 kyr (low sea), % | 22.0 | 31.9 | 38.4 |
| sea at 180 kyr (low sea), % | 21.8 | 32.3 | 38.3 |
| sea at 280 kyr (low sea), % | 21.4 | 32.7 | 38.3 |
| sea at 380 kyr (low sea), % | 20.4 | 32.9 | 38.7 |
| sea at 480 kyr (low sea), % | 19.7 | 32.5 | 39.0 |
| lowest ground, m, at 480 kyr | -932 | -938 | -965 |
| land with more than 10 m of sediment, % of the map, at 480 kyr | 20.0 | 14.3 | 12.9 |
| lowest ground, m, at 497 kyr | -941 | -947 | -973 |
| land with more than 10 m of sediment, % of the map, at 497 kyr | 4.7 | 3.3 | 2.9 |
| M4e's part 1 at 480 kyr, floors of 100 m or more, % | 62.6 | 69.6 | 58.1 |
| M4e's part 2 at 480 kyr, straight reaches at that time alone, % | 6.3 | 9.3 | 7.3 |
| M4e's part 4 at 480 kyr, slope, room and gravel to braid, % | 28.20 | 36.58 | 32.55 |

### Other cell sizes and steps

With steps of 5000 yr high sea is read 2 kyr earlier.

| part | asked | n512-s1 | n2048-s1 | n1024-s1-dt500 | n1024-s1-dt5000 |
| --- | --- | --- | --- | --- | --- |
| 1. The sea at 197 to 497 kyr, % of that at 97 kyr | 80 to 120, each | 95.9 to 97.9 | 94.8 to 97.9 | 95.2 to 97.8 | 95.9 to 97.6 |
| 2. M4e's part 1. Floors of 100 m or more, rivers of 100 to 300 km2, % | 30 to 60, each | 57.4 | 41.1 | 44.1 | 42.3 |
| 2. M4e's part 2. Straight reaches on low ground, mean over times, % | at most 5, each | 18.0 | 0.7 | 5.7 | 3.3 |
| 2. M4e's part 3. Straight reaches on dried lakes, mean over times, % | at most 5, mean of all pairs | 18.1 | 0.4 | 4.3 | 1.6 |
| 2. M4e's part 4. Slope, room and gravel to braid, % | at least 15, each | 16.03 | 14.20 | 16.22 | 13.26 |
| 3. The ledger's largest residual, share of its limit | at most 1, each | 0.025 | 0.023 | 0.017 | 0.057 |

| measure | n512-s1 | n2048-s1 | n1024-s1-dt500 | n1024-s1-dt5000 |
| --- | --- | --- | --- | --- |
| sea at 97 kyr (high sea), % | 43.3 | 43.1 | 43.4 | 42.8 |
| sea at 197 kyr (high sea), % | 42.4 | 42.1 | 42.4 | 41.8 |
| sea at 297 kyr (high sea), % | 42.0 | 41.6 | 41.9 | 41.6 |
| sea at 397 kyr (high sea), % | 41.7 | 41.2 | 41.6 | 41.3 |
| sea at 497 kyr (high sea), % | 41.5 | 40.8 | 41.3 | 41.0 |
| sea at 80 kyr (low sea), % | 21.7 | 22.2 | 21.9 | 22.1 |
| sea at 180 kyr (low sea), % | 21.5 | 22.2 | 21.7 | 22.1 |
| sea at 280 kyr (low sea), % | 20.9 | 22.1 | 21.5 | 22.2 |
| sea at 380 kyr (low sea), % | 20.1 | 20.8 | 20.4 | 21.4 |
| sea at 480 kyr (low sea), % | 19.8 | 20.3 | 19.9 | 21.0 |
| lowest ground, m, at 480 kyr | -926 | -940 | -1049 | -951 |
| land with more than 10 m of sediment, % of the map, at 480 kyr | 20.4 | 19.0 | 19.9 | 18.4 |
| lowest ground, m, at 497 kyr | -934 | -948 | -1057 | -959 |
| land with more than 10 m of sediment, % of the map, at 497 kyr | 4.9 | 4.9 | 4.7 | 4.9 |
| M4e's part 1 at 480 kyr, floors of 100 m or more, % | 73.2 | 59.7 | 68.2 | 52.7 |
| M4e's part 2 at 480 kyr, straight reaches at that time alone, % | 22.8 | 1.8 | 8.5 | 3.8 |
| M4e's part 4 at 480 kyr, slope, room and gravel to braid, % | 27.68 | 23.60 | 28.28 | 22.09 |

### Beside Marlborough Sounds, 200 m cells

| measure | n512-s1 | Marlborough Sounds |
| --- | --- | --- |
| sea, % | 41.5 | 51.0 |
| crook | 1.40 | 2.74 |
| arms of the sea of 5 km or longer | 1 | 7 |
| longest arm, km | 5.0 | 43.7 |
| ponds of at most 1 km2 near the sea for every 100 km of coast | 7.4 | 4.3 |
| those with 0.5 m of water or more | 1.4 | 3.3 |
| islands of at most 1 km2 for every 100 km of coast | 6.1 | 1.6 |
| river cells from 10 km2 with slope and room to braid on the ground, % | 1.1 | 27.9 |
| crossings per 10 km of low ground | 3.05 | 3.93 |
| valley width 20 m above the river, m (open, %) | 400 (17) | 1200 (19) |
| valley width 40 m above the river, m (open, %) | 600 (21) | 1400 (24) |
| valley width 80 m above the river, m (open, %) | 800 (31) | 1800 (37) |

### Beside Marlborough Sounds, 100 m cells

| measure | n1024-s1 | n1024-s2 | n1024-s3 | n1024-s1-dt500 | n1024-s1-dt5000 | Marlborough Sounds |
| --- | --- | --- | --- | --- | --- | --- |
| sea, % | 41.2 | 49.8 | 55.7 | 41.3 | 41.0 | 51.9 |
| crook | 1.51 | 1.41 | 1.36 | 1.51 | 1.37 | 3.01 |
| arms of the sea of 5 km or longer | 1 | 0 | 0 | 0 | 0 | 7 |
| longest arm, km | 6.6 | 1.7 | 1.5 | 3.0 | 1.6 | 43.3 |
| ponds of at most 1 km2 near the sea for every 100 km of coast | 12.4 | 12.6 | 9.2 | 10.6 | 42.4 | 11.0 |
| those with 0.5 m of water or more | 1.8 | 2.0 | 3.5 | 0.2 | 32.2 | 10.0 |
| islands of at most 1 km2 for every 100 km of coast | 14.1 | 12.7 | 8.7 | 15.9 | 10.6 | 2.3 |
| river cells from 10 km2 with slope and room to braid on the ground, % | 0.6 | 0.6 | 0.5 | 0.6 | 1.5 | 26.6 |
| crossings per 10 km of low ground | 3.54 | 2.86 | 4.08 | 3.54 | 2.92 | 3.68 |
| valley width 20 m above the river, m (open, %) | 300 (16) | 200 (15) | 200 (14) | 300 (17) | 200 (19) | 1000 (17) |
| valley width 40 m above the river, m (open, %) | 400 (20) | 400 (18) | 300 (17) | 400 (20) | 400 (24) | 1300 (22) |
| valley width 80 m above the river, m (open, %) | 700 (30) | 600 (26) | 600 (20) | 700 (29) | 700 (36) | 1600 (35) |

### Beside Marlborough Sounds, 50 m cells

| measure | n2048-s1 | Marlborough Sounds |
| --- | --- | --- |
| sea, % | 40.8 | 52.5 |
| crook | 1.48 | 3.19 |
| arms of the sea of 5 km or longer | 1 | 8 |
| longest arm, km | 7.3 | 43.1 |
| ponds of at most 1 km2 near the sea for every 100 km of coast | 22.0 | 42.0 |
| those with 0.5 m of water or more | 3.6 | 39.5 |
| islands of at most 1 km2 for every 100 km of coast | 23.9 | 4.2 |
| river cells from 10 km2 with slope and room to braid on the ground, % | 1.1 | 26.7 |
| crossings per 10 km of low ground | 3.71 | 3.21 |
| valley width 20 m above the river, m (open, %) | 200 (14) | 900 (18) |
| valley width 40 m above the river, m (open, %) | 300 (19) | 1250 (23) |
| valley width 80 m above the river, m (open, %) | 550 (27) | 1600 (34) |

## What was tried (from the plan; trials 1 to 10; the study above gave the same figures)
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

## Alternatives dropped

- **Floors twice as fast, `k_sediment` as today** (the draft's start): seed 1 misses part 1, seed 2 part 2.
- **Floors three times as fast:** 75 % on seed 2 in part 1.
- **5.0e-10 and 3.4e-10:** passes, but floors no longer differ between the rocks (Goal). 5.5e-10 and 3.4e-10 is too much on seed 2 (60.6 %).
- **`k_sediment` 4.5e-5:** seed 1 falls to 14.0 % in part 4.
- **A longer mean of the cutting rate** (`floor_mean_yr`), rougher deltas: above.
- **A smaller fall of the sea or slower sinking:** the user's choices of 2026-12-25, not searched.

