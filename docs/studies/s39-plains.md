# S39: rivers on low ground, and hillslopes

Run on 2026-12-10, release build, on the development machine. The measures are defined in `tools/python/landform.py` (`plain_measures`, `landform`), the cases and the classes of ground in the docstring of `tools/python/study_plains.py`.

The numbers are those of the config at M4; for today's see `s43-study.md`.

## How to run it

    cmake --build --preset release
    tools/.venv/bin/python -I tools/python/study_plains.py
    tools/.venv/bin/python -I tools/python/compare_real_land.py --ours out/time-step/study3 --out out/s39

The first makes the runs, downloads the elevation tiles to `out/s39/dem/` and writes `out/s39/tables.md`, `classes-512.png`, `classes-256.png` and `real.png`. Its runs take about 12 GB under `out/s39/runs/`, 5 GB of it the check with a snapshot every step. The second needs the time-step step's runs (`time-step.md`). Nothing under `out/` is committed.

## Finding

**The side-by-side rivers are on delta ground: former sea that rivers filled.** The suspected cause holds for the delta cones. Filled lake beds are a small part.

- **Where.** From 800 kyr, 90 to 92 % of our low ground is delta. Of the river cells on low ground at 1 Myr, 62 to 76 % are on delta and 12 to 27 % on former sea with under 1 m of sediment (three seeds). That second class is probably mostly delta that its rivers have cut through (inference). Dried lake beds hold 2 to 14 %, current lakes 3 to 9 %.
- **Side by side.** A transect crosses 3.1 to 3.9 rivers of 10 km² or more per 10 km at 100 m, against 1.0 to 1.9 on the real plains. For rivers of 100 km² or more it is 2.2 against 0.2 to 0.5 (config's seed). See the limits: the real figures are probably low, the second one most.
- **Straight.** 15 % of our low-ground river cells (19 % on delta) lie on a reach of 1 km or more in one of the 8 directions, against 4 % in Texas, 14 % in the Yazoo basin (most of whose river cells are on filled ground, which is routed in straight lines too), 0 % in Kansas, and 5 % off low ground on our own map. Seeds 2 and 3 give 19 and 31 %. At 200 m, 18 % are on reaches of 2 km or more against 2 to 6 %. The maps show it better than the numbers: long diagonals run side by side from where the rivers reach the old sea.
- **Not different from real land,** by these measures: the median sinuosity over 5 km, the junction angles over both branches, and the largest river's share on a transect. Our junctions follow each other more closely (median 1.5 km against 4.5 to 5.9, from about 30 junctions).
- **Current lakes** (what S40 would act on) hold 3 to 9 % of low-ground river cells at 1 Myr. The one exception seen: at 600 kyr and 100 m, a shallow lake (under 0.5 m) on the large eastern delta holds 16 % of them, with straight parallel rivers across it. At 200 m current lakes hold 2 %.

**Which measure to trust.** The share on straight reaches at 100 m is the cleanest sign: it has its own control, our own map off low ground (5 %). The crossing count is weaker: our transects lie on deltas right below the hills, the real ones span whole plains with trunks from outside, so part of the difference may be how many catchments leave the hills rather than a failure to merge. By the largest river's share, the most direct measure of merging, ours are not worse than real.

**What this does not show.** Our maps have hardly any low ground that is not delta, so the classes cannot separate the cone's shape from anything else our plains share. That the cone makes the rivers straight and parallel is an inference: the lines appear as the cone is laid down, run radially, and the same map off low ground is much less straight.

## The real plains

**Data:** USGS 3D Elevation Program, 1 arc-second DEM, bare earth, public domain; courtesy of the U.S. Geological Survey; tiles downloaded 2026-12-10. Cell means at 100 and 200 m, then our fill, routing and drainage with four outlet edges, as in S36.

**Squares,** 51.2 km each: Texas coastal plain (29.40 N, 96.45 W), Yazoo basin in Mississippi (33.55 N, 90.45 W), Kansas High Plains (39.40 N, 100.90 W, a case of real parallel rivers). The centres were chosen from general knowledge and a look at each hillshade.

**Rejected in a pilot** at 100 m, from the Copernicus GLO-30 surface model (centre; filled ground; share of river cells of 10 km² or more on it): the Taquari megafan (18.25 S, 55.55 W; 728 km², 70 %) and the Llanos in Casanare (5.20 N, 71.30 W; 678 km², 66 %), both with forest standing in the heights; the Turgay steppe (49.30 N, 63.30 E; 522 km², 69 %), without forest; the Chaco (24.30 S, 60.80 W; 855 km², 86 %); the Yazoo basin in this model (903 km², 89 %). A square in eastern Mongolia (46.90 N, 115.00 E) turned out to be hills. The user chose the three above (2026-12-10).

**Copernicus data** (the pilot, and the S36 regions under Hillslopes): produced using Copernicus WorldDEM-30 © DLR e.V. 2010-2014 and © Airbus Defence and Space GmbH 2014-2018 provided under COPERNICUS by the European Union and ESA; all rights reserved. The organisations in charge of the Copernicus programme by law or by delegation do not incur any liability for any use of the Copernicus WorldDEM-30.

## Limits

- **The real trunks come in from outside the square,** so their drainage area is too small: 58 to 83 % of the crossing area on the real transects is in catchments that touch the edge, ours 0 %. Large real rivers can fall under a threshold, which lowers the real crossing counts.
- **The real routing has artefacts of its own:** 30 to 87 % of the real squares' low-ground river cells are on filled ground (mostly shallow pits in the data), which D8 crosses in straight, axis-aligned lines. That is probably why the real squares have more links along rows and columns than ours.
- **The Yazoo basin is farmed,** with levees, ditches and many old river loops.
- **Our sample is small:** 210 to 430 km² of low ground against about 2500 (Kansas 1700 to 1900), about 130 km of transect against 2400 (Kansas 725), and about 30 junctions.
- Snapshots 10 kyr apart: a snapshot every step moves at most 3 points between classes (table below).
- One set of rates. Seeds 2 and 3 only at 100 m and 1 Myr.
- Low ground is a slope under 0.01, a loose bound: the delta cones are laid down at 0.001.
- "Straight" was added after the maps were seen.
- At 200 m a junction arm of 500 m is 2 or 3 cells, so those angles are mostly exactly 45°: only the 100 m angles say anything.

## All low ground

### 512 cells

| measure | ours 200 kyr | ours 400 kyr | ours 600 kyr | ours 800 kyr | ours 1000 kyr | Texas coastal plain | Yazoo basin | Kansas High Plains |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| low ground km2 | 143 | 116 | 192 | 219 | 210 | 2562 | 2599 | 1721 |
| river cells on it | 2388 | 2458 | 2597 | 2366 | 1996 | 6175 | 6739 | 4872 |
| transect km | 6 | 6 | 92 | 133 | 130 | 2405 | 2549 | 725 |
| crossings per 10 km | 12.50 | 3.51 | 4.80 | 3.92 | 3.86 | 1.78 | 1.90 | 1.03 |
| largest river's share % | 14 | 88 | 55 | 55 | 56 | 48 | 47 | 83 |
| crossing area not closed % | 0 | 0 | 0 | 0 | 0 | 60 | 75 | 79 |
| junction share % | 0.84 | 0.90 | 1.08 | 1.23 | 1.65 | 0.70 | 0.86 | 0.72 |
| junctions | 20 | 22 | 28 | 29 | 33 | 43 | 58 | 35 |
| junction spacing km | 6.43 | 4.86 | 1.45 | 2.03 | 1.47 | 4.54 | 4.46 | 5.92 |
| junction angle, each | 31 | 46 | 35 | 38 | 36 | 42 | 40 | 42 |
| angle, larger branch | 34 | 36 | 35 | 28 | 26 | 45 | 34 | 53 |
| angle, smaller branch | 31 | 54 | 39 | 56 | 49 | 39 | 42 | 38 |
| sinuosity over 5 km | 1.426 | 1.421 | 1.364 | 1.371 | 1.335 | 1.285 | 1.355 | 1.374 |
| links along rows or columns % | 39 | 35 | 37 | 36 | 35 | 55 | 58 | 53 |
| most used of 8 directions % | 19 | 19 | 22 | 22 | 24 | 31 | 23 | 35 |
| on straight reaches of 1 km % | 5 | 6 | 13 | 12 | 15 | 4 | 14 | 0 |
| on straight reaches of 2 km % | 0 | 1 | 2 | 2 | 3 | 1 | 3 | 0 |
| the same, 1 km, off low ground % | 3 | 4 | 5 | 4 | 5 | - | - | 0 |
| the same, 2 km, off low ground % | 0 | 0 | 0 | 0 | 0 | - | - | 0 |
| river cells on filled ground % | 3 | 3 | 18 | 6 | 4 | 47 | 87 | 36 |

### 256 cells

| measure | ours 200 kyr | ours 400 kyr | ours 600 kyr | ours 800 kyr | ours 1000 kyr | Texas coastal plain | Yazoo basin | Kansas High Plains |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| low ground km2 | 127 | 171 | 257 | 235 | 229 | 2555 | 2580 | 1855 |
| river cells on it | 923 | 1075 | 1117 | 1011 | 966 | 2954 | 2954 | 2218 |
| transect km | 0 | 37 | 143 | 139 | 140 | 2446 | 2539 | 980 |
| crossings per 10 km | - | 6.22 | 3.98 | 3.88 | 3.85 | 1.69 | 1.69 | 0.93 |
| largest river's share % | - | 51 | 66 | 65 | 59 | 50 | 50 | 88 |
| crossing area not closed % | - | 0 | 0 | 0 | 0 | 58 | 83 | 65 |
| junction share % | 1.52 | 2.70 | 3.31 | 3.46 | 2.80 | 1.49 | 2.20 | 1.58 |
| junctions | 14 | 29 | 37 | 35 | 27 | 44 | 65 | 35 |
| junction spacing km | - | 4.48 | 1.77 | 2.01 | 2.83 | 4.38 | 4.20 | 5.06 |
| junction angle, each | 45 | 41 | 45 | 45 | 45 | 38 | 45 | 36 |
| angle, larger branch | 45 | 41 | 45 | 45 | 37 | 34 | 45 | 34 |
| angle, smaller branch | 28 | 41 | 45 | 45 | 45 | 45 | 45 | 45 |
| sinuosity over 5 km | 1.273 | 1.236 | 1.232 | 1.243 | 1.231 | 1.224 | 1.283 | 1.232 |
| links along rows or columns % | 33 | 29 | 32 | 31 | 34 | 55 | 56 | 54 |
| most used of 8 directions % | 20 | 26 | 28 | 29 | 28 | 34 | 24 | 41 |
| on straight reaches of 1 km % | 24 | 36 | 38 | 39 | 40 | 19 | 30 | 14 |
| on straight reaches of 2 km % | 8 | 18 | 18 | 18 | 18 | 2 | 6 | 2 |
| the same, 1 km, off low ground % | 23 | 22 | 23 | 24 | 24 | - | - | 0 |
| the same, 2 km, off low ground % | 3 | 3 | 4 | 4 | 4 | - | - | 0 |
| river cells on filled ground % | 0 | 0 | 1 | 1 | 3 | 34 | 80 | 30 |

## Which ground

### 512 cells

| class | 200 kyr: area % | 200 kyr: rivers % | 400 kyr: area % | 400 kyr: rivers % | 600 kyr: area % | 600 kyr: rivers % | 800 kyr: area % | 800 kyr: rivers % | 1000 kyr: area % | 1000 kyr: rivers % |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| lake >= 0.5 m | 0 | 0 | 0 | 1 | 1 | 2 | 0 | 3 | 0 | 2 |
| lake < 0.5 m | 2 | 3 | 1 | 2 | 14 | 16 | 0 | 3 | 0 | 2 |
| dried lake bed | 28 | 18 | 15 | 14 | 4 | 7 | 4 | 7 | 3 | 8 |
| delta | 52 | 57 | 67 | 58 | 73 | 50 | 90 | 64 | 92 | 63 |
| former sea, bare | 8 | 16 | 8 | 22 | 5 | 23 | 3 | 22 | 3 | 23 |
| rest | 10 | 5 | 8 | 4 | 4 | 2 | 2 | 1 | 1 | 1 |

### 256 cells

| class | 200 kyr: area % | 200 kyr: rivers % | 400 kyr: area % | 400 kyr: rivers % | 600 kyr: area % | 600 kyr: rivers % | 800 kyr: area % | 800 kyr: rivers % | 1000 kyr: area % | 1000 kyr: rivers % |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| lake >= 0.5 m | 0 | 0 | 0 | 0 | 0 | 1 | 0 | 0 | 0 | 2 |
| lake < 0.5 m | 0 | 0 | 0 | 0 | 0 | 1 | 0 | 1 | 0 | 1 |
| dried lake bed | 21 | 16 | 7 | 8 | 3 | 6 | 3 | 6 | 2 | 5 |
| delta | 59 | 62 | 76 | 63 | 88 | 68 | 91 | 67 | 90 | 63 |
| former sea, bare | 10 | 17 | 9 | 25 | 5 | 21 | 5 | 25 | 6 | 27 |
| rest | 11 | 6 | 7 | 4 | 3 | 4 | 1 | 2 | 1 | 2 |

### 512 cells by class, 600 kyr

| measure | all | lake >= 0.5 m | lake < 0.5 m | dried lake bed | delta | former sea, bare | rest |
| --- | --- | --- | --- | --- | --- | --- | --- |
| low ground km2 | 192 | 1 | 27 | 7 | 141 | 9 | 7 |
| river cells on it | 2597 | 60 | 408 | 190 | 1293 | 585 | 61 |
| transect km | 92 | 0 | 27 | 1 | 63 | 0 | 0 |
| crossings per 10 km | 4.80 | - | 10.70 | 0.00 | 2.37 | - | - |
| largest river's share % | 55 | - | 79 | - | 53 | - | - |
| crossing area not closed % | 0 | - | 0 | - | 0 | - | - |
| junction share % | 1.08 | 1.67 | 2.70 | 0.53 | 0.85 | 0.51 | 1.64 |
| junctions | 28 | 1 | 11 | 1 | 11 | 3 | 1 |
| junction spacing km | 1.45 | - | 0.82 | - | - | - | - |
| junction angle, each | 35 | - | 30 | - | 53 | - | - |
| angle, larger branch | 35 | - | 31 | - | 39 | - | - |
| angle, smaller branch | 39 | - | 15 | - | 67 | - | - |
| sinuosity over 5 km | 1.364 | 1.316 | 1.228 | 1.423 | 1.385 | 1.433 | 1.364 |
| links along rows or columns % | 37 | 38 | 59 | 38 | 28 | 39 | 62 |
| most used of 8 directions % | 22 | 25 | 36 | 25 | 30 | 20 | 38 |
| on straight reaches of 1 km % | 13 | 0 | 31 | 2 | 15 | 3 | 2 |
| on straight reaches of 2 km % | 2 | 0 | 5 | 0 | 1 | 0 | 0 |
| the same, 1 km, off low ground % | 5 | - | - | - | - | - | - |
| the same, 2 km, off low ground % | 0 | - | - | - | - | - | - |
| river cells on filled ground % | 18 | 100 | 100 | 0 | 0 | 0 | 0 |

### 512 cells by class, 1000 kyr

| measure | all | lake >= 0.5 m | lake < 0.5 m | dried lake bed | delta | former sea, bare | rest |
| --- | --- | --- | --- | --- | --- | --- | --- |
| low ground km2 | 210 | 1 | 1 | 7 | 193 | 6 | 2 |
| river cells on it | 1996 | 46 | 41 | 168 | 1255 | 467 | 19 |
| transect km | 130 | 0 | 0 | 2 | 128 | 0 | 0 |
| crossings per 10 km | 3.86 | - | 0.00 | 0.00 | 3.92 | - | - |
| largest river's share % | 56 | - | - | - | 56 | - | - |
| crossing area not closed % | 0 | - | - | - | 0 | - | - |
| junction share % | 1.65 | 2.17 | 2.44 | 1.19 | 1.99 | 0.86 | 0.00 |
| junctions | 33 | 1 | 1 | 2 | 25 | 4 | 0 |
| junction spacing km | 1.47 | - | - | - | 1.47 | - | - |
| junction angle, each | 36 | - | - | - | 33 | - | - |
| angle, larger branch | 26 | - | - | - | 26 | - | - |
| angle, smaller branch | 49 | - | - | - | 45 | - | - |
| sinuosity over 5 km | 1.335 | 1.309 | 1.309 | 1.340 | 1.313 | 1.414 | 1.359 |
| links along rows or columns % | 35 | 43 | 51 | 44 | 34 | 33 | 53 |
| most used of 8 directions % | 24 | 30 | 24 | 22 | 30 | 19 | 47 |
| on straight reaches of 1 km % | 15 | 4 | 20 | 9 | 19 | 5 | 26 |
| on straight reaches of 2 km % | 3 | 0 | 2 | 0 | 4 | 1 | 0 |
| the same, 1 km, off low ground % | 5 | - | - | - | - | - | - |
| the same, 2 km, off low ground % | 0 | - | - | - | - | - | - |
| river cells on filled ground % | 4 | 100 | 100 | 0 | 0 | 0 | 0 |

## Other seeds (100 m, 1 Myr)

| seed | low ground km2 | crossings per 10 km | largest river's share % | sinuosity over 5 km | on straight reaches of 1 km % | river cells on filled ground % | rivers: lake >= 0.5 m % | rivers: lake < 0.5 m % | rivers: dried lake bed % | rivers: delta % | rivers: former sea, bare % | rivers: rest % |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| config's | 210 | 3.86 | 56 | 1.335 | 15 | 4 | 2 | 2 | 8 | 63 | 23 | 1 |
| 2 | 369 | 3.08 | 76 | 1.298 | 19 | 6 | 2 | 4 | 14 | 62 | 16 | 1 |
| 3 | 428 | 3.75 | 68 | 1.254 | 31 | 9 | 3 | 6 | 2 | 76 | 12 | 0 |

## A snapshot every step (200 m): river cells on low ground by class, %

| years between snapshots | kyr | lake >= 0.5 m | lake < 0.5 m | dried lake bed | delta | former sea, bare | rest |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 10000 | 200 | 0 | 0 | 16 | 62 | 17 | 6 |
| 10000 | 400 | 0 | 0 | 8 | 63 | 25 | 4 |
| 10000 | 600 | 1 | 1 | 6 | 68 | 21 | 4 |
| 10000 | 800 | 0 | 1 | 6 | 67 | 25 | 2 |
| 10000 | 1000 | 2 | 1 | 5 | 63 | 27 | 2 |
| 1000 | 200 | 0 | 0 | 16 | 61 | 17 | 6 |
| 1000 | 400 | 0 | 0 | 8 | 63 | 25 | 4 |
| 1000 | 600 | 1 | 1 | 8 | 68 | 21 | 3 |
| 1000 | 800 | 0 | 1 | 7 | 66 | 24 | 1 |
| 1000 | 1000 | 2 | 1 | 8 | 63 | 26 | 1 |

Every table, with the other times and the 1 and 100 km² thresholds, is in `out/s39/tables.md`.

## Hillslopes, for S42

S36's comparison again, on the current maps at 1 Myr, with slopes over hillslope cells only (under 1 km² of drainage and not low ground). Against the four unglaciated regions of S36 (`s36-sediment-real-land.md`):

- **Hillslope median:** ours is 1.4 to 2.4 times the real one at 100 m and 1.9 to 2.9 times at 200 m (`g = 0`).
- **Hillslope 95th percentile:** 2.1 to 3.0 times at 100 m, 1.9 to 2.8 times at 200 m.
- **Hard rock is most of it:** 71 to 77 % of our hillslope cells have hard rock at the surface (`g = 0`), with a median of 0.53 to 0.57. Soft rock's median (0.36 to 0.39) is also above the real range; sediment covers only 4 to 6 %.

### 512 cells

| measure | ours g=0 | ours g=1 | Oregon Coast Range | San Gabriel Mts | Appalachian Plateau | Betic hills | Ticino Alps (glaciated) | real range (unglaciated) | ours g=0 against the range |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| slope, median | 0.397 | 0.354 | 0.332 | 0.232 | 0.244 | 0.184 | 0.559 | 0.184 to 0.332 | above |
| slope, 95th percentile | 1.442 | 1.460 | 0.611 | 0.689 | 0.511 | 0.480 | 1.060 | 0.480 to 0.689 | above |
| hillslope slope, median | 0.474 | 0.430 | 0.347 | 0.272 | 0.252 | 0.199 | 0.583 | 0.199 to 0.347 | above |
| hillslope slope, 95th percentile | 1.464 | 1.474 | 0.616 | 0.698 | 0.515 | 0.487 | 1.075 | 0.487 to 0.698 | above |

| surface | map | share of hillslopes % | slope, median | slope, 95th percentile |
| --- | --- | --- | --- | --- |
| sediment | ours g=0 | 6 | 0.117 | 0.493 |
| soft rock | ours g=0 | 23 | 0.393 | 0.753 |
| hard rock | ours g=0 | 71 | 0.571 | 1.490 |
| sediment | ours g=1 | 7 | 0.154 | 0.467 |
| soft rock | ours g=1 | 34 | 0.282 | 0.753 |
| hard rock | ours g=1 | 59 | 0.672 | 1.496 |

### 256 cells

| measure | ours g=0 | ours g=1 | Oregon Coast Range | San Gabriel Mts | Appalachian Plateau | Betic hills | Ticino Alps (glaciated) | real range (unglaciated) | ours g=0 against the range |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| slope, median | 0.364 | 0.319 | 0.235 | 0.180 | 0.170 | 0.142 | 0.517 | 0.142 to 0.235 | above |
| slope, 95th percentile | 1.099 | 1.185 | 0.450 | 0.593 | 0.402 | 0.397 | 0.947 | 0.397 to 0.593 | above |
| hillslope slope, median | 0.469 | 0.423 | 0.252 | 0.233 | 0.183 | 0.163 | 0.550 | 0.163 to 0.252 | above |
| hillslope slope, 95th percentile | 1.144 | 1.235 | 0.456 | 0.607 | 0.408 | 0.408 | 0.966 | 0.408 to 0.607 | above |

| surface | map | share of hillslopes % | slope, median | slope, 95th percentile |
| --- | --- | --- | --- | --- |
| sediment | ours g=0 | 4 | 0.058 | 0.422 |
| soft rock | ours g=0 | 20 | 0.361 | 0.729 |
| hard rock | ours g=0 | 77 | 0.534 | 1.202 |
| sediment | ours g=1 | 5 | 0.083 | 0.334 |
| soft rock | ours g=1 | 24 | 0.223 | 0.725 |
| hard rock | ours g=1 | 70 | 0.577 | 1.320 |
