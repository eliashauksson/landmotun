# S55: Gravel on the river bed

What changes when a river that cuts down keeps a thin cover of gravel and cuts the rock under it (THE GRAVEL COVER, `src/sim/gravel.hpp`, after SPACE, Shobe et al. 2017), instead of cutting rock only once all sediment is gone. Run on 2026-12-24, release build, on the development machine. The worlds of [S54](s54-lakes.md) are the "S54" of every table here.

**With gravel** means the study's `RULES`: S54's (`g = g_sediment = 1`, `lake_topset_slope = 0.001`), `gravel_scale_m = 1`, and `k = 1.875e-5` and `k_sediment = 3.75e-5`, three quarters of S54's, which keeps the steepness of rivers in soft rock. S55's default of 0 left results unchanged.

## How to run it

S57 enabled the rules by default and removed `--rules`. Get the old config (all four off) with `git show 33a1ba7:configs/default.toml > out/s55.toml`. Apply the `RULES` above.

    cmake --build --preset release
    tools/.venv/bin/python -I tools/python/study_valleys.py --config out/s55.toml --out out/s55/repeat --spread

Part 2 pairs the old figure with the 200–500 kyr mean excluding water depths ≥ 0.5 m.

Worlds are 102.4 km wide, run for 500 kyr with a snapshot every 10 kyr (21 minutes, 37 GB). They are under `out/s55/` and not committed, nor are the scripts for the land, the ledger and the times (`out/s55/final/`, `out/s55/scripts/`). At 50, 200, 350 and 500 kyr all seven worlds equal those of the plan's trial copy in every field.

## Finding

**Rivers now run on gravel: a median of 0.35, 0.42 and 0.39 m under the rivers that are steep enough to braid, where S54 had none. The price is more straight rivers.** On dried lakes they are at the limit of 5 % (part 3 of M4e's check: 4.94 %, S54 1.7 %). On all low ground (part 2) seeds 1 and 2 stay under 5 %, and seed 3 is far over it, because a large bay of its sea closes off about 100 kyr sooner than without gravel and rivers cross the lake that it leaves in straight lines. The user accepted both figures with the plan, which did not say how much sooner the bay closes.

At 500 kyr, 100 m cells, steps of 1000 yr. River cells from 10 km² of drainage area over the braiding line:

| | asked | Seed 1 | Seed 2 | Seed 3 |
| --- | --- | --- | --- | --- |
| Gravel, median, S54 → with gravel | 0.3 m, each | 0.00 → **0.35 m** | 0.00 → **0.42 m** | 0.00 → **0.39 m** |
| ... 10th to 90th percentile | | 0.18 to 0.60 m | 0.21 to 0.62 m | 0.20 to 0.69 m |
| ... cells with 0.3 m or more | | 60 % | 76 % | 70 % |
| On soft rock, median | 0.41 m if steady | 0.48 m | 0.48 m | 0.51 m |
| ... cells with 0.3 m or more | | 96 % | 98 % | 95 % |
| On hard rock, median | 0.22 m if steady | 0.25 m | 0.27 m | 0.29 m |
| ... cells with 0.3 m or more | | 30 % | 34 % | 46 % |

- **Hard rock stays under 0.3 m in most places.** That follows from `H*` = 1 m, the value of the published tests; no measured one was found. With 1.5 m (seed 1, in the trial only) the medians are 0.70 m on soft and 0.38 m on hard rock. The user chose 1 m.
- **A little deeper than the steady depth** `H* ln(1 + g k / k_sediment)`, probably since many of these rivers carry more rock than a steady one (not checked).

## The check of M4e

S54 → with gravel:

| part | asked | Seed 1 | Seed 2 | Seed 3 |
| --- | --- | --- | --- | --- |
| 1. Floors of 100 m or more, rivers of 100 to 300 km² | 30 to 60 % | 2.4 → 2.8 | 1.5 → 2.0 | 1.9 → 2.2 |
| 2. Straight reaches on low ground | at most 5 % | 2.4 → 3.9 | 2.4 → 3.3 | 5.6 → **22.2** |
| ... without the river cells under water | | 2.5 → 4.2 | 2.3 → 3.8 | 3.1 → 4.6 |
| 3. Straight reaches on dried lakes, mean over times | at most 5 % over all pairs | 1.8 → 3.9 | 0.7 → 6.4 | 1.9 → 5.4 |
| 4. Slope, room and gravel to braid | at least 15 % | 0.00 → 0.36 | 0.00 → 0.36 | 0.05 → 0.49 |

- **Part 4 now lacks only the room,** which S56's floors bring. With the floors of S56's trial (pair A) laid over these worlds, 26.3, 29.1 and 24.2 % of the river cells have the slope, the room and the gravel (15 % asked). That is worked out from the finished worlds; the floors did not act on them.
- **Part 3 is at its limit and not safely met:** 4.94 % over 14 pairs of seed and time (12 with S54). Chance moves a seed by several points: with an earlier form of the solve, whose worlds differ by less than 1e-6 m after a few steps, seeds 2 and 3 gave 2.1 and 4.2 % instead of 6.4 and 5.4 %.
- **Part 2, seed 3: two arms of the sea close off about 100 kyr sooner.** A strait near (43, 24) km closes at about 350 kyr (460 with S54), and the bay near (72, 46) km at about 410 kyr (505 with S54's rules, in its trial). The bay leaves a lake of 1150 km², its bed down to 724 m below the sea, of which 670 km² are left at 500 kyr. Rivers cross such water in straight lines, so on lakes and dried lakes 36 to 67 % are straight from 350 kyr on; without the river cells under water part 2 is 4.6 %. The rivers bring more rock (the land carries more sediment, below), but why the arms close that much sooner was not looked into.
- **Straight rivers rise on all kinds of low ground,** also where there never was a lake: 2.8 → 4.2, 2.5 → 3.4 and 3.2 → 5.0 %. It comes with the cover and not with the lower `k`: with gravel and S54's `k`, seed 1 has 3.8 % in part 2 and 2.9 % in part 3. What in the cover does it is not known.
- **Rivers side by side:** 4.72 → 4.81, 4.20 → 4.48 and 3.54 → 3.01 crossings per 10 km of low ground. Real plains have 1.0 to 1.9.
- **No straight dam** of 1 km or more in any world.

## Other steps and cells

Seed 1, S54 → with gravel, at 500 kyr or as the mean over times:

| | 500 yr | 1000 yr | 5000 yr | 50 m cells | 200 m cells |
| --- | --- | --- | --- | --- | --- |
| Gravel over the line, median | 0.35 m | 0.35 m | 0.37 m | 0.34 m | 0.36 m |
| ... soft / hard rock | 0.48 / 0.26 m | 0.48 / 0.25 m | 0.51 / 0.27 m | 0.49 / 0.25 m | 0.48 / 0.26 m |
| Part 2 | 4.9 → 6.1 % | 2.4 → 3.9 % | 5.1 → 5.6 % | 0.1 → 1.1 % | 20.2 → 21.8 % |
| Part 3 | 5.0 → 6.8 % | 1.8 → 3.9 % | 2.0 → 1.5 % | 0.1 → 0.3 % | 18.4 → 24.7 % |

- **The gravel's depth hardly depends on the step or the cell.** At steps of 5000 yr a tenth of the cells lies under 2.3 m or more, against 0.6 m at 1000 yr.
- **The share of straight rivers depends on both, as before.** At 200 m cells the limit is far off, with and without gravel.

## The land

At 500 kyr, S54 → with gravel (reported and not tuned):

| | Seed 1 | Seed 2 | Seed 3 |
| --- | --- | --- | --- |
| Mean height, m | 240 → 233 | 222 → 218 | 222 → 179 |
| ... without ground below the sea's level | | | 222 → 209 |
| Highest point, m | 944 → 970 | 1000 → 1010 | 1095 → 1141 |
| Mean sediment, m | 38.0 → 40.5 | 54.8 → 58.5 | 50.7 → 65.4 |
| Ground under lakes, km² | 34 → 50 | 121 → 136 | 168 → 874 |
| `ksn` | 26.3 → 25.5 | 23.9 → 23.9 | 25.6 → 23.2 |
| `theta` | 0.62 → 0.61 | 0.61 → 0.60 | 0.60 → 0.54 |
| Slope of hillside cells, median | 0.238 → 0.247 | 0.259 → 0.265 | 0.242 → 0.256 |
| ... 95th percentile | 0.616 → 0.625 | 0.667 → 0.666 | 0.679 → 0.685 |

Hillslopes change by at most 6 %. Seed 3's lower land is mostly the bed of the closed bay, which counts as land once it is a lake.

## Stability and cost

- **Ledger:** it closes in all 350 segments of the seven worlds; the residual is at most 0.082 of the rounding limit. Passes: 9 a step at most.
- **Long steps:** from seed 1 of S54, steps of 5000, 10 000, 20 000 and 100 000 yr all run (100 kyr each), with at most 9 passes a step. On small maps with rock layers of 0.5 m, 17 of 18 hard cases with gravel run (`n` 0.5, 1 and 2, `g` 1 and 4, steps of 1000 to 20 000 yr). The one that is refused has sediment five times harder than the rock and steps of 20 000 yr; the passes are only sure to settle while `k` is at most `k_sediment`.
- **The solve:** no cell failed to settle in any of these worlds. Its method was made safer after the worlds of the trial were run (it only bisects after 20 iterations, `docs/plans/s55-plan.md`, Execute notes); the worlds came out the same in every field.
- **Time at 4096²** (two steps from `out/speed2/worlds/n4096-200kyr.lmsnap` with M4e's `g`, `k` and fans; medians of three runs of each in turn, on mains, the processor held to half its clock): a step takes 8.05 s with gravel and 7.00 s without, so **15 % longer**. The erosion's part goes from 2.14 to 3.29 s. The trial measured 19 and 17 %. With gravel off the program is as fast as before S55 (7.20 s with `main`'s; single runs vary by 0.5 s).
- **Memory at 4096²:** 3.34 GiB at the peak, with and without gravel.

## Not measured

- Why there are more straight rivers with the cover.
- Seeds 2 and 3 at other steps and cell sizes; cells finer than 50 m; `n` other than 1 in whole worlds; other values of `g` with gravel; `H*` other than 1 m but for the one world at 1.5 m.
- After 500 kyr.
- The time at 4096² with the processor at its full clock, with the final program.
