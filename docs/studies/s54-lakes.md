# S54: Lakes fill from their inlets

What changes when a river that enters a lake builds a sloping fan into it (FANS, `src/sim/lakes.hpp`; the fan itself is `src/sim/fan.hpp`) instead of the lake filling dead level. Run on 2026-12-23, release build, on the development machine. The worlds of [S53](s53-load.md), whose rivers carry the hillsides' rock, are the "S53" of every table here.

**With fans** means the study's `RULES`: S53's (`g = g_sediment = 1`, `k = 2.5e-5`, `k_sediment = 5e-5`) and `lake_topset_slope = 0.001`. S54 disabled both by default, preserving results.

## How to run it

S57 enabled the rules by default and removed `--rules`. Get the old config (all four off) with `git show 33a1ba7:configs/default.toml > out/s54.toml`. Apply the `RULES` above.

    cmake --build --preset release
    tools/.venv/bin/python -I tools/python/study_valleys.py --config out/s54.toml --out out/s54/repeat --spread

Part 2 pairs the old figure with the 200–500 kyr mean excluding water depths ≥ 0.5 m.

Worlds are 102.4 km wide, run for 500 kyr with a snapshot every 10 kyr (19 minutes, 37 GB). They are under `out/s54/` and not committed, nor are the scripts for the land, the ledger, the shallow cells and the times (`out/s54/final/`). At 50, 200, 350 and 500 kyr the three worlds of the check equal those of the plan's trial copy in every field.

## Finding

**Straight rivers on dried lakes: 1.7 % on average, against 9.7 % with S53 and at most 5 % asked (part 3 of M4e's check). The straight dams are gone.** Straight rivers on all low ground (part 2) meet the 5 % on seeds 1 and 2. Seed 3 misses it with 5.6 %, which the user accepted with the plan.

At 500 kyr, 100 m cells, steps of 1000 yr, S53 → with fans:

| | asked | Seed 1 | Seed 2 | Seed 3 |
| --- | --- | --- | --- | --- |
| Straight on dried lakes, mean over times (part 3) | 5 % over all pairs | 10.9 → **1.8 %** | 6.1 → **0.7 %** | 16.0 → **1.9 %** |
| Straight on all low ground (part 2) | 5 % on each | 8.3 → **2.4 %** | 11.9 → **2.4 %** | 19.1 → **5.6 %** |
| ... without the river cells under water | | 2.5 % | 2.3 % | 3.1 % |
| Dams of 1 km or more, together | none | 10 → **0 km** | 68 → **0 km** | 161 → **0 km** |
| Ground under lakes | | 90 → 34 km² | 221 → 121 km² | 323 → 168 km² |
| ... of it 0.5 m deep or more | | 2 → 6 km² | 3 → 0 km² | 0 → 38 km² |
| Dry cells with water on both sides | | 825 → 468 | 2494 → 2435 | 2713 → 1510 |

- **Part 3** is counted over 12 pairs of world and time (15 with S53): only times with 50 km² or more of dried lake count.
- **Seed 3 at 500 kyr** has a strait near (43, 24) km that closed at about 460 kyr and is still filling. Rivers cross its water in straight lines, and that decides part 2 there. Of its 38 km² of deeper water the most is in long strips between the fans, up to 4.3 m deep.
- **A dam** is a straight line of 1 km or more, along a row, a column or a diagonal, of dry cells with water on both sides (`water_measures`, `tools/python/landform_valleys.py`).
- **Small pools stay.** Fans slope away from their inlets and not towards the exit, so water stays in far corners and between fans. On seed 2 the count of dry cells between water hardly falls. The user accepted the pools on 2026-12-23.

## The check of M4e

| part | asked | Seed 1 | Seed 2 | Seed 3 |
| --- | --- | --- | --- | --- |
| 1. Floors of 100 m or more, rivers of 100 to 300 km² | 30 to 60 % | 2.1 → 2.4 | 0.8 → 1.5 | 1.4 → 1.9 |
| 2. Straight reaches on low ground | at most 5 % | 8.3 → 2.4 | 11.9 → 2.4 | 19.1 → 5.6 |
| 3. Straight reaches on dried lakes, mean over times | at most 5 % over all pairs | 10.9 → 1.8 | 6.1 → 0.7 | 16.0 → 1.9 |
| 4. Slope, room and gravel to braid | at least 15 % | 0.00 → 0.00 | 0.00 → 0.00 | 0.03 → 0.05 |

- **Part 3 passes; part 2 fails on seed 3 only.** S54 was not meant to move parts 1 and 4.
- **Rivers still run side by side, a little more than before:** 4.25 → 4.72, 3.88 → 4.20 and 3.53 → 3.54 crossings per 10 km of low ground. Real plains have 1.0 to 1.9.
- **Low ground that was never a lake** (S53's measure, level ground left out) stays under 5 %: 3.6 → 2.8, 2.8 → 2.5 and 3.2 → 3.2 %. On lakes, dried lakes and level ground it goes from 18.8 to 1.4, 29.9 to 2.3 and 53.0 to 12.9 %; the last is seed 3's strait.

## Other steps and cells

Seed 1, S53 → with fans, at 500 kyr or as the mean over times:

| | 500 yr | 1000 yr | 5000 yr | 50 m cells | 200 m cells |
| --- | --- | --- | --- | --- | --- |
| Dried lakes, mean over times (part 3) | 13.0 → 5.0 % | 10.9 → 1.8 % | 8.7 → 2.0 % | 8.4 → 0.1 % | 31.2 → **18.4 %** |
| All low ground (part 2) | 11.0 → 4.9 % | 8.3 → 2.4 % | 18.0 → **5.1 %** | 9.6 → 0.1 % | 25.3 → **20.2 %** |
| Never a lake, level ground left out | 5.2 → 5.0 % | 3.6 → 2.8 % | 1.7 → 1.1 % | 0.7 → 0.1 % | 20.4 → 20.1 % |
| Ground under lakes, with fans | 31 km² | 34 km² | 194 km² | 53 km² | 23 km² |

- **No dam of 1 km or more in any of them.**
- **It helps at every step and cell size, but the figures still depend on both.** At steps of 500 yr the share of straight rivers is about two to three times that at 1000 yr, on all three kinds of ground.
- **At 200 m cells the limit is far off.** A straight kilometre is five cells there, and the check holds at 100 m only.
- **At steps of 5000 yr 194 km² stay under water,** 92 of them 0.5 m deep or more.

## The land

At 500 kyr, S53 → with fans (reported and not tuned):

| | Seed 1 | Seed 2 | Seed 3 |
| --- | --- | --- | --- |
| Mean height, m | 237 → 240 | 221 → 222 | 220 → 222 |
| Highest point, m | 944 → 944 | 998 → 1000 | 1069 → 1095 |
| Mean sediment, m | 38.6 → 38.0 | 55.5 → 54.8 | 50.4 → 50.7 |
| `ksn` | 26.4 → 26.3 | 24.7 → 23.9 | 26.2 → 25.6 |
| `theta` | 0.59 → 0.62 | 0.57 → 0.61 | 0.56 → 0.60 |
| Slope of hillside cells, median | 0.238 → 0.238 | 0.259 → 0.259 | 0.243 → 0.242 |
| ... 95th percentile | 0.619 → 0.616 | 0.666 → 0.667 | 0.681 → 0.679 |

Hillslopes and river steepness hardly change.

## Stability and cost

- **Ledger:** it closes in all 350 segments of the seven worlds; the residual is at most 0.067 of the rounding limit. Passes: 9 a step at most.
- **Time at 4096²** (three steps from `out/speed2/worlds/n4096-200kyr.lmsnap`, S53's rules, lakes level and with fans in turn, four runs of each): the lakes' part of a step takes 0.21 to 0.28 s with fans and 0.01 to 0.03 s with level lakes, so about 0.2 s more. **The whole step was not measured well:** the laptop was in use, and every part of the step varied, also those that S54 did not touch. The fastest of the four runs took 6.5 s a step with fans and 6.1 s with level lakes; the slowest 10.1 and 10.7 s.
- **Memory at 4096²:** 3.39 GiB at the peak with fans, 3.35 GiB with level lakes.
- **Lakes a rounding error deep.** With fans a lake that got all it has room for can end a rounding short of full (LEVEL FILL), and such a cell counts as water and does not erode. On made-up lakes that creep alone over-fills, 63 of 2000 ended so. In 14 steps of each of the three worlds there were 0 to 2 such cells a step, against 0 to 214 with level lakes from the same start, and none lasted into a second step. A test holds that (`tests/test_lakes.cpp`).

## Not measured

- The time of a whole step at 4096² on a quiet machine.
- Seeds 2 and 3 at other steps and cell sizes; cells finer than 50 m; other values of `lake_topset_slope`; `n` other than 1 in whole worlds.
- **After 500 kyr** only seed 3 to 530, in the trial. A bay of the sea of about 900 km² closes off there with S53 too, and 30 to 47 % of the rivers on all low ground are then straight, with and without fans; 2.2 to 3.2 % without the river cells under water.
- How high the fans' inlets stand above their lakes, with the built program. In the trial it was 2.3, 2.8 and 10.4 m at most (450 to 500 kyr).
