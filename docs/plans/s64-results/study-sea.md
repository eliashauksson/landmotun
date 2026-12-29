## The check

| part | asked | n1024-s1 | n1024-s2 | n1024-s3 | result |
| --- | --- | --- | --- | --- | --- |
| 1. The sea at 197 to 497 kyr, % of that at 97 kyr | 80 to 120, each | 95.4 to 97.7 | 100.8 to 102.7 | 100.6 to 102.4 | pass |
| 2. M4e's part 1. Floors of 100 m or more, rivers of 100 to 300 km2, % | 30 to 60, each | 39.0 | 55.1 | 48.9 | pass |
| 2. M4e's part 2. Straight reaches on low ground, mean over times, % | at most 5, each | 3.4 | 4.8 | 3.9 | pass |
| 2. M4e's part 3. Straight reaches on dried lakes, mean over times, % | at most 5, mean of all pairs | 2.5 | 4.3 | - | pass: 3.3 % over 12 pairs |
| 2. M4e's part 4. Slope, room and gravel to braid, % | at least 15, each | 16.64 | 21.20 | 16.74 | pass |
| 3. The ledger's largest residual, share of its limit | at most 1, each | 0.036 | 0.012 | 0.010 | pass |

That check_step.py matches, the rest of part 3, is run by ctest.

## Beside Marlborough Sounds, at 497 kyr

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

## Also reported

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

## Other cell sizes and steps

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
