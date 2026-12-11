# Time step: the dependence S36 found, and its fix

Run on 2026-12-09, release build, on the development machine. It follows `s36-sediment-real-land.md`, whose numbers are those of the old rule. **The results below are those of the config as it was then; with today's defaults the time step matters more again** (`s43-study.md`). "Mean height" is the mean dry height at 1 Myr; unless said otherwise 256², `g = 0`, `configs/default.toml`.

Set at the start: 500 and 5000 yr within 5 %, and 500 and 1000 yr within 2 %.

## The cause

A cell kept for a whole step the `k` of the cover and rock it started it on. Shown two ways:

- **One thing at a time** (S36's code, 500 against 5000 yr). Rock layers alone: 599 against 446 m (-26 %). The cover alone: 253 against 218 m (-14 %). Landslides alone: 262 against 260 m (-1 %). "Layers alone" still has sediment at bedrock's `k` over hard rock, so it is not free of the cover.
- **Substeps** (a throwaway build: the erosion of one step in 10 parts, routing and drainage kept). At 5000 yr with `k` found again between the parts: 577 m for the config; with `k` held: 359 m, the plain result.

With parts of 100 yr, steps of 500 to 5000 yr all gave 602 to 606 m, as did plain 100 yr steps (605 m). So the default, 525 m at 1000 yr, was about 13 % low.

## The fix

Substeps worked but cost about 28 % more time per run with 2 parts and 2.8 times with 10 (1024²). Chosen instead (user, 2026-12-08): **the implicit solve is split in time at every boundary where `k` changes**, per cell (`sim/erosion.hpp`, THE COLUMN and THE SPLIT), and **any sediment erodes at `k_sediment`** until it is gone, without the 1 m blend, which stays for `g`. With deposition each cell's split is made once a step, without deposition, and the passes keep its equivalent coefficient (THE HELD COEFFICIENT): a split made anew in every pass was refused where `main` converged.

With uniform rock and one material nothing is split, and the 1 Myr snapshots are S36's bit for bit (variants "all-three" and "slides-only", 500 and 5000 yr).

## Result

The target is met: 597.8, 597.0, 596.4 and 595.6 m at 500, 1000, 2000 and 5000 yr, so -0.1 % at 1000 and -0.4 % at 5000. At 512²: -0.1 % and -0.3 %.

What difference remains:

- **`g = 1`:** mean height 698.5 to 685.8 m (-1.8 %) at 256² and 720.4 to 695.7 m (-3.4 %) at 512², from 500 to 5000 yr (S36: -22 and -19 %). **Exported rock still grows with the step**, by 11 % at 256² and 26 % at 512², and lakes are larger. How much of this comes from the held coefficient was not established.
- **`g = 0`:** at 5000 yr against 500, `S*sqrt(A)` is 3 % higher (6 % at 512²), landslides cut 10 to 15 % less, drainage density is 4 to 9 % lower and lakes cover more (a few km²).
- **Cell size is now the larger dependence:** mean height 597, 650 and 696 m at 200, 100 and 50 m (1000 yr), which the time step's effect partly hid (S36: 525, 530, 588).
- One seed, one set of rates, one map size in km.

Other things that moved with it (1000 yr): the sea is full later (600, 700 and 800 kyr at 200, 100 and 50 m, `g = 0`), landslides cut less than half as much, and the maps are further from a steady state ("balance" 0.31 to 0.60).

## One long step against many short ones

A five-cell channel with a 0.2 m cover, sediment's `k` three times bedrock's or a third of it, `n` 1 and 2; one step against 1000. Error as a share of the cell's drop, cells 1 and 3, measured with a throwaway test:

| | `main` | new |
| --- | --- | --- |
| `g = 0` | 0.12 to 0.32 | 0.004 to 0.054 |
| `g = 1` | 0.10 to 0.24 | 0.17 to 1.7 |

**With deposition the new rule is often worse at the level of one step**, most with harder sediment: the split ignores what is deposited meanwhile, so one step wears through a cover that many short steps keep renewing. The whole-map results above, with softer sediment, improve all the same. `g = 0` is the default.

## Convergence with deposition

Compared with `main`'s rule over 108 settings on `check-64` and 96 on a 64×48 test map (`n` 0.5 to 2, `g` 1 and 2, steps to 10 000 yr, sediment's `k` far above and below bedrock's), most of them far outside the defaults. `main` refused 12 and 21 of them, the new rule 10 and 23. **Some settings `main` completes are now refused** (2 and 3) and some the other way round (4 and 1), all at `g = 2`. At `g = 1` neither sweep found a new refusal.

## Cost

100 steps of 1000 yr at 1024², `lmcli run`: `g = 0` 34.5 s against 33.3 s (erosion 7.7 against 5.9 s); `g = 1` 58 s against 82 s (erosion 31 against 53 s), since later passes no longer recompute a cell's coefficient. With `g > 0` erosion holds 8 more bytes a cell.

## At 1 Myr

### g = 0

| measure | 256, 500 yr | 256, 1000 yr | 256, 2000 yr | 256, 5000 yr | 512, 500 yr | 512, 1000 yr | 512, 2000 yr | 512, 5000 yr | 1024, 1000 yr |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| mean m | 597.8 | 597.0 | 596.4 | 595.6 | 651.2 | 650.3 | 649.1 | 649.2 | 696.2 |
| relief m | 1511 | 1511 | 1511 | 1510 | 1551 | 1550 | 1550 | 1549 | 1566 |
| theta | 1.208 | 1.335 | 1.287 | 1.209 | 1.207 | 1.172 | 1.114 | 1.042 | 0.969 |
| S*sqrt(A) m | 163.2 | 164.5 | 164.7 | 168.3 | 150.8 | 156.4 | 155.8 | 159.5 | 152.6 |
| density 1/km | 0.711 | 0.701 | 0.696 | 0.680 | 0.802 | 0.781 | 0.770 | 0.734 | 0.822 |
| sea km2 | 7.8 | 8.8 | 7.8 | 7.8 | 4.3 | 4.5 | 5.2 | 4.0 | 2.0 |
| land gained km2 | 880.0 | 879.1 | 880.0 | 880.0 | 882.9 | 882.7 | 882.0 | 883.2 | 885.2 |
| covered sea km2 | 0.0 | 1.0 | 0.0 | 0.0 | 0.4 | 0.5 | 1.3 | 0.0 | 0.0 |
| lake km2 | 2.24 | 1.60 | 3.44 | 6.24 | 1.47 | 1.43 | 3.61 | 7.25 | 2.17 |
| lake volume 1e9 m3 | 0.014 | 0.025 | 0.045 | 0.047 | 0.008 | 0.007 | 0.028 | 0.039 | 0.010 |
| sediment 1e9 m3 | 83.93 | 83.98 | 84.24 | 84.38 | 85.84 | 86.02 | 86.21 | 86.95 | 87.62 |
| river deposits 1e9 m3 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| lakes kept 1e9 m3 | 5.35 | 5.41 | 5.15 | 4.50 | 8.55 | 8.29 | 7.36 | 6.25 | 6.71 |
| deltas kept 1e9 m3 | 130.3 | 130.4 | 132.1 | 132.1 | 129.0 | 129.3 | 130.1 | 129.6 | 126.4 |
| slides cut 1e9 m3 | 41.72 | 40.65 | 39.83 | 35.59 | 76.54 | 76.02 | 75.52 | 68.67 | 93.45 |
| exported 1e9 m3 | 626.0 | 627.8 | 629.5 | 633.2 | 487.6 | 489.9 | 494.2 | 494.1 | 369.2 |
| balance | 0.591 | 0.592 | 0.593 | 0.595 | 0.478 | 0.481 | 0.485 | 0.485 | 0.382 |

### g = 1

| measure | 256, 500 yr | 256, 1000 yr | 256, 2000 yr | 256, 5000 yr | 512, 500 yr | 512, 1000 yr | 512, 2000 yr | 512, 5000 yr | 1024, 1000 yr |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| mean m | 698.5 | 697.7 | 694.1 | 685.8 | 720.4 | 716.8 | 710.1 | 695.7 | 733.3 |
| relief m | 1557 | 1557 | 1557 | 1556 | 1568 | 1567 | 1566 | 1564 | 1573 |
| theta | 0.533 | 0.539 | 0.603 | 0.634 | 0.573 | 0.558 | 0.615 | 0.608 | 0.557 |
| S*sqrt(A) m | 168.2 | 173.9 | 170.9 | 185.3 | 149.9 | 157.0 | 164.9 | 155.9 | 154.8 |
| density 1/km | 0.730 | 0.723 | 0.711 | 0.689 | 0.823 | 0.806 | 0.768 | 0.747 | 0.835 |
| sea km2 | 7.8 | 7.8 | 7.8 | 7.8 | 4.0 | 4.0 | 4.0 | 4.0 | 2.0 |
| land gained km2 | 880.0 | 880.0 | 880.0 | 880.0 | 883.2 | 883.2 | 883.2 | 883.2 | 885.2 |
| covered sea km2 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 |
| lake km2 | 0.12 | 0.40 | 2.32 | 13.36 | 3.82 | 8.60 | 19.26 | 32.73 | 28.34 |
| lake volume 1e9 m3 | 0.001 | 0.001 | 0.021 | 0.074 | 0.008 | 0.026 | 0.026 | 0.059 | 0.010 |
| sediment 1e9 m3 | 87.19 | 87.46 | 87.20 | 87.64 | 88.94 | 89.07 | 89.36 | 90.24 | 90.45 |
| river deposits 1e9 m3 | 1.08 | 1.02 | 0.76 | 0.60 | 0.64 | 0.52 | 0.39 | 0.34 | 0.24 |
| lakes kept 1e9 m3 | 6.78 | 7.13 | 7.61 | 7.77 | 8.76 | 9.11 | 9.67 | 9.18 | 8.16 |
| deltas kept 1e9 m3 | 123.2 | 124.3 | 124.7 | 125.9 | 122.1 | 122.1 | 123.7 | 125.5 | 121.5 |
| slides cut 1e9 m3 | 40.03 | 39.84 | 39.89 | 41.09 | 67.50 | 69.47 | 74.23 | 78.96 | 97.20 |
| exported 1e9 m3 | 364.7 | 366.9 | 377.2 | 405.0 | 309.2 | 321.5 | 345.7 | 390.2 | 291.4 |
| balance | 0.377 | 0.376 | 0.383 | 0.399 | 0.334 | 0.340 | 0.356 | 0.377 | 0.313 |

## One thing at a time, after the fix (256², `g = 0`)

| variant | mean m, 500 yr | mean m, 5000 yr | change % | S*sqrt(A), 500 yr | S*sqrt(A), 5000 yr | change % |
| --- | --- | --- | --- | --- | --- | --- |
| the config | 597.8 | 595.6 | -0.4 | 163.2 | 168.3 | +3.2 |
| slides-off | 595.4 | 592.6 | -0.5 | 149.0 | 157.0 | +5.3 |
| one-rock | 252.7 | 249.7 | -1.2 | 81.6 | 82.0 | +0.5 |
| one-material | 610.1 | 605.9 | -0.7 | 164.8 | 169.6 | +2.9 |
| all-three | 262.2 | 260.2 | -0.8 | 84.4 | 85.2 | +1.0 |
| layers-only | 603.4 | 599.7 | -0.6 | 147.8 | 156.2 | +5.7 |
| cover-only | 252.7 | 249.4 | -1.3 | 80.6 | 81.2 | +0.7 |
| slides-only | 262.4 | 260.1 | -0.9 | 83.8 | 85.6 | +2.2 |

## Against real land again

The comparison of S36 with the same regions and code, our maps now those above (1000 yr, 1 Myr).

512 cells:

| measure | ours g=0 | ours g=1 | Oregon Coast Range | San Gabriel Mts | Appalachian Plateau | Betic hills | Ticino Alps (glaciated) | real range (unglaciated) | ours g=0 against the range |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| sea km2 | 4 | 4 | 124 | 0 | 0 | 0 | 0 | - | - |
| filled depressions km2 | 1.4 | 8.6 | 198.9 | 32.9 | 154.6 | 18.5 | 33.6 | 18.5 to 198.9 | below |
| level dry land % | 0.11 | 0.06 | 0.00 | 0.03 | 0.00 | 0.00 | 1.42 | 0.00 to 0.03 | above |
| mean height m | 650 | 717 | 251 | 1048 | 453 | 800 | 1579 | 251 to 1048 | inside |
| relief m | 1550 | 1567 | 864 | 2771 | 653 | 2112 | 3166 | 653 to 2771 | inside |
| hypsometric integral | 0.419 | 0.457 | 0.291 | 0.350 | 0.398 | 0.355 | 0.438 | 0.291 to 0.398 | above |
| slope, median | 0.397 | 0.354 | 0.332 | 0.232 | 0.244 | 0.184 | 0.559 | 0.184 to 0.332 | above |
| slope, 95th percentile | 1.442 | 1.460 | 0.611 | 0.689 | 0.511 | 0.480 | 1.060 | 0.480 to 0.689 | above |
| drainage density 1/km | 0.781 | 0.806 | 0.293 | 0.735 | 0.328 | 0.715 | 0.517 | 0.293 to 0.735 | above |
| closed channel cells % | 100 | 99 | 90 | 92 | 85 | 91 | 82 | - | - |
| closed channel cells not downhill % | 0.7 | 0.7 | 0.0 | 0.1 | 0.0 | 0.0 | 4.5 | 0.0 to 0.1 | above |
| slope-area theta, all cells | 1.165 | 0.558 | 0.367 | 0.229 | 0.228 | 0.255 | 0.410 | 0.228 to 0.367 | above |
| theta, 1-30 km2 | 0.455 | 0.529 | 0.401 | 0.191 | 0.217 | 0.280 | 0.463 | 0.191 to 0.401 | above |
| theta, 1-30 km2, 1 km reach | 0.456 | 0.480 | 0.506 | 0.153 | 0.342 | 0.214 | 0.404 | 0.153 to 0.506 | inside |
| steepness ksn (theta 0.45) | 72.7 | 74.2 | 42.8 | 44.0 | 32.4 | 45.0 | 181.0 | 32.4 to 45.0 | above |
| Hack exponent h | 0.549 | 0.545 | 0.591 | 0.478 | 0.613 | 0.531 | 0.483 | 0.478 to 0.613 | inside |
| Hack length at 10 km2, km | 6.67 | 6.93 | 6.03 | 7.08 | 6.27 | 6.93 | 5.66 | 6.03 to 7.08 | inside |

256 cells:

| measure | ours g=0 | ours g=1 | Oregon Coast Range | San Gabriel Mts | Appalachian Plateau | Betic hills | Ticino Alps (glaciated) | real range (unglaciated) | ours g=0 against the range |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| sea km2 | 9 | 8 | 117 | 0 | 0 | 0 | 0 | - | - |
| filled depressions km2 | 1.6 | 0.4 | 220.4 | 28.9 | 215.2 | 18.9 | 35.6 | 18.9 to 220.4 | below |
| level dry land % | 0.07 | 0.01 | 0.00 | 0.02 | 0.00 | 0.00 | 1.26 | 0.00 to 0.02 | above |
| mean height m | 597 | 698 | 251 | 1047 | 456 | 801 | 1578 | 251 to 1047 | inside |
| relief m | 1511 | 1557 | 862 | 2739 | 641 | 2105 | 3131 | 641 to 2739 | inside |
| hypsometric integral | 0.395 | 0.448 | 0.292 | 0.353 | 0.403 | 0.356 | 0.442 | 0.292 to 0.403 | inside |
| slope, median | 0.364 | 0.319 | 0.235 | 0.180 | 0.170 | 0.142 | 0.517 | 0.142 to 0.235 | above |
| slope, 95th percentile | 1.099 | 1.185 | 0.450 | 0.593 | 0.402 | 0.397 | 0.947 | 0.397 to 0.593 | above |
| drainage density 1/km | 0.701 | 0.723 | 0.353 | 0.750 | 0.363 | 0.687 | 0.525 | 0.353 to 0.750 | inside |
| closed channel cells % | 99 | 99 | 90 | 91 | 83 | 91 | 80 | - | - |
| closed channel cells not downhill % | 0.4 | 0.1 | 0.0 | 0.0 | 0.0 | 0.0 | 3.7 | 0.0 to 0.0 | above |
| slope-area theta, all cells | 1.315 | 0.535 | 0.349 | 0.216 | 0.230 | 0.257 | 0.413 | 0.216 to 0.349 | above |
| theta, 1-30 km2 | 0.457 | 0.398 | 0.354 | 0.146 | 0.266 | 0.256 | 0.441 | 0.146 to 0.354 | above |
| theta, 1-30 km2, 1 km reach | 0.435 | 0.422 | 0.469 | 0.070 | 0.323 | 0.190 | 0.367 | 0.070 to 0.469 | inside |
| steepness ksn (theta 0.45) | 77.0 | 82.2 | 37.7 | 44.0 | 29.7 | 48.1 | 188.8 | 29.7 to 48.1 | above |
| Hack exponent h | 0.576 | 0.549 | 0.604 | 0.469 | 0.632 | 0.539 | 0.501 | 0.469 to 0.632 | inside |
| Hack length at 10 km2, km | 5.84 | 6.04 | 5.68 | 6.74 | 5.88 | 6.40 | 5.35 | 5.68 to 6.74 | inside |

Changes from S36: the median slope is 1.2 to 2.2 times the real range at 100 m (it was 2 to 4) and 1.5 to 2.6 at 200 m; the 95th percentile is still 2 to 3 times too steep. The hypsometric integral at 100 m is now just above the range at `g = 0` (0.42). Concavity over 1 to 30 km² fell from about 0.58 to 0.46, and channel steepness `ksn` rose further above the range (73 to 77 against 30 to 48).

## How to run it

    cmake --build --preset release
    tools/.venv/bin/python tools/python/study_sediment.py --out out/time-step/study3
    tools/.venv/bin/python -I tools/python/compare_real_land.py --ours out/time-step/study3 --out out/time-step/compare-out

The throwaway substep code is not committed.
