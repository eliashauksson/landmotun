# S56: Valley floors

What changes when every river of 1 km² and more keeps the width of its valley floor and the ground comes down to the river where that floor is wider than a cell (VALLEY FLOORS, `src/sim/floors.hpp`, after Turowski et al. 2024 and 2025; [model card](../models/valley-floors.md)). Run on 2026-12-24, release build, on the development machine. The worlds of [S55](s55-gravel.md) are the "S55" of every table here.

**With floors** means the study's `RULES`: [S55's](s55-gravel.md), and `[valley_floors]` with `soft_rate_per_yr = 3.4e-10`, `hard_rate_per_yr = 1.2e-10` and `belt_depths = 321`. S56's default left both rates at 0 and results unchanged.

## How to run it

S57 enabled the rules by default and removed `--rules`. Get the old config (all four off) with `git show 33a1ba7:configs/default.toml > out/s56.toml`. Apply the `RULES` above.

    cmake --build --preset release
    tools/.venv/bin/python -I tools/python/study_valleys.py --config out/s56.toml --out out/s56/repeat --spread

Part 2 pairs the old figure with the 200–500 kyr mean excluding water depths ≥ 0.5 m.

Worlds are 102.4 km wide, run for 500 kyr with a snapshot every 10 kyr (24 minutes, 47 GB). They are under `out/s56/` and not committed, nor are the scripts for the land, the ledger, the times and the lakes below (`out/s56/final/`, `out/s56/scripts/`). The worlds were made before `/simplify` and the reviews; the final program gives the last 10 kyr of three of them as the same files. Since S57, the script can no longer reuse the worlds saved under `out/s56/study`, so the command above recreates them under `out/s56/repeat`.

## Finding

**Rivers now have valley floors as wide as real ones: 45 to 58 % of the river cells of 100 to 300 km² have a floor of 100 m or more, where 30 to 60 % is asked, wide in soft rock and narrow in hard. With them 23 to 30 % of the rivers have the slope, the room and the gravel to braid.** So parts 1 and 4 of M4e's check are met on each seed, for the first time. Part 3 is met over all seeds. Part 2 is met on seeds 1 and 2 and missed on seed 3, as in S55 and for the same reason: a large bay closes off, and rivers cross its shallow water in straight lines.

## The check of M4e

At 500 kyr, 100 m cells, steps of 1000 yr, S55 → with floors:

| part | asked | Seed 1 | Seed 2 | Seed 3 |
| --- | --- | --- | --- | --- |
| 1. Floors of 100 m or more, rivers of 100 to 300 km² | 30 to 60 % | 2.8 → **51.9** | 2.0 → **57.7** | 2.2 → **45.0** |
| ... in soft / hard rock | | 83 / 33 | 72 / 21 | 61 / 22 |
| ... read from the ground | | 2.8 → 18.9 | 2.0 → 16.1 | 2.2 → 17.7 |
| 2. Straight reaches on low ground | at most 5 % | 3.9 → 4.3 | 3.3 → 3.6 | 22.2 → **22.0** |
| ... without the river cells under water | | 4.2 → 4.4 | 3.8 → 3.6 | 4.6 → 5.0 |
| 3. Straight reaches on dried lakes, mean over times | at most 5 % over all pairs | 3.9 → 4.2 | 6.4 → 3.2 | 5.4 → 7.5 |
| 4. Slope, room and gravel to braid | at least 15 % | 0.36 → **26.4** | 0.36 → **30.0** | 0.49 → **23.4** |
| ... with the room read from the ground | | 0.36 → 1.0 | 0.36 → 1.1 | 0.49 → 1.2 |

- **From this step on parts 1 and 4 count the stored width** (decided at S52). S55 stored none, so its figures are the ground's.
- **The ground shows less than the stored width does,** because a floor narrower than about two cells covers no cell beside its river. With 50 m cells the ground shows 49 % in part 1.
- **Part 3** is 4.6 % over 17 pairs of seed and time (S55: 4.9 % over 14). It stays close to its limit, and chance moves a seed by several points.
- **Rivers side by side:** 4.8 → 5.1, 4.5 → 4.0 and 3.0 → 3.2 crossings per 10 km of low ground. Real plains have 1.0 to 1.9.
- **The gravel is as deep as before:** a median of 0.35, 0.42 and 0.40 m over the braiding line.
- **No straight dam** of 1 km or more in any world.

## How wide the floors are

Median stored width of the river cells in a valley, by drainage area:

| | 10 to 30 km² | 30 to 100 km² | 100 to 300 km² | from 300 km² |
| --- | --- | --- | --- | --- |
| Seed 1, soft rock | 25 m | 60 m | 138 m | 566 m |
| Seed 1, hard rock | 16 m | 35 m | 87 m | 249 m |
| Seed 2, soft rock | 23 m | 56 m | 120 m | 354 m |
| Seed 2, hard rock | 14 m | 36 m | 80 m | none |
| Seed 3, soft rock | 22 m | 51 m | 121 m | none |
| Seed 3, hard rock | 16 m | 38 m | 85 m | none |

- **On low ground** 34, 24 and 23 % of the dry land is some river's floor. Rivers of 1 to 10 km² have a median of 14 to 16 m there, so small rivers on plains keep narrow floors.
- **The floors are too even.** Along 5 km of a river the 90th percentile of the ground's floor is 1.2 to 1.3 times the 10th (S55: 1.1); the law has little of what makes real floors open and close. At 50 m cells it is 4.3 (S55: 1.2), probably because a floor about two cells wide shows in one place and not in the next.

## Other steps and cells

Seed 1, at 500 kyr or as the mean over times:

| | 500 yr | 1000 yr | 5000 yr | 50 m cells | 200 m cells |
| --- | --- | --- | --- | --- | --- |
| Part 1 | 48.1 % | 51.9 % | **28.8 %** | 55.3 % | 57.7 % |
| Median width, 100 to 300 km², soft / hard | 138 / 83 m | 138 / 87 m | 105 / 69 m | 158 / 82 m | 146 / 85 m |
| Part 2, S55 → with floors | 6.1 → 6.4 % | 3.9 → 4.3 % | 5.6 → 4.1 % | 1.1 → 1.6 % | 21.8 → 22.1 % |
| Part 3, S55 → with floors | 6.8 → 6.6 % | 3.9 → 4.2 % | 1.5 → 2.1 % | 0.3 → 0.7 % | 24.7 → 25.5 % |
| Part 4 | 25.7 % | 26.4 % | 16.9 % | 22.5 % | 29.1 % |

- **The width hardly depends on the cell size,** which was the main doubt before the step: the trials on saved worlds lost a quarter of it between 200 and 50 m cells.
- **Steps of 5000 yr give floors narrower by about a quarter,** and part 1 is then just missed. Their world is another one without floors too.

## The land

At 500 kyr, S55 → with floors (reported and not tuned):

| | Seed 1 | Seed 2 | Seed 3 |
| --- | --- | --- | --- |
| Mean height, m | 233 → 230 | 218 → 216 | 179 → 179 |
| Highest point, m | 970 → 970 | 1010 → 1010 | 1141 → 1141 |
| Mean sediment, m | 40.5 → 39.9 | 58.5 → 57.7 | 65.4 → 67.4 |
| Ground under lakes, km² | 50 → 60 | 136 → 138 | 874 → 697 |
| `ksn` | 25.5 → 25.8 | 23.9 → 23.8 | 23.2 → 21.9 |
| `theta` | 0.61 → 0.62 | 0.60 → 0.60 | 0.54 → 0.63 |
| Slope of hillside cells, median | 0.247 → 0.252 | 0.265 → 0.267 | 0.256 → 0.256 |
| ... 95th percentile | 0.625 → 0.636 | 0.666 → 0.671 | 0.685 → 0.689 |

Hillslopes change by at most 2 %. The cells under a floor count as hillsides in the last two rows, since the measure tells the two apart by drainage area; they are about 1 % of the map.

## Stability and cost

- **Ledger:** it closes in all 350 segments of the seven worlds; the residual is at most 0.055 of the rounding limit. Passes: 12 a step at most (S55: 9).
- **Long steps:** steps of 20 000 yr on `check-64` run and close their ledger (a `ctest` case).
- **Time at 4096²** (two steps from a trial world that had run 48 kyr with floors, M4e's rules; medians of three runs of each, on mains, the processor held to half its clock): a step takes 9.68 s with floors and 8.62 s without, so **12 % longer**. The floors themselves take 0.30 s, and the erosion 4.04 instead of 3.37 s, since it needs 10 passes and not 8. The trial measured 12 to 18 %, which the user accepted with the plan; M4e allows a tenth without asking.
- **Memory at 4096²:** 3.59 GiB at the peak with floors, and 3.53 GiB with the rates at 0 on the same world, which holds the two fields already. A world without them peaks at 3.34 GiB (S55). The two fields make a snapshot 268 MB larger.
- **The belt's limit.** With both rates at their limit of 1e-6, the floors of a 1024² map take 0.1 s a step at a belt of 1000 depths and 1.4 s at 5000. At 10 000 depths, 20 steps were not done after 100 s. So the settings end at 5000, ten times the theory's 500.
- **Lakes that spill onto a hillside.** A covered cell may drain into a small lake whose water leaves over hillside cells, and what the lake has no room for crosses them without settling. In 16 snapshots (seeds 1, 2 and 3, and seed 1 at 50 m cells) that holds for 0 to 34 covered cells, at most 0.3 % of them (4 of 1300, at 50 kyr) and 0.06 % at 500 kyr, over 1 to 4 hillside cells. No rock is lost.

## Not measured

- Why part 2 and part 3 are a little higher on some seeds with floors than without.
- Seeds 2 and 3 at other steps and cell sizes; cells finer than 50 m; `n` other than 1 in whole worlds; other rates or belts than those above, but for the plan's trial.
- After 500 kyr.
- The app's memory and pictures a second at 4096² with floors, and the time with the processor at its full clock.
