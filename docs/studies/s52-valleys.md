# S52: valley floors, straight rivers and room to braid, today

The baseline of M4e (`IMPLEMENTATION.md`): the four parts of its check on the program as it is before the milestone changes it, and what is reported beside them. Run on 2026-12-22, release build, on the development machine. The simulation did not change in this step. The measures are defined in `tools/python/landform_valleys.py` (floors, room, gravel, unevenness) and `tools/python/landform.py` (rivers on low ground); the worlds and the parts in the docstring of `tools/python/study_valleys.py`.

## How to run it

S57 enabled the rules by default and removed `--rules`. Get the old config (all four off) with `git show 33a1ba7:configs/default.toml > out/s52.toml`.

    cmake --build --preset release
    tools/.venv/bin/python -I tools/python/study_valleys.py --config out/s52.toml --out out/s52/repeat    # the check
    tools/.venv/bin/python -I tools/python/study_valleys.py --config out/s52.toml --out out/s52/repeat --spread --real    # all tables below

Part 2 pairs the old figure with the 200–500 kyr mean excluding water depths ≥ 0.5 m.

Each 102.4 km world runs for 500 kyr with snapshots every 10 kyr in `out/s52/repeat/runs/` (originally `out/s52/runs/`). Storage totalled 39 GB, including 4.3 GB per 1024² world and 17 GB for the 2048² world. Delete the folder after simulation changes to avoid reusing finished segments. `--real` downloads elevation tiles to `out/s52/repeat/dem/`. With everything there, measuring takes a minute. It writes `out/s52/repeat/tables.md`. Nothing under `out/` is committed.

## Finding

**All four parts fail, by a wide margin,** as the milestone expects.

| part | asked | n1024-s1 | n1024-s2 | n1024-s3 | result |
| --- | --- | --- | --- | --- | --- |
| 1. Floors of 100 m or more, rivers of 100 to 300 km2, % | 30 to 60, each | 1.8 | 1.9 | 2.0 | fail |
| 2. Straight reaches on low ground, % | at most 5, each | 10.8 | 13.5 | 15.7 | fail |
| 3. Straight reaches on dried lakes, mean over times, % | at most 5, mean of all pairs | 15.2 | 10.1 | 54.8 | fail: 17.4 % over 11 pairs |
| 4. Slope, room and gravel to braid, % | at least 15, each | 0.03 | 0.00 | 0.00 | fail |

- **Floors.** Under rivers of 100 to 300 km² about 2 % of the river cells have a floor of 100 m or more, and the median floor is 0 m in every bin of drainage area: the valleys are V-shaped down to the largest rivers. Hard and soft rock differ little (1 to 2 % and 2 to 3 %).
- **Straight reaches on low ground** hold two to three times the share asked. The crossings per 10 km (3.0 to 3.5) are reported and are no check.
- **Straight reaches on dried lakes.** Eleven pairs of world and time have 50 km² or more of dried lake: seven of seed 1, three of seed 2 and one of seed 3. That one is 55 %, on 300 km² of lake bed that dried within the last 50 kyr; without it the mean is 13.7 %, not 17.4 %. So one large lake can move this part by several percent.
- **Rivers that could braid.** About half of the river cells are steep enough, under 1 % also have the room, and next to none also have the gravel. Room is what is missing first.

## Beside the check

The same three worlds.

| measure | n1024-s1 | n1024-s2 | n1024-s3 |
| --- | --- | --- | --- |
| crossings per 10 km on low ground | 3.47 | 3.33 | 3.03 |
| largest river's share of a crossing, % | 71 | 75 | 69 |
| floor width along 5 km, 90th / 10th percentile: lower quartile | 1.1 | 1.1 | 1.1 |
| the same, median | 1.1 | 1.1 | 1.1 |
| the same, upper quartile | 1.4 | 1.4 | 1.3 |
| wide to narrow or back, per 10 km | 0.1 | 0.1 | 0.1 |
| stretches of 5 km | 1577 | 1263 | 952 |
| river cells from 10 km2 | 21315 | 21098 | 18808 |
| over the braiding line, % | 52.9 | 46.9 | 46.2 |
| ... with room, % | 0.76 | 0.40 | 0.69 |
| ... and 0.3 m of gravel, % | 0.03 | 0.00 | 0.00 |

River cells in a valley, median floor, share of 100 m or more:

| map | rock at the bed | 10 to 30 km2 | 30 to 100 km2 | 100 to 300 km2 | from 300 km2 |
| --- | --- | --- | --- | --- | --- |
| n1024-s1 | all | 6185, 0 m, 1.7 % | 3204, 0 m, 1.9 % | 1418, 0 m, 1.8 % | 228, 0 m, 4.4 % |
| n1024-s1 | soft rock | 2992, 0 m, 1.5 % | 1611, 0 m, 1.9 % | 522, 0 m, 3.1 % | 124, 0 m, 5.6 % |
| n1024-s1 | hard rock | 3193, 0 m, 1.8 % | 1593, 0 m, 1.9 % | 896, 0 m, 1.0 % | 104, 0 m, 2.9 % |
| n1024-s2 | all | 5905, 0 m, 0.9 % | 2767, 0 m, 1.3 % | 949, 0 m, 1.9 % | 164, 0 m, 3.7 % |
| n1024-s2 | soft rock | 3930, 0 m, 1.0 % | 1799, 0 m, 1.6 % | 661, 0 m, 2.1 % | 159, 0 m, 3.8 % |
| n1024-s2 | hard rock | 1975, 0 m, 0.8 % | 968, 0 m, 0.6 % | 288, 0 m, 1.4 % | 5, - m, - % |
| n1024-s3 | all | 5074, 0 m, 1.2 % | 2390, 0 m, 0.8 % | 604, 0 m, 2.0 % | 0, - m, - % |
| n1024-s3 | soft rock | 2537, 0 m, 1.4 % | 1194, 0 m, 1.0 % | 283, 0 m, 2.1 % | 0, - m, - % |
| n1024-s3 | hard rock | 2537, 0 m, 0.9 % | 1196, 0 m, 0.7 % | 321, 0 m, 1.9 % | 0, - m, - % |

Dried lake beds, km2, and straight reaches on them:

| map | 200 kyr | 250 kyr | 300 kyr | 350 kyr | 400 kyr | 450 kyr | 500 kyr |
| --- | --- | --- | --- | --- | --- | --- | --- |
| n1024-s1 | 310, 10 % | 323, 25 % | 252, 20 % | 174, 15 % | 125, 9 % | 150, 14 % | 139, 14 % |
| n1024-s2 | 95, 11 % | 42, 6 % | 40, 9 % | 35, 8 % | 49, 5 % | 89, 9 % | 80, 10 % |
| n1024-s3 | 8, 18 % | 15, 11 % | 14, 13 % | 13, 13 % | 17, 21 % | 17, 25 % | 316, 55 % |

## What a floor reads as

A cell's height is a mean, so the floor measure sees nothing much narrower than a cell. Made-up valleys with a flat floor and straight walls (slopes of 0.15, 0.3 and 0.6, several directions together; median reading in m):

| True floor, m | 100 m cells | 50 m cells |
|---|---|---|
| 0 | 58, 33, 0 | 35, 29, 7 |
| 100 | 70, 42, 33 | 94, 79, 54 |
| 150 | 102, 70, 30 | 145, 127, 105 |
| 200 | 154, 107, 92 | 195, 174, 156 |
| 300 | 253, 209, 190 | 295, 276, 258 |

- **At 100 m cells "100 m or more" needs a true floor of 150 to 200 m.** It holds for our maps and for real land alike, so the two can be compared, but the figures are not true widths.
- **At 200 m cells the measure reads noise.** Those figures are marked in the tables.
- `tools/python/check_valleys.py`, which `ctest` runs, holds the readings, the room, the straight reaches and part 4 on such valleys.

**From S56 on the stored width decides part 1,** and part 4's floor (the user, 2026-12-21). The width read from the ground stays beside it.

## Other cell sizes and steps

Seed 1 at 200 m (`n512`) and 50 m cells (`n2048`), and at 100 m with steps of 500 and 5000 yr.

- **No part would pass on any of them.** Floors, room and gravel are about as rare at 50 m cells and at steps of 500 yr.
- **Straight reaches depend on both.** On low ground: 25, 11 and 9 % at 200, 100 and 50 m cells, and 9, 11 and 22 % at steps of 500, 1000 and 5000 yr. A reach of 1 km is 5 cells at 200 m, so the check holds at 100 m only.
- **Steps of 5000 yr give another world.** It has 13 779 river cells from 10 km² against 21 315, a third as many in valleys in the bin of part 1 (439 against 1418), and 1.4 % that could braid, against 0.03 %. Results of a step of this milestone at 5000 yr are to be compared with this column, not with the check.

| part | asked | n512-s1 | n2048-s1 | n1024-s1-dt500 | n1024-s1-dt5000 |
| --- | --- | --- | --- | --- | --- |
| 1. Floors of 100 m or more, rivers of 100 to 300 km2, % | 30 to 60, each | 0.7 (not readable) | 2.4 | 2.5 | 3.9 |
| 2. Straight reaches on low ground, % | at most 5, each | 25.1 | 8.9 | 8.7 | 21.6 |
| 3. Straight reaches on dried lakes, mean over times, % | at most 5, mean of all pairs | 40.9 | 13.7 | 14.5 | 10.1 |
| 4. Slope, room and gravel to braid, % | at least 15, each | 0.00 | 0.14 | 0.00 | 1.41 |

| measure | n512-s1 | n2048-s1 | n1024-s1-dt500 | n1024-s1-dt5000 |
| --- | --- | --- | --- | --- |
| crossings per 10 km on low ground | 3.48 | 3.33 | 3.94 | 3.81 |
| largest river's share of a crossing, % | 67 | 72 | 73 | 73 |
| floor width along 5 km, 90th / 10th percentile: lower quartile | 1.0 (not readable) | 1.1 | 1.0 | 1.1 |
| the same, median | 1.1 (not readable) | 1.1 | 1.1 | 1.2 |
| the same, upper quartile | 1.3 (not readable) | 1.4 | 1.3 | 1.5 |
| wide to narrow or back, per 10 km | 0.0 (not readable) | 0.2 | 0.0 | 0.2 |
| stretches of 5 km | 759 (not readable) | 3014 | 1475 | 79 |
| river cells from 10 km2 | 9787 | 41311 | 21729 | 13779 |
| over the braiding line, % | 55.6 | 52.5 | 52.5 | 42.5 |
| ... with room, % | 0.79 | 0.61 | 0.79 | 1.84 |
| ... and 0.3 m of gravel, % | 0.00 | 0.14 | 0.00 | 1.41 |

River cells in a valley, median floor, share of 100 m or more:

| map | rock at the bed | 10 to 30 km2 | 30 to 100 km2 | 100 to 300 km2 | from 300 km2 |
| --- | --- | --- | --- | --- | --- |
| n512-s1 (not readable) | all | 3043, 0 m, 1.8 % | 1653, 0 m, 2.5 % | 599, 0 m, 0.7 % | 117, 0 m, 2.6 % |
| n512-s1 (not readable) | soft rock | 1434, 0 m, 1.7 % | 812, 0 m, 2.5 % | 234, 0 m, 0.0 % | 61, 0 m, 4.9 % |
| n512-s1 (not readable) | hard rock | 1609, 0 m, 1.8 % | 841, 0 m, 2.6 % | 365, 0 m, 1.1 % | 56, 0 m, 0.0 % |
| n2048-s1 | all | 13098, 0 m, 1.3 % | 6538, 0 m, 1.1 % | 2564, 0 m, 2.4 % | 481, 0 m, 4.4 % |
| n2048-s1 | soft rock | 6085, 0 m, 1.5 % | 3286, 0 m, 1.3 % | 972, 0 m, 3.4 % | 278, 0 m, 5.8 % |
| n2048-s1 | hard rock | 7013, 0 m, 1.1 % | 3252, 0 m, 1.0 % | 1592, 0 m, 1.8 % | 203, 1 m, 2.5 % |
| n1024-s1-dt500 | all | 6003, 0 m, 1.4 % | 3049, 0 m, 1.5 % | 1544, 0 m, 2.5 % | 295, 0 m, 8.1 % |
| n1024-s1-dt500 | soft rock | 2849, 0 m, 1.2 % | 1547, 0 m, 1.5 % | 667, 0 m, 3.6 % | 172, 0 m, 10.5 % |
| n1024-s1-dt500 | hard rock | 3154, 0 m, 1.5 % | 1502, 0 m, 1.5 % | 877, 0 m, 1.6 % | 123, 0 m, 4.9 % |
| n1024-s1-dt5000 | all | 4111, 0 m, 1.8 % | 1391, 0 m, 2.7 % | 439, 0 m, 3.9 % | 76, 1 m, 9.2 % |
| n1024-s1-dt5000 | soft rock | 1707, 0 m, 2.2 % | 708, 0 m, 3.2 % | 179, 0 m, 3.4 % | 35, 3 m, 11.4 % |
| n1024-s1-dt5000 | hard rock | 2404, 0 m, 1.4 % | 683, 0 m, 2.2 % | 260, 0 m, 4.2 % | 41, 0 m, 7.3 % |

Dried lake beds, km2, and straight reaches on them:

| map | 200 kyr | 250 kyr | 300 kyr | 350 kyr | 400 kyr | 450 kyr | 500 kyr |
| --- | --- | --- | --- | --- | --- | --- | --- |
| n512-s1 | 376, 41 % | 289, 45 % | 227, 41 % | 196, 38 % | 176, 41 % | 181, 42 % | 157, 39 % |
| n2048-s1 | 443, 39 % | 323, 15 % | 221, 3 % | 223, 8 % | 183, 13 % | 174, 9 % | 111, 9 % |
| n1024-s1-dt500 | 391, 20 % | 249, 10 % | 216, 15 % | 193, 15 % | 184, 14 % | 208, 15 % | 186, 13 % |
| n1024-s1-dt5000 | 470, 8 % | 484, 18 % | 403, 5 % | 345, 5 % | 295, 4 % | 272, 4 % | 504, 27 % |

## Real land

The squares of `compare_real_land.py` (51.2 km, Copernicus GLO-30) and the plains of `study_plains.py` (USGS 3DEP). Where the data come from and their credits are in `s36-sediment-real-land.md` and `s39-plains.md`.

- **30 to 60 % for part 1 fits real land at both cell sizes.** Floors of 100 m or more at 100 to 300 km²: 51, 36, 8, 31 and 31 % at 100 m cells (Oregon, San Gabriel, Appalachia, Betics, Ticino) and 62, 26, 9, 32 and 35 % at 50 m.
- **Slope and room to braid,** gravel not known: 5, 43, 2, 29 and 9 % at 100 m cells, 4, 40, 5, 26 and 10 % at 50 m. Part 4 asks for 15 %, with gravel: two of the five squares have that much room, three do not.
- **Real floors open and close along a river:** in the three squares with enough stretches at 100 m cells the 90th percentile of the width within 5 km is 5 to 15 times the 10th (medians). Ours reads 1.1, because where no floor is seen the river's own width is taken. The real figures are too high, since a floor under about a cell reads 0 there too.

Elevation says nothing of gravel, nor of what the ground has been.

| measure | Oregon Coast Range, 100 m cells | Oregon Coast Range, 50 m cells | San Gabriel Mts, 100 m cells | San Gabriel Mts, 50 m cells | Appalachian Plateau, 100 m cells | Appalachian Plateau, 50 m cells | Betic hills, 100 m cells | Betic hills, 50 m cells | Ticino Alps (glaciated), 100 m cells | Ticino Alps (glaciated), 50 m cells |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| floor width along 5 km, 90th / 10th percentile: lower quartile | - | 2.7 | 13.1 | 9.7 | - | - | 3.3 | 3.5 | 8.8 | 9.5 |
| the same, median | - | 3.5 | 15.4 | 14.1 | - | - | 5.1 | 4.5 | 10.9 | 11.7 |
| the same, upper quartile | - | 4.5 | 47.7 | 51.1 | - | - | 8.4 | 6.0 | 13.7 | 18.5 |
| wide to narrow or back, per 10 km | - | 6.5 | 4.6 | 9.9 | - | - | 5.0 | 8.9 | 4.0 | 10.6 |
| stretches of 5 km | 0 | 39 | 99 | 133 | 0 | 0 | 207 | 490 | 86 | 115 |
| river cells from 10 km2 | 688 | 1691 | 3929 | 8226 | 641 | 1686 | 4561 | 9651 | 2935 | 5916 |
| over the braiding line, % | 58.9 | 43.6 | 89.9 | 84.6 | 76.8 | 71.4 | 89.3 | 86.7 | 82.9 | 77.4 |
| ... with room, % | 4.65 | 4.02 | 42.78 | 39.51 | 1.72 | 4.92 | 29.31 | 25.99 | 8.89 | 9.91 |

River cells in a valley, median floor, share of 100 m or more:

| map | rock at the bed | 10 to 30 km2 | 30 to 100 km2 | 100 to 300 km2 | from 300 km2 |
| --- | --- | --- | --- | --- | --- |
| Oregon Coast Range, 100 m cells | all | 297, 15 m, 17.8 % | 115, 33 m, 11.3 % | 85, 100 m, 50.6 % | 76, 604 m, 72.4 % |
| Oregon Coast Range, 50 m cells | all | 657, 45 m, 28.3 % | 373, 107 m, 50.7 % | 249, 146 m, 62.2 % | 233, 51 m, 36.1 % |
| San Gabriel Mts, 100 m cells | all | 1145, 4 m, 11.5 % | 480, 16 m, 14.6 % | 324, 52 m, 35.5 % | 81, 178 m, 67.9 % |
| San Gabriel Mts, 50 m cells | all | 2238, 24 m, 11.6 % | 1127, 33 m, 17.1 % | 621, 46 m, 26.4 % | 136, 144 m, 52.9 % |
| Appalachian Plateau, 100 m cells | all | 399, 22 m, 5.8 % | 122, 27 m, 9.8 % | 40, 14 m, 7.5 % | 34, 69 m, 2.9 % |
| Appalachian Plateau, 50 m cells | all | 880, 37 m, 9.4 % | 288, 44 m, 12.8 % | 111, 39 m, 9.0 % | 361, 34 m, 1.7 % |
| Betic hills, 100 m cells | all | 1551, 12 m, 12.6 % | 739, 19 m, 18.7 % | 272, 72 m, 30.9 % | 127, 123 m, 52.8 % |
| Betic hills, 50 m cells | all | 3381, 23 m, 10.2 % | 1612, 32 m, 15.7 % | 589, 59 m, 32.1 % | 316, 85 m, 44.0 % |
| Ticino Alps (glaciated), 100 m cells | all | 1297, 4 m, 16.1 % | 511, 12 m, 12.9 % | 441, 41 m, 30.8 % | 280, 142 m, 55.7 % |
| Ticino Alps (glaciated), 50 m cells | all | 2575, 25 m, 17.6 % | 1003, 36 m, 18.3 % | 897, 45 m, 34.6 % | 499, 24 m, 33.9 % |

| measure | Texas coastal plain | Yazoo basin | Kansas High Plains |
| --- | --- | --- | --- |
| straight reaches on low ground, % | 4.4 | 14.1 | 0.3 |
| crossings per 10 km | 1.78 | 1.90 | 1.03 |

## Limits

- One config, three seeds at the check's cell size and step, one seed for the rest.
- The real squares have few large rivers: 40 to 441 river cells in valleys at 100 to 300 km² at 100 m cells. Trunks that come in from outside are too small, as in S39.
- The Copernicus heights include tree tops, which narrow the floors measured in forest.
- A valley whose walls get steeper upwards counts as partly floored.
- "Gravel" is any sediment: the program has one kind. It is the thickness as the cell stores it, not gathered on the floor (the user, 2026-12-21).
- Snapshots 10 kyr apart decide what was once a lake.
- "Wide to narrow or back" counts only floors that pass both 3/4 and 4/3 of their own median, so one that switches between two widths hardly counts: the made valley that does so every 2 km has 0.3 per 10 km.
