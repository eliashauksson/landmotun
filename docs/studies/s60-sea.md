# S60: How much sea lasts?

S60 starts M4f, “ground that sinks, and a sea level that changes”. It adds the command for M4f’s check and measures the baseline for S61 to S65. The simulation is unchanged. Ground does not sink and sea level stays fixed.

## How to run it

    cmake --build --preset release
    tools/.venv/bin/python -I tools/python/study_sea.py --spread --out out/s60 --jobs 2

Today’s defaults reproduce S57’s worlds on a 102.4 km map. Seeds 1, 2 and 3 use 1024 × 1024 cells of 100 m and steps of 1000 yr. `--spread` varies one setting at a time on seed 1, using 200 or 50 m cells or steps of 500 or 5000 yr.

“High sea” and “low sea” are the moments at which M4f’s worlds will have them: 97, 197, 297, 397 and 497 kyr (7 kyr after the sea has stopped rising), and 80, 180, 280, 380 and 480 kyr. Worlds have a snapshot every 10 kyr, so each high sea is a side run of 7 kyr from the one before. With steps of 5000 yr it lasts 5 kyr, and high sea is read 2 kyr earlier. Missing worlds are made: 45 GB in all, 34 minutes in S57. The side runs add 4.7 GB. With finished worlds the study took 3 min 23 s, side runs included (two jobs, nothing else running, 2026-12-25). Four elevation tiles (55.7 MB) are downloaded if missing. Nothing in `out/` is committed. `ctest` checks the measures on artificial ground with `tools/python/check_coast.py` and `tools/python/check_valleys.py`.

For snapshots saved by `lmcli` with `--routing`, this prints coast, ground and three M4e parts without a verdict or file writes.

    tools/.venv/bin/python -I tools/python/study_sea.py --snapshots FILE...

## Finding

**Only part 1 fails, as expected.** Sea covers 29.6, 36.9 and 44.3 % of the map at 97 kyr in seed order. By 197 kyr only 66.1, 78.2 and 81.1 % of those shares remain. Only seed 3 clears the 80 % minimum. By 497 kyr the shares fall to 5.2, 9.5 and 14.9 % of the map, leaving 17.6, 25.8 and 33.6 % of the sea at 97 kyr.

**One bay can decide part 1.** Routing follows cells at or below 0 m from the map edge through eight neighbours. Land can cut off water below 0 m, making a lake that drops out of the sea count. Between 497 and 500 kyr land closes seed 3’s largest bay (11.8 % of the map). Sea becomes lake on 9.3 % of the map. Sea coverage falls nearly threefold in 3 kyr, from 14.9 to 5.4 %. In S62 and S65 check lakes below 0 m before concluding the sea filled with sediment.

## The check

Only 100 m cells with 1000 yr steps receive a verdict. Part 1 gives the extremes of the four later high seas relative to 97 kyr. Each world must meet each limit except on dried lakes, where the mean across 13 pairs is 3.1 %. All four M4e parts match S57 and pass. The ledger closes. Its residual is the discrepancy left in the balance. A run over its limit stops the study without tables. Part 3 also requires agreement with `check_step.py`, run by `ctest`.

| Part | Required | n1024-s1 | n1024-s2 | n1024-s3 | Result |
| --- | --- | --- | --- | --- | --- |
| 1. Sea retained, % | 80 to 120 each time | 17.6 to 66.1 | 25.8 to 78.2 | 33.6 to 81.1 | fail |
| 2. M4e 1, floors ≥100 m wide, drainage 100 to 300 km², % | 30 to 60 | 48.8 | 57.6 | 46.7 | pass |
| 2. M4e 2, straight reaches on low ground, mean over times, % | ≤5 | 3.2 | 4.0 | 3.7 | pass |
| 2. M4e 3, straight reaches on dried lakes, mean over times, % | ≤5 across pairs | 3.6 | 2.6 | 2.4 | pass |
| 2. M4e 4, slope, room and gravel for a river to split and rejoin (braid), % | ≥15 | 21.41 | 25.30 | 19.08 | pass |
| 3. Largest residual divided by its limit | ≤1 | 0.046 | 0.040 | 0.051 | pass |

## Other cell sizes and steps

Seed 1 retains only 17.6 to 20.1 % of its first sea share by the last high sea across all settings. S57 explains the M4e figures. Columns below follow the check above.

| World | Sea retained, % | Floors, % | Low ground, % | Dried lakes, % | Braid, % | Residual / limit |
| --- | --- | --- | --- | --- | --- | --- |
| n512-s1 | 17.6 to 66.5 | 57.5 | 18.0 | 20.7 | 23.34 | 0.045 |
| n2048-s1 | 18.4 to 66.2 | 55.2 | 0.8 | 0.3 | 18.43 | 0.043 |
| n1024-s1-dt500 | 20.1 to 73.4 | 46.9 | 5.5 | 9.1 | 21.40 | 0.027 |
| n1024-s1-dt5000 | 18.6 to 68.2 | 27.7 | 2.8 | 1.1 | 14.95 | 0.075 |

## Also reported

Sea shrinks steadily at both sets of dates. The columns give map percentages in time order at low sea (80, 180, 280, 380, 480 kyr) and high sea (97, 197, 297, 397, 497 kyr), subject to the 2 kyr shift above.

| World | Low sea, % | High sea, % |
| --- | --- | --- |
| n1024-s1 | 31.4 / 20.5 / 13.9 / 8.5 / 5.5 | 29.6 / 19.5 / 13.1 / 7.4 / 5.2 |
| n1024-s2 | 38.3 / 30.0 / 23.1 / 16.3 / 10.9 | 36.9 / 28.9 / 22.1 / 15.2 / 9.5 |
| n1024-s3 | 45.9 / 37.3 / 29.0 / 22.6 / 15.6 | 44.3 / 35.9 / 27.8 / 21.7 / 14.9 |
| n512-s1 | 31.1 / 20.3 / 13.5 / 8.4 / 5.5 | 29.2 / 19.4 / 12.3 / 7.6 / 5.1 |
| n2048-s1 | 31.7 / 20.6 / 14.8 / 9.1 / 5.7 | 29.9 / 19.8 / 13.7 / 8.5 / 5.5 |
| n1024-s1-dt500 | 28.0 / 20.4 / 13.8 / 8.7 / 5.6 | 26.4 / 19.4 / 12.8 / 8.1 / 5.3 |
| n1024-s1-dt5000 | 31.5 / 21.1 / 15.7 / 10.1 / 5.9 | 29.8 / 20.3 / 14.7 / 9.5 / 5.5 |

Pairs give 480 kyr then the last high sea. The deepest sea floor stays level in the three main worlds. Sediment counts the map share of land outside lakes with over 10 m of sediment. M4e columns give single readings at 480 kyr.

| World | Lowest ground, m | Sediment, % | Floors ≥100 m, % | Straight on low ground, % | Braid, % |
| --- | --- | --- | --- | --- | --- |
| n1024-s1 | -640 / -640 | 17.5 / 17.4 | 49.5 | 3.2 | 21.34 |
| n1024-s2 | -674 / -674 | 18.6 / 19.4 | 56.3 | 4.4 | 25.59 |
| n1024-s3 | -725 / -725 | 19.2 / 20.0 | 46.0 | 4.0 | 19.70 |
| n512-s1 | -654 / -648 | 17.8 / 17.9 | 58.8 | 20.1 | 22.31 |
| n2048-s1 | -657 / -657 | 17.0 / 16.9 | 52.5 | 1.3 | 18.26 |
| n1024-s1-dt500 | -656 / -651 | 17.4 / 17.4 | 45.8 | 6.2 | 21.48 |
| n1024-s1-dt5000 | -651 / -650 | 17.2 / 17.6 | 24.2 | 2.7 | 16.31 |

## Beside the Marlborough Sounds

The Marlborough Sounds are a drowned hilly coast in New Zealand (41.30 S, 174.00 E). Compare only equal cell sizes at the last high sea. Each real cell contains at least 48, 12 or 2 elevation samples at 200, 100 or 50 m respectively. This comparison carries no verdict.

Crook divides coast length measured in 200 m boxes by length in 6.4 km boxes. Straight test coasts give about 1 (0.89 to 0.97 because large boxes project beyond the map). Smaller cells raise crook. Skip it unless whole cells span 200 m. An arm is sea too narrow for a disc of radius 1.5 km. Follow cells to open water. Distance is exact along rows, columns and diagonals and up to 8 % too long between those directions. One cell can decide whether an arm reaches 5 km, so read the count beside the longest length.

Widths give the median distance between valley sides at each height above rivers draining 20 to 300 km². Both sides must reach that height within 5 km. Brackets give the percentage excluded as open. The minimum width is two cells. Room counts river cells draining at least 10 km² with space and slope to braid.

| World | Sea, % | Crook | Arms ≥5 km | Longest, km | Room, % | Crossings per 10 km of low ground | Widths at 20 / 40 / 80 m, m (open, %) |
| --- | --- | --- | --- | --- | --- | --- | --- |
| n512-s1 | 5.1 | 1.28 | 0 | 3.6 | 1.4 | 4.34 | 400 (14) / 800 (21) / 1400 (34) |
| Sounds 200 m | 51.0 | 2.74 | 7 | 43.7 | 27.9 | 3.93 | 1200 (19) / 1400 (24) / 1800 (37) |
| n1024-s1 | 5.2 | 1.37 | 0 | 3.4 | 1.9 | 4.82 | 300 (13) / 600 (20) / 1200 (34) |
| n1024-s2 | 9.5 | 1.40 | 1 | 6.8 | 1.3 | 3.91 | 300 (19) / 500 (27) / 900 (41) |
| n1024-s3 | 14.9 | 1.41 | 1 | 7.7 | 1.0 | 3.80 | 300 (23) / 500 (31) / 900 (45) |
| n1024-s1-dt500 | 5.3 | 1.43 | 0 | 4.8 | 2.0 | 4.33 | 300 (15) / 600 (23) / 1100 (35) |
| n1024-s1-dt5000 | 5.5 | 1.28 | 0 | 1.9 | 2.3 | 3.61 | 400 (12) / 600 (20) / 1300 (35) |
| Sounds 100 m | 51.9 | 3.01 | 7 | 43.3 | 26.6 | 3.68 | 1000 (17) / 1300 (22) / 1600 (35) |
| n2048-s1 | 5.5 | 1.38 | 0 | 2.3 | 3.3 | 4.57 | 250 (11) / 450 (17) / 900 (28) |
| Sounds 50 m | 52.5 | 3.19 | 8 | 43.1 | 26.7 | 3.21 | 900 (18) / 1250 (23) / 1600 (34) |

**Our coasts are much smoother at all three sizes.** At 100 m on seed 1, crook falls from 1.43 to 1.37 to 1.28 as steps increase from 500 to 1000 to 5000 yr. Rivers on low ground lie about as close together as in the Sounds on seeds 2 and 3, and closer on seed 1 (4.82 against 3.68 crossings per 10 km). In all three main worlds valleys at 20 m are less than a third as wide and far fewer cells allow braiding. Why valleys are narrow remains open. We measured no other real coast.

## Reading the trials again

The [trials](../research/sinking-ground.md) joined sea over four neighbours. With eight as in routing, the chosen worlds at 497 kyr on seeds 2 and 3 give crook 1.48 and 1.45 in place of 1.39 and 1.36. Marlborough stays at 3.0 at 100 m. Seed 3 has one 5.4 km arm connected through a corner at a single cell. The trials also merged arms separated by one or two rows of land. Counting them separately gives Marlborough seven arms at 200 m too, up from six.
