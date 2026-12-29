# S64: Choosing the defaults

## How to run it

    cmake --build --preset release
    tools/.venv/bin/python -I tools/python/study_sea.py --spread --out out/s64/study --jobs 2
    tools/.venv/bin/python -I tools/python/study_values.py --stage s64 --config configs/default.toml --out out/s64/values --jobs 2
    docs/plans/s64-trial/long.sh out/s64/study/runs/n1024-s1 out/s64/long

`study_sea.py` writes 50 GB and downloads Marlborough Sounds elevation tiles. Four concurrent runs on four cloud cores took 22 minutes.
`study_values.py` needs 5.3 GB and tiles (`--dem`). `compare_real_land.py` downloads missing tiles.
`long.sh` needs the first study's seed 1 world to continue to 2 Myr.
To print the previous default run `git show 2fb7f93:configs/default.toml`.

## Finding

Sinking ground and a cycling sea keep the high sea near its first measured extent on the 102.4 km maps. The sea falls 120 m over 80,000 years, rises over 10,000 and stays high for 10,000.

| Setting | S57 | S64 |
|---|---|---|
| `sinking_share` | 0 | 0.5 |
| `fall_m` | 0 | 120 |
| `soft_rate_per_yr` | 3.0e-10 | 7.0e-10 |
| `hard_rate_per_yr` | 1.2e-10 | 2.8e-10 |
| `k_sediment` | 3.75e-5 | 4.2e-5 |

All other settings follow S57. Simulation rules stayed the same. Rivers cut about twice as fast while the sea falls, narrowing valley floors. The soft rate compensates at about twice the fastest measured valley fit (1.2e-10 to 3.4e-10). The hard rate fits that range.

Seeds 1 to 3 pass all of M4f. The user accepted S64 on 2026-12-29 after seeing before and after maps and the app.

## The check, seeds 1 to 3

1024² cells of 100 m, 1000 yr steps. M4e percentages below use time means for straight reaches. Only dried lakes pool eligible world/time pairs.

| M4f | Requirement per seed unless pooled | 1 | 2 | 3 |
|---|---|---|---|---|
| Sea at each high, 197 to 497 kyr, % of 97 kyr | 80 to 120 | 95.4 to 97.7 | 100.8 to 102.7 | 100.6 to 102.4 |
| M4e 1. Floors ≥100 m, rivers of 100 to 300 km² | 30 to 60 | 39.0 | 55.1 | 48.9 |
| 2. Straight reaches on low ground | ≤5 | 3.4 | 4.8 | 3.9 |
| 3. Straight reaches on dried lakes | ≤5 pooled | 2.5 | 4.3 | — |
| 4. Slope, room and gravel to braid | ≥15 | 16.64 | 21.20 | 16.74 |
| Largest ledger residual / limit | ≤1 | 0.036 | 0.012 | 0.010 |

Part 3 averaged 3.3 % over 12 pairs.

Since S64a, hollows inland don't sink (`docs/models/uplift.md`). With that rule seeds 1 to 3 still pass: part 1 is 31.4, 53.7 and 49.0 %, part 2 is 3.6, 4.9 and 4.5 %, part 4 is 16.7, 21.1 and 16.2 %, and part 3 is 3.2 % over 12 pairs. The other tables here were made without it.

| Sea, % of map | 1 | 2 | 3 | 200 m, seed 1 | 50 m, seed 1 | 500 yr, seed 1 | 5000 yr, seed 1 |
|---|---|---|---|---|---|---|---|
| High, 97 kyr | 43.2 | 48.5 | 54.4 | 43.3 | 43.1 | 43.4 | 42.8 |
| 197 kyr | 42.3 | 48.9 | 54.7 | 42.4 | 42.1 | 42.4 | 41.8 |
| 297 kyr | 41.8 | 49.4 | 55.0 | 42.0 | 41.6 | 41.9 | 41.6 |
| 397 kyr | 41.5 | 49.8 | 55.3 | 41.7 | 41.2 | 41.6 | 41.3 |
| 497 kyr | 41.2 | 49.8 | 55.7 | 41.5 | 40.8 | 41.3 | 41.0 |
| Low, 80 kyr | 22.0 | 31.9 | 38.4 | 21.7 | 22.2 | 21.9 | 22.1 |
| 180 kyr | 21.8 | 32.3 | 38.3 | 21.5 | 22.2 | 21.7 | 22.1 |
| 280 kyr | 21.4 | 32.7 | 38.3 | 20.9 | 22.1 | 21.5 | 22.2 |
| 380 kyr | 20.4 | 32.9 | 38.7 | 20.1 | 20.8 | 20.4 | 21.4 |
| 480 kyr | 19.7 | 32.5 | 39.0 | 19.8 | 20.3 | 19.9 | 21.0 |

With 5000 yr steps read highs 2 kyr earlier. At 480 kyr low sea exposes more sediment.

| Seed | Lowest m, 480 / 497 kyr | Land with >10 m sediment, % map, 480 / 497 kyr | Parts 1 / 2 (instant) / 4 at 480 kyr, % |
|---|---|---|---|
| 1 | -932 / -941 | 20.0 / 4.7 | 62.6 / 6.3 / 28.20 |
| 2 | -938 / -947 | 14.3 / 3.3 | 69.6 / 9.3 / 36.58 |
| 3 | -965 / -973 | 12.9 / 2.9 | 58.1 / 7.3 / 32.55 |

ctest runs the remaining M4f part 3 comparison. On 256² cells of 100 m after 40 and 150 kyr (sea -60 and -76.5 m), one step matched `check_step.py` bit for bit with floors, marshes, slides and both rocks.

## Four more seeds

The user requested these on 2026-12-28. None guided tuning. The sea lasted on all four.

| Seed and set | Sea relative to 97 kyr, % | 1, % | 2, % | 3, % (pairs) | 4, % | Largest initial hollow, % map |
|---|---|---|---|---|---|---|
| 4 S64 | 92 to 97 | 51.8 | 4.74 | 3.4 (1) | 16.6 | <1 |
| 5 S64 | 101 to 103 | 49.0 | 4.13 | 1.3 (5) | 21.2 | <1 |
| 6 S64 | 101 to 105 | 100 (30 cells) | 10.64 | 7.6 (7) | 17.3 | 8.0 |
| 7 S64 | 100 | 57.1 | 4.85 | 1.6 (4) | 11.9 | <1 |
| 6 alternative 5.0 / 3.4, 3.9 | 102 to 105 | 100 (42 cells) | 8.62 | 7.0 (7) | 21.8 | |
| 7 alternative | 100 | 41.9 | 5.27 | 4.0 (4) | 13.7 | |
| 6 previous | 29 to 80 | 59.7 | 5.14 | 7.4 (7) | 23.3 | |
| 7 previous | 28 to 77 | 54.2 | 3.12 | 3.9 (3) | 21.3 | |

Seed 6 starts with 841 km² inland below sea level down to -701 m. Rivers previously filled and drained it. Sinking depends on height alone (`sim/uplift.hpp`, `docs/models/uplift.md`). At 500 kyr lakes cover 280 km² up to 255 m deep. Part 1 samples too few cells (others 184 to 396).

| Straight river cells, % | Sinking low ground | Elsewhere |
|---|---|---|
| Seed 6 | 22.7 | 5.1 |
| Seed 2 | 0.5 | 5.5 |

Seed 7 lacks such a hollow. Both candidates miss part 4 there. S64 lowers it on every seed (S57 seeds 1–3, 21.4 / 25.3 / 19.1 %).

| Initial hollows >3 % of map, hollows.py, seeds 1–60, 256² | Count | Seeds |
|---|---|---|
| 102.4 km | 7 | 6, 8, 60, 52, 36, 42, 11 |
| 51.2 km | 4 | 52, 59, 26, 57 |

## Real land

AF2's targets at 51.2 km, 2 Myr, 1000 yr steps, seeds 1 / 2 / 3. The full default study matched the pre-default trial. S57 had fixed sea and no sinking.

| Measure | Targets 200 m, 100 m | S64 200 m | S64 100 m | S57 100 m |
|---|---|---|---|---|
| a. Cutting / steady rate, class furthest from 1 | within 10 % | 1.044 / 1.071 / 1.026 | 1.064 / 1.092 / 1.033 | 1.027 / 1.024 / 1.009 |
| b. River steepness ksn | 29.7–48.1, 32.4–45.0 | 40.7 / 41.0 / 42.2 | 39.6 / 40.4 / 41.3 | 38.7 / 32.6 / 32.5 |
| c. Median hillside slope | ≤0.303, ≤0.416 | 0.399 / 0.410 / 0.425 | 0.371 / 0.385 / 0.396 | 0.361 / 0.343 / 0.350 |
| d. Mean height, m | 251–1047, 251–1048 | 290 / 279 / 305 | 299 / 285 / 315 | 326 / 281 / 289 |
| d. Relief, m | 641–2739, 653–2771 | 926 / 886 / 885 | 973 / 921 / 938 | 1027 / 943 / 967 |

`study_values.py` samples whole cycles ≥200,000 years apart. Even second-half means represent the end of high sea. The time while the sea falls was not compared with real land.

All targets pass at 100 m. At 200 m only hillsides miss (32 / 35 / 40 %, S57 25 / 18 / 22 %). They give way first. No towers appeared. Export was 0.966 to 1.012 of uplift, putting seed 2 at 200 m outside the script's steady range of 0.97 to 1.03.

As in S57 the script counts 50 m for (a), flagging seed 2 (30–100 km² rivers, 1.120 against S57's 1.017). S64 reports the figure at 50 m without judging it, as its plan said beforehand, because there is no real land at that cell size.

Seed 1 (51.2 km, 2 Myr). Target (a) allows ±10 % for rivers ≤100 km².

5000 yr steps fit worse than S57's default.

Cells | Second-half mean cutting/steady (10–30/30–100/>100 km²) | Mean height vs 1000 yr
---|---|---
100 m|1.42/1.75/1.26|+6.3 %
S57 100 m|1.19/1.26/1.16|+1.3 %
200 m|—/1.17/1.33|+1.2 %

Both sizes miss (a) at 5000 yr and pass at 500 yr (mean height within 0.5 % of 1000 yr).

At 497 kyr simulated valleys are narrower and sea arms shorter. Each Marlborough grid had ≤0.72 % shear and zero missing ocean tiles. Minimum samples per cell were 48 / 12 / 2 at 512 / 1024 / 2048 cells.

| Coast | 200 m seed 1 | Sounds 200 m | 100 m seeds 1 / 2 / 3 | 500 / 5000 yr seed 1 | Sounds 100 m | 50 m seed 1 | Sounds 50 m |
|---|---|---|---|---|---|---|---|
| Sea % | 41.5 | 51.0 | 41.2 / 49.8 / 55.7 | 41.3 / 41.0 | 51.9 | 40.8 | 52.5 |
| Crook | 1.40 | 2.74 | 1.51 / 1.41 / 1.36 | 1.51 / 1.37 | 3.01 | 1.48 | 3.19 |
| Arms ≥5 km | 1 | 7 | 1 / 0 / 0 | 0 / 0 | 7 | 1 | 8 |
| Longest km | 5.0 | 43.7 | 6.6 / 1.7 / 1.5 | 3.0 / 1.6 | 43.3 | 7.3 | 43.1 |
| Coastal ponds ≤1 km² per 100 km coast | 7.4 | 4.3 | 12.4 / 12.6 / 9.2 | 10.6 / 42.4 | 11.0 | 22.0 | 42.0 |
| Of those ≥0.5 m deep | 1.4 | 3.3 | 1.8 / 2.0 / 3.5 | 0.2 / 32.2 | 10.0 | 3.6 | 39.5 |
| Islands ≤1 km² per 100 km coast | 6.1 | 1.6 | 14.1 / 12.7 / 8.7 | 15.9 / 10.6 | 2.3 | 23.9 | 4.2 |
| River cells from 10 km² with slope and room to braid, % | 1.1 | 27.9 | 0.6 / 0.6 / 0.5 | 0.6 / 1.5 | 26.6 | 1.1 | 26.7 |
| Crossings per 10 km low ground | 3.05 | 3.93 | 3.54 / 2.86 / 4.08 | 3.54 / 2.92 | 3.68 | 3.71 | 3.21 |
| Width 20 m above river, m (open %) | 400 (17) | 1200 (19) | 300 (16) / 200 (15) / 200 (14) | 300 (17) / 200 (19) | 1000 (17) | 200 (14) | 900 (18) |
| At 40 m | 600 (21) | 1400 (24) | 400 (20) / 400 (18) / 300 (17) | 400 (20) / 400 (24) | 1300 (22) | 300 (19) | 1250 (23) |
| At 80 m | 800 (31) | 1800 (37) | 700 (30) / 600 (26) / 600 (20) | 700 (29) / 700 (36) | 1600 (35) | 550 (27) | 1600 (34) |

## Other cells and steps

Reported only. Sea passes throughout (95 to 103 %).

| Seed 1 unless indicated | Part 1 % | Part 2 % | Part 3 % | Part 4 % |
|---|---|---|---|---|
| 100 m, 1000 yr | 39.0 | 3.4 | 2.5 | 16.6 |
| 50 m | 41.1 | 0.7 | 0.4 | 14.20 |
| 200 m seeds 1 / 2 / 3 | 57.4 / 64.9 / 58.2 | 18.0 / 22.1 / 24.9 | 18.1 / 20.9 / no pairs | 16.03 / 20.1 / 16.8 |
| 500 yr | 44.1 | 5.7 | 4.3 | 16.22 |
| 5000 yr | 42.3 | 3.3 | 1.6 | 13.26 |

S57 showed similar straight reaches (0.8 / 18.0 / 5.5 % at 50 m / 200 m / 500 yr). At 5000 yr floors hold up (S57 27.7 %) but ponds rise from 12 to 42 per 100 km coast.

## Two million years

Seed 1, 100 m. High sea stabilizes around 1200 kyr. Later readings retain 92 to 95 % of the 97 kyr extent.

| kyr | 97 | 497 | 997 | 1997 |
|---|---|---|---|---|
| Sea % | 43.2 | 41.2 | 40.3 | 40.0 |

Part 1 ranges from 28.5 to 51.2 %, part 4 from 16 to 24 %. Ledger residual reaches 0.002 of its limit. Unfed seabed sinks from -941 to -1598 m.

## How the set was found

The user fixed sinking and fall on 2026-12-25. Trials kept both. Rates below multiply 1e-10 and `k_sediment` multiplies 1e-5. Dashes mark unrun seeds.

| Soft / hard, sediment | Sea % relative to 97 kyr by seed | 1 % | 2 % | 3 % (pairs) | 4 % | Median qualifying sample floor widths soft and hard, m |
|---|---|---|---|---|---|---|
| 3.4 / 3.4, 4.2 | 95–98 / 101–103 / — | 25.9 / 42.3 / — | 3.15 / 4.69 / — | 2.3 (12) | 13.8 / 16.4 / — | 67 and 86 / 95 and 96 / — |
| 5.0 / 3.4, 3.9 | 95–98 / 101–102 / 101–102 | 30.8 / 55.3 / 38.3 | 3.47 / 4.89 / 4.95 | 3.4 (12) | 17.8 / 23.8 / 19.5 | 90 and 88 / 103 and 101 / 101 and 77 |
| 5.5 / 3.4, 4.0 | 95–98 / 101–102 / — | 31.5 / 60.6 / — | 3.51 / 4.54 / — | 2.6 (11) | 16.8 / 23.0 / — | 96 and 86 / 117 and 102 / — |
| 6.0 / 2.4, 3.75 | 94–98 / 101–102 / 100–102 | 24.5 / 46.1 / 43.6 | 3.87 / 5.15 / 4.18 | 3.8 (12) | 19.2 / 23.9 / 20.8 | 91 and 76 / 115 and 85 / 106 and 83 |
| **7.0 / 2.8, 4.2** | 95–98 / 101–103 / 101–102 | 39.0 / 55.1 / 48.9 | 3.44 / 4.77 / 3.87 | 3.3 (12) | 16.6 / 21.2 / 16.7 | 116 and 83 / 124 and 93 / 107 and 81 |
| 7.5 / 3.0, 4.1 | 95–98 / 101–103 / — | 44.2 / 59.4 / — | 3.49 / 5.74 / — | 3.7 (11) | 16.3 / 22.5 / — | 109 and 86 / 117 and 108 / — |
| 9.0 / 3.6, 3.75 | 95–98 / 101–102 / 100–102 | 49.1 / 75.1 / 67.0 | 3.82 / 6.50 / 4.34 | 4.2 (12) | 20.1 / 25.3 / 24.7 | 126 and 92 / 140 and 111 / 125 and 101 |
| 9.0 / 3.6, 4.5 | 96–98 / 101–103 / 101–103 | 50.6 / 74.5 / 63.1 | 3.58 / 4.36 / 4.75 | 2.7 (11) | 14.0 / 18.2 / 15.6 | 125 and 97 / 135 and 105 / 123 and 101 |

The passing 5.0 / 3.4 pair lost the intended floor difference between rocks. S64 keeps it. Even cycle-wide cutting roughly doubles.

| Rejected trial | Result |
|---|---|
| Published maximum for both rates | Seed 1 misses floors and braiding |
| Double S57 rates, then triple | Double misses floors on 1 and straightness on 2. Triple overshoots floors on 2 |
| Previous settings with floor_mean_yr 100 000 replacing 10 000 (mean100.patch), seeds 1 / 2 | Parts 1 and 4 respectively 8.0 / 7.4 % and 11.8 / 12.1 % |
| Delta roughness 5 replacing 3, seeds 2 / 3 | Part 2 still 4.76 / 3.45 %. Ponds per 100 km coast rise from 12.6 / 9.2 to 26.6 / 19.7 |

Tiny changes to `k` alter details without visibly changing rivers.

| Seed, k = 1.5e-5 then +0.1 / -0.1 / +0.2 % | 1 % | 2 % | 4 % |
|---|---|---|---|
| 1 | 39.0 / 36.6 / 34.8 / 31.3 | 3.44 / 3.81 / 3.19 / 3.66 | 16.6 / 15.3 / 15.9 / 16.1 |
| 2 | 55.1 / 56.5 / 55.7 / 54.0 | 4.77 / 4.83 / 4.52 / 5.37 | 21.2 / 21.0 / 20.6 / 21.7 |
| 3 | 48.9 / 53.6 / 50.5 / 56.6 | 3.87 / 5.09 / 4.71 / 4.71 | 16.7 / 16.6 / 17.0 / 17.1 |

Parts 1 and 4 pass all twelve, narrowly on seed 1. Part 2 passes seed 1 but misses twice in eight on the others. No candidate comfortably clears it. Differences of three points in part 1 or half a point in part 2 cannot distinguish sets. `study_sea.py` judges exact settings.

Straight reaches occur on exposed shelf. Sampling every 50 kyr catches four highs and three mid-falls.

| S64 sampling | Straight % |
|---|---|
| High sea, every 10 kyr | 1.8 to 3.6 |
| 50 to 80 kyr into cycle, sea down 75 to 120 m | 6.3 to 7.6 |
| All 31 readings, seeds 1 / 2 / 3 | 4.10 / 5.21 / 4.52 |

## The default map

Seed 1 starts without a hollow. A new map has 34 % sea. One run each, 512² cells of 100 m (51.2 km).

| High sea, % map, kyr | 97 | 197 | 297 | 397 | 497 | 697 | 997 |
|---|---|---|---|---|---|---|---|
| Before | 20.4 | 12.7 | 8.2 | 5.0 | 3.2 | 0.2 | 0.2 |
| S64 | 27.5 | 24.9 | 23.6 | 22.3 | 21.3 | 20.4 | 19.7 |

Sea still shrinks. At 497 kyr it retains 77 % of its 97 kyr area, below the 80 % required at 102.4 km only.

## Time and memory

We alternated S64 and the S57 default in the same program on a laptop on mains (eight threads, 4700 MHz limit). Other programs used about one core, so individual steps vary by up to a fifth. S57 and S62 timings at 2350 MHz aren’t directly comparable.

| 4096² cells, medians of three runs each | S64 | S57 default |
|---|---|---|
| Create 51.2 km map | 3.2 s | 3.5 s |
| Create 10 km map | 2.5 s | 3.2 s |
| One 1000 yr step at 60 kyr, 100 m cells | 4.6 s | 3.6 s |
| Erosion within step | 1.65 s | 1.12 s |
| `lmcli run` peak | 3.62 GiB | 3.57 GiB |

For cells of 25 m or less, smoothing the ground under the sinking in blocks at creation costs almost nothing.

Each default used its own young world at 60 kyr, a costly point with sea level down to -90 m. S64 steps took 28 % longer by median and 18 % longer by minimum (4.1 vs 3.5 s).

At 1024² cells of 100 m we alternated 10 kyr pieces over 200 kyr, one run each. Both averaged 0.200 s per 1000 yr step in the first cycle. In the second, S64 averaged 0.196 s against 0.214 s, 8 % shorter.

## What remains unknown

Why do 5000 yr steps fit worse now? One untested guess is that sea rise and high stand each last 10,000 years, just two steps each.

Seed 2's cutting excess at 50 m remains unexplained. So does the larger slowdown at 4096² than at 1024². Measurements omit later steps beyond 60 kyr at 4096² and app memory.
