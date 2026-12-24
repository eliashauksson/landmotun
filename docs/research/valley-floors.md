# Valley floors and plains: what rivers can build, and what they cannot

Research and measurements for the first large-scale milestone (rivers that build valley floors and plains), plan session of 2026-12-20. It continues `m4b-m4c-methods.md` (S38) and `s47a-braiding.md`, and does not repeat them.

**How this was checked:** four AI agents each read the sources for one question. Their notes, their scripts and the source texts are in `out/valley/` (not committed). The writer measured today's program (section 1) and compared the claims marked "checked" in the table near the end with the saved source texts. No human has checked any of it.

Marks, as in S38: **shows** is a figure, measurement or test in a source. **claims** is a statement without one. **inference** is reasoning or arithmetic by an agent or the writer. `V1`, `V2`, ... point to the table "Claims later steps rely on".

## Summary

- **River deposition (`g`) does next to nothing since AF1, for two reasons** (measured, V1, V2). 77 % of the rock that goes down the rivers is handed over by the hillsides and is no part of the flux the law sees. And the law lays sediment down only where a river is flatter than a slope set by its load, which mountain rivers are not by a factor of 5 to 15.
- **No deposition law of our kind keeps gravel on a river that cuts down** (V3). At steady uplift they make the river steeper by `(1 + g)^(1/n)` and store nothing. One law, SPACE, keeps a cover of decimetres (V4). Valleys fill in models only when out of balance: more load than the slope carries, a rising base level, sinking ground, or a dam (V6).
- **Real wide gravel floors in mountains are mostly not the river's own work** (V7 to V9): glacial troughs and their fill, valleys dammed by landslides, and deposition on gentle reaches. Sideways cutting by the river gives floors of tens of metres to a few hundred.
- **Sideways cutting gives floors narrower than a 100 m cell on all but the largest rivers** (V10, V14): about 7 to 19 m beyond the channel at 10 km², 40 to 116 m at 100 km², 150 to 470 m at 1000 km². The one grid method that widens valleys depends on the cell size and loses rock as coded (V11, V12). No 2D model was found that keeps a floor width per cell (V13).
- **Measured the same way, real land has floors of 100 m or more under 30 to 50 % of its rivers from 100 km², and our maps under 1 to 3 %** (section 1.4). This is the number the milestone can be checked with.
- **The straight rivers on a dried lake lie on a level bed that stays level for over 100 kyr** (section 1.3). This is a different cause from the delta cones of S39 and S41.
- **On delta ground rivers do not merge because the surface is smooth at the scale of kilometres** (V17 to V19). Waiting does not help, and the grid is not the main cause. A toy with roughness 3 km long and 3 m high takes 17 rivers to 7 within 10 km. In the program itself it does not work (section 1.5, tried 2026-12-21).
- **A floor width per river gives widths like the published ones** (section 1.6, tried 2026-12-21 on the saved worlds): medians of 60 to 210 m from 100 to 300 km², and 5 to 53 % of the river cells from 10 km² both steep enough to braid and with room for it, against about 1 % now. The floors are more even than real ones, and they lie on bare rock. With wide floors in soft rock and narrow ones in hard rock (section 1.7) the widths come close to the real squares, but are still too even.
- **The target differs by kind of plain** (V20, V21): one trunk along the axis on a filled lake; on ground that was delta, one river per feeding catchment, about 1 to 2 crossings per 10 km and not one trunk.
- **S47a's finding holds on three seeds and at 50, 100 and 200 m cells** (section 1.2).
- **The valley of the user's reference photo** is in the eastern Brooks Range, a glaciated range (V26). A river of that size exists on our 102 km map with seed 1; what it lacks is the floor.

## 1. Measured on today's program

All runs are the default config on a 102.4 km map (`width_m = 102400`), with a snapshot every 10 kyr: seeds 1, 2 and 3 at 1024² (100 m cells), seed 1 at 512² (200 m) and at 2048² (50 m). The scripts are throwaway and in `out/valley/scripts/` (not committed): `runs.py` makes the runs, `measure.py` gives sections 1.2 and 1.3, `load.py` section 1.1, `floor.py` section 1.4, `picture.py` the maps. The real squares are those of `compare_real_land.py`, as `route_region` makes them (`out/s39/compare/maps/`).

### 1.1 Why `g = 1` deposits next to nothing

S47a's world with `g = g_sediment = 1` (512², 100 m, 300 kyr) was run one step further, and each river cell's loss, the flux that arrives at it and the rock handed over upstream of it were added up along the river tree.

- In that step the river cells lost 273 million m³ and the hillside cells 888 million m³. The hillsides' share, 77 %, is handed to the rivers and leaves the land (PASSING DOWN, `sim/channels.hpp`); it is no part of `Q`.
- The river cells are 0.20 of the cells upstream of a river cell, at every drainage area, so `g = 1` acts as 0.20. The share goes with the cell size: 0.40, 0.19 and 0.08 at 200, 100 and 50 m (an agent's script on the runs above; the 50 m world was a younger one).
- 78 river cells of 48 412 were raised, by 0.02 million m³ together.

The law deposits where a river's slope is below `S* = (g / N) Q / (k_sediment sqrt(A) dt)`, the slope at which the deposition term equals what the river law cuts from sediment (an explicit estimate, V2).

| Drainage area, km² | River cells | Median slope | `S*` as built | `S*` with the hillsides' rock in `Q` | Cells flatter than `S*`, as built | With the hillsides' rock |
|---|---|---|---|---|---|---|
| 0.05 to 0.2 | 22 490 | 0.219 | 0.0129 | 0.0508 | 0 % | 1 % |
| 0.2 to 1 | 10 859 | 0.091 | 0.0051 | 0.0231 | 0 % | 2 % |
| 1 to 3 | 6 077 | 0.058 | 0.0032 | 0.0141 | 0 % | 1 % |
| 3 to 10 | 4 489 | 0.032 | 0.0021 | 0.0089 | 0 % | 4 % |
| 10 to 30 | 2 334 | 0.016 | 0.0012 | 0.0054 | 0 % | 17 % |
| 30 to 100 | 1 585 | 0.0099 | 0.0007 | 0.0029 | 1 % | 24 % |
| 100 to 1000 | 578 | 0.0035 | 0.0004 | 0.0016 | 6 % | 45 % |

Along the largest river (47 km, 326 km² at its mouth) the bed is bare rock for 33 km and then 46 to 137 m of delta sediment, which the river still cuts by 0.2 to 0.3 m a step at slopes of 0.0003 to 0.0013.

So a larger `g` alone gives no gravel floors. With the hillsides' rock counted, the law would act on the lower reaches of the large rivers, which is where it builds plains with a slope of their own.

### 1.2 The room beside rivers, on other seeds and cell sizes

S47a's measures (river cells from 10 km² with a channel piece; the line is Leopold & Wolman's at 5 times the mean flow; room is the narrower side within 1 m of the bed), which S47a had only for seed 1 at 100 m.

| Run | Time, kyr | Room under 8 m | Over the line with room for four water widths | Bare rock under those over the line | Median room |
|---|---|---|---|---|---|
| Seed 1, 100 m | 210, 300, 500 | 57, 59, 64 % | 1.4, 1.2, 0.8 % | 98.0, 97.8, 99.2 % | 6.6, 6.3, 5.3 m |
| Seed 2, 100 m | 210, 300 | 66, 67 % | 1.3, 0.8 % | 97.9, 98.2 % | 5.2, 5.0 m |
| Seed 3, 100 m | 210, 300 | 67, 67 % | 1.5, 1.0 % | 97.9, 99.3 % | 5.4, 5.1 m |
| Seed 1, 200 m | 210, 300 | 52, 56 % | 2.1, 1.4 % | 99.7, 99.8 % | 7.6, 6.9 m |
| Seed 1, 50 m | 210, 300 | 62, 65 % | 1.9, 1.2 % | 89.3, 89.6 % | 5.6, 5.1 m |

The finding does not depend on the seed or the cell size: next to no river is steep enough to braid and has room, and those steep enough run on bare rock.

### 1.3 Rivers on low ground, and the level lake bed

S39's measures (`plain_measures`, `landform.py`) on all low ground, rivers from 10 km².

| Run | Time, kyr | Crossings per 10 km | On straight reaches of 1 km | Largest river's share |
|---|---|---|---|---|
| Seed 1, 100 m | 210, 300, 500 | 4.13, 3.76, 3.47 | 8.5, 6.2, 10.8 % | 71, 83, 71 % |
| Seed 2, 100 m | 210, 300 | 4.91, 4.36 | 2.0, 4.0 % | 68, 71 % |
| Seed 3, 100 m | 210, 300 | 2.73, 4.20 | 1.3, 4.0 % | 63, 62 % |
| Seed 1, 200 m | 210, 300 | 3.18, 3.56 | 19.9, 19.9 % | 80, 78 % |
| Seed 1, 50 m | 210, 300 | 3.18, 4.24 | 9.4, 6.0 % | 77, 81 % |
| Real plains (S39) | | 1.0 to 1.9 | 0 to 14 % | |

With rivers from 1 km², which is nearer what the app draws, the crossings are 6.2 to 9.2 per 10 km.

**The level lake bed.** On the seed 1 map a lake in the middle is 260 m deep at 150 kyr, 56 m at 180 kyr and full by 200 kyr. Its bed is then level to within 1 cm over 5 643 cells (56 km²) at 210 kyr, 5 390 at 250 kyr, 2 840 at 300 kyr, 288 at 400 kyr and 8 at 500 kyr. At 210 kyr it still holds water of millimetres, and from 220 kyr it is dry. Rivers cross it in straight rows and columns into one diagonal trunk, at every one of these times (`out/valley/pictures/n1024-s1-210-lake.png`, `-250-lake.png`, `-300-lake.png`). This is the map the user saw at 208 kyr (`STATUS.md`, Open questions).

Why it stays level (inference from the rules): a river without slope cuts nothing; the uplift is the same over the whole bed; creep moves nothing on level ground; and no river deposits on it (section 1.1). It is used up only from the outlet, as that cuts down, and from the sides. S39's classes hide it: while it holds millimetres of water it counts as "lake < 0.5 m", not as a dried bed.

### 1.4 Valley floor widths, ours against real land

No published method measures floors of one to three cells (V24), so this one was written for it (`floor.py`). At each river cell a line at right angles to the river (the direction to the cell three steps downstream) is sampled every half cell by bilinear interpolation. `W(H)` is the distance between the two points where the ground first is `H` above the cell's bed. A V valley has `W(2H) = 2 W(H)`, so the floor is `F = max(0, 2 W(5 m) - W(10 m))`: the width at 5 m less what straight walls would add. A cell counts if both sides rise 50 m above the bed within 1500 m (it is in a valley, not on a plain). Heights are cell means on both sides, so a floor narrower than about a cell is not seen.

Share of the river cells in a valley with a floor of 100 m or more, and the median floor, at 100 m cells:

| Drainage area, km² | Ours: seed 1 at 300 and 500 kyr, seeds 2 and 3 at 300 kyr | Oregon Coast Range | San Gabriel Mts | Appalachian Plateau | Betic hills | Ticino Alps (glaciated) |
|---|---|---|---|---|---|---|
| 10 to 30 | 1.4, 1.7, 1.2, 0.7 %; 0 m | 18 %; 15 m | 12 %; 4 m | 6 %; 22 m | 13 %; 12 m | 16 %; 4 m |
| 30 to 100 | 1.5, 1.9, 0.8, 0.5 %; 0 m | 11 %; 33 m | 15 %; 16 m | 10 %; 27 m | 19 %; 19 m | 13 %; 12 m |
| 100 to 300 | 1.3, 1.8, 1.4, 2.8 %; 0 m | 51 %; 100 m | 36 %; 52 m | 8 %; 14 m | 31 %; 72 m | 31 %; 41 m |
| 300 and more | 2.3, 4.4, 2.3 %, too few; 0 m | 72 %; 604 m | 68 %; 178 m | 3 %; 69 m | 53 %; 123 m | 56 %; 142 m |

- **Cell size.** Ours at 50 m: 1.3, 1.5, 1.5 and 2.3 % in the four bins; at 200 m: 1.7, 2.0, 1.5 and 1.8 %. The real squares at 200 m give 17 to 23 % at 10 to 30 km² and 19 to 29 % at 100 to 300 km² (Oregon, San Gabriel, Betics, Ticino). So the measure changes little with the cell size. (Not so, see the last point of this list.)
- **Near the bed our valleys are narrower too:** `W(5 m)` has a median of 34 to 39 m at 1 to 30 km² on our maps and 50 to 84 m on the real squares.
- **Limits.** The real squares are 51 km across, so their bins from 100 km² hold 35 to 475 river cells, and Oregon's largest rivers are tidal (slope 0). The real heights include tree tops (Copernicus GLO-30), which narrows floors measured in forest. A valley whose walls get steeper upwards counts as partly floored. Appalachia's rivers lie in narrow floors at every size.
- **What the measure reads where the floor is known** (added at S52, 2026-12-22). On made-up valleys with a flat floor and straight walls, a true floor of 100 m reads 33 to 70 m at 100 m cells, so "100 m or more" needs a true floor of 150 to 200 m there. At 50 m cells it reads 54 to 94 m. At 200 m cells the measure reads noise, so the figures at 200 m above say nothing. The real squares at 50 m cells have 62, 26, 9, 32 and 35 % of floors from 100 m at 100 to 300 km² (Oregon, San Gabriel, Appalachia, Betics, Ticino). The measure is now in `tools/python/landform_valleys.py`, and all figures are in `docs/studies/s52-valleys.md`.

### 1.5 Trial: roughness of kilometres on delta deposit (2026-12-21)

Option 1 of section 6, tried in the program with a throwaway patch (`out/valley/roughness-trial.patch`: lattice noise added to the offsets of ROUGHNESS, 3 km long and 3 m high). The 102.4 km map to 500 kyr, each run beside the same run without the patch. It was to work if the crossings fell toward 2 per 10 km or below, with pits under a few percent of the plain, at both cell sizes and with other step lengths. **It does not work.**

All low ground, rivers from 10 km²; without the patch, then with it:

| Run | Crossings per 10 km, 300 kyr | Crossings per 10 km, 500 kyr | Low ground under 0.5 m of water or more, 500 kyr |
|---|---|---|---|
| Seed 1, 100 m | 3.76, 3.85 | 3.47, 3.37 | 0.4, 0.3 % |
| Seed 2, 100 m | 4.36, 3.90 | 3.33, 3.17 | 0.1, 18.5 % |
| Seed 3, 100 m | 4.20, 2.97 | 3.03, 2.89 | 0.2, 47.4 % |
| Seed 1, 200 m | 3.56, 3.63 | 3.48, 3.41 | 0.0, 0.0 % |
| Seed 1, 100 m, steps of 500 yr | 4.51, 4.21 | 3.94, 3.54 | 0.6, 2.2 % |
| Seed 1, 100 m, steps of 5000 yr | 3.76, 3.75 | 3.81, 3.41 | 5.9, 4.6 % |

- **Crossings** fall in all six pairs at 500 kyr, by 0.2 on average, and stay at 2.9 to 3.5.
- **Straight reaches**, S39's cleaner measure (river cells on low ground on a reach of 1 km or more in one of the 8 directions), at 500 kyr without and with the bumps: 10.8 → 14.1, 13.5 → 26.5 and 15.7 → 50.2 % on seeds 1, 2 and 3; 25.1 → 29.2 % at 200 m; 8.7 → 13.8 % with steps of 500 yr and 21.6 → 20.7 % with 5000 yr. So the bumps made the rivers straighter in five of six pairs (in seed 3 the closed-off lake has its share).
- **Water.** In seeds 2 and 3 most of it is one arm of the sea that a delta closed off and that became a lake. In the run of seed 3 without the patch the same strait is nearly closed at 500 kyr too, so part of this is when it closes, not pits on the plain.
- **By eye** (the user and Claude): the rivers do not look more natural. They are the same long straight lines, in other places (`out/valley/trial/pictures/`).
- **Larger bumps** (seed 1 at 200 m only, 500 kyr, 3.48 without): 3 km and 10 m give 2.98, 3 km and 30 m 2.74, 10 km and 10 m 3.12. None comes to 2.

Why (measured, `trial_emergence.py`, `trial_surface.py`; new land where the uplift map is 0, within blocks of 6 km, seeds 1 to 3 at 100 m): of each metre of the bumps 0.3 to 0.4 m is in the ground when it first is land, and 0.05 to 0.1 m at 500 kyr. A fan fills only cells that were sea at the start of the step, so a cell gets nothing more once it stands above the sea: new land comes up at a median of 0.2 to 0.3 m. The toy laid its bumps on a plane with a slope of 0.001; the largest plain of seed 1 has a median height of 0.6 to 0.7 m at 500 kyr, and the rivers on it a median slope of 0 to 0.000007.

What follows (inference): the plains lack height and slope before they lack roughness. Rivers would have to go on building a plain after it is land (option 5, or deposits spread over delta tops, which S41 left open), and roughness could then be tried again on ground that keeps it.

### 1.6 Trial: a floor width per river (2026-12-21)

Option 7 of section 6, tried with scripts on the saved worlds (`trial_width.py`, `trial_width_where.py`, `trial_width_bed.py`, `trial_width_picture.py`); the program did not change. For every river cell from 1 km²:

- **The settled width** by Turowski et al. 2024, Eq. 11 (Eq. 15 with `q_H = 0`), with `q_L = a A`. `W_C` is the WIDTH LAW's width. `U` is how fast the bed cuts down relative to the rock beside it, the cell's uplift less its change in height, over the last 10 kyr: a median of 0.4 to 0.8 mm/yr in valleys, and next to nowhere 0 there.
- **The grown width**, as our worlds are young: from `W_C` towards the settled width by Turowski et al. 2025, Eq. 11, through all snapshots. The wall `H+` is taken as that of a floor cut into a V valley, the slope beside the river times half the floor's width (inference; no source).
- **Four settings:** `a` = 1.2 or 3.4 e-10 per year, and `W_0 - W_C` = 300 or 1000 m, or `k_0` times a depth: 321 times the depth at mean flow, or 500 times that at four times the mean flow. The depth law is the channels' (`0.27 Q^0.39`); using it at bankfull flow is an inference.

Grown widths, channel included, of river cells in a valley (section 1.4's rule) at 500 kyr and 100 m cells; seeds 1, 2, 3 (seed 3 has too few cells from 300 km²). Medians in m, and the share of floors of 100 m or more:

| Drainage area, km² | `a` low, 321 depths | `a` low, 300 m | `a` high, 500 depths | `a` high, 1000 m | Real squares (section 1.4) |
|---|---|---|---|---|---|
| 10 to 30 | 14, 13, 14; 0 % | 17, 15, 16; 0 % | 29, 26, 28; 0 % | 34, 29, 31; 0 to 1 % | 4 to 22; 6 to 18 % |
| 30 to 100 | 31, 30, 30; 0 % | 38, 36, 37; 0 % | 69, 65, 67; 16 to 21 % | 90, 81, 84; 32 to 41 % | 12 to 33; 10 to 19 % |
| 100 to 300 | 71, 61, 68; 3 to 13 % | 85, 73, 83; 14 to 27 % | 163, 140, 157; 91 to 98 % | 213, 178, 203; 97 to 100 % | 14 to 100; 8 to 51 % |
| 300 and more | 192, 175; 100 % | 203, 181; 100 % | 457, 409; 100 % | 541, 464; 100 % | 69 to 604; 3 to 72 % |

- **It works for what it was tried for.** The widths lie among the published ones (section 5): the low settings near the steep ranges at 100 km², the high ones between those and soft rock. The low ones come nearest the real squares.
- **Room for a bed four water widths wide**, S47a's start condition: 46 to 56 % of all river cells from 10 km² lie over Leopold & Wolman's line at 5 times the mean flow. Steep enough and with room are 0.4 to 1.4 % of all of them now, 5 to 11 % and 15 to 25 % with the two low settings, and 42 to 53 % with the high ones, which is nearly every river steep enough (all runs, 300 and 500 kyr).
- **That room is on bare rock.** Of those cells 98 to 100 % have under 0.5 m of sediment (69 to 92 % at 50 m cells and 300 kyr). A floor gives the room, not the gravel; for that a cover is needed (option 6).
- **The law is too even.** Its width follows the drainage area closely, while real floors open and close along a river: under rivers of 10 to 30 km² real land has 6 to 18 % of floors from 100 m and the law next to none, and from 300 km² the law gives every river one. Nothing in it knows of weak and hard rock.
- **Small rivers stay narrow:** 13 to 34 m at 10 to 30 km², where the fits of section 5 give 20 to 50 m at 10 km² and 40 to 80 m at 100 km² for steep ranges.
- **Cell size** (seed 1 at 300 kyr, 200, 100 and 50 m, rivers of 100 to 300 km²): the settled width hardly depends on it (91, 90, 92 m with the low `a` and 300 m; 243, 234, 243 m with the high one and 1000 m). The grown width does (84, 79, 65 m; 202, 186, 147 m), because the slope beside the river is steeper on smaller cells. In the program the wall must be found in a way that does not depend on the cell.
- **Time:** at 500 kyr and 100 m cells the grown widths are 82 to 97 % of the settled ones for rivers from 100 km² (medians).
- **Floors wider than a cell:** at 100 m cells, 15 to 25 % of the river cells from 10 km² with the low settings and 36 to 49 % with the high ones, plains included. The rock in the way (two wedges under a V valley's sides, all rivers) is 160 to 2240 million m³, 0.3 to 4 % of what the land loses in 10 kyr, and it goes only once.
- **Not tested:** the step length (the scripts read a snapshot every 10 kyr), a river that wanders within its floor, and what lowering the cells beside a river does to the hillsides.

Pictures at true scale, today's valley beside the narrowest and the widest setting: `out/valley/width/pictures/`. **The user's look (2026-12-21):** the wide floors look "not bad" where the terrain is hillier, as they take away the V shape. The wide end is wider than most of the real squares (table above).

### 1.7 Trial: the rock decides the floor's width (2026-12-21)

The user chose this over wide floors everywhere (section 1.6), and asked for a test on the saved worlds (`trial_rock.py`, `trial_rock_where.py`, `trial_rock_picture.py`). Each river cell takes one of two settings of the width law by the rock at its bed (THE ROCK AT THE SURFACE, `sim/geology.hpp`). That hard rock gets the narrow end is an assumption: Turowski et al. fitted the constants to weak rock only. Three pairs, soft then hard: **A**, `a` = 3.4 e-10 and 1000 m, then 1.2 e-10 and 300 m; **B**, the same `a` with 500 and 321 depths; **C**, only `a` differs, with 1000 m in both.

Grown widths at 500 kyr and 100 m cells, river cells in a valley, seeds 1, 2, 3; medians in m, and the share of floors of 100 m or more:

| Drainage area, km² | Wide everywhere | Pair A | Pair B | Pair C | Real squares |
|---|---|---|---|---|---|
| 10 to 30 | 34, 29, 31; 0 % | 21, 20, 20; 0 % | 18, 19, 18; 0 % | 23, 21, 21; 0 % | 4 to 22; 6 to 18 % |
| 30 to 100 | 90, 81, 84; 32 to 41 % | 52, 51, 46; 9 to 18 % | 46, 48, 40; 6 to 10 % | 61, 57, 53; 10 to 18 % | 12 to 33; 10 to 19 % |
| 100 to 300 | 213, 178, 203; 97 to 100 % | 95, 114, 101; 45 to 59 % | 80, 103, 85; 35 to 53 % | 125, 135, 126; 74 to 82 % | 14 to 100; 8 to 51 % |
| 300 and more | 541, 464; 100 % | 280, 452; 100 % | 283, 404; 100 % | 374, 455; 100 % | 69 to 604; 3 to 72 % |

- **The widths come close to the real squares** with pairs A and B, up to 300 km². Rivers from 300 km² still have a floor of 100 m everywhere.
- **By rock** (pair A, 100 to 300 km²): 145 to 165 m in soft rock and 78 to 88 m in hard rock. Soft rock gives less than the 180 to 210 m of wide floors everywhere, because a floor needs time to widen after the river has cut down into the soft layer. When it cuts into a hard one the script narrows the floor at once.
- **Still too even along a river.** The 90th over the 10th percentile of the width within 5 km has a median of 1.4 to 1.5 with wide floors everywhere, 1.7 to 2.0 with pair A, 1.9 to 2.1 with B and 1.6 to 1.8 with C, against 5 (Betics), 11 (Ticino) and 15 (San Gabriel). The real figures are too high: the measure gives no floor at all where it is narrower than about a cell. Oregon and Appalachia had too few stretches. The width changes between narrow and wide 0.6 to 0.9 times per 10 km with pair A, 4 to 5 times on the real squares.
- **Room to braid** (section 1.6's measure): 28 to 34 % of the river cells from 10 km² with pair A, 42 to 50 % with wide floors everywhere, about 1 % now.
- **Cell size:** as in section 1.6, the grown width depends on it (pair A, seed 1 at 300 kyr, 100 to 300 km²: 99, 91 and 75 m at 200, 100 and 50 m cells).

What else makes real floors uneven, and is not in this test (inference): rock that changes over less than our 100 m layers, landslides and fans that narrow a floor, and fills behind them.

Pictures at true scale: `out/valley/width/pictures/rock-*.png`. **Chosen by the user after looking at them (2026-12-21):** the rock decides, with pair A, over wide floors everywhere and over the wider pair C.

**Built in S56** (`src/sim/floors.hpp`, [model card](../models/valley-floors.md)), with two changes that the user chose or approved with its plan (2026-12-24): the belt is 321 depths of each river, in any rock, in place of 1000 and 300 m, since a fixed belt gave every brook on a plain a floor a kilometre wide; and the wall is read 200 m beyond the floor's edge, so that the widths no longer depend on the cell size.

## 2. Gravel on the floor: deposition laws

**The family has one surface and no store** (V3). Davy & Lague 2009, Yuan et al. 2019 (ours), the three forms of Hergarten 2020b and Braun 2022 each move one height. At a steady state with uplift the bed must cut rock at `U`, so deposition only makes the river steeper: by `(1 + G)^(1/n)` in Yuan's Eq. 24, which follows from our Eq. in two lines (`U = k A^m S^n - (g/N) N U`). The deposit our run counted, 10 of 66 000 million m³, is what they all predict.

**SPACE is the exception** (Shobe et al. 2017, V4). It keeps a sediment layer `H` over the rock and cuts both, the rock by a share `exp(-H / H*)`. Its steady cover is `H = H* ln(1 + (V/r) K_r / K_s)` (their Eq. 21, rearranged), the same at every drainage area and uplift rate. With our `k_sediment = 2 k` that is 0.41 `H*` at `V/r = 1`; `H*` is 1 m in all their tests. So it is a cover of decimetres, enough to say "this river runs on gravel", not a valley fill. Our column cannot keep even that: THE SPLIT (`sim/erosion.hpp`) cuts sediment first and rock only when the sediment is gone (inference, V5). Since S55 river cells can keep it, with `gravel_scale_m` above 0 (THE GRAVEL COVER, `src/sim/gravel.hpp`; `docs/studies/s55-gravel.md`).

**Every depositing model that was read counts the hillsides' rock in the river's flux** (V15): SPACE's coupled run, HyLands, Yuan and FastScape, CIDRE. TTLEM, which AF1's split comes from, has no deposition at all.

**Implicit and O(N) with one receiver** is published for the one-surface laws only: Yuan (with passes, ours), Hergarten 2020b (direct, `n = 1`) and Braun 2022 (1D). No implicit SPACE was found; Landlab's (MIT) is one pass along the stack, explicit in the slope (V16).

**The grid's share.** Yuan's form, SPACE's Eq. 31, Landlab and our `g / N` all spread the deposit over the whole cell. Following Davy & Lague strictly, the deposit falls on the bed of width `W`, and `g` would be scaled by `W / dx`: 0.04 to 0.4 on 100 m cells, so less still (inference). Which width the gravel spreads over is an open choice; no paper read tests it on a grid.

**When valleys fill in models** (shows, V6): supply above capacity (Wickert & Schildgen 2019; Tofelde et al. 2019; Shobe's coupled run when uplift falls), a rising base level or sinking ground (Wickert's Fig. 6c), dams and lakes (Hergarten 2020b, sect. 8), and switching on forelands that do not rise (Yuan; Braun 2022). None of these acts at steady uplift with steady supply (inference).

**When they fill in reality.**
- Glacial troughs and their fill: about 1800 km³ in the Alps (Mey et al. 2016, a summary only), up to about 1000 m thick (second-hand). In fluvial Idaho, tens of metres at most (V9).
- Landslide dams: in the Karakoram "more than one fifth of main channel length passes through and over rock avalanche debris", and "most of the well-known lacustrines, braided river gravels, and sediment fans developed upstream of landslide impoundments" (Hewitt 2001, full text, V8).
- The Himalaya as a whole: over 1.5 million widths from a 30 m model show that "valley widening predominantly results from sediment deposition" along gentle floors, not sideways cutting; widths fall with steepness and exhumation rate, and the narrowest are about 100 m. The authors argue that rivers keep "substantial alluvial cover" even at the highest uplift rates (Clubb et al. 2023, V7).
- No source gives the share of river length that runs on alluvium by drainage area (V25).

**The honest answer to "can a fluvial model make such floors"** (inference): without ice, a changing base level, sinking ground or dams, it can give a thin cover (SPACE) and fills that come and go: behind slides, during pulses of supply, and on the gentle reaches of rivers above about 100 km². It will not give thick, wide, lasting floors at steady uplift.

## 3. Floors wider than the river: cutting sideways

**Langston & Tucker 2018** is the only family of grid models found that makes a floor wider than a cell (V11). It keeps one receiver: it takes rock from the neighbour on the outside of each D8 turn (a random side on a straight reach) and lowers that whole cell to the height of the downstream cell once a stored volume is reached. It is built in Landlab's `LateralEroder` and in Kwang et al. 2021's code (both MIT; both read).
- As coded, neither variant keeps the ledger (V12): one sends the volume downstream every step whether or not the cell is lowered, the other counts only the part below the water, and Kwang's code routes none of it. It can be mended by booking the volume when the cell drops.
- It depends on the cell size by construction: the curvature of a bend is 0.23, 0.67 or 1.37 over `dx`. From 10 to 20 m the authors' own test loses a factor of 1.4 to 3.
- At 100 m cells lowering one neighbour takes about 1.3 Myr at 10 km² and 14 kyr at 1000 km² (inference, at our `k`), and each lowering widens the floor by a whole cell.

**A floor width as a value of its own** exists only in reach models (V13): Turowski et al. 2024 and 2025, Wickert & Schildgen 2019 (a width that is given, not grown), Hancock & Anderson 2002, Limaye & Lamb 2014. No 2D grid model was found that keeps one per cell.

**Turowski, Bufe & Tofelde 2024** (V10, checked). A river sweeps sideways and moves rock from its walls at a lateral transport capacity `q_L` (m² a year per metre of valley); a wall of height `H+` retreats at `q_L / H+`. With uplift `U` and a supply `q_H` from the walls,

    W = ((q_L - q_H) / U) ln(1 + U (W_0 - W_C) / q_L) + W_C        (their Eq. 15)

where `W_C` is the channel's width and `W_0` the width of the belt an unconfined river would sweep. Fitted to twelve rivers that cross rising folds in the Tian Shan, with `q_L = a A`: `a` = 1.2 to 3.4 e-10 per year, `W_0` 495 to 971 m, `W_C` 22 to 243 m (R² 0.70 to 0.97). The rocks there are weak (young sandstone and mudstone).
- At `U` = 1 mm/yr this gives a floor wider than the channel by 7 to 19 m at 10 km², 40 to 116 m at 100 km² and 150 to 470 m at 1000 km² (inference, V14; with `W_0 - W_C` = 300 to 1000 m).
- `W_0` is one fitted number for rivers of very different size, as the paper says. For a width per river it would have to go with the river (their Eq. 8, `W_0 = k_0 h + W_C`, `k_0` about 320 to 500).
- The fitted values hold the walls' supply already. Our hillsides deliver 0.2 to 1 m² a year per metre, more than `q_L` on all but the largest rivers, so Eq. 15 with that `q_H` gives no floor anywhere (inference). Use the fits with `q_H = 0`.
- The paper sets aside Himalayan valleys wider than 300 m as made "dominantly" by "glacial erosion, alluvial valley infilling, or large-scale landsliding" (checked).
- Turowski et al. 2025 give the approach to that width: `dW/dt = ((W_0 - W) / (W_0 - W_C)) q_L / H+`, an exponential with a time of 90 kyr or more for our rivers. Applied exactly, it does not depend on the step, and the width does not depend on the cell size while it is under a cell (inference).

**Where the walls' rock goes.** In CIDRE (Carretier et al. 2016) the bank's rock joins the river cell's flux in the same step, which closes its ledger; CIDRE spreads water over several neighbours, so it is not one receiver.

## 4. Rivers on plains

**What the real plains are like** (V20, V21).
- A filled lake: the plain has few channels and one trunk along its axis, between the deltas at its margins (Lake Agassiz and the Red River; Meghani & Anders 2025 map old lake floors as zones of low drainage density). After the outlet cuts down, the trunk cuts in and takes the fill from below; parts far from it stay level for millions of years (the Duero; Vacherat et al. 2018).
- Ground that was delta: not one trunk. One river per feeding catchment crosses the plain, spaced as the outlets on the mountain front are (spacing ratios near 2; Hovius 1996, abstract), with short tributaries between. S39's real squares have 1.0 to 1.9 crossings per 10 km. Rivers join along an axis only where the plain is a trough.
- A plain between mountain fronts: fans feed a river along their toes, with smaller rivers in the lows between fans (search results only).
- No source gives rivers per transect or junction spacing for lake, delta and coastal plains separately.

**Why ours do not merge** (V17 to V19).
- Castelltort & Simpson 2006 (full text): on a rough, tilted surface rivers run at an angle `alpha = atan(S_r / S_R)` to the tilt, with the roughness slope `S_r = 2 A_r / lambda_r` and the regional slope `S_R`, and so run into each other downstream. They claim that rivers "wander and coalesce on the lowland plains" while the surface is still being built, and that the network is fixed once the surface is cut into.
- Our cones are smooth above the size of a cell, so `alpha` is 0. S41b's roughness has a length of one cell: a river's path is then a random walk with a step of 100 m, and two rivers 2.9 km apart meet after about 84 km (inference).
- Later merging is too slow (inference): creep moves a divide by about `sqrt(D t)`, 2.9 km in 21 Myr. Kwang et al. 2021 needed sideways cutting and 5 to 10 Myr (abstract only). With steepest descent a network freezes (Pelletier 2004, abstract).
- **A toy** (an agent's script, geometry only: a plane of slope 0.001 at 100 m cells, our ε flood and D8, 17 rivers 3 km apart, mean of three seeds; no erosion, deposition or time). Rivers left after 10 km: 17 on a smooth plane; 14.7 with S41b's roughness, with 12 % of the plane in pits; 6.7 with roughness 3 km long and 3 m high (1.3 per 10 km, within the real range), with 1 % in pits; 7.0 with the same on cones that touch. It takes a plain about 10 km long. The scale has a physical reading: ridges one channel depth high and lobes one backwater length `h / S` long (Ganti et al. 2014), about 3 m and 3 km.

**How models fill a basin from its inlets** (V22). goSPL, FastScape's marine part, Badlands, Landlab, Cordonnier et al. 2019, Braun 2022 and Fill-Spill-Merge all leave a level fill that is crossed as a star, or a deposit along one path. None builds a lowest line. The only lowest lines that come for free are the creases where the fans of two inlets meet.

**Switching and spreading** (V23). Martin & Edmonds 2023 (full text) get tributary networks on a fan only where later flow is drawn into channels left earlier. A rule that puts each step's deposit in the lows left by the steps before is conserving and would fit a 1000 yr step, but needs more state.

## 5. Real figures, and how to measure a floor

**Width against drainage area** (V27). Published fits `W = K A^c` have `c` mostly 0.2 to 0.5 (57 compiled values, mean 0.29; Turowski 2024, Table 4). Rock changes `K` by 2 to 3 times, marls by up to 10. Expected floor widths from the fits (an agent's table; any one valley can be 2 to 3 times off):

| Kind of range | 1 km² | 10 km² | 100 km² | 1000 km² |
|---|---|---|---|---|
| Steep, never glaciated | 10 to 30 m | 20 to 50 m | 40 to 80 m | 75 to 230 m |
| Glaciated | 10 to 45 m | 25 to 75 m | 70 to 130 m | 210 to 260 m |
| Soft-rock foothills | 40 to 110 m | 100 to 230 m | 225 to 460 m | 490 to 950 m |

Sources: Schanz & Montgomery 2016 (Oregon); Clubb et al. 2022 (Appalachian Plateau); Lurin et al. 2026, a preprint (Alps, Scotland, Pyrenean foothills); Brocard & van der Beek 2006 and Snyder et al. 2003, both second-hand. Unit doubts are in the agent's notes: Clubb 2022's prefactors only make sense with the area in m², and Lurin's are printed to two decimals.

**What a cell size can show** (inference). A floor of two cells: at 100 m, soft rock from about 100 km² and other ranges only on trunks from about 1000 km²; at 25 m, glaciated valleys from 10 to 100 km² and steep fluvial ones from about 100 km²; at 12.5 m, nearly all from 10 km². So "no floor wider than a cell" is about right for a hard-rock fluvial range at 100 m, except on its largest rivers. Section 1.4 shows the real squares still differ from ours at 100 m, because the measure also sees floors of one to two cells.

**Methods** (V24). The usual one is a mask of low slope and low height above the nearest channel, joined to the channel (Clubb et al. 2017; Lurin et al. 2026, with heights of 6 to 13 m and slopes of 0.05 to 0.16). Lurin's flooding method is steadier but about 100 times slower. GFPLAIN (Nardi et al. 2019) lets the height grow with the area. None resolves floors of one to three cells; a cross-section does, and section 1.4 uses one. MRVBF's equations and VBET's defaults were not obtained.

**The reference photo** (V26). The cover of Salgado's *Genesis* is in the eastern Brooks Range, in the Arctic Refuge, 2009; no source names the river. The Hulahula there: 1779 km² at its gauge, a mean flow of 16.4 m³/s (0.29 m of runoff a year), a median yearly peak of 308 m³/s, a slope of about 0.004 to 0.005 (an agent's estimate), 4 to 5 times Leopold & Wolman's line. A flood of 300 m³/s at our 1 m of rain a year needs about 2400 km² if the bankfull flow is 4 times the mean. On the 102 km map the largest river drains 2625 km² with seed 1, 835 with seed 2 and 515 with seed 3 (measured); on the default 51 km map 380 km².

## 6. Options for the milestone

Each with what it gives, what it does not, and what it touches. Ranked within its group by the agents; the choice is the user's. **Chosen 2026-12-21 for M4e:** options 2, 5, 6 and 7 (`IMPLEMENTATION.md`, M4e).

**Plains**
1. **Roughness with a length of kilometres on delta deposit** (lattice noise in metres in place of S41b's per-cell offsets; about 3 km and 3 m). Gives merging on delta ground in the toy. A made-up surface, though one with a physical scale. Touches SHAPE and ROUGHNESS (`sim/deltas.hpp`), `step_fills.py` and the config; not the ledger or the routing. At cells near a third of its length it turns back into cell-sized noise. **Tried 2026-12-21, does not work on its own** (section 1.5): new land keeps a tenth of the bumps or less.
2. **Lakes fill from their inlets** (each inflow builds its fan into the lake with the delta rule; only what is left fills level). Gives a lake bed that is not level, with creases toward the outlet. Touches FILLING (`sim/lakes.hpp`) and `step_fills.py`; "a lake never rises above its water surface" no longer holds for fan tops; no new pit may form at the spill. Not the routing.
3. **Deposits placed in the lows left by earlier ones.** More state and code.
4. **Converging routing on flats** (S40's draft, Barnes et al. 2014). Acts on exact flats, which the level lake bed is while it holds water. Changes the frozen routing definition and every pinned hash.

**The river's load**
5. **The hillsides' rock counts in the river's flux** (and `g` about 1 to 2). Every depositing model does it; it removes the dependence of `g` on the cell size and lets rivers build the lower plains with a slope of their own. On its own it makes steady rivers steeper by `(1 + g)`, so `k` and the other values are set again; it stores sediment only where things change. S41's experiment (a), run before AF1, was this law at the old values: it bent rivers at 1000 yr, depended on the step and added crossings.
6. **A sediment cover that rock is cut under** (SPACE's split). Gives rivers on gravel at every size, decimetres thick (with our values and `V/r = 1` 0.41 m in soft rock and 0.22 m in hard rock, from V4's formula). Needs a new solve, unpublished in implicit form, and a test at 500 against 5000 yr.

**Valley floors**
7. **A floor width per river cell** (Turowski's law, relaxed exactly each step). Moves no rock while narrower than a cell; beyond that it would lower the neighbour and book the volume into the river's load. One value per cell; the detail (M4d) would draw it. Gives floors of tens of metres to a few hundred, most under a cell. **Tried 2026-12-21 on the saved worlds** (section 1.6): widths as published, but too even along a river, and on bare rock.
8. **Langston & Tucker's rule alone**, with the bookkeeping mended. Depends on the cell size.

**Not in this milestone's reach:** thick, wide fills. They need a base level that rises or ground that sinks (the next milestone), dams by landslides, or glaciers (M7b).

## Claims later steps rely on

"Checked" means the writer compared the claim with the saved source text or measured it. "Agent" means one agent read it and nobody checked.

| # | Claim | Source and place | Checked |
|---|---|---|---|
| V1 | At `g = 1`, 77 % of the rock that goes down the rivers is handed over and not in `Q`; river cells are 0.20 of the upstream cells at 100 m (0.40 at 200 m, 0.08 at 50 m) | `load.py` on `out/s47a/g1-300k.lmsnap`; an agent's `q2_river_share.py` | measured; the 200 and 50 m figures by an agent |
| V2 | The law deposits only below `S* = (g/N) Q / (k_s sqrt(A) dt)`; 0 to 6 % of river cells are flatter, 1 to 45 % with the hillsides' rock | Section 1.1 | measured, with an explicit estimate of the cut |
| V3 | Yuan's law at a steady state stores nothing and steepens by `(1 + G)^(1/n)` | Yuan et al. 2019, Eq. 24; algebra on our Eq. | yes (algebra) |
| V4 | SPACE: steady cover `H = H* ln(1 + (V/r) K_r / K_s)`, the same at every area; `H*` = 1 m in its tests | Shobe et al. 2017, Eqs. 20, 21 | yes for the equation; `H*` by an agent |
| V5 | THE SPLIT cuts sediment before rock, so no cover lasts under net lowering | `src/sim/erosion.hpp` | agent's reading of the header; confirmed by S52 to S54 (next to no gravel under the rivers over the braiding line); S55 adds the cover |
| V6 | Valleys fill in models with supply above capacity, a rising base level, sinking ground or dams | Wickert & Schildgen 2019, Fig. 6c; Tofelde et al. 2019; Shobe 2017, sect. 8; Hergarten 2020b, sect. 8 | agent |
| V7 | Himalaya: widening "predominantly results from sediment deposition"; "substantial alluvial cover" even at high uplift; narrowest floors about 100 m | Clubb et al. 2023, abstract and discussion | yes for the two quotes; the figures by an agent |
| V8 | Karakoram: over a fifth of main channel length on rock avalanche debris; braided gravels upstream of the dams | Hewitt 2001, Erdkunde 55 | agent (full text) |
| V9 | Alpine fill about 1800 km³; fluvial Idaho tens of metres | Mey et al. 2016; Amerson et al. 2007 | agent (Mey from a summary) |
| V10 | Valley width `W = ((q_L - q_H)/U) ln(1 + U (W_0 - W_C)/q_L) + W_C`; Tian Shan fits `W_0` 495 and 971 m, `W_C` 243 and 22 m; valleys over 300 m set aside as not fluvial | Turowski et al. 2024, Eq. 15, sect. 4, Table 3 | yes; `a` = 1.2 to 3.4 e-10 /yr by an agent |
| V11 | Langston & Tucker: outside neighbour of each D8 turn, whole cell lowered, curvature 0.23, 0.67, 1.37 over `dx` | L&T 2018, Eq. 13b; Landlab `LateralEroder` | agent; the curvatures also in S38 (C18) |
| V12 | Neither variant, nor Kwang's code, closes the volume as coded | Landlab and LEM-wLE code | agent (code read) |
| V13 | No 2D grid model keeps a floor width per cell | Search | agent; the search was limited |
| V14 | Floors beyond the channel at `U` = 1 mm/yr: 7 to 19, 40 to 116, 150 to 470 m at 10, 100, 1000 km² | Arithmetic on V10 (`q1_rates.py`) | agent |
| V15 | Every depositing model read counts hillside rock in the river's flux | SPACE, HyLands, Yuan, CIDRE | agent |
| V16 | No implicit SPACE is published; Landlab's is explicit in the slope | Landlab `SpaceLargeScaleEroder` (MIT) | agent (code read) |
| V17 | `alpha = atan(S_r / S_R)`, `S_r = 2 A_r / lambda_r`; shown for ratios 0 to 1 | Castelltort & Simpson 2006a, Eq. 2, Fig. 7 | definitions yes; the figure by an agent |
| V18 | Toy: 17 rivers become 6.7 within 10 km with roughness of 3 km and 3 m; 14.7 with S41b's | `q3_roughness_merge.py` | agent's script; not rerun |
| V19 | Merging by creep takes about 21 Myr across 2.9 km | Arithmetic, `D` = 0.4 | agent |
| V20 | Old lake floors are zones of low drainage density with an axial trunk | Meghani & Anders 2025, Fig. 1B; Red River second-hand | agent |
| V21 | Emerged delta ground: one river per feeding catchment, 1 to 2 crossings per 10 km | S39's real squares; Hovius 1996 (abstract) | inference |
| V22 | No model read fills a basin so that the fill has a lowest line | goSPL, FastScape, Badlands, Landlab, Cordonnier 2019, Braun 2022 | agent |
| V23 | Tributary networks on fans need flow drawn into abandoned channels | Martin & Edmonds 2023 | agent (full text) |
| V24 | Published methods do not resolve floors of two pixels or fewer | Clubb et al. 2023; Lurin et al. 2026 | agent |
| V25 | No data set gives the alluvial share of river length by area | Whipple 2004; search | agent |
| V26 | *Genesis* cover: eastern Brooks Range, 2009; Hulahula 1779 km², 16.4 m³/s, peak 308 m³/s | Gallery and catalogue text; USGS 15980000 | agent; the river is a guess |
| V27 | Width fits `W = K A^c`, `c` mostly 0.2 to 0.5; the table of section 5 | Turowski 2024, Table 4; Schanz 2016; Clubb 2022; Lurin 2026 | agent; unit doubts noted |

## Sources

Licences are for code. "Read" is how far an agent read it.

| Source | Link | Code licence | Read |
|---|---|---|---|
| Yuan, Braun, Guerit, Rouby, Cordonnier 2019, JGR ES 124:1346 | https://doi.org/10.1029/2018JF004867 | FastScape GPL-3.0, ideas only | full |
| Hergarten 2020b, ESurf 8:841 | https://doi.org/10.5194/esurf-8-841-2020 | none | full |
| Hergarten 2020a, ESurf 8:367 | https://doi.org/10.5194/esurf-8-367-2020 | none | full |
| Shobe, Tucker, Barnhart 2017 (SPACE), GMD 10:4577 | https://doi.org/10.5194/gmd-10-4577-2017 | Landlab MIT | full |
| Landlab `SpaceLargeScaleEroder`, `LateralEroder` | https://github.com/landlab/landlab | MIT | code |
| Campforts et al. 2020 (HyLands), GMD 13:3863 | https://doi.org/10.5194/gmd-13-3863-2020 | Landlab MIT | full |
| Campforts et al. 2017 (TTLEM), ESurf 5:47 | https://doi.org/10.5194/esurf-5-47-2017 | not checked | full |
| Braun 2022, ESurf 10:301 | https://doi.org/10.5194/esurf-10-301-2022 | none | full |
| Wickert & Schildgen 2019, ESurf 7:17 | https://doi.org/10.5194/esurf-7-17-2019 | not checked | full |
| Carretier et al. 2016 (CIDRE), ESurf 4:237 | https://doi.org/10.5194/esurf-4-237-2016 | on request | full |
| Tofelde et al. 2019, ESurf 7:609 | https://doi.org/10.5194/esurf-7-609-2019 | none | full |
| Tofelde, Bufe, Turowski 2022, AGU Advances 3 | https://doi.org/10.1029/2021AV000641 | none | abstract |
| Clubb et al. 2023, Nature Geoscience 16:739 | https://doi.org/10.1038/s41561-023-01238-8 | none | main text and methods |
| Clubb et al. 2022, ESurf 10:437 | https://doi.org/10.5194/esurf-10-437-2022 | not checked | full |
| Clubb et al. 2017, ESurf 5:369 | https://doi.org/10.5194/esurf-5-369-2017 | not checked | methods |
| Lurin, Steer, Clubb, Gailleton 2026, EGUsphere preprint | https://doi.org/10.5194/egusphere-2026-3145 | TopoToolbox GPL-3, not opened | full |
| Hewitt 2001, Erdkunde 55 | Erdkunde open archive | none | full |
| Mey et al. 2016, Nature Communications | PMC5109590 | none | summary |
| Amerson, Montgomery, Meyer 2007, Geomorphology | not checked | none | full |
| Langston & Tucker 2018, ESurf 6:1 | https://doi.org/10.5194/esurf-6-1-2018 | Landlab MIT | full, with supplement |
| Kwang, Langston, Parker 2021, PNAS 118 | https://doi.org/10.1073/pnas.2015770118 | LEM-wLE MIT (code read) | abstract only |
| Turowski, Bufe, Tofelde 2024, ESurf 12:493 | https://doi.org/10.5194/esurf-12-493-2024 | none | full |
| Turowski et al. 2025, ESurf 13:97 | https://doi.org/10.5194/esurf-13-97-2025 | none | full |
| Bufe et al. 2019, ESPL 44:2823 | https://doi.org/10.1002/esp.4710 | none | parts |
| Limaye & Lamb 2014, JGR ES 119:927 | https://doi.org/10.1002/2013JF002997 | none | parts |
| Castelltort & Simpson 2006a, Basin Research 18:267 | https://doi.org/10.1111/j.1365-2117.2006.00293.x | none | full |
| Castelltort & Simpson 2006b, C. R. Geoscience 338:1184 | https://doi.org/10.1016/j.crte.2006.09.006 | none | full |
| Meghani & Anders 2025, AJS 325:2 | https://doi.org/10.2475/001c.129219 | none | full |
| Vacherat et al. 2018, ESurf 6:369 | https://doi.org/10.5194/esurf-6-369-2018 | none | full |
| Martin & Edmonds 2023, Geology | https://doi.org/10.1130/G51138.1 | none | full |
| Hovius 1996, Basin Research 8 | https://doi.org/10.1111/j.1365-2117.1996.tb00113.x | none | abstract |
| Schanz & Montgomery 2016, Geomorphology 258:58 | not checked | none | full |
| Nardi et al. 2019 (GFPLAIN), Scientific Data 6:180309 | https://pmc.ncbi.nlm.nih.gov/articles/PMC6335616/ | not checked | parts |
| Whipple 2004, Annu. Rev. Earth Planet. Sci. 32 | not checked | none | full |
| USGS gauge 15980000, Hulahula River | https://waterdata.usgs.gov/monitoring-location/USGS-15980000 | public domain | data |

## Not obtained

Full texts of Davy & Lague 2009, Guerit et al. 2019 (the range of `G`, 1 to 2, is second-hand), Kwang et al. 2021, Tofelde et al. 2022, Hancock & Anderson 2002, Langston & Temme 2019, Perron et al. 2008 to 2012, Phillips & Schumm 1987, Montgomery et al. 1996, Massong & Montgomery 2000 and Blöthe & Korup 2013. Yuan's runs at 100 and 20 m (their Fig. S1). MRVBF's equations and VBET's defaults. Any measured share of river length on alluvium. Any measured rivers per transect on lake, delta or coastal plains taken separately.
