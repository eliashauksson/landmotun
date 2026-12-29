# First rock trials

The five tests of `docs/research/rock-kinds.md`, section 7, run on 2026-12-29 in a cloud session with `main` at `4cdee42`. They inform the draft of the rock milestone; nothing in the program changed. Written by Claude, as Codex runs only on the laptop.

## How it was run

    cmake --preset release && cmake --build --preset release --target lmcli
    python3 -I docs/plans/rock-trials/worlds.py check t1 t2 t3 t4 t5 long
    python3 -I docs/plans/rock-trials/measure.py
    python3 -I docs/plans/rock-trials/zones.py
    python3 -I docs/plans/rock-trials/pictures.py

About 80 minutes on 4 cores for all worlds. They were not kept. `docs/plans/rock-trials/` has the scripts, every figure (`measures.json`, `zones.txt`) and the pictures. Maps are 51.2 km wide with 100 m cells, steps of 1000 yr and seeds 1 to 3, unless said otherwise. Settings not named are `configs/default.toml` of `main`: sea fixed, nothing sinks. Test 5 ran also with the default of `step/s64-values` as it stood that day (`s64-default.toml`), to 500 kyr.

Measures are the research's: hillsides drain under 1 km², off low ground, with under 1 m of sediment; steepness is slope times the root of the area. On today's three 102.4 km worlds `measure.py` gives the research's table again (hillside ratio 1.01, 1.09, 1.00; river ratio at 1 to 10 km² 1.44, 1.51, 1.40). "Var" is the share of the variance that the kind of rock explains.

## 1. Upright bands: the formula holds

200 m cells, `dip_deg` 89, bands about 5 km wide, 40 % hard. River steepness hard over soft, 1 to 30 km², on ground at the full rise, range over the seeds:

| `hard_k_factor` | Formula | 1 Myr | 2 Myr | 4 Myr |
| --- | --- | --- | --- | --- |
| 0.5 | 1.71 | 1.63 to 1.67 | 1.69 to 1.70 | 1.70 to 1.71 |
| 0.3 | 2.67 | 2.31 to 2.49 | 2.58 to 2.61 | 2.63 to 2.64 |
| 0.2 | 3.86 | 2.97 to 3.36 | 3.63 to 3.64 | 3.80 to 3.82 |

So `(0.4 + 1/f) / 1.4` can be used for the values. Hillsides reached 1.70 to 1.90 at 0.2 after 4 Myr with creep at 0.4, but on 200 m cells a hillside is often one cell beside a river.

## 2. Level layers and creep

After 500 kyr, range over the seeds:

| | Tilted 3°, D 0.4 | Level, D 0.4 | Level, D 0.1 |
| --- | --- | --- | --- |
| Hillside cells of slope 1 or more | 0.4 to 0.9 % | 0.3 to 3.6 % | 12 to 23 % |
| Hillside cells of slope under 0.1 | 5.7 to 5.8 % | 6.1 to 8.4 % | 4.3 to 5.2 % |
| Median hillside slope | 0.29 to 0.31 | 0.26 to 0.35 | 0.58 to 0.72 |

Cliffs need low creep. Flat tops came with neither. D of 0.1 for all rock makes hillsides steeper than all ten real squares (at most 0.55).

## 3. Level layers and cell size

From 200 to 50 m cells at 500 kyr, seeds 1, 2, 3: mean height of the risen land +5, +7, +7 % level against +7, +6, +7 % tilted; river steepness (1 to 30 km²) -30, +1, -5 % level against -10, -1, -8 % tilted. Only the steepness of seed 1 drifts more. Neither a tilt of 0.5 to 2° nor thicker layers were tried.

## 4. Weak zones

Zones one cell wide, 6 km apart, in level layers 10 km thick. Share of the zones' cells that are rivers after 500 kyr, mean over the seeds, in brackets the same cells without zones:

| Weaker by | Angle | From 1 km² | From 10 km² |
| --- | --- | --- | --- |
| 10 | 0° | 60 % (4 %) | 12 % (1.4 %) |
| 10 | 20° | 58 % (3 %) | 8 % (0.8 %) |
| 10 | 45° | 63 % (4 %) | 10 % (1.2 %) |
| 3.3 | 0° | 21 % (7 %) | 1.6 % (1.6 %) |
| 3.3 | 20° | 15 % (4 %) | 1.0 % (0.8 %) |
| 3.3 | 45° | 19 % (6 %) | 1.4 % (1.3 %) |

Angle matters little. At 3.3, inside the 2 to 5 proposed for old faults, only small rivers follow. At 10 the rock around the zones was far from balance: rivers cut it at 0.17 to 0.24 of the uplift.

## 5. Strong contrast

"Strong" is `hard_k_factor` 0.2 with rock slide limits of 0.7 and 2.0. Hillside ratio on seeds 1, 2, 3, and the range of var. Check A asks for 1.3 and 5 % on all three:

| Settings | 500 kyr | 2 Myr |
| --- | --- | --- |
| Today, D 0.4 | 1.04, 1.18, 1.03 (0.4 to 3 %) | 1.02, 1.00, 0.99 (0.1 to 0.5 %) |
| Today, D 0.1 | 1.17, 1.33, 1.22 (5 to 13 %) | 1.22, 1.15, 1.22 (8 to 12 %) |
| Strong, D 0.4 | 0.96, 0.93, 0.95 (0.2 to 2 %) | 1.10, 0.84, 1.04 (1 to 4 %) |
| Strong, D 0.1 | 0.94, 1.04, 1.07 (2 to 8 %) | 1.41, 1.05, 1.31 (12 to 20 %) |
| S64, today, D 0.4 | 1.05, 1.16, 1.07 (0.5 to 3 %) | not run |
| S64, today, D 0.1 | 1.25, 1.34, 1.30 (7 to 17 %) | not run |
| S64, strong, D 0.4 | 0.96, 0.99, 0.99 (0.3 to 3 %) | not run |
| S64, strong, D 0.1 | 1.05, 1.24, 1.26 (4 to 11 %) | not run |

River ratios rose from 1.44 to 1.60 today to 2.35 to 2.87 (1 to 10 km², `main`, D 0.4). Nothing passes check A. After 500 kyr very hard rock still stands as smooth uplands that streams have hardly cut; with D 0.4, 2 Myr does not change the ratio much.

## For the draft

- A creep rate per rock is the first thing to try in code. That it passes check A is likely, not shown.
- Decide how the hardest rock should look after a default run: 0.2 leaves smooth uplands with steep rims.
- Faults at 2 to 5 times weaker will guide streams, not main valleys.
- Not separated: the slide limits from the contrast in test 5. Not tried: level layers at 0.2, wider zones, tests 1 to 4 with S64's default.
