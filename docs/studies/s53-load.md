# S53: rivers carry the hillsides' rock

What changes when the rock that creep and landslides bring to a river is part of the load the river can lay down (THE LOAD, `src/sim/channels.hpp`). Run on 2026-12-22 and 2026-12-23, release build, on the development machine. The measures are those of [S52](s52-valleys.md), whose worlds are the "without" of every table here.

**With** the load means the study's `RULES`: `g = g_sediment = 1`, `k = 2.5e-5` and `k_sediment = 5e-5`, doubling both erodibilities to preserve steady river steepness at `n = 1`. **Without** uses S52's default (`g = 0`). The comparison includes all these changes and cannot isolate the effect of hillside rock on deposition.

## How to run it

S57 enabled the rules by default and removed `--rules`. Get the old config (all four off) with `git show 33a1ba7:configs/default.toml > out/s53.toml`. Apply the `RULES` above.

    cmake --build --preset release
    tools/.venv/bin/python -I tools/python/study_valleys.py --config out/s53.toml --out out/s53/repeat --spread

Part 2 pairs the old figure with the 200–500 kyr mean excluding water depths ≥ 0.5 m.

Worlds are 102.4 km wide, run for 500 kyr with a snapshot every 10 kyr. They were under `out/s53/`, not committed, and were deleted on 2026-12-24, after S54's replaced them. Not committed either are the scripts for heights, lakes and times (`out/s53/scripts/`: `m4b.py`, `ribs.py`, `time4096b.py`). The three worlds of the check were made by the plan's trial copy of the program. The built program, run again over the last 10 kyr, gives the same worlds in every field.

## Finding

**On low ground that was never a lake, the load meets S53's limit of 5 % on all three seeds.** Seeds 2 and 3 improve, seed 1 does not. On level lake beds it makes things worse: rivers build straight dams there.

Share of the river cells on dead straight reaches, at 500 kyr, 100 m cells, steps of 1000 yr, without → with:

| | Seed 1 | Seed 2 | Seed 3 |
| --- | --- | --- | --- |
| **Never a lake, level ground left out (S53's measure)** | 3.5 → **3.6 %** | 8.0 → **2.8 %** | 6.1 → **3.2 %** |
| ... the highest at any 50 kyr from 200 | 8.5 → 3.6 % | 8.0 → 3.3 % | 6.3 → 3.2 % |
| Lakes, dried lakes and level ground | 28.9 → 18.8 % | 30.3 → 29.9 % | 46.4 → 53.0 % |

Level ground is a river cell whose link falls by 1e-6 m or less. It is counted with the lakes, since it was lake between two snapshots. Rivers without the load may also cut some level ground, so the first row can make today look better than it is.

## The check of M4e

| part | asked | Seed 1 | Seed 2 | Seed 3 |
| --- | --- | --- | --- | --- |
| 1. Floors of 100 m or more, rivers of 100 to 300 km² | 30 to 60 % | 1.8 → 2.1 | 1.9 → 0.8 | 2.0 → 1.4 |
| 2. Straight reaches on low ground | at most 5 % | 10.8 → 8.3 | 13.5 → 11.9 | 15.7 → 19.1 |
| 3. Straight reaches on dried lakes, mean over times | at most 5 % over all pairs | 15.2 → 10.9 | 10.1 → 6.1 | 54.8 → 16.0 |
| 4. Slope, room and gravel to braid | at least 15 % | 0.03 → 0.00 | 0.00 → 0.00 | 0.00 → 0.03 |

- **All four parts still fail.** S53 was not meant to move parts 1 and 4. Part 2 is judged after S54 (the user, 2026-12-22), as most of what is left lies on lakes and dried lakes.
- **Part 3** goes from 17.4 % over 11 pairs of world and time to 9.7 % over 15.
- **More rivers run side by side:** 3.47 → 4.25, 3.33 → 3.88 and 3.03 → 3.53 crossings per 10 km of low ground. Real plains have 1.0 to 1.9.

## Other steps and cells

Seed 1 at 500 kyr, without → with:

| | 500 yr | 1000 yr | 5000 yr | 50 m cells | 200 m cells |
| --- | --- | --- | --- | --- | --- |
| Never a lake, level ground left out | 3.3 → **5.2 %** | 3.5 → 3.6 % | 9.9 → 1.7 % | 8.6 → 0.7 % | 16.7 → **20.4 %** |
| Lakes, dried lakes and level ground | 21.0 → 26.4 % | 28.9 → 18.8 % | 23.3 → 21.4 % | 9.7 → 22.9 % | 47.6 → 38.6 % |
| All low ground (part 2) | 8.7 → 11.0 % | 10.8 → 8.3 % | 21.6 → 18.0 % | 8.9 → 9.6 % | 25.1 → 25.3 % |
| Dried lakes, mean over times (part 3) | 14.5 → 13.0 % | 15.2 → 10.9 % | 10.1 → 8.7 % | 13.7 → 8.4 % | 40.9 → 31.2 % |

- **At steps of 500 yr the share is just over 5 %, and higher than without the load.** It grows through the run: 3.7, 5.0 and 5.2 % at 400, 450 and 500 kyr. The plan's trial, whose first form read the rock after uplift, gave 4.2 %. One seed was run, so whether the step length or chance decides this is not known.
- **It depends less on the step than before,** 1.7 to 5.2 % against 3.3 to 9.9 %, but it is not independent of it.
- **It helps most at 50 m cells and not at all at 200 m,** where it is higher at every time from 200 kyr. A reach of 1 km is 5 cells there, and the check holds at 100 m only.

## Dams on level ground

A river lays its rock on its own cells only, one cell wide, and on the level bed of a filled lake it runs dead straight. So it builds a straight dam there. At 500 kyr, without → with:

| | Seed 1 | Seed 2 | Seed 3 |
| --- | --- | --- | --- |
| Ground under lakes, km² | 22 → 90 | 107 → 221 | 27 → 323 |
| Median depth of the lakes, m | 0.009 → 0.008 | 0.046 → 0.009 | 0.012 → 0.189 |
| Dry cells with water on both sides | 190 → 825 | 504 → 2494 | 121 → 2713 |
| ... their height above the water, 90th percentile, m | 0.95 → 0.24 | 0.38 → 0.28 | 0.31 → 0.45 |

Some of the dams are over 10 km long. The 2D and 3D views draw no lake shallower than 0.5 m, so most of this water is not seen in the app. The tables of the plan's trial did not show the fault; pictures of the finished worlds did. The user accepted it for S53 and left it to S54 (2026-12-22).

## The land

At 500 kyr, without → with (S36's and M4b's measures, reported and not tuned):

| | Seed 1 | Seed 2 | Seed 3 |
| --- | --- | --- | --- |
| Mean height, m | 246 → 237 | 225 → 221 | 227 → 220 |
| Highest point, m | 1035 → 944 | 1151 → 998 | 1215 → 1069 |
| Mean sediment, m | 36.8 → 38.6 | 53.5 → 55.5 | 48.5 → 50.4 |
| `ksn` | 26.0 → 26.4 | 22.9 → 24.7 | 23.4 → 26.2 |
| `theta` | 0.96 → 0.59 | 1.02 → 0.57 | 1.14 → 0.56 |
| Slope of hillside cells, median | 0.240 → 0.238 | 0.261 → 0.259 | 0.246 → 0.243 |
| ... 95th percentile | 0.667 → 0.619 | 0.722 → 0.666 | 0.758 → 0.681 |

The land is 2 to 4 % lower and its highest points 9 to 13 %; sediment is 4 to 5 % thicker. S57 sets `k` anew.

## Stability and cost

- **Ledger:** it closes in all 350 segments of the seven worlds; the residual is at most 0.075 of the rounding limit.
- **Passes:** 5.6 to 7.5 a step on average by world, 11 at most, of 100 allowed.
- **Time at 4096²:** five steps from an evolved world (`out/speed2/worlds/n4096-200kyr.lmsnap`), two runs of each in turn, on mains, seconds a step:

  | | Run 1 | Run 2 | Mean | Peak memory |
  | --- | --- | --- | --- | --- |
  | `main`, default | 5.15 | 5.63 | 5.39 | 3.16 GiB |
  | S53, default | 5.16 | 5.83 | 5.50 | 3.16 GiB |
  | S53, with the load | 6.03 | 6.15 | 6.09 | 3.41 GiB |

  The load makes a step about 11 % longer (17 % in the first round, 5 % in the second), all of it in the river law's passes (0.88 → 2.18 s). The same program varied by 9 to 13 % between the rounds, and short file commands ran beside them, so this is rough. The trial gave 17 % on battery. The default takes the same time as on `main`, within that scatter.

## Not measured

- Seeds 2 and 3 at other steps and cell sizes; anything past 500 kyr; cells finer than 50 m.
- `n` other than 1 in whole worlds. Tests hold the steady slope at `n = 1` and 2.
- `g = 1` with the old order and `k` doubled, which would show what the hillsides' rock alone does.
