# S43: the default config after M4b

Run on 2026-12-11, release build, on the development machine (mains power). It reruns M4's measurements with the default config as M4b left it: rough deltas (S41b) and new `k`, `k_sediment`, `hard_k_factor` and `D` (S42). No code changed.

**"M4" in the tables** is the same measurement on the config as M4 was tagged: the time-step step's runs (`time-step.md`), their comparison with real land (made in S39), and S39's plains.

## How to run it

    cmake --build --preset release
    tools/.venv/bin/python tools/python/study_sediment.py --out out/s43/sediment
    tools/.venv/bin/python -I tools/python/compare_real_land.py --ours out/s43/sediment --out out/s43
    tools/.venv/bin/python -I tools/python/study_plains.py --out out/s43/plains

The full tables are written to `tables.md` in `out/s43/sediment/`, `out/s43/compare/` and `out/s43/plains/` (not committed). Elevation tiles are those of S36 and S39 (linked, or downloaded again). S27's own script (`study_stream_power.py`) switches off rock layers, the second material and landslides, so it was not rerun; `study_sediment.py` makes the same comparison with them on. The `g = 0`, 1000 yr runs at 100 and 200 m match S42's chosen seed-1 runs bit for bit in every field.

## Findings

- **The time step matters again.** From 500 to 5000 yr, mean height at 1 Myr falls 4.9 % at 200 m and 6.4 % at 100 m (`g = 0`; M4: 0.4 and 0.3 %). The time-step step's targets (500 against 5000 yr within 5 %, against 1000 within 2 %) are missed at 100 m: 6.4 and 2.1 %. The main cause is S42's stronger creep, with the softer hard rock adding to it.
- **Cell size matters much more.** Mean height 336, 438 and 564 m at 200, 100 and 50 m: each halving adds about 30 % (M4: 9 and 7 %). Channel steepness now rises with finer cells (`S*sqrt(A)` 109, 139, 177 m; M4: 165, 156, 153), as S27 found where creep is strong.
- **Slopes are much nearer real ones**, as S42 set them to be; drainage density moved inside the real range. Channels are still steeper than real at 100 m, and just above the range at 200 m.
- **Landslides almost never happen now:** under a tenth of M4's volume. Creep holds slopes below the limits.
- **Plains:** straight reaches fell on the config's seed and seed 3 (10 points each), little on seed 2. Rivers still run side by side and do not merge as on the real plains.
- **Cost:** about 15 % more time per `lmcli run` at 4096², almost all of it creep's substeps; unchanged at 1024² at `g = 0` (+5 % at `g = 1`). Memory unchanged.

## Time step and cell size

At 1 Myr. Every case ran, none was refused.

| `g = 0` | 200 m M4 | 200 m now | 100 m M4 | 100 m now | 50 m M4 | 50 m now |
| --- | --- | --- | --- | --- | --- | --- |
| mean height m, 500 yr | 597.8 | 336.4 | 651.2 | 447.7 | - | - |
| mean height m, 1000 yr | 597.0 | 336.5 | 650.3 | 438.2 | 696.2 | 564.3 |
| mean height m, 2000 yr | 596.4 | 330.4 | 649.1 | 423.4 | - | - |
| mean height m, 5000 yr | 595.6 | 319.9 | 649.2 | 419.1 | - | - |
| `S*sqrt(A)` m, 1000 yr | 165 | 109 | 156 | 139 | 153 | 177 |
| relief m, 1000 yr | 1511 | 1163 | 1550 | 1285 | 1566 | 1445 |
| drainage density 1/km, 1000 yr | 0.701 | 0.660 | 0.781 | 0.703 | 0.822 | 0.684 |
| lake km², 1000 yr | 1.6 | 0.16 | 1.4 | 0.50 | 2.2 | 0.53 |
| landslides cut, 10⁹ m³ | 40.7 | 0.52 | 76.0 | 3.7 | 93.5 | 5.0 |
| exported, 10⁹ m³ | 628 | 1299 | 490 | 1041 | 369 | 713 |
| balance (rock out / in, last 100 kyr) | 0.59 | 0.94 | 0.48 | 0.84 | 0.38 | 0.66 |
| sea under 12 km² by, kyr | 600 | 400 | 700 | 500 | 800 | 600 |

| `g = 1` | 200 m M4 | 200 m now | 100 m M4 | 100 m now | 50 m M4 | 50 m now |
| --- | --- | --- | --- | --- | --- | --- |
| mean height m, 500 yr | 698.5 | 498.7 | 720.4 | 561.1 | - | - |
| mean height m, 1000 yr | 697.7 | 495.7 | 716.8 | 550.7 | 733.3 | 632.6 |
| mean height m, 5000 yr | 685.8 | 463.3 | 695.7 | 519.9 | - | - |
| change in mean height, 500 to 5000 yr % | -1.8 | -7.1 | -3.4 | -7.3 | - | - |
| change in exported rock, 500 to 5000 yr % | +11 | +11 | +26 | +15 | - | - |
| lake km², 5000 yr | 13.4 | 3.1 | 32.7 | 8.8 | - | - |

**What the time step's effect comes from** (200 m, `g = 0`, change in mean height from 500 to 5000 yr, %):

| variant | M4 | now |
| --- | --- | --- |
| the config | -0.4 | -4.9 |
| landslides off | -0.5 | -4.9 |
| uniform rock | -1.2 | -6.3 |
| sediment as hard as rock | -0.7 | -3.9 |
| all three | -0.8 | -1.9 |

So part of it is there with uniform rock, one material and no slides (-1.9 %), and more with the softer sediment (uniform rock: -6.3 %).

**What changed since M4:** `roughness`, `k` and `k_sediment`, `hard_k_factor` and `D`. A further diagnosis put `D`, `k` (both) or `hard_k_factor` back to M4's values, one at a time and all together, with the rest as today (a throwaway script on `study_runs.py`, in `out/s43/dt-cause/`).

| values | 200 m: mean m at 500, 5000 yr | change % | 100 m: mean m at 500, 5000 yr | change % |
| --- | --- | --- | --- | --- |
| today's | 336, 320 | -4.9 | 448, 419 | -6.4 |
| M4's `D` (0.01) | 311, 304 | -2.2 | 392, 393 | +0.3 |
| M4's `k` | 412, 394 | -4.6 | 526, 496 | -5.7 |
| M4's `hard_k_factor` (0.2) | 516, 505 | -2.0 | 583, 566 | -2.9 |
| all of M4's (rough deltas kept) | 599, 595 | -0.7 | 653, 650 | -0.4 |

- **The time step:** the strong creep (`D = 0.2`) is the main cause; at 100 m the old value removes the effect. `hard_k_factor = 0.5` adds to it: its old value more than halves the effect while `D` stays high. `k` has little to do with it, and roughness nothing. How creep and the time step interact was not shown.
- **Cell size** (200 to 100 m at 500 yr): today +33 %; with M4's `D` +26 %, `k` +27 %, `hard_k_factor` +13 %, all three +9 %. No one value explains it; `hard_k_factor` counts most.
- Both values were chosen in S42 for the match with real slopes, so changing them back would lose that.

**Not steady at 1 Myr,** though nearer than M4: balance 0.94, 0.84 and 0.66. Part of the cell-size difference may be how far from steady each map is.

## Against real land

`g = 0`, 1000 yr, seed 1, at 1 Myr. Real ranges are the four unglaciated regions of S36.

| measure | 100 m M4 | 100 m now | real, 100 m | 200 m M4 | 200 m now | real, 200 m |
| --- | --- | --- | --- | --- | --- | --- |
| mean height m | 650 | 438 | 251 to 1048 | 597 | 336 | 251 to 1047 |
| relief m | 1550 | 1285 | 653 to 2771 | 1511 | 1163 | 641 to 2739 |
| hypsometric integral | 0.419 | 0.341 | 0.291 to 0.398 | 0.395 | 0.289 | 0.292 to 0.403 |
| slope, median | 0.397 | 0.300 | 0.184 to 0.332 | 0.364 | 0.249 | 0.142 to 0.235 |
| slope, 95th percentile | 1.442 | 0.632 | 0.480 to 0.689 | 1.099 | 0.530 | 0.397 to 0.593 |
| hillslope slope, median | 0.474 | 0.330 | 0.199 to 0.347 | 0.469 | 0.284 | 0.163 to 0.252 |
| hillslope slope, 95th percentile | 1.464 | 0.647 | 0.487 to 0.698 | 1.144 | 0.547 | 0.408 to 0.607 |
| drainage density 1/km | 0.781 | 0.703 | 0.293 to 0.735 | 0.701 | 0.660 | 0.353 to 0.750 |
| filled depressions km² | 1.4 | 0.5 | 18.5 to 198.9 | 1.6 | 0.2 | 18.9 to 220.4 |
| theta, 1-30 km² | 0.455 | 0.560 | 0.191 to 0.401 | 0.457 | 0.571 | 0.146 to 0.354 |
| theta, 1-30 km², 1 km reach | 0.456 | 0.482 | 0.153 to 0.506 | 0.435 | 0.507 | 0.070 to 0.469 |
| steepness `ksn` | 72.7 | 63.5 | 32.4 to 45.0 | 77.0 | 50.1 | 29.7 to 48.1 |
| Hack exponent | 0.549 | 0.576 | 0.478 to 0.613 | 0.576 | 0.594 | 0.469 to 0.632 |
| Hack length at 10 km², km | 6.67 | 6.15 | 6.03 to 7.08 | 5.84 | 5.59 | 5.68 to 6.74 |

- **Moved towards real:** slopes, `ksn`, drainage density, and the hypsometric integral at 100 m.
- **Moved away:** filled depressions, still fewer; hypsometry and Hack length at 200 m, now just below the range.
- **Concavity** still cannot be judged: the real values change with the method (S36).
- The slope targets of S42 hold; they were set against the top of the range with a margin, so a median "above" the range at 200 m is within them.
- At `g = 1` the maps are higher and `ksn` is larger (81 and 75 at 100 and 200 m). Slopes are close to `g = 0` at 100 m; at 200 m the hillslope median is 0.336, above S42's target of 0.302, which was set at `g = 0`.

## Rivers on low ground

At 1 Myr, rivers from 10 km². Definitions as in S39.

| measure | 100 m M4 | 100 m now | 200 m M4 | 200 m now | real plains, 100 m |
| --- | --- | --- | --- | --- | --- |
| crossings per 10 km | 3.86 | 3.55 | 3.85 | 3.39 | 1.0 to 1.9 |
| largest river's share % | 56 | 73 | 59 | 60 | 47 to 83 |
| on straight reaches of 1 km % | 15 | 5 | 40 | 24 | 0 to 14 |
| on straight reaches of 2 km % | 3 | 1 | 18 | 9 | 0 to 3 |
| the same 1 km, off low ground % | 5 | 4 | 24 | 22 | - |
| sinuosity over 5 km | 1.335 | 1.374 | 1.231 | 1.301 | 1.29 to 1.37 |
| crossings per 10 km, rivers from 100 km² | 2.16 | 1.41 | 1.36 | 1.27 | 0.2 to 0.5 |

Other seeds at 100 m:

| seed | straight % M4 | straight % now | crossings M4 | crossings now |
| --- | --- | --- | --- | --- |
| config's | 15 | 5 | 3.86 | 3.55 |
| 2 | 19 | 17 | 3.08 | 3.03 |
| 3 | 31 | 21 | 3.75 | 2.82 |

M4b's check asks for fewer rivers side by side on plains: crossings fell a little (more on seed 3) and are still about twice the real ones. S39's limits on the comparison hold.

## Cost

`lmcli run`, generate included, the current binary with M4's config values (and `roughness = 0`) against today's, back to back, one run each:

| run | M4 values | today's | peak memory |
| --- | --- | --- | --- |
| 4096², 5 steps | 41.5 s | 48.1 s | 2.85 GiB both |
| 4096², 10 steps | 77.8 s | 89.4 s | 2.9 GiB both |
| 1024², 100 steps | 37.5 s | 37.3 s | 0.29 GiB both |
| 1024², 100 steps, `g = 1` | 63.1 s | 66.4 s | 0.30 GiB both |

At 4096² the difference is diffusion (3.3 to 14.5 s over 10 steps, 6 substeps) and deltas (0.6 to 1.1 s).

The app, `--play` at 4096² for 2 minutes (11 pictures), against S37:

| | S37 (M4) | now |
| --- | --- | --- |
| a picture every | 7.6 s | 9.4 s (longest 13.6) |
| step | 3.5 s | 4.9 s |
| copy, water, upload | 0.37, 3.66, 0.77 s | 0.39, 4.02, 0.79 s |
| peak memory | 4.85 GiB | 4.56 GiB |

## Limits

- One seed except for the plains, one set of rates, one map size in km.
- No cell finer than 50 m, and one time step there. S42's hillslope values were set at 100 and 200 m only.
- The maps are not steady at 1 Myr.
- One timing run each; the app figures are from 11 pictures and were not measured with M4's values on the same day.
