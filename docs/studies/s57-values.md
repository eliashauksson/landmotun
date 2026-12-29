# S57: Choosing the defaults

## How to run it

    cmake --build --preset release
    mkdir -p out/s57 && git show 2fb7f93:configs/default.toml > out/s57/default.toml
    tools/.venv/bin/python -I tools/python/study_valleys.py --spread --config out/s57/default.toml --out out/s57/study --jobs 2
    tools/.venv/bin/python -I tools/python/study_values.py --stage s57 --config out/s57/default.toml --out out/s57/values --jobs 2

The second line fetches the default from before S64, which changed it (`s64-values.md`).

Calibration needs tiles (`--dem`, default `out/s36/dem`, downloaded by `compare_real_land.py`). Development machine, 2026-12-24 and 25. Valleys took 34 minutes (45 GB), values 1 h 25 min (5.3 GB). Both ran two jobs, one core each via `--lmcli`. Neither wrapper nor `out/` is committed.

## Finding

**All four M4e checks pass.** The user chose S57 from before/after maps on 2026-12-24. M4e had priority over river steepness and mean height, which outranked 200 m hillsides. Only 200 m hillsides miss AF2 targets at 2 Myr with 1000 yr steps.

On the default map (seed 1, 512², 100 m), at 500 kyr `ksn` rose from 33.4 to 35.1 and mean height from 296 to 299 m. Floors reach 430 m. Sea coverage rose from 19.8 to 20.1 % at 100 kyr and from 2.9 to 3.1 % at 500 kyr, remaining 0.2 % at 600 kyr (edges only). No towers appeared.

## The check of M4e

1024², 102.4 km, 100 m cells, 1000 yr steps to 500 kyr. Seed order is 1/2/3. Parts 1 and 4 use final floors, at least the river’s width.

| River cells (%) | Target | Old default (S52) | S57 |
|---|---|---|---|
| 1. Floor ≥100 m in valleys draining 100–300 km² | 30–60 each | 1.8/1.9/2.0 (ground) | 48.8/57.6/46.7 (stored) |
| 2. Straight on low ground | ≤5 each | 10.8/13.5/15.7 (500 kyr, all depths) | 3.2/4.0/3.7 |
| 3. Straight on dried lakes | ≤5 pooled | 17.4 (11 pairs) | 3.6/2.6/2.4, pooled 3.1 (13 pairs) |
| 4. Slope, room and gravel to braid | ≥15 each | 0.03/0/0 | 21.4/25.3/19.1 |

Parts 2–4 start at 10 km². Part 4 requires slope above the braiding line, four water widths and ≥0.3 m gravel. Straight reaches extend ≥1 km. Average shares every 50 kyr from 200 to 500 kyr, per seed for part 2 (skip times without eligible rivers), across seed/time pairs with ≥50 km² of dried beds for part 3. Part 2 excludes depths ≥0.5 m where lakes hide the river. Shallower water counts. Seed 3’s bay closes late. At 500 kyr alone the shares are 3.7/3.7/5.0 %, or 3.7/3.8/35.1 % counting all depths as through S56. Changes could tip parts 1 and 2 on seed 2.

Rivers still fail to merge. Lowland crossings per 10 km were 4.28/4.17/3.32 (S56 5.1/4.0/3.2, real plains 1.0–1.9). No lake dam reached 1 km. Floors remain too uniform along rivers. Over 5 km the median ratio of 90th to 10th percentile width was 1.2 on every seed.

| At 500 kyr | Soft rock | Hard rock | Both |
|---|---|---|---|
| Median gravel above braiding line (m) | 0.38/0.39/0.40 | 0.20/0.21/0.23 | 0.28/0.33/0.31 |
| Median stored floor, 100–300 km² (m) | 136/119/128 | 86/74/84 | — |
| Floors ≥100 m there (%) | 79/70/67 | 31/25/20 | — |

## Real land and balance

[AF2 targets](af2-values.md), 51.2 km, 2 Myr, 1000 yr steps. With gravel, steady rivers recut deposits. For THE GRAVEL COVER, using THE STEADY STATE (`src/sim/gravel.hpp`), divide `K A^m S / U` by `1 + g k_r / k_s` for local rock and sediment erodibilities. Divisors are 1.4 (soft), 1.2 (hard), or 1 without gravel or at zero deposition. `steady_cut` in `tools/python/accuracy_cells.py` requires equal deposition coefficients with gravel. Target (a) checks second-half means by drainage class (0.1–100 km², ≥20 cells) and mean height changes per cell halving (1.2–3.7 %, limit 9 %).

| Measure | Target at 200 then 100 m | 200 m | 100 m | 50 m (no real comparison) |
|---|---|---|---|---|
| a. Class furthest from 1 | within 10 % | 1.036/1.030/0.980 | 1.027/1.024/1.009 | 0.966/1.017/0.965 |
| b. ksn | 29.7–48.1, 32.4–45.0 | 39.3/33.6/32.7 | 38.7/32.6/32.5 | 39.0/33.2/31.7 |
| c. Hillslope median | ≤0.303, ≤0.416 | **0.380/0.358/0.369** | 0.361/0.343/0.350 | 0.371/0.347/0.356 |
| d. Mean height (m) | 251–1047, 251–1048 | 316/272/282 | 326/281/289 | 328/289/292 |
| d. Relief (m) | 641–2739, 653–2771 | 1007/931/964 | 1027/943/967 | 987/957/991 |

At 200 m hillsides still miss, by 25/18/22 %. At 1 Myr, 100 m `ksn` was 39.4/31.9/30.7 (formerly 35.4/29.0/27.2), still low on seeds 2 and 3. At 50 m the 0.1–0.3 km² class now gives 1.006/0.999/0.965 at 2 Myr (formerly 0.87–0.92 at 5 Myr).

At 5 Myr and 200 m, (a) furthest was 1.039/0.964/0.970, `ksn` 39.7/36.4/32.5, mean height 303/300/288 m and (c) missed by 26/28/23 %. Seed 1, 100 m, gave (a) 1.037, `ksn` 39.5, mean 310 m.

Export/uplift reached 0.99–1.02 in every 2 Myr run. Every segment balanced. No towers appeared. Seed 1 slides cut 8, 57 and 294 × 10⁹ m³ over 2 Myr at 200, 100 and 50 m respectively (0, 2 and 9 % of hillside delivery).

## Other cells and steps

Seed 1, varying one setting. M4e judges only 100 m, 1000 yr. At 200 m a kilometre spans five cells.

| Part (%) | 100 m, 1000 yr | 50 m | 200 m | 500 yr | 5000 yr |
|---|---|---|---|---|---|
| 1 | 48.8 | 55.2 | 57.5 | 46.9 | 27.7 |
| 2 | 3.2 | 0.8 | 18.0 | 5.5 | 2.8 |
| 3 | 3.6 | 0.3 | 20.7 | 9.1 | 1.1 |
| 4 | 21.4 | 18.4 | 23.3 | 21.4 | 14.95 |
| 1 from ground | 15.6 | 47.9 | unreadable | 16.1 | 12.0 |

At 100 m and 1000 yr, ground shares were 15.6/17.1/19.2 %.

At 2 Myr (seed 1, 200/100 m), 500 yr steps kept mean heights within 0.4 % and met (a), (b), (d). At 5000 yr heights changed −0.4 % and +1.3 % respectively. At 100 m incision reached 1.19/1.26/1.16 times steady rates (10–30/30–100/>100 km²). The first two miss (a). AF2 reached 1.21 at 30–100 km² (5 Myr).

## How the set was found

[Trials](../plans/s57-plan.md) under M4e conditions. Pre-S57 (`33a1ba7`) used `k=1.25e-5`, `k_sediment=2.5e-5` and all four rules off. Unchanged `channel_area_m2=50000`, `D=0.4`, `hard_k_factor=0.5`, slides 0.6/0.8/1.5, `kept_share=0.5`, `roughness=3`. Erodibilities in 10⁻⁵/yr, soft rate in 10⁻¹⁰/yr, shares in %.

| `k` / `k_sediment` / soft rate | 1 | 2 | 2 final | 3 (pairs) | 4 | Median gravel above line (m) |
|---|---|---|---|---|---|---|
| S56 1.875/3.75/3.4 | 51.9/57.7/45.0 | 4.2/3.2/5.1 | 4.3/3.6/4.7 | 4.6 (17) | 26.4/30.0/23.4 | 0.35/0.42/0.40 |
| 1.5/3.0/3.4 | 48.8/63.6/42.9 | 5.4/4.0/4.7 | 6.4/4.3/9.3 | 5.5 (17) | 30.3/33.2/27.9 | 0.35/0.41/0.38 |
| 1.5/3.75/3.4 | 48.7/62.6/50.9 | 3.4/3.7/3.7 | 4.7/4.4/6.0 | 3.4 (16) | 22.4/26.8/20.1 | 0.28/0.33/0.31 |
| S57 1.5/3.75/3.0 | 48.8/57.6/46.7 | 3.2/4.0/3.7 | 3.7/3.7/5.0 | 3.1 (13) | 21.4/25.3/19.1 | 0.28/0.33/0.31 |

Slower rock erosion steepened hills without changing sediment plains. Slowing sediment erosion too straightened lowland rivers. Slower soft-rock widening brought seed 2 below 60 %.

At 1 Myr `hard_k_factor` 0.4 barely moved `ksn` (36.8/28.7/27.9 at S56’s `k`, 200 m). At 100 m, 1.6/3.2 gave 32.3/31.1 on seeds 2/3. We skipped its M4e check because slowing both hurt part 2. Hillsides could give way, so we kept AF2’s creep and slide settings. We held both `g` at 1 and retained the chosen or published gravel scale (1 m), lake slope (0.001), belt (321 depths) and hard rate (1.2e-10/yr).

## Time and memory

We ran three pairs on mains with the processor at half its clock speed, alternating the old and new defaults. Each run took two steps from S56’s evolved world of 4096² cells of 100 m.

| Seconds per step | Pair 1 | Pair 2 | Pair 3 |
|---|---:|---:|---:|
| All stages, old default | 6.45 | 6.39 | 7.22 |
| All stages, new default | 9.64 | 10.63 | 10.27 |
| Erosion alone, old default | 0.83 | 0.90 | 1.01 |
| Erosion alone, new default | 4.03 | 4.37 | 4.35 |

The median time for a full step rose from 6.45 s to 10.27 s, about 59 % longer (42 to 66 % across pairs). We excluded the six slower, uneven battery runs (6.4 to 8.7 s per step with the old default, 9.8 to 15.0 s with the new).

Peak memory was 3.25 GiB in every mains run with the old default and 3.59 GiB in every one with the new. Floors add 16 bytes/cell to worlds and snapshots after stepping (268 MB here), none at generation.

## What remains unknown

One trial run with the new default before the plan took 14.4 s per step. The cause remains unknown, and none of the six runs on mains took that long.

S57 skipped 25 m cells and 250 and 2000 yr steps.
