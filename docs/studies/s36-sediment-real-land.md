# S36: sediment study and comparison with real land

**The numbers here are those of S36's rule.** The time-step dependence it found has since been fixed, which changed the results with the default config; see `time-step.md`. For today's default config see `s43-study.md`.

Run on 2026-12-08, release build, on the development machine. The measures are defined in `tools/python/landform.py`, the cases in the docstrings of the two scripts.

## How to run it

    cmake --build --preset release
    tools/.venv/bin/python tools/python/study_sediment.py
    tools/.venv/bin/python -I tools/python/compare_real_land.py

The first makes many long runs, three at a time, and writes their snapshots to `out/s36/sediment/` with `tables.md` and `sediment.png`; segments already there are not run again. The second needs the first, downloads the elevation tiles to `out/s36/dem/` and writes `tables.md`, `curves-512.png`, `curves-256.png` and `hillshades.png` to `out/s36/compare/`. Nothing under `out/` is committed.

## Sediment study

`configs/default.toml` (51.2 km, seed 1, four outlet edges, rock layers, two materials, landslides, deltas) with only `nx`, `ny`, `dt_yr`, `g` and `g_sediment` changed, for 1 Myr: 256² and 512² at 500, 1000, 2000 and 5000 yr, 1024² at 1000 yr, each at `g = g_sediment = 0` (the default) and 1. No case was refused.

### Findings

- **The model depends strongly on the time step, and is not converged at any step tried.** Mean dry height at 1 Myr (256², `g = 0`) is 567, 525, 455 and 359 m at 500, 1000, 2000 and 5000 yr; at 512² 597, 530, 461 and 419 m. The default step, 1000 yr, differs from 500 yr by 7 to 11 % at `g = 0`. `g = 1` spreads less (512²: 677, 632, 584, 551 m). S27's one-material model agreed within 1 % up to 2000 yr at 100 m.
- **The cause is the rock layers and the softer sediment, not the landslides** (table below). With landslides off, one rock and one material together, 500 and 5000 yr agree within 1 %. A likely mechanism, not proven: a cell keeps for a whole step the `k` of the rock and cover it starts it on (`sim/erosion.hpp`, THE TWO MATERIALS; `sim/geology.hpp`), so a long step cuts into hard rock at the soft rock's rate, and into rock under a cover at the cover's.
- **Cell size** matters less here than the step: at 1000 yr, mean height 525, 530 and 588 m at 200, 100 and 50 m (`g = 0`). Landslide volume does depend on it (91, 196 and 191 × 10⁹ m³), as S35 expected.
- **The sea fills.** From about 887 km² to about 12 km² or less by 400 to 800 kyr, sooner with longer steps and later with `g = 1`. The maps at 1 Myr are land with flat plains where the sea was.
- **Lakes** shrink from 130 to 165 km² at the start to mostly under 10 km² within 200 kyr, then come and go: single checkpoints reach 57 km² (1024², `g = 1`).
- **Not steady at 1 Myr:** "balance" (rock out over rock in, last 100 kyr) is 0.47 to 0.99, and mean height still rises in most runs.
- **Deposition (`g = 1`)** leaves the land higher (512², 1000 yr: mean 632 m against 530) and less is exported (542 against 804 × 10⁹ m³). What the run counts as river deposits on dry land is small (under 1.7 × 10⁹ m³ against about 125 × 10⁹ kept by deltas); most of the effect is slower net erosion.

### What the time step's effect comes from


| variant | mean m, 500 yr | mean m, 5000 yr | change % | S*sqrt(A), 500 yr | S*sqrt(A), 5000 yr | change % |
| --- | --- | --- | --- | --- | --- | --- |
| the config | 567.1 | 359.2 | -36.7 | 160.3 | 65.1 | -59.4 |
| slides-off | 566.1 | 320.3 | -43.4 | 142.6 | 60.7 | -57.4 |
| one-rock | 253.1 | 217.4 | -14.1 | 81.2 | 68.8 | -15.3 |
| one-material | 606.2 | 489.9 | -19.2 | 170.1 | 119.4 | -29.8 |
| all-three | 262.2 | 260.2 | -0.8 | 84.4 | 85.2 | +1.0 |

### At 1 Myr


`g = 0`:

| measure | 256, 500 yr | 256, 1000 yr | 256, 2000 yr | 256, 5000 yr | 512, 500 yr | 512, 1000 yr | 512, 2000 yr | 512, 5000 yr | 1024, 1000 yr |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| mean m | 567.1 | 524.6 | 455.3 | 359.2 | 597.0 | 530.1 | 461.1 | 419.0 | 588.0 |
| relief m | 1509 | 1492 | 1435 | 1263 | 1551 | 1533 | 1480 | 1403 | 1556 |
| theta | 1.397 | 1.226 | 1.416 | 1.290 | 1.246 | 1.167 | 1.309 | 1.292 | 1.084 |
| S*sqrt(A) m | 160.3 | 140.9 | 103.4 | 65.1 | 146.6 | 108.9 | 80.5 | 63.4 | 98.8 |
| density 1/km | 0.709 | 0.702 | 0.709 | 0.689 | 0.797 | 0.774 | 0.751 | 0.725 | 0.817 |
| sea km2 | 8.4 | 7.8 | 7.8 | 7.8 | 4.0 | 4.8 | 4.0 | 4.0 | 2.6 |
| land gained km2 | 879.5 | 880.0 | 880.0 | 880.0 | 883.2 | 882.4 | 883.2 | 883.2 | 884.6 |
| covered sea km2 | 0.6 | 0.0 | 0.0 | 0.0 | 0.1 | 0.8 | 0.1 | 0.0 | 0.6 |
| lake km2 | 1.72 | 3.04 | 5.12 | 19.44 | 2.06 | 5.61 | 10.12 | 19.15 | 3.81 |
| lake volume 1e9 m3 | 0.002 | 0.036 | 0.048 | 0.331 | 0.013 | 0.046 | 0.093 | 0.098 | 0.016 |
| sediment 1e9 m3 | 84.26 | 84.92 | 85.97 | 88.03 | 86.54 | 87.13 | 88.04 | 89.23 | 88.11 |
| river deposits 1e9 m3 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| lakes kept 1e9 m3 | 8.41 | 11.25 | 14.91 | 18.38 | 16.59 | 21.82 | 23.72 | 18.23 | 13.62 |
| deltas kept 1e9 m3 | 131.0 | 131.7 | 133.2 | 135.5 | 129.2 | 131.3 | 133.2 | 136.6 | 129.0 |
| slides cut 1e9 m3 | 63.07 | 90.81 | 139.46 | 185.26 | 133.14 | 196.46 | 243.38 | 213.67 | 191.17 |
| exported 1e9 m3 | 705.1 | 814.6 | 993.3 | 1242.3 | 628.5 | 803.8 | 982.9 | 1093.2 | 652.3 |
| balance | 0.691 | 0.812 | 0.942 | 0.985 | 0.653 | 0.784 | 0.847 | 0.841 | 0.614 |

`g = 1`:

| measure | 256, 500 yr | 256, 1000 yr | 256, 2000 yr | 256, 5000 yr | 512, 500 yr | 512, 1000 yr | 512, 2000 yr | 512, 5000 yr | 1024, 1000 yr |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| mean m | 671.5 | 642.4 | 598.4 | 522.8 | 676.6 | 631.8 | 584.4 | 550.7 | 666.2 |
| relief m | 1557 | 1556 | 1548 | 1487 | 1568 | 1565 | 1552 | 1521 | 1570 |
| theta | 0.524 | 0.532 | 0.580 | 0.538 | 0.592 | 0.577 | 0.558 | 0.573 | 0.591 |
| S*sqrt(A) m | 176.8 | 164.6 | 139.6 | 104.4 | 158.7 | 132.1 | 110.5 | 89.6 | 117.1 |
| density 1/km | 0.740 | 0.734 | 0.729 | 0.705 | 0.815 | 0.799 | 0.776 | 0.757 | 0.810 |
| sea km2 | 7.8 | 7.8 | 7.8 | 7.8 | 4.0 | 4.0 | 4.0 | 4.0 | 2.0 |
| land gained km2 | 880.0 | 880.0 | 880.0 | 880.0 | 883.2 | 883.2 | 883.2 | 883.2 | 885.2 |
| covered sea km2 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 |
| lake km2 | 1.04 | 1.60 | 7.04 | 25.04 | 4.01 | 10.63 | 19.14 | 31.09 | 25.45 |
| lake volume 1e9 m3 | 0.017 | 0.023 | 0.113 | 0.318 | 0.013 | 0.061 | 0.109 | 0.134 | 0.015 |
| sediment 1e9 m3 | 87.98 | 89.14 | 91.13 | 94.09 | 90.05 | 91.04 | 92.38 | 93.98 | 91.56 |
| river deposits 1e9 m3 | 1.34 | 1.54 | 1.66 | 1.50 | 0.92 | 0.91 | 0.89 | 0.71 | 0.39 |
| lakes kept 1e9 m3 | 12.18 | 16.74 | 23.11 | 28.84 | 16.26 | 22.05 | 23.84 | 19.27 | 11.90 |
| deltas kept 1e9 m3 | 123.1 | 124.8 | 126.4 | 129.4 | 122.6 | 124.1 | 127.5 | 130.4 | 123.1 |
| slides cut 1e9 m3 | 64.33 | 88.44 | 127.09 | 189.56 | 122.29 | 173.92 | 217.03 | 210.61 | 175.36 |
| exported 1e9 m3 | 434.8 | 509.9 | 624.9 | 825.8 | 422.5 | 542.1 | 668.4 | 759.6 | 462.4 |
| balance | 0.470 | 0.553 | 0.660 | 0.779 | 0.472 | 0.573 | 0.640 | 0.657 | 0.472 |

### Over time, at 1000 yr


**sea km2**

| g | cells | dt yr | 0 kyr | 100 kyr | 200 kyr | 300 kyr | 400 kyr | 500 kyr | 600 kyr | 700 kyr | 800 kyr | 900 kyr | 1000 kyr |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | 256 | 1000 | 887.8 | 496.7 | 326.6 | 207.6 | 133.8 | 42.9 | 9.3 | 8.9 | 8.5 | 8.1 | 7.8 |
| 0 | 512 | 1000 | 887.2 | 529.4 | 333.9 | 238.8 | 142.8 | 68.7 | 5.8 | 5.7 | 5.5 | 5.3 | 4.8 |
| 0 | 1024 | 1000 | 887.2 | 540.1 | 349.0 | 252.8 | 164.5 | 98.7 | 3.4 | 2.8 | 2.7 | 2.7 | 2.6 |
| 1 | 256 | 1000 | 887.8 | 550.1 | 367.8 | 283.0 | 196.4 | 134.3 | 92.1 | 8.9 | 8.5 | 8.1 | 7.8 |
| 1 | 512 | 1000 | 887.2 | 561.2 | 367.3 | 291.8 | 211.6 | 133.7 | 85.8 | 4.5 | 4.3 | 4.1 | 4.0 |
| 1 | 1024 | 1000 | 887.2 | 573.8 | 373.0 | 290.5 | 221.2 | 137.1 | 98.2 | 5.6 | 2.1 | 2.1 | 2.0 |

**land gained km2**

| g | cells | dt yr | 0 kyr | 100 kyr | 200 kyr | 300 kyr | 400 kyr | 500 kyr | 600 kyr | 700 kyr | 800 kyr | 900 kyr | 1000 kyr |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | 256 | 1000 | 0.0 | 387.8 | 561.2 | 680.1 | 754.0 | 844.9 | 878.6 | 878.9 | 879.4 | 879.7 | 880.0 |
| 0 | 512 | 1000 | 0.0 | 357.8 | 551.3 | 648.4 | 744.4 | 818.5 | 881.4 | 881.5 | 881.8 | 881.9 | 882.4 |
| 0 | 1024 | 1000 | 0.0 | 345.0 | 538.2 | 634.2 | 722.6 | 788.3 | 883.8 | 884.4 | 884.5 | 884.5 | 884.6 |
| 1 | 256 | 1000 | 0.0 | 335.1 | 520.0 | 604.8 | 691.0 | 753.6 | 795.8 | 878.9 | 879.4 | 879.7 | 880.0 |
| 1 | 512 | 1000 | 0.0 | 324.0 | 517.8 | 595.4 | 673.5 | 753.5 | 801.5 | 882.7 | 883.0 | 883.1 | 883.2 |
| 1 | 1024 | 1000 | 0.0 | 308.3 | 514.2 | 596.6 | 664.8 | 748.5 | 789.0 | 874.8 | 885.1 | 885.1 | 885.2 |

**covered sea km2**

| g | cells | dt yr | 0 kyr | 100 kyr | 200 kyr | 300 kyr | 400 kyr | 500 kyr | 600 kyr | 700 kyr | 800 kyr | 900 kyr | 1000 kyr |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | 256 | 1000 | 0.0 | 167.8 | 154.0 | 132.2 | 110.4 | 33.3 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 |
| 0 | 512 | 1000 | 0.0 | 143.5 | 130.9 | 150.6 | 119.6 | 63.0 | 1.2 | 1.2 | 1.2 | 1.2 | 0.8 |
| 0 | 1024 | 1000 | 0.0 | 87.0 | 101.9 | 130.6 | 125.5 | 91.3 | 1.1 | 0.6 | 0.6 | 0.6 | 0.6 |
| 1 | 256 | 1000 | 0.0 | 144.2 | 128.2 | 125.8 | 114.3 | 100.6 | 79.8 | 0.0 | 0.0 | 0.0 | 0.0 |
| 1 | 512 | 1000 | 0.0 | 110.0 | 98.1 | 127.0 | 119.0 | 93.3 | 78.3 | 0.0 | 0.0 | 0.0 | 0.0 |
| 1 | 1024 | 1000 | 0.0 | 100.9 | 89.3 | 105.2 | 112.3 | 91.6 | 90.5 | 3.2 | 0.0 | 0.0 | 0.0 |

**lake km2**

| g | cells | dt yr | 0 kyr | 100 kyr | 200 kyr | 300 kyr | 400 kyr | 500 kyr | 600 kyr | 700 kyr | 800 kyr | 900 kyr | 1000 kyr |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | 256 | 1000 | 128.88 | 9.52 | 1.00 | 0.56 | 4.08 | 45.92 | 1.92 | 1.64 | 3.44 | 2.24 | 3.04 |
| 0 | 512 | 1000 | 152.52 | 3.93 | 5.84 | 4.60 | 1.63 | 27.90 | 4.35 | 4.37 | 4.49 | 5.10 | 5.61 |
| 0 | 1024 | 1000 | 164.18 | 20.54 | 2.33 | 3.21 | 5.29 | 6.21 | 8.08 | 4.06 | 4.02 | 3.97 | 3.81 |
| 1 | 256 | 1000 | 128.88 | 14.84 | 4.24 | 2.32 | 4.68 | 1.64 | 1.20 | 10.28 | 3.32 | 4.80 | 1.60 |
| 1 | 512 | 1000 | 152.52 | 15.17 | 5.37 | 2.24 | 7.64 | 10.29 | 11.39 | 31.60 | 26.80 | 15.14 | 10.63 |
| 1 | 1024 | 1000 | 164.18 | 21.48 | 9.09 | 1.89 | 5.41 | 18.19 | 21.30 | 57.25 | 35.74 | 34.74 | 25.45 |

**lake volume 1e9 m3**

| g | cells | dt yr | 0 kyr | 100 kyr | 200 kyr | 300 kyr | 400 kyr | 500 kyr | 600 kyr | 700 kyr | 800 kyr | 900 kyr | 1000 kyr |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | 256 | 1000 | 1.722 | 0.113 | 0.001 | 0.001 | 0.001 | 0.005 | 0.035 | 0.025 | 0.024 | 0.013 | 0.036 |
| 0 | 512 | 1000 | 1.845 | 0.003 | 0.028 | 0.017 | 0.006 | 0.016 | 0.040 | 0.050 | 0.042 | 0.050 | 0.046 |
| 0 | 1024 | 1000 | 1.889 | 0.131 | 0.003 | 0.008 | 0.013 | 0.016 | 0.012 | 0.017 | 0.016 | 0.016 | 0.016 |
| 1 | 256 | 1000 | 1.722 | 0.158 | 0.000 | 0.000 | 0.011 | 0.015 | 0.012 | 0.021 | 0.023 | 0.108 | 0.023 |
| 1 | 512 | 1000 | 1.845 | 0.073 | 0.018 | 0.008 | 0.045 | 0.021 | 0.026 | 0.027 | 0.036 | 0.038 | 0.061 |
| 1 | 1024 | 1000 | 1.889 | 0.289 | 0.047 | 0.009 | 0.024 | 0.035 | 0.015 | 0.158 | 0.019 | 0.017 | 0.015 |

**sediment 1e9 m3**

| g | cells | dt yr | 0 kyr | 100 kyr | 200 kyr | 300 kyr | 400 kyr | 500 kyr | 600 kyr | 700 kyr | 800 kyr | 900 kyr | 1000 kyr |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | 256 | 1000 | 0.00 | 26.98 | 47.94 | 70.11 | 83.90 | 100.11 | 96.84 | 92.69 | 89.68 | 87.01 | 84.92 |
| 0 | 512 | 1000 | 0.00 | 20.16 | 40.49 | 64.07 | 82.37 | 99.35 | 100.24 | 95.87 | 92.45 | 89.45 | 87.13 |
| 0 | 1024 | 1000 | 0.00 | 15.53 | 34.84 | 56.38 | 77.47 | 93.09 | 102.04 | 97.66 | 93.88 | 90.75 | 88.11 |
| 1 | 256 | 1000 | 0.00 | 17.25 | 32.59 | 47.74 | 64.94 | 76.01 | 88.27 | 96.25 | 93.39 | 91.17 | 89.14 |
| 1 | 512 | 1000 | 0.00 | 14.00 | 29.38 | 45.55 | 65.08 | 78.52 | 92.28 | 99.10 | 95.97 | 93.29 | 91.04 |
| 1 | 1024 | 1000 | 0.00 | 11.60 | 26.83 | 42.27 | 61.15 | 77.02 | 89.99 | 100.37 | 97.11 | 94.16 | 91.56 |

**river deposits 1e9 m3**

| g | cells | dt yr | 0 kyr | 100 kyr | 200 kyr | 300 kyr | 400 kyr | 500 kyr | 600 kyr | 700 kyr | 800 kyr | 900 kyr | 1000 kyr |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | 256 | 1000 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 0 | 512 | 1000 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 0 | 1024 | 1000 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 1 | 256 | 1000 | 0.00 | 0.06 | 0.08 | 0.10 | 0.12 | 0.21 | 0.36 | 0.63 | 0.96 | 1.29 | 1.54 |
| 1 | 512 | 1000 | 0.00 | 0.03 | 0.05 | 0.05 | 0.07 | 0.12 | 0.21 | 0.35 | 0.51 | 0.70 | 0.91 |
| 1 | 1024 | 1000 | 0.00 | 0.02 | 0.03 | 0.03 | 0.04 | 0.06 | 0.09 | 0.14 | 0.21 | 0.29 | 0.39 |

**exported 1e9 m3**

| g | cells | dt yr | 0 kyr | 100 kyr | 200 kyr | 300 kyr | 400 kyr | 500 kyr | 600 kyr | 700 kyr | 800 kyr | 900 kyr | 1000 kyr |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | 256 | 1000 | 0.0 | 6.8 | 28.7 | 58.6 | 108.2 | 169.0 | 264.9 | 378.8 | 509.1 | 654.8 | 814.6 |
| 0 | 512 | 1000 | 0.0 | 5.0 | 22.7 | 50.4 | 97.3 | 160.2 | 254.8 | 371.6 | 503.1 | 648.4 | 803.8 |
| 0 | 1024 | 1000 | 0.0 | 3.6 | 17.7 | 43.1 | 81.5 | 137.3 | 211.0 | 308.6 | 415.3 | 530.3 | 652.3 |
| 1 | 256 | 1000 | 0.0 | 4.2 | 16.2 | 35.3 | 60.6 | 101.3 | 150.4 | 216.0 | 303.3 | 401.1 | 509.9 |
| 1 | 512 | 1000 | 0.0 | 2.8 | 13.2 | 33.1 | 60.9 | 104.8 | 159.0 | 231.2 | 324.8 | 428.6 | 542.1 |
| 1 | 1024 | 1000 | 0.0 | 2.2 | 11.0 | 29.7 | 54.8 | 92.0 | 140.9 | 200.4 | 281.1 | 368.6 | 462.4 |

**balance**

| g | cells | dt yr | 0 kyr | 100 kyr | 200 kyr | 300 kyr | 400 kyr | 500 kyr | 600 kyr | 700 kyr | 800 kyr | 900 kyr | 1000 kyr |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | 256 | 1000 | - | 0.035 | 0.111 | 0.152 | 0.252 | 0.309 | 0.487 | 0.579 | 0.662 | 0.741 | 0.812 |
| 0 | 512 | 1000 | - | 0.025 | 0.089 | 0.140 | 0.237 | 0.317 | 0.478 | 0.590 | 0.664 | 0.734 | 0.784 |
| 0 | 1024 | 1000 | - | 0.018 | 0.071 | 0.128 | 0.193 | 0.281 | 0.371 | 0.492 | 0.537 | 0.578 | 0.614 |
| 1 | 256 | 1000 | - | 0.021 | 0.061 | 0.097 | 0.128 | 0.207 | 0.250 | 0.333 | 0.444 | 0.497 | 0.553 |
| 1 | 512 | 1000 | - | 0.014 | 0.052 | 0.101 | 0.140 | 0.222 | 0.274 | 0.365 | 0.472 | 0.524 | 0.573 |
| 1 | 1024 | 1000 | - | 0.011 | 0.044 | 0.094 | 0.126 | 0.187 | 0.246 | 0.299 | 0.406 | 0.441 | 0.472 |

Every time step's rows are in `out/s36/sediment/tables.md`.


## Comparison with real land

**Data:** Copernicus GLO-30 DEM, from the AWS open-data copy (`copernicus-dem-30m`, no account). Produced using Copernicus WorldDEM-30 © DLR e.V. 2010-2014 and © Airbus Defence and Space GmbH 2014-2018 provided under COPERNICUS by the European Union and ESA; all rights reserved. The organisations in charge of the Copernicus programme by law or by delegation do not incur any liability for any use of the Copernicus WorldDEM-30.

**Regions**, each 51.2 km square: Oregon Coast Range (44.00 N, 123.85 W), San Gabriel Mountains (34.30 N, 117.95 W), Appalachian Plateau in West Virginia (38.40 N, 81.00 W), Betic hills near Almería (37.10 N, 2.40 W), and the Ticino Alps in Switzerland (46.35 N, 8.75 E). **The Ticino square was shaped by glaciers, which the model lacks**; it is a contrast, asked for by the user, and left out of the "real range". The centres were chosen from general knowledge of these areas.

**Same treatment:** cell means of the 30 m samples on a metric grid at 100 and 200 m, then our fill, routing and drainage (`lmcli route --heights`, four outlet edges). Ours are the study's maps at 1 Myr, 1000 yr steps, seed 1.

### Findings (against the four unglaciated regions)

- **Alike:** Hack's law (exponent 0.56 to 0.59 against 0.47 to 0.63, and the length at 10 km² inside the range) and the hypsometric integral at `g = 0` (0.35 against 0.29 to 0.40; at `g = 1`, 0.40 to 0.41, just above). Hack's law largely follows from how D8 paths fill a square, so agreement says little about the erosion.
- **Our hillslopes are 2 to 4 times too steep:** median slope 0.70 against 0.18 to 0.33 at 100 m, and 0.53 against 0.14 to 0.24 at 200 m. The 95th percentile, 1.4 to 1.5, sits at the hard rock's landslide limit (1.5); real land reaches 0.40 to 0.69. This holds under either way of resampling.
- **Channel concavity is higher than measured on the real squares,** but **the real values are not robust** at these cell sizes: they change with how the slope is taken and with the resampling (Appalachian Plateau at 100 m: 0.22 to 0.34), and the San Gabriel and Betic squares stay near 0.15 to 0.28, below what is usually reported for bedrock rivers (about 0.4 to 0.6, from background knowledge, not checked). Over 1 to 30 km² ours are 0.43 to 0.58 at 100 m, close to the `m/n = 0.5` the equations give.
- **Our theta over all cells (1.16 at 100 m and 1.21 at 200 m, `g = 0`) is not a concavity:** the plains where the sea filled have channel slopes near zero, which dominate a fit over single cells.
- **Real squares have far more closed depressions** (19 to 220 km² against 2 to 11). Taking the lowest sample instead of the mean removes only part of it (Appalachian, 100 m: 155 to 127 km²). The cause was not established; reservoirs, forest canopy over narrow valleys, bridges and averaging are candidates.
- **Channel steepness** (`ksn`) is somewhat above the real range, but it scales with the chosen `U / K` and the maps are not steady, so this says little.
- **Drainage density** at a fixed 1 km² is at or just above the top of the real range.
- **Ticino** is steeper than the other real squares (median slope 0.56, `ksn` 181 at 100 m). It is the nearest in slope to our maps, for a different reason.

### Tables

#### 512 cells

| measure | ours g=0 | ours g=1 | Oregon Coast Range | San Gabriel Mts | Appalachian Plateau | Betic hills | Ticino Alps (glaciated) | real range (unglaciated) | ours g=0 against the range |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| sea km2 | 5 | 4 | 124 | 0 | 0 | 0 | 0 | - | - |
| filled depressions km2 | 5.6 | 10.6 | 198.9 | 32.9 | 154.6 | 18.5 | 33.6 | 18.5 to 198.9 | below |
| level dry land % | 0.25 | 0.11 | 0.00 | 0.03 | 0.00 | 0.00 | 1.42 | 0.00 to 0.03 | above |
| mean height m | 530 | 632 | 251 | 1048 | 453 | 800 | 1579 | 251 to 1048 | inside |
| relief m | 1533 | 1565 | 864 | 2771 | 653 | 2112 | 3166 | 653 to 2771 | inside |
| hypsometric integral | 0.346 | 0.404 | 0.291 | 0.350 | 0.398 | 0.355 | 0.438 | 0.291 to 0.398 | inside |
| slope, median | 0.702 | 0.677 | 0.332 | 0.232 | 0.244 | 0.184 | 0.559 | 0.184 to 0.332 | above |
| slope, 95th percentile | 1.499 | 1.498 | 0.611 | 0.689 | 0.511 | 0.480 | 1.060 | 0.480 to 0.689 | above |
| drainage density 1/km | 0.774 | 0.799 | 0.293 | 0.735 | 0.328 | 0.715 | 0.517 | 0.293 to 0.735 | above |
| closed channel cells % | 100 | 99 | 90 | 92 | 85 | 91 | 82 | - | - |
| closed channel cells not downhill % | 1.8 | 1.3 | 0.0 | 0.1 | 0.0 | 0.0 | 4.5 | 0.0 to 0.1 | above |
| slope-area theta, all cells | 1.156 | 0.577 | 0.367 | 0.229 | 0.228 | 0.255 | 0.410 | 0.228 to 0.367 | above |
| theta, 1-30 km2 | 0.577 | 0.515 | 0.401 | 0.191 | 0.217 | 0.280 | 0.463 | 0.191 to 0.401 | above |
| theta, 1-30 km2, 1 km reach | 0.531 | 0.433 | 0.506 | 0.153 | 0.342 | 0.214 | 0.404 | 0.153 to 0.506 | above |
| steepness ksn (theta 0.45) | 50.4 | 61.4 | 42.8 | 44.0 | 32.4 | 45.0 | 181.0 | 32.4 to 45.0 | above |
| Hack exponent h | 0.569 | 0.564 | 0.591 | 0.478 | 0.613 | 0.531 | 0.483 | 0.478 to 0.613 | inside |
| Hack length at 10 km2, km | 6.57 | 6.76 | 6.03 | 7.08 | 6.27 | 6.93 | 5.66 | 6.03 to 7.08 | inside |

#### 512 cells: real heights by cell mean or by lowest sample

| measure (mean / lowest sample) | Oregon Coast Range | San Gabriel Mts | Appalachian Plateau | Betic hills | Ticino Alps (glaciated) |
| --- | --- | --- | --- | --- | --- |
| filled depressions km2 | 198.9 / 183.3 | 32.9 / 26.1 | 154.6 / 126.6 | 18.5 / 4.9 | 33.6 / 21.7 |
| slope, median | 0.332 / 0.304 | 0.232 / 0.202 | 0.244 / 0.227 | 0.184 / 0.166 | 0.559 / 0.544 |
| slope-area theta, all cells | 0.367 / 0.457 | 0.229 / 0.256 | 0.228 / 0.292 | 0.255 / 0.264 | 0.410 / 0.412 |
| theta, 1-30 km2 | 0.401 / 0.581 | 0.191 / 0.216 | 0.217 / 0.280 | 0.280 / 0.260 | 0.463 / 0.524 |
| theta, 1-30 km2, 1 km reach | 0.506 / 0.551 | 0.153 / 0.169 | 0.342 / 0.332 | 0.214 / 0.188 | 0.404 / 0.398 |
| steepness ksn (theta 0.45) | 42.8 / 32.0 | 44.0 / 46.3 | 32.4 / 25.0 | 45.0 / 43.6 | 181.0 / 164.9 |

#### 256 cells

| measure | ours g=0 | ours g=1 | Oregon Coast Range | San Gabriel Mts | Appalachian Plateau | Betic hills | Ticino Alps (glaciated) | real range (unglaciated) | ours g=0 against the range |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| sea km2 | 8 | 8 | 117 | 0 | 0 | 0 | 0 | - | - |
| filled depressions km2 | 3.0 | 1.6 | 220.4 | 28.9 | 215.2 | 18.9 | 35.6 | 18.9 to 220.4 | below |
| level dry land % | 0.14 | 0.05 | 0.00 | 0.02 | 0.00 | 0.00 | 1.26 | 0.00 to 0.02 | above |
| mean height m | 525 | 642 | 251 | 1047 | 456 | 801 | 1578 | 251 to 1047 | inside |
| relief m | 1492 | 1556 | 862 | 2739 | 641 | 2105 | 3131 | 641 to 2739 | inside |
| hypsometric integral | 0.351 | 0.413 | 0.292 | 0.353 | 0.403 | 0.356 | 0.442 | 0.292 to 0.403 | inside |
| slope, median | 0.525 | 0.502 | 0.235 | 0.180 | 0.170 | 0.142 | 0.517 | 0.142 to 0.235 | above |
| slope, 95th percentile | 1.407 | 1.437 | 0.450 | 0.593 | 0.402 | 0.397 | 0.947 | 0.397 to 0.593 | above |
| drainage density 1/km | 0.702 | 0.734 | 0.353 | 0.750 | 0.363 | 0.687 | 0.525 | 0.353 to 0.750 | inside |
| closed channel cells % | 99 | 99 | 90 | 91 | 83 | 91 | 80 | - | - |
| closed channel cells not downhill % | 0.6 | 0.4 | 0.0 | 0.0 | 0.0 | 0.0 | 3.7 | 0.0 to 0.0 | above |
| slope-area theta, all cells | 1.206 | 0.531 | 0.349 | 0.216 | 0.230 | 0.257 | 0.413 | 0.216 to 0.349 | above |
| theta, 1-30 km2 | 0.591 | 0.421 | 0.354 | 0.146 | 0.266 | 0.256 | 0.441 | 0.146 to 0.354 | above |
| theta, 1-30 km2, 1 km reach | 0.563 | 0.394 | 0.469 | 0.070 | 0.323 | 0.190 | 0.367 | 0.070 to 0.469 | above |
| steepness ksn (theta 0.45) | 64.8 | 76.5 | 37.7 | 44.0 | 29.7 | 48.1 | 188.8 | 29.7 to 48.1 | above |
| Hack exponent h | 0.589 | 0.570 | 0.604 | 0.469 | 0.632 | 0.539 | 0.501 | 0.469 to 0.632 | inside |
| Hack length at 10 km2, km | 5.68 | 5.97 | 5.68 | 6.74 | 5.88 | 6.40 | 5.35 | 5.68 to 6.74 | inside |

#### 256 cells: real heights by cell mean or by lowest sample

| measure (mean / lowest sample) | Oregon Coast Range | San Gabriel Mts | Appalachian Plateau | Betic hills | Ticino Alps (glaciated) |
| --- | --- | --- | --- | --- | --- |
| filled depressions km2 | 220.4 / 160.0 | 28.9 / 18.7 | 215.2 / 103.6 | 18.9 / 2.8 | 35.6 / 9.6 |
| slope, median | 0.235 / 0.187 | 0.180 / 0.146 | 0.170 / 0.135 | 0.142 / 0.119 | 0.517 / 0.488 |
| slope-area theta, all cells | 0.349 / 0.502 | 0.216 / 0.237 | 0.230 / 0.357 | 0.257 / 0.232 | 0.413 / 0.407 |
| theta, 1-30 km2 | 0.354 / 0.586 | 0.146 / 0.171 | 0.266 / 0.361 | 0.256 / 0.209 | 0.441 / 0.530 |
| theta, 1-30 km2, 1 km reach | 0.469 / 0.605 | 0.070 / 0.117 | 0.323 / 0.361 | 0.190 / 0.160 | 0.367 / 0.406 |
| steepness ksn (theta 0.45) | 37.7 / 26.2 | 44.0 / 47.5 | 29.7 / 19.5 | 48.1 / 46.2 | 188.8 / 158.0 |


### How the squares were made

- oregon, 512 cells: at least 12 samples a cell; shear up to 0.39 %; no tile (ocean): none
- sangabriel, 512 cells: at least 9 samples a cell; shear up to 0.28 %; no tile (ocean): none
- appalachia, 512 cells: at least 12 samples a cell; shear up to 0.32 %; no tile (ocean): none
- betics, 512 cells: at least 12 samples a cell; shear up to 0.31 %; no tile (ocean): none
- ticino, 512 cells: at least 12 samples a cell; shear up to 0.42 %; no tile (ocean): none
- oregon, 256 cells: at least 48 samples a cell; shear up to 0.39 %; no tile (ocean): none
- sangabriel, 256 cells: at least 42 samples a cell; shear up to 0.28 %; no tile (ocean): none
- appalachia, 256 cells: at least 48 samples a cell; shear up to 0.32 %; no tile (ocean): none
- betics, 256 cells: at least 48 samples a cell; shear up to 0.31 %; no tile (ocean): none
- ticino, 256 cells: at least 54 samples a cell; shear up to 0.42 %; no tile (ocean): none


The projection is sinusoidal about each square's centre; the shear above is the angle its meridians lean at the square's corners.

## Limits

- The elevation model is a surface model: trees and buildings are in the heights. Forested squares (Oregon, Appalachian) are affected most.
- Lakes and large rivers are flat in the data and are measured as ground unless the fill makes them lakes.
- Rivers entering a real square lose their upstream area at its edge. Slope against area and Hack's law use closed catchments only (80 to 100 % of channel cells), which also drops the largest rivers.
- One seed and one set of rates on our side; nothing was calibrated to a region. Uplift, erodibility and rain differ between the regions and from ours, so absolute heights, relief and steepness are not a test.
- Our maps have no inflow, no glaciers, no faults, and one uplift rate.
- The regions were not checked on a map for dams, mines or other human changes.
- The hillshades show a few odd smooth or rounded patches (seen in the San Gabriel and Ticino squares). The one looked at, in San Gabriel, is also in the raw 30 m tile, so the binning did not make it; what it is was not established.
- The time-step cause was narrowed down at 256² and `g = 0` only.

