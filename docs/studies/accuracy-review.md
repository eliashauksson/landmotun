# Accuracy review

Between S46e and speed step 2 (`IMPLEMENTATION.md`). How accurate the simulation is against real land, where corners were cut, and which of them to fix. It changes no simulation code, config default or frozen definition.

**State: session 3 of 3 (2026-12-15).** Done in session 1: every process read in the code, the list of shortcuts, the runs designed and started. Done in session 2: all runs and their tables; what the cells of each run say about the shortcuts that have no config key; the rest of `src/sim` read; the claims checked against their sources; for each shortcut that moves the result, a more accurate method with its cost and difficulty. Done in session 3: the ranking with a recommendation for each shortcut ("The ranking"), the model cards and Known limits brought up to date, the statements corrected, D3 reworded, and the user's choice of what to fix ("The user's choice"): three steps, AF1 to AF3 in `IMPLEMENTATION.md`. The review is complete; approved by the user 2026-12-15.

**What is marked how.** *Measured*: by a run named here. *Read*: from the code or a study of ours. *Source*: from a published source, with how much of it was read: **full** text, **abstract**, or **secondary** (as another source quotes it). *Not checked*: said from background knowledge. The sources were read by helper sessions (Opus), which gave back each figure with a quote; this session checked the quotes of Hergarten 2020, Litwin et al. 2025, Harel et al. 2016, Molnar & England 1990, Hurst et al. 2013, Dixon & von Blanckenburg 2012 and DiBiase & Whipple 2011 in the saved texts, and the code readers' findings in the code. A helper's own arithmetic is marked as such.

## The findings in short

1. **What hillsides shed is laid on the river's bed, a cell wide, and the river must cut it again (H2, L5).** This is the largest error found. At a steady state the channels of the default map cut 1.3, 1.8 and 2.9 times their uplift at 200, 100 and 50 m, and the mean height grows by 39 and 56 % with each halving of the cells. Creep does it in the default config and landslides do it where creep is weak. It is a known fault of this kind of model (Hergarten 2020; Litwin et al. 2025), and a published remedy costs no run time. It also means the hillslopes of S42 were matched to real land with a creep that steepens the channels: `ksn` is 64 at 100 m against 32 to 45 on the real squares, and 40 without creep.
2. **The river law on every cell has no answer that finer cells approach (E1).** With nothing but the law, hillsides gain about 30 m of height with each halving, without end (Kwang & Parker 2017 show the same). In the default config creep hides this on fine cells.
3. **No run is steady at 1 Myr.** The default map balances after 1.5, 2 and 2.5 Myr at 200, 100 and 50 m. Every figure "at 1 Myr" in the earlier studies is of a land still rising, more so on finer cells. And the 1000 yr step is not converged on cells of 100 m and finer: 5 % low at 100 m once balanced, through the same creep on the river's bed.
4. **The sea fills because the map keeps everything.** A third of the filling is the sea floor's own uplift. Real coasts lose a quarter to most of their mud to deeper water and sink by up to some mm a year.
5. **Three values stand apart from what is published:** creep's `D = 0.2 m²/yr` is above every value found (field 0.0001 to 0.016, other models up to 0.1); `n = 1` is a convenience, and field data mostly give more; `k` gives channels as steep as weak rock's.
6. **Two statements of session 1 were wrong:** edge cells under the sea do rise (U2), and a fan in a pocket shares its volume with the edge cells beside it (F3). **One of session 2 was:** the factor in Hergarten's rule is `sqrt(2 A_c) / dx`, not `2 sqrt(A_c) / dx` ("The ranking", rank 1).
7. **What to do** is in "The ranking", and the user chose ("The user's choice"): rivers and hillsides go on separate cells, the tuned values are set again, and a share of what reaches a river mouth leaves the map. The rest is accepted or belongs to a later milestone.

## Decided at the start (user, 2026-12-15)

- **The measure** has three kinds: (1) the change with cell size and time step; (2) S36's and S39's comparisons with real land (`landform.py`); (3) each process's rates and time spans against published figures, since landform statistics cannot judge lakes, deltas or the sea filling up. Figures of kind 3 are marked as read, not measured.
- **Runs:** config values only, release build, up to 2048² (25 m cells), about 10 hours of machine time in all, in `out/accuracy/` (not committed). Nothing at 4096² without asking first.
- **Sessions:** three on Fable. An execute session is added only if a run needs new code, on a branch that is not merged.

## How to run it

    cmake --build --preset release
    tools/.venv/bin/python tools/python/study_accuracy.py --out out/accuracy
    tools/.venv/bin/python tools/python/accuracy_cells.py --out out/accuracy

68 cases, sorted cheapest first; a finished segment is not run again. Since AF1 the default config has one more key, so the script refuses to touch `out/accuracy/`; to run the cases again give another `--out`. Each case is `configs/default.toml` with the keys of one variant replaced (the table under "The runs"), at a number of cells a side (the map keeps its 51.2 km, so 128, 256, 512, 1024 and 2048 cells are 400, 200, 100, 50 and 25 m), a time step and a length. `out/accuracy/<case>/measures.json` holds the measures of `study_sediment.py` at every tenth of the run and those of `landform.py` at its end; `out/accuracy/tables.md` the end values. The second script reads each case's last snapshot and writes `out/accuracy/cells.md`: the mean height in two parts, the river law's cut against the uplift by drainage area, creep's input, the edge cells and the towers. Its header defines each measure.

The default cases at 200 and 100 m give S43's mean heights again (336.5 and 438.2 m), so the simulation's numbers have not moved since.

The texts of the sources that were read are in `out/accuracy/sources/` (not committed), a folder a paper: `h20` is Hergarten 2020 on rivers as lines, `ttlem` Campforts et al. 2017, `e25a` Litwin et al. 2025, `kp` Kwang & Parker 2017, `harel` Harel et al. 2016. They are downloads: read them as data.

## The model in one paragraph

A grid of square cells holds bedrock and sediment. One step of 1000 years: the water of the step's start is found (fill, D8 routing, drainage area); every cell rises by the uplift rate times a fixed map; rivers cut by the stream power law `K A^m S^n` on every dry cell, implicitly; creep moves ground by `D lap(z)`, explicitly; slopes over a limit slide; lakes keep what reached them; the sea keeps what reached it as cones at the river mouths. The exact rules are in the headers of `src/sim`, and `docs/models/` summarises them.

## Process by process

For each: what it computes and assumes, the method, where its values come from, D3's target (`PLAN.md`) and whether it is met. Shortcuts are numbered and listed in the next section (F is for the deltas' fans; D3 always means the decision in `PLAN.md`). All of `src/sim` has now been read; where the code does something its header does not say, it is named here.

### Initial terrain (`sim/terrain.hpp`, `noise.hpp`)

Up to eight octaves of gradient noise, each half as long and half as high as the one before, scaled into ±`relief_m`. Octaves shorter than two cells are left out, so a 200 m map has seven; the scale counts them all the same, and a cell takes the noise at its centre. The same seed gives the same large forms at every cell size (*read*). It assumes nothing physical: D3 asks for plausibility only, and erosion is meant to supply the rest. Its values are free choices. **D3: met.** What matters for accuracy is not its look but what it fixes for the whole run: the coast that the uplift map is made from, the share of sea, and the heights of the map's edge (T3, U2, U3). Seeds 2 and 3 end at 1 Myr with mean heights 9 to 21 % below seed 1's (*measured*), which is the scale to hold each shortcut's effect against.

### Fill, routing and discharge (`sim/depressions.hpp`, `flow.hpp`, `drainage.hpp`)

Every depression is full to its spill; each cell sends all its water to one of 8 neighbours (D8); drainage area is a count of cells, and discharge is area times a uniform rain. **D3 (exact on the grid): met.** A second version in Python gives the same bits, and the water balances to 1e-12. The code does what the headers say (*read*). Against real land the shortcuts are the usual ones of D8 and of steady rain (R1 to R8). Three reach into other processes: a river has no width or banks, so it cannot split or leave its bed (R4), which is part of why rivers on plains do not merge; on an even slope a cell's drainage area is a strip one cell wide, so it changes with the cell size (R1, used by E1); and a river's path is counted along D8 steps, so it is longer on finer cells (R8). Two consequences of the stated rules are not written down anywhere: water and the sea pass between two cells that touch only at a corner, so a ridge one cell thick on a diagonal holds nothing back; and across a flat or a lake the path runs along rows and columns, since a straight step is steeper than a diagonal one, with ties going south, then west.

### River erosion and deposition (`sim/erosion.hpp`)

`dz/dt = U - K A^m S^n + (g / N) Q`, solved implicitly down the routing tree (Braun & Willett 2013), with Yuan et al.'s (2019) deposition term, off by default (`g = 0`). **D3 (an established law, verified numerics): met as worded.** The steady slope and the knickpoint speed are tested, and a second version gives the same bits. But D3 also asks for convergence under grid refinement, strictly, and that is **not met**, for two reasons that are both known faults of this kind of model: E1 and H2. The values: `m / n = 0.5` is well supported (Harel et al. 2016: 0.51 ± 0.12); `n = 1` is what the direct solver needs and is not what most field data give (E3); `K` was set against real slopes at 100 and 200 m (S42), which is a calibration (E4). On the largest rivers a step of 1000 yr moves a knickpoint about three cells of 100 m (a helper's arithmetic from `K sqrt(A)`), so their changes are smeared (E6).

### Rock layers (`sim/geology.hpp`)

Level bins 100 m thick, 40 % of them hard, tilted and folded, with half the `K` on hard rock. A picture of our own making; only `hard_k_factor` has a reason, and that is tuning (S42). D3 has no row for it. With uniform rock the mean height at 1 Myr is 32, 26 and 16 % lower at 200, 100 and 50 m (*measured*, G1): a feature without a source moves the result by more than the choice of seed. The fold is a single octave of noise without a shift, so it is exactly 0 on a 15 km grid from the map's origin (*read*; it cannot be seen).

### Hillslopes (`sim/diffusion.hpp`)

`dz/dt = D lap(z)`, explicit, on every cell that is not water, rivers' cells included. **D3 (mass-conserving, slope limits): met.** The sine hill and the steady parabola are tested. `D = 0.2 m²/yr` is 12 to 2000 times the creep of real soil and twice the largest value found in another model (H1); it stands for everything below a cell that moves ground downhill. At the rate our land erodes, real hillsides have little soil left and shed rock by landslides, which a creep law does not describe (H3). What creep brings to a river's cell is the review's main finding (H2).

### Landslides (`sim/landslides.hpp`)

Ground steeper than its material's limit over one cell is cut to the limit, and the debris runs downhill. **D3 (slope limits, no failure mechanics): met.** The limits have no source and are slopes over a cell, not of a rock face (L1). With `D = 0.2` they hardly act at 200 m and do little at 100 m. Without creep, or on cells of 50 m, they carry the hillsides' rock, and what they carry stays on the first river cell it reaches: a cell keeps `1 - (S / 0.6)²` of the debris that arrives, which is over 99 % at a river's slope (*read*, L5). The rule looks at slopes only and knows no river.

### Lakes (`sim/lakes.hpp`)

A lake keeps all sediment that reaches it until it is full, each cell rising by the same share of its depth. D3 has it under routing ("lakes: exact on the grid"), which holds; how a lake fills is ours (K1 to K4). Of the starting map's 130 to 170 km² of lakes, 1 to 7 km² are left after 100 kyr at 200 to 50 m (*measured*), and nothing makes new ones.

### Deltas (`sim/deltas.hpp`)

What reaches the sea stays at the mouth as a cone with two slopes. D3 has only "Coasts: qualitative trends", a later milestone. A geometric rule, not a transport model (F1 to F5). Debris and creep that reach a shore cell build such a cone too, not only rivers (*read*). The default map's sea is full after 0.4 to 0.8 Myr because nothing carries sediment away, nothing sinks, and the sea floor near the coast rises by itself.

### Uplift and edges (`sim/uplift.hpp`, `depressions.hpp`)

Every cell rises at one rate times a map made once from the starting coast. Sea within 5 km of that coast has a factor above 0 and rises too: 85 % of the starting sea, at a mean factor of 0.39 (*measured*). The map's edge: a dry edge cell never moves, stays at the height the noise gave it and is base level for the rivers that reach it. **An edge cell under the sea rises like any sea cell until it is above 0 m, and then never moves again** (RISE, `sim/uplift.hpp`; session 1 had "stays as deep as it began", which holds only further than 5 km offshore). D3 has no row for either.

### How a step puts them together (`sim/evolution.hpp`)

The processes act one after another, each once, on the water of the step's start. That is first order in the time step (S1): every step size is stable and balances, and none is thereby accurate. Other models do the same (Landlab, FastScape, TTLEM; *source*, their code and papers).

## The shortcuts

*Real land* is *not checked* unless a source is named under "Against the sources". *Where* says where it is written down today: a model card, Known limits (`STATUS.md`), or **new** if nowhere as a shortcut. *Effect* is on the mean height of dry land at 1 Myr at 200, 100 and 50 m unless said, *measured*; seeds 2 and 3 are 9 to 21 % below seed 1.

| # | What the model does | Real land | Where | Effect |
|---|---|---|---|---|
| T1 | Starting ground is noise, alike everywhere | Mountain belts, basins and coasts have causes | card | not measured |
| T2 | A cell takes the noise at its centre; octaves shorter than 2 cells are left out, so maps of 200 m and coarser start smoother | - | card | in the ladder, not separated |
| T3 | The starting ground fixes the coast, the sea's share and the edge's heights for the whole run | - | in part | seeds 2 and 3: -21 and -16 %, -17 and -15 %, -9 and -13 % |
| R1 | D8: all of a cell's water to one neighbour, over edges and corners alike | Water spreads on slopes and gathers in hollows | card | S39 to S43; see R8 |
| R2 | Lakes always full; no evaporation or ground water | Dry climates have closed basins | card | M6 |
| R3 | Across lakes and flats the path is a flood's order with a tiny ε, along rows and columns | Flats have channels of their own | card, limits | read |
| R4 | A river has no width, depth or banks: it cannot split, braid, leave its bed or build levees | All of these shape plains and deltas | in part | S39 to S43 |
| R5 | Rain uniform and steady; all of it runs off | Storms and floods do most of the work; 35 to 40 % of the world's rain reaches rivers | card | nothing on the land (R6); the discharges shown, and S46e's river widths with them, are those of a land where all rain runs off, 2.5 times the world's mean share |
| R6 | Erosion reads drainage area, not discharge | Wetter rivers cut faster | card | M6 |
| R7 | Sea level fixed at 0 | About 130 m lower in each ice age, every 100 kyr | card | not measured |
| R8 | A river's length is counted along D8 steps | - | **new** | in `bare`, rivers are 9 to 14 % longer with each halving and the channels' height grows 6 to 16 % |
| **E1** | **The river law acts on every dry cell, down to one that drains only itself: no channel head and no hillside beside the river** | Channels begin at 100 to 10 000 m²; hillsides are 90 to 230 m long; the law fits rivers from 0.1 to 5 km² up | **new** | in `bare`: +18, +16, +20 % with each halving, two thirds or more of it hillside; hidden by creep in the default on fine cells |
| E2 | The whole cell is lowered as its river is: a valley floor is one cell wide | Rivers are metres to tens of metres wide (S46e) | D3 | through H2 |
| E3 | `m = 0.5`, `n = 1`; `n = 1` allows the direct solver | `m / n` about 0.5; `n` mostly above 1, near 2 | card | `n = 2`: -17, -20 % |
| E4 | `K` set to match real slopes at 100 and 200 m | Channels in hard rock are 2 to 3 times steeper at our rate | limits | S42 |
| E5 | No threshold of flow below which nothing is cut | Thresholds and floods together shape the law; they are why `n` is found above 1 | in part | not measured; `n = 2` stands in |
| E6 | Implicit, first order: stable at any step, smears knickpoints | - | card | step ladder |
| E7 | `g = 0`: rivers put nothing down on land, and their load crosses the map within a step | Valley floors and plains store sediment for long | card | `g = 1`: +47, +26, +12 % |
| E8 | One sediment: no grain size, no pore space; `k_sediment = 2k` and 1 m of cover without a source | Sand stays near the mouth and mud travels; a fresh deposit takes 1.7 to 2.6 times the room of its rock | limits | sediment as hard as rock: +15, +21, +16 % |
| E9 | With `g > 0`: own cell in `Q`, a held coefficient, a loose tolerance | - | limits | S29, time-step step |
| E10 | Routing, areas and water levels are those of the step's start | - | limits | read |
| G1 | Two kinds of rock in layers of our own making | Rock varies in many ways, with faults | limits | uniform rock: -32, -26, -16 % |
| H1 | `D = 0.2`, set by tuning | Soil creep 0.0001 to 0.016; other models 0.01 to 0.1 | limits | creep off: -8, -13, -13 %, hillslopes twice as steep; and through H2 |
| **H2** | **Creep treats a river's cell like any other: what creeps in is laid on the bed, a cell wide, and the river must cut it again** | The same volume enters a river a few metres wide and is carried off | **new** | **channels cut 1.3, 1.8, 2.9 times their uplift once steady; most of the default's change with cell size** |
| H3 | Linear, the same on rock and soil, the same everywhere | Soil forms at up to about 0.17 mm/yr; land that erodes faster is bare and slides | in part | not measured |
| H4 | Explicit, after the rivers, once a step | - | card | step ladder |
| L1 | Slope limits without a source, measured over one cell | Hillsides stop steepening at 30 to 34 degrees on 10 m data; slopes read lower on coarser cells | limits | read |
| L2 | Every cell over its limit fails in every step; none under water | Triggers; few large slides move most | limits | read |
| L3 | Runout by a share per cell; differs from the HyLands it cites | - | limits, open | read |
| L4 | With `D = 0.2` slides hardly occur at 200 and 100 m | - | S43 | slides off: 0.0, -0.1 % |
| **L5** | **Debris comes to rest on the first river cell it reaches and is cut again there** | As H2 | **new** | without creep, channels cut 1.0, 1.1, 2.4 times their uplift once steady |
| K1 | A lake keeps everything that reaches it | Lakes hold their water a year or more and keep about 95 % | card | read |
| K2 | A lake fills evenly, each cell by the same share of its depth | It fills from its inlets, as a delta | rule in card | read |
| K3 | Lake beds never erode; level a step late; filled beds flicker | - | limits | read |
| K4 | Nothing makes new basins | Ice, faults, slides and sinking do | open | lakes mostly gone within 100 kyr |
| F1 | All that reaches the sea stays at the mouth, as a cone | A quarter to four fifths stays near the mouth; most mud leaves | card | sea full by 0.4 to 0.8 Myr |
| F2 | Nothing sinks under load or compacts | Deltas sink by 0 to 5 mm/yr | card | the same |
| F3 | A mouth in a pocket of edge cells shares a step's sediment with them only: no limit to its height | - | limits ("57 m seen") | towers of 3 to 166 km, only with creep and slides both off |
| F4 | One fan per mouth cell, by straight-line distance; a roughness pattern that is the same for every seed | - | limits | smooth deltas: -1.3, -0.7 % |
| F5 | Foreset slope 0.05 and topset slope 0.001 without a source | Those of gravelly deltas; large muddy deltas are 3 to 50 times flatter | limits | not measured |
| U1 | Uplift is a rate times a fixed map: no faults, no tilt, no answer to load | A plate spreads loads over hundreds of km: a map of 51 km rises nearly as one | limits | read |
| U2 | Dry edge cells never move and are base level at their starting height; wet ones rise to just above 0 m and then stay | A map has no edge | rule in card | 3 to 7 % of the map drains to dry edges at 100 to 200 m |
| U3 | The uplift map is of the starting coast: sea near it rises by itself, and land that deltas build far out never rises | - | limits | no fade: -21, -17 %; a third of the sea's filling |
| S1 | Processes one after another, once a step | Other models do the same | card | step ladder |
| S2 | One step length for all, 1000 yr | - | D6 | against 1000 yr at 1 Myr: 5000 yr -4.9, -4.4 %; 250 yr +0.1, +3.0, +3.5 %. Over 2.5 to 5 Myr at 200 and 100 m: 5000 yr -7, -6 %; 250 yr 0, +5 % |

## The runs

All at seed 1 unless named, `g = 0`, to 1 Myr at 1000 yr steps unless said.

| Variant | Keys changed | Cells a side | For |
|---|---|---|---|
| `default` | none | 128 to 2048; steps of 250 to 5000 yr at 256 and 512, 250 and 500 at 1024; 5 Myr at 256 to 1024, and at 250 and 5000 yr at 256 and 512 | both ladders; whether a difference at 1 Myr lasts |
| `bare` | `D = 0`, no slides, uniform rock, `k_sediment = k` | 256 to 2048; steps 500, 5000 at 256, 512 | E1 alone |
| `no-creep` | `D = 0` | as `bare`; 5 Myr at 256 to 1024 | H1, H2, H4, L5 |
| `soil-creep` | `D = 0.01` | 256 to 2048 | H1 at a real soil's value |
| `one-rock` | `hard_fraction = 0` | 256 to 1024 | G1; H2 without layers |
| `one-material` | `k_sediment = k` | 256 to 1024 | E8, H2 |
| `g1` | `g = g_sediment = 1` | 256 to 1024 | E7 |
| `seed2`, `seed3` | `seed` | 256 to 1024 | the yardstick |
| `slides-off` | `sediment_slope = 0` | 256, 512 | L1 to L4 |
| `smooth-deltas` | `roughness = 0` | 256, 512 | F4, F5 |
| `no-fade` | both fades 0 | 256, 512 | U3 |
| `n2` | `n = 2`, `m = 1`, `k = k²/U` (the same steady slopes where the uplift map is 1) | 256, 512 | E3 |

## Results

Mean height is of dry land. "Steady" is the 5 Myr runs' end, where what leaves balances the uplift within 3 %. The balance is what left the map in the last tenth of a run over what uplift added in it.

### 1. No run is steady at 1 Myr

| | 400 m | 200 m | 100 m | 50 m | 25 m |
|---|---|---|---|---|---|
| balance of the default at 1 Myr | 0.98 | 0.94 | 0.84 | 0.66 | 0.43 |
| default first balanced (0.99 or more) at | | 1.5 Myr | 2.0 Myr | 2.5 Myr | |
| `bare` first balanced at | | 0.6 Myr | 0.8 Myr | 0.8 Myr | 1.0 Myr |

After the first balance the mean height goes on falling slowly, by about a tenth to 5 Myr (336 to 302 m at 200 m, 460 to 418 m at 100 m), with ups and downs of 1 to 2 % that runs of the same map share: a steady state is neared, not reached. Why it falls was not looked into. The finer the cells, the higher the land the model is heading for and the longer the way. So every "at 1 Myr" figure of S27 to S43, the README's pictures and the comparison with real land describe a land that is still rising, and the 1 Myr change with cell size (below) is smaller than the steady one. *Source*: travel time of a knickpoint up rivers of 30 to 50 km at our `K` is 0.3 to 1.5 Myr (a helper's arithmetic from `integral dx / (K A^m)`, Whipple & Tucker 1999 as given by Armitage et al. 2018, **full**), which fits `bare`; the default takes longer because hard rock and the debris on the beds (H2) slow its rivers.

### 2. Cell size

Mean height in m at 1 Myr, 1000 yr steps.

| Variant | 400 m | 200 m | 100 m | 50 m | 25 m |
|---|---|---|---|---|---|
| `default` | 264 | 336 | 438 | 564 | 677 |
| `default`, steady | | 302 | 418 | 654 | |
| `bare` | | 203 | 240 | 278 | 333 |
| `no-creep` | | 311 | 382 | 494 | 613 |
| `no-creep`, steady | | 274 | 358 | 593 | |
| `soil-creep` | | 310 | 385 | 495 | 620 |
| `one-rock` | | 230 | 325 | 472 | |
| `one-material` | | 388 | 531 | 657 | |
| `g1` | | 496 | 551 | 633 | |
| `seed2`, `seed3` | | 267, 281 | 364, 371 | 514, 489 | |
| `n2`, `no-fade` | | 279, 267 | 350, 363 | | |
| `slides-off`, `smooth-deltas` | | 336, 332 | 438, 435 | | |

The default gains 27, 30, 29 and 20 % with each halving at 1 Myr, and 39 and 56 % once steady: it does not converge, and the gain grows. No variant converges. Relief and steepness follow: the steady default has a relief of 1.0, 1.5 and 2.3 km and a `ksn` of 45, 60 and 100.

### 3. Where the height is: channels and hillsides

Each dry cell's height is split into the height of its foot (the first cell on its way down that drains 1 km², or water) and its height above that foot. Means over dry land, in m: channel part / hillside part.

| Variant | 400 m | 200 m | 100 m | 50 m | 25 m |
|---|---|---|---|---|---|
| `default` | 167 / 97 | 214 / 122 | 291 / 148 | 400 / 165 | 511 / 167 |
| `default`, steady | | 187 / 116 | 257 / 162 | 392 / 262 | |
| `bare` | | 115 / 88 | 126 / 114 | 134 / 144 | 155 / 178 |
| `no-creep` | | 178 / 133 | 218 / 164 | 318 / 176 | 449 / 164 |
| `no-creep`, steady | | 151 / 124 | 196 / 162 | 353 / 240 | |
| `one-rock` | | 144 / 86 | 206 / 119 | 316 / 156 | |

In `bare` the growth is in the hillsides (E1). In every run with creep or slides, most of it is in the channels (H2, L5): the default's channel part grows by 28 to 37 % with each halving at 1 Myr, and by 37 and 53 % once steady.

### 4. The river law alone (E1, R8)

In `bare` the law holds the ground steady everywhere: `K A^m S` is 1.00 times the uplift in every class of drainage area at every cell size. A cell that drains only itself (62 % of dry cells at every size) then has the slope `(U/K) / dx`: 0.400, 0.800, 1.609 and 3.218 at 200, 100, 50 and 25 m, against 0.4, 0.8, 1.6 and 3.2 by the arithmetic of session 1. The hillside part is 88, 114, 144 and 178 m: each halving adds 26 to 33 m, a third of `U/K = 80 m`, and the additions do not shrink. *Source*: Kwang & Parker 2017 (**full**): with `m/n = 0.5` and no diffusion there is "singular behavior near the ridges ... that makes maximum relief entirely and unrealistically dependent on grid size". So the equations as built have no answer that finer cells approach.

The channel part grows too, by 10, 6 and 16 %, though each channel cell cuts exactly its uplift. Rivers are longer on finer cells: the channels' length per area is 0.70, 0.79, 0.86 and 0.94 km/km², and the path to a point draining 10 km² is 5.6, 6.5, 7.3 and 7.8 km long (R8). A longer river with the same slopes starts higher.

In the default, creep takes the smallest cells over from the river: cells that drain only themselves are 58, 52, 33, 14 and 5 % of dry cells at 400 to 25 m, and the river law does 0.80, 0.57, 0.28, 0.09 and 0.02 of the work of holding them steady. So E1 fades on fine cells where `D = 0.2`. At a soil's `D` it does not: the slopes rise to the slide limits by 50 m (hillslope median 0.74 against a limit of 0.8).

### 5. Hillside rock on the river's bed (H2, L5)

Channel cells draining 3 to 10 km², at full uplift. *Cut* is `K A^m S` with the cell's own rock, over its uplift. *Expected* is 1 plus creep's input, counted at the rate sediment is cut at (`k / k_sediment` of it, half on soft rock), over the uplift.

| Run | cell | cut / uplift | creep in, mm/yr | sediment on the bed, m | cut / expected |
|---|---|---|---|---|---|
| `default`, 1 Myr | 400 m | 0.99 | 0.28 | 0.28 | 0.92 |
| | 200 m | 1.16 | 0.88 | 0.89 | 0.91 |
| | 100 m | 1.57 | 2.06 | 2.22 | 0.94 |
| | 50 m | 1.89 | 3.21 | 4.23 | 0.95 |
| | 25 m | 1.91 | 2.77 | 5.69 | 1.03 |
| `default`, steady | 200 m | 1.26 | 0.73 | 0.75 | 0.97 |
| | 100 m | 1.78 | 1.95 | 2.11 | 0.99 |
| | 50 m | 2.91 | 3.76 | 5.58 | 1.16 |
| `one-rock`, 1 Myr | 200 m | 1.29 | 0.63 | 0.64 | 0.98 |
| | 100 m | 1.79 | 1.67 | 1.79 | 0.97 |
| | 50 m | 2.61 | 3.12 | 3.98 | 1.03 |
| `no-creep`, steady | 200 m | 0.98 | 0 | 0.00 | |
| | 100 m | 1.14 | 0 | 0.07 | |
| | 50 m | 2.43 | 0 | 4.12 | |
| `bare` | all | 1.00 | 0 | 0.00 | 1.00 |

- **Creep brings a river's cell up to four times its uplift,** and more on finer cells, because the same volume is spread over a narrower cell. The river cuts uplift plus half of it (sediment is twice as easy to cut): the last column is within a few per cent of 1 wherever the land is steady and creep is the only carrier. The other classes of area from 0.1 km² up give the same (`cells.md`).
- **The sediment on the bed is one step's creep.** At 200 m it is 0.23, 0.44, 0.89, 1.77 and 4.47 m for steps of 250 to 5000 yr.
- **Slides do the same where creep does not.** Without creep the hillsides stand at the slide limits by 50 m, slides move a third of the uplifted rock (323 of 993 km³ in the last 0.5 Myr), 4 m of debris lies on the river cells and they cut 2.4 times their uplift (L5). At 100 m slides move 11 % and the channels cut 1.1 times.
- **The softness of sediment sets the size.** With sediment as hard as rock the river must cut all of what arrives, not half: the land is 15 to 21 % higher (`one-material`). `k_sediment = 2k` has no source.
- *Source*: Hergarten 2020 (**full**, checked): "the river not only has to incise into the rock at its bed but also has to remove the material coming from the hillslopes", by a factor of the valley spacing over the cell size. Litwin et al. 2025 (**full**, checked) ran our set-up (implicit river law, explicit linear creep on every cell, in Landlab) and found the channels steeper on finer cells by about `l_c / dx`, with `l_c = sqrt(D / K)` at `n = 1`, and "already double" at `l_c / dx = 1`. Our `l_c` is 126 m. Creep's input over the uplift in `one-rock` is 0.63, 1.67 and 3.12 at 200, 100 and 50 m, against `l_c / dx` of 0.63, 1.26 and 2.53; our channels steepen by half of that because of the softer sediment.

So the hillslopes that S42 matched to real land with `D = 0.2` were bought with channels that are too steep, and the match holds at one cell size only: `ksn` at 100 m is 64 against 32 to 45 on the real squares, and 40 without creep.

### 6. Time step

Mean height in m at 1 Myr.

| Run | 250 yr | 500 yr | 1000 yr | 2000 yr | 5000 yr |
|---|---|---|---|---|---|
| `default`, 200 m | 336.7 | 336.4 | 336.5 | 330.4 | 319.9 |
| `default`, 100 m | 451.4 | 447.7 | 438.2 | 423.4 | 419.1 |
| `default`, 50 m | 584.2 | 575.7 | 564.3 | | |
| `no-creep`, 200 m | | 310.6 | 310.7 | | 304.8 |
| `no-creep`, 100 m | | 386.2 | 381.6 | | 393.6 |
| `bare`, 200 m | | 202.8 | 202.6 | | 200.9 |
| `bare`, 100 m | | 240.4 | 239.6 | | 257.6 |

At 1 Myr the default step of 1000 yr is converged at 200 m and 3 % below 250 yr at 100 and 50 m. All of the change is in the channel part (at 100 m: 306, 302, 291, 274 and 273 m), none in the hillsides.

**The effect lasts.** Mean height in m over 2.5 to 5 Myr of the 5 Myr runs (a mean over time, since the runs rise and fall together):

| Run | 250 yr | 1000 yr | 5000 yr |
|---|---|---|---|
| `default`, 200 m | 311.1 | 311.4 | 290.7 |
| `default`, 100 m | 451.6 | 430.9 | 405.6 |

At 100 m the default step is 5 % low and 5000 yr 10 % low against 250 yr, which need not be converged itself; at 200 m only 5000 yr is off, by 7 %. It comes through H2: creep acts once a step, after the river has cut the whole step's depth, and with a longer step it brings a river cell less per year (at 100 m, cells draining 3 to 10 km²: 2.08, 1.95 and 1.38 mm/yr at 250, 1000 and 5000 yr). The channels then cut less (1.83, 1.78 and 1.49 times their uplift) and lie lower. Without creep the step's effect has no one direction: from 1000 to 5000 yr `no-creep` changes by -1.9 % at 200 m and +3.1 % at 100 m, `bare` by -0.8 % and +7.5 %, the last not steady at 1 Myr (balance 1.05). So a remedy for H2 should take away the part that comes through creep; what is left is to be measured with it.

### 7. The shortcuts that have a key

Change of the mean height at 1 Myr against the default, at 200, 100 and 50 m. The seeds differ by 9 to 21 %.

| Variant | 200 m | 100 m | 50 m | Other |
|---|---|---|---|---|
| `g1`, deposition on | +47 % | +26 % | +12 % | further from steady than the default (balance 0.72, 0.65, 0.51) |
| `one-rock` | -32 % | -26 % | -16 % | relief 819 against 1163 m at 200 m |
| `no-fade` | -21 % | -17 % | | of a different land: sea stays sea |
| `n2` | -17 % | -20 % | | steady at 1 Myr (balance 1.00, 0.99) |
| `one-material` | +15 % | +21 % | +16 % | through H2 |
| `no-creep`, `soil-creep` | -8 % | -13, -12 % | -13, -12 % | hillslope median 0.41, 0.68, 0.80 against 0.28, 0.33, 0.31 |
| `smooth-deltas` | -1.3 % | -0.7 % | | |
| `slides-off` | 0.0 % | -0.1 % | | |
| `bare` | -40 % | -45 % | -51 % | all four at once |

### 8. Edges and towers (U2, F3)

- **Edges.** Of the 2044 edge cells at 100 m, 951 were dry at the start and never move; they take 5 to 6 % of the map's drainage (3 to 7 % over all runs), half of it below about 150 m and the highest at 555 m. Of the 1093 under the sea, 697 have risen above 0 m by 1 Myr and stay there as base level at 0 to 0.7 m; they take a quarter to a third. The rest is still sea. So the dry edges matter for a twentieth of the land, and the risen ones behave as sea level does.
- **Towers.** A mouth cell with no sea beside it but edge cells shares its step's sediment with those cells only, and theirs leaves the map (*read*). The volume is in metres over one cell, so the same river builds four times higher at half the cell size. `bare` ends with 8, 17, 39 and 54 single cells of 3, 12, 38 and 166 km at 200 to 25 m, all in the ring next to the edge, holding 0.6 to 0.8 km³. No other run ends with one, and no snapshot of the default or of `slides-off` shows a cell more than 16 m above all its neighbours: creep or slides alone spread them. So it is a hole in the rule, not an error of the default map; `bare`'s relief and hypsometric integral are useless because of it.

### 9. The sea and the lakes

At 100 m the starting sea is 887 km² of 2621 (34 %), 168 km³, 189 m deep in the mean and 782 m at most. Its volume is 111, 68, 33 and 5 km³ after 100 to 400 kyr. The rivers bring 0.5 km³ per kyr in the first 100 kyr, of which the deltas keep 78 %, and 1.7 km³ per kyr at 1 Myr. Of the 163 km³ of sea lost by 400 kyr, sediment fills about two thirds (109 km³ lie on the map then); the rest is the sea floor rising under the uplift map. The sea is under 1 % of the map from 0.4 Myr at 200 m, 0.5 at 100 m, 0.6 at 50 m and 0.8 at 25 m. The lakes of the starting map (129 to 168 km², 1.8 km³ at 100 m) are down to 1, 2, 7 and 24 km² at 100 kyr at 200 to 25 m.

### 10. Against real land (kind 2)

At 100 m and 1 Myr; the real ranges are the four unglaciated squares of S36. There is no real square at 50 or 25 m, so this kind cannot judge the change with cell size.

| Measure | real | `default` | `no-creep` | `one-rock` | `one-material` | `g1` | `n2` |
|---|---|---|---|---|---|---|---|
| slope, median | 0.18 to 0.33 | 0.30 | 0.60 | 0.29 | 0.26 | 0.31 | 0.39 |
| hillslope, median | 0.20 to 0.35 | 0.33 | 0.68 | 0.31 | 0.29 | 0.34 | 0.41 |
| hillslope, 95th percentile | 0.49 to 0.70 | 0.65 | 1.41 | 0.47 | 0.56 | 0.68 | 0.65 |
| steepness `ksn` | 32 to 45 | 64 | 40 | 50 | 83 | 81 | 51 |
| drainage density, 1/km | 0.29 to 0.74 | 0.70 | 0.79 | 0.70 | 0.66 | 0.71 | 0.67 |
| hypsometric integral | 0.29 to 0.40 | 0.34 | 0.31 | 0.29 | 0.38 | 0.39 | 0.31 |
| Hack exponent | 0.48 to 0.61 | 0.58 | 0.57 | 0.58 | 0.55 | 0.56 | 0.58 |

The default by cell size, 400 to 25 m: `ksn` 44, 50, 64, 82, 98; hillslope median 0.20, 0.28, 0.33, 0.31, 0.22. The default is inside the real ranges for slopes because S42 set it so; no variant has both the slopes and the steepness of the real squares. Heights, relief and `ksn` depend on the uplift rate and `K` we chose and on rock and climate we do not have, so they are no test by themselves (S36); the slopes are the stronger evidence, and they are the tuned ones.

### 11. Rates and time spans (kind 3)

| Quantity | Our runs (*measured*) | Published | Source, how much read |
|---|---|---|---|
| Rock leaving the land | 0.64 mm/yr at 1 Myr at 100 m; 0.77 to 0.79 once steady | Basins by ¹⁰Be: mean 0.22, median 0.054 mm/yr (1149 basins); in seismically active regions 0.37 | Portenga & Bierman 2011, **full** |
| Channel steepness at that rate | `ksn` 45, 60, 100 once steady | San Gabriel Mountains: 30 to 180 for 0.035 to 1.1 mm/yr; Siwaliks: 60 at 10 mm/yr; eastern Tibet: 500 at a tenth of that | DiBiase & Whipple 2011, **full**, checked |
| Hillslope gradient | median 0.27, 0.38, 0.49 once steady | Mean slopes stop rising near 30 to 34 degrees (0.58 to 0.67) above about 0.3 mm/yr, on 10 m data; 1.6 times lower on 90 m than on 2 m data in one basin | Montgomery & Brandon 2002, Binnie et al. 2007, **full**; Zhang & Montgomery 1994, **secondary** |
| Soil | a creep law at 0.6 to 0.8 mm/yr | Soil forms at up to about 0.17 mm/yr; disputed: thinner, patchier soil without a sudden end | Dixon & von Blanckenburg 2012, **full**, checked; Heimsath et al. 2012, **abstract** |
| Relief | highest less lowest: 1.0, 1.5, 2.3 km once steady | Active ranges: mean relief within 10 km of 1.0 to 1.5 km (another measure) | Montgomery & Brandon 2002, **full** |
| Time to a steady balance | 0.8 to 1.0 Myr (`bare`), 1.5 to 2.5 Myr (default) | 0.3 to 1.5 Myr by the formula (a helper's arithmetic); real ranges are held not to be steady through the ice ages | Whipple 2001, **abstract** |
| The sea filling | 168 km³ gone in 0.4 to 0.5 Myr: the sea floor rises 0.4 mm/yr in the mean, 0.3 of it deposit | Shelf prisms build up at 0.025 to 2 mm/yr and out at 0.8 to 80 km/Myr; deltas over long spans 1 to 30 km/Myr | Patruno et al. 2015, **full** |
| What stays at the mouth | all | Mississippi 67 to 81 %; large Asian rivers about half; Amazon two thirds on the shelf; Eel 20 to 50 %; Waipaoa 25 %; western Taiwan: the sand, and 15 % of the mud | Maloney et al. 2018, Nittrouer et al. 1991, Kao et al. 2008, **full**; Warrick 2014, **abstract**; others **secondary** |
| Sinking of deltas | none | Compaction up to 3 mm/yr, other natural sinking 0 to 5 mm/yr | Syvitski et al. 2009, **full** |
| Delta slopes | foreset 0.05 (2.9 degrees), topset 0.001 (0.06 degrees) | Foresets: muddy 0.03 to 1.5 degrees, sandy 0.1 to 2.7, shelf prisms 0.6 to 4.7, coarse fjord deltas 3 to 20. Plains of large deltas 0.001 degrees, gravelly ones 0.06 to 0.13 | Patruno et al. 2015, **full** |
| Lakes | gone within 100 kyr; none new | Lakes at the Alps' foot last 15 to 40 kyr and fill by deltas from their inlets; landslide dams mostly under a year; lakes are densest where the ice was | Einsele & Hinderer 1997, **secondary**; Messager et al. 2016, **full** |
| Sea level | fixed | About 130 m lower at each ice age, in cycles of about 100 kyr | Spratt & Lisiecki 2016, **full** |

Read together: the rates of our land are those of a fast, weak-rock range, which is what an uplift of 1 mm/yr and this `K` ask for. The speed of the sea's filling is not out of line with real shelves. What is out of line is that the map keeps all of it and makes no new room: real coasts lose a quarter to most of their mud beyond the mouth, sink by amounts of the same size as our deposit, and are cut into every 100 kyr by a sea 130 m lower. Fresh deposits would also take about twice the room of their rock (E8), which alone would fill the sea twice as fast. The lakes' short lives are as on real land; what is missing is anything that makes new ones (K4).

## Against the sources

The five claims named in session 1, then the others that the ranking will lean on.

| Claim | What the sources say | Source, how much read |
|---|---|---|
| The range of `n` | 1457 basins in 59 areas: mean `n = 2.6 ± 0.4`, "generally > 1"; `m/n = 0.51 ± 0.12`. Steady-state data give mostly `n` about 2, moving knickpoints about 1; `n = 1` "is mainly a matter of convenience" | Harel et al. 2016, **full**, checked; Lague 2014, **full**; Hergarten & Pietrek 2023, **full** |
| Where channels begin | Mapped channel heads at mean areas of 413 to 20 816 m² in four regions; hillsides 89 to 123 m long as basin medians (98 to 228 m singly); the river law's slope against area breaks down below 0.1 to 5 km², where debris flows cut | Clubb et al. 2014, Grieve et al. 2016, **full**; Hergarten 2020 quoting Wobus et al. 2006 and Stock & Dietrich 2003; Montgomery & Dietrich 1988, **abstract** |
| Soil creep's `D` | 0.0001 to 0.0007 m²/yr in deserts, 0.0005 to 0.0055 in half-dry regions, 0.0085 to 0.016 on wet coasts; 0.0048 and 0.0088 at one site by rock. Other models: 0.01 to 0.1 (TTLEM 0.036 at 100 and 500 m, a FastScape example 0.1 at 250 m, HyLands 0.01 at 50 m) | Hurst et al. 2013 quoting Hanks 2000, **full**, checked; Campforts et al. 2017, 2022, **full**; Fernandes & Dietrich 1997 not read |
| What share of a river's load stays at its mouth | A quarter to four fifths; sand stays and mud travels (row "What stays at the mouth" above) | as there |
| How much the crust rises when rock is taken off | Five sixths of the thickness, if the region is wide. A plate 10 to 50 km thick spreads a load over 190 to 650 km, so a strip 51 km wide gets back 0.2 to 0.6 of what it loses and a valley almost nothing (the table is a helper's arithmetic from Montgomery & Stolar's formula). Delta loads: 0.5 to 8 mm/yr in older studies, under 0.5 in newer ones | Molnar & England 1990, **full**, checked; Montgomery & Stolar 2006, Tesauro et al. 2012, **full**; Wolstencroft et al. 2014, **secondary** |
| Thresholds and floods | "A successful model must include at least thresholds of motion and/or detachment and a representation of the stochastic distribution of floods"; with them the law behaves as with `n` of 1.6 to 2.2 | DiBiase & Whipple 2011, Lague 2014, **full** |
| The slope where hillsides give way | In the nonlinear creep law 0.8 to 1.25 (fits down to 0.57); HyLands uses 1.2 and 0.78. Ours: 0.6, 0.8, 1.5 | Hurst et al. 2013, Campforts et al. 2020, 2022, **full**; Roering et al. 1999, **secondary** |
| How HyLands slides | A cell steeper than the friction angle fails by chance, more likely the higher it stands; the scar is a plane cut back into the slope; debris spreads to all lower cells and comes to rest over a length that grows without limit near the critical slope. Ours fails every step, trims one slope and drops a share per cell | Campforts et al. 2020, 2022, **full** |
| D8 against spreading routes | D8 "yields unrealistic predictions" on slopes not along one of its 8 directions; spreading over all lower cells errs under 10 % on cones. A spreading route made one model's valley spacing independent of cell size, but that model moves sediment by a diffusion-like law, not ours | Prescott et al. 2025, Armitage 2019, **full** |
| Runoff | 35 to 40 % of the rain on land reaches rivers | **secondary** (two water-budget summaries) |
| Splitting and the time step | "All models in this field compute flow directions and changes in topography in separate steps"; the implicit river step is exact for a steady state and not for changes; without a limit on the step it halves the swing of erosion rates at 100 m | Hergarten 2020 (ESurf 8, 841), Campforts et al. 2017, **full**; Braun & Willett 2013 not read |

Not found: any published number for the error of doing the processes one after another, any study of what fixed edge heights do to a map, and a table of `K` from field studies at `m = 0.5`.

## More accurate methods

For the shortcuts that move the result. Times are for a step of the default config: about 0.4 s at 1024² (these runs, three side by side) and 4.9 s at 4096² (S43); of it, fill and routing take 46 %, the river law 23 %, slides 19 %, creep 5 % (1024²). `lmcli run` peaks at 2.9 GiB at 4096² (S37). Costs of methods we do not have are estimates.

| For | Method | Source | Time | Memory | Difficulty and risk |
|---|---|---|---|---|---|
| H2, L5, E1, E2 | **Rivers as lines.** Cells that drain less than a channel area `A_c` are hillside: no river law, only creep and slides. Cells from `A_c` up are river, with `K` times `sqrt(2 A_c) / dx`, the number of cells each river cell takes rock from | Hergarten 2020, eq. 16, **full**, checked | none | none | One step for the rule (river law, a config key, the Python second version, the steady-slope tests) and one for setting `k`, `D`, `hard_k_factor` and the slide limits again (S42's study), since every result and picture changes. The paper shows a "much weaker dependence", not none (steepness 1.6 to 2.0 over a tenfold change of cell size), on steady maps without slides or layers. With `g > 0` and with two materials nothing is published. `A_c` is a new value, 0.01 to 5 km² in the sources; where it is below a cell's own area every cell is a river |
| H2, L5, E1, E2 | **The same split, with hand-over.** Below `A_c` only creep and slides; from `A_c` up only the river law, and what creep and slides bring to a river cell joins the river's load at once, as it now does at a lake or the sea | TTLEM (Campforts et al. 2017, **full**): `A_c = 0.05 km²` in their runs | none | 1 byte a cell | As above. The steady state is the same as the first method's; they differ while things change. Hergarten calls it one-way: rivers do not feel the hillsides. With `g > 0` they would, through the load. `sim/fixed_cells.hpp` already hands creep and debris to lakes and mouths |
| H2 | Scale the river law by a river width over the cell size, or creep's input by its inverse | Perron et al. 2008, **full**; Pelletier 2010, **secondary** | none | none | Small, but Hergarten shows both leave channels too steep by the valley spacing over the width. Not advised |
| H2 | Keep `K dx^m` fixed (area per width) | Litwin et al. 2025, **full** | none | none | Small; it "does reduce the dependence ... but does not eliminate it" |
| E1 | Hillsides by a river law without area | Hergarten & Pietrek 2023, **full** | less | none | Large: replaces creep, never reaches a steady state, fails on a real 5 m map by its authors' account. Not ready |
| F1, F2, U3 | **Let the open sea take sediment:** what a fan would put beyond the edge leaves, or a share of the mud does | none; S32 tried two such rules | none | none | Small. The user chose the present rule at S32 after seeing 46 and 65 % lost, and on 2026-12-15 a share that leaves at each mouth (AF3) |
| F1 | Diffusion of sediment under the sea, sand and mud apart | Yuan et al. 2019, **abstract**; FastScape's code read | each pass over the sea is cheap (under 1 s at 4096² by a helper's estimate), but passes repeat until settled, up to 1000 | 2 to 3 fields | Large: a new solver (alternating directions), a second sediment kind, porosity, two coefficients (150 and 300 m²/yr in FastScape's example) without a source for our map. At 25 m cells the scheme is far past where it is accurate |
| F2, U1 | Bending of the plate under loads | gFlex (Wickert 2016, **full**); FastScape's code | one transform a step, on a coarse grid if wished: small | 1 field | Medium in code. But the map is smaller than the length a plate bends over, so the answer is set by what is assumed outside the map, and inside it is nearly one rise for all: the same as another uplift rate. Not worth a solver at this map size |
| R1, R4, R8 | Spreading routes (water to all lower cells) | FastScape's code read: the implicit river law takes several receivers, "only for the linear case" (`n = 1`) | routing, areas and the river law about 2 to 3 times (they are 70 % of a step) | 8 shares a cell: 0.5 GiB at 4096² as 4-byte numbers | Very large: routing, areas, river law, lakes, mouths, the river display and both Python versions assume one receiver; the `n` other than 1 solver would go. No source shows it removes E1 or H2 in a model like ours |
| E3, E5 | `n = 2` as a stand-in for thresholds and floods | Lague 2014, Harel et al. 2016 | river law 4 times slower (S24): a step about 1.7 times | none | A config change and the tuned values set again. The solver exists and is tested |
| E7 | `g = 1` | Yuan et al. 2019 | river law 5 times at 1024², 12 times at 4096² (S29) | none | A config change. Which `g` is nearer real land was not checked against a source |
| L1 to L3 | Slides by chance on a cut-back plane | HyLands (Campforts et al. 2020, 2022, **full**) | about that of our slide stage | none | Large: three new values (cohesion, friction angle, a return time) without a source for our map; results then depend on the random numbers and, through the chance per step, on the step |
| H3 | Creep that speeds up near a critical slope | Roering et al. 1999, **secondary**; Perron 2011 not read | above linear creep; explicit steps shrink near the critical slope | none | Medium. TTLEM itself uses linear creep and a threshold cut, as we do; Landlab's implicit version carries a warning of known instability |
| E6, S1, S2 | Shorter steps | - | in proportion: 250 yr is 4 times | none | A config change. Needed on fine cells as things stand (3 % at 50 m) |
| E6 | An explicit river step that keeps knickpoints sharp | TTLEM (Campforts et al. 2017, **full**) | several small steps inside each, more on fine cells and large rivers: about 3 at 100 m, 12 at 25 m | none | Large: a second solver beside the implicit one; with `g > 0` nothing is published |
| K2 | Lakes filled from their inlets | our own delta rule | small | none | Medium (fans inside lake groups, the spill level, the ledger). Lakes are gone in 100 kyr either way |
| U2 | Dry edge cells that follow the land beside them | none | none | none | Small in code, but a new rule of our own; it concerns 5 % of the land |
| F3 | A limit to what a mouth cell takes, the rest off the map | none | none | none | Small. Only shows with creep and slides both off |
| E8 | Pore space: a deposit takes more room than its rock | porosities of 0.4 to 0.6, **secondary** | none | none | Medium: the ledger counts rock, so it needs a second volume. It fills the sea faster |
| R7 | Sea level as a forcing over time | Spratt & Lisiecki 2016, **full** | none | none | Medium: `sea_level_m` is a value in the delta rule already, but the uplift map, the coast and the lakes assume 0 |

## The ranking

Largest effect on the result first. Shortcuts that share a cause or a remedy share a row, and every shortcut of the list is in one row. *Effect* is from "The shortcuts" and "Results", on the mean height of dry land at 200, 100 and 50 m unless said. Method, cost and difficulty are those of "More accurate methods", in short. *Now* means before speed step 2. The recommendations are Claude's; what the user chose is under "The user's choice".

| Rank | Shortcuts | Effect on the result | More accurate method | Cost | Difficulty and risk | Recommendation |
|---|---|---|---|---|---|---|
| 1 | **H2, L5, E1, E2**: hillside rock is laid on the river's bed; the river law acts on every cell | Once steady, +39 and +56 % with each halving of the cells; channels cut 1.3, 1.8 and 2.9 times their uplift; `ksn` 64 at 100 m against 32 to 45 real. With the river law alone, hillsides gain about 30 m with each halving, without end. Part of the time step's effect (rank 3) | Rivers and hillsides on separate cells: below a channel area `A_c` only creep and slides, from `A_c` up only the river law, and what creep and slides bring to a river cell joins the river's load (as in TTLEM) | No time; at most 1 byte a cell | One step: river law, creep, slides, the ledger, a config key, the Python second version, tests. Its check is the ladder at 200, 100 and 50 m to 5 Myr (1.5 hours of runs). Nothing is published for a model with slides, layers and two materials; `A_c` is a new value; a cell larger than `A_c` has no hillside | **Implement now.** The largest error; it sits in the code speed step 2 makes faster and in the rivers S47 cuts channels along; no later milestone removes it |
| 2 | **H1, E4, H3, L1** and G1's factor: `D`, `k`, `hard_k_factor` and the slide limits were set by tuning at 100 and 200 m, with rank 1's error in place | `D = 0.2` is 12 to 2000 times a real soil's and twice the largest of another model. It bought real hillslopes with channels too steep. Creep off: -8, -13, -13 % | Set them again once rank 1 is in, with `A_c`, by S42's method: against the real squares and against the cell-size ladder | No run time; a study's runs | One study step. Every result and picture changes, so the README's pictures are retaken. Without a river law on hillsides, slopes may stand at the slide limits; then the limits, which have no source and are measured over one cell, carry the weight `D` carries now | **Implement now**, as rank 1's second step. Not a choice of its own: the split undoes S42's values. *Done 2026-12-16 (AF2): `D = 0.4`, the rest kept; `af2-values.md`* |
| 3 | **S2, S1, E6, H4, E10**: one step of 1000 yr, processes one after another; and no run is steady at 1 Myr | Balance at 1 Myr 0.94, 0.84, 0.66; steady after 1.5, 2 and 2.5 Myr. The 1000 yr step is 3 % low at 100 and 50 m at 1 Myr and 5 % low at 100 m once steady; 5000 yr is 7 to 10 % low | Shorter steps; or an explicit river step that keeps knickpoints sharp (TTLEM) | Steps: in proportion (250 yr is 4 times). Explicit: about 3 inner steps at 100 m, 12 at 25 m | Steps: a config change. Explicit: large, a second solver, nothing published with `g > 0` | **Accept, and measure again with rank 1.** The part that comes through creep on the river's bed should go with it; rank 1's ladder runs at 250 and 1000 yr and says what is left. No second solver. From now on studies are read at a steady state. *Measured again (AF2): 1000 yr within 1 % of 250 yr, 2000 and 5000 yr 3 to 4 % low; `af2-values.md`* |
| 4 | **F1, F2, U3, R7** and E8's pore space: the sea keeps all that reaches it, nothing sinks, the sea floor near the coast rises, sea level is fixed | The sea is full by 0.4 to 0.8 Myr: two thirds of the filling is sediment, one third the floor's own rise. Real coasts keep a quarter to four fifths at the mouth and sink by 0 to 5 mm/yr, and the sea stands about 130 m lower in every ice age | (a) A share of what reaches a mouth leaves the map. (b) Sediment spreading under the sea, sand and mud apart. (c) Sinking. (d) Sea level over time | (a) none. (b) up to 1000 passes over the sea a step, 2 to 3 fields. (c), (d) none | (a) small: one key, and the ledger has the term. (b) large, with two coefficients without a source. (c) no rule with a source at this map size: a plate spreads loads over 190 to 650 km. (d) medium | **(a) as a small step after rank 2, if the user reverses the choice of S32;** else accept. It makes the sea last longer, not for good. (b), (c), (d): later sediment work and M10. U3: accept, a choice of the world |
| 5 | **E7**: `g = 0`, rivers put nothing down on land | `g = 1`: +47, +26, +12 %, and further from steady. No valley floors or plains built by rivers | `g = 1` (Yuan et al. 2019) | River law 5 times at 1024², 12 times at 4096² | A config change, values set again. Which `g` is nearer real land was not checked against a source | **Accept for now.** Decide with the open problem of rivers on plains (before M4c), after speed step 2 has measured runs with deposition. Rank 1's plan says what its hand-over does at `g > 0` |
| 6 | **E3, E5**: `n = 1`; no thresholds or floods | `n = 2` at the same steady slopes: -17, -20 %, steady by 1 Myr. Where uplift changes (the fade, a command) our steepness follows in proportion; real channels by about its square root (DiBiase & Whipple 2011: 6 times the steepness for 31 times the rate; this session's arithmetic) | `n = 2` as a stand-in | River law 4 times, a step 1.7 times | A config change, values set again; the solver exists and is tested | **Accept until M6**, where discharge replaces area (R6) and floods and thresholds can be put in themselves. The card names `n = 1` a convenience |
| 7 | **G1**: two kinds of rock in layers of our own making | Uniform rock: -32, -26, -16 % | None short of a geological history | | | **Accept.** Part of the world, like the seed and the starting ground; D3 gets a row for it. Its factor is set in rank 2 |
| 8 | **E8**: one sediment, twice as easy to cut as rock, without a source | Sediment as hard as rock: +15, +21, +16 %, through H2 | Grain sizes; pore space | Pore space: none | Medium: the ledger counts rock, so a second volume | **Accept; measure again after rank 1**, which takes the hillside rock off the beds. Grain sizes and pore space: later sediment work. *Measured again (AF2): 1 to 2 %; `af2-values.md`* |
| 9 | **R8, T2, R1, R3**: D8; a river's length counted along its steps; a smoother start on coarse cells | With the river law alone, rivers are 9 to 14 % longer with each halving and the channels 6 to 16 % higher | Spreading routes | Routing, areas and river law 2 to 3 times (70 % of a step); 0.5 GiB at 4096² | Very large; the solver for `n` other than 1 would go; no source shows that it removes E1 or H2 | **Accept.** Likely what is left of the change with cell size after rank 1; the ladder says how much |
| 10 | **R4**: a river has no width or banks, so rivers on plains do not merge | 2.8 to 3.6 crossings per 10 km against 1.0 to 1.9 real (S43) | Not known for this model | | | **Later:** the open problem before M4c, as decided 2026-12-11 |
| 11 | **L2, L3, L4**: every cell over its limit fails each step; runout by a share per cell | Default: 0.0, -0.1 %. Where creep is weak, slides carry a third of the rock | Slides by chance on a cut-back plane (HyLands) | About that of our slide stage | Large: three values without a source; results depend on the random numbers and the step | **Accept**; look again after rank 2 if slides then carry much of the rock |
| 12 | **U2, U1, T1, T3**: fixed edges; uplift a rate times a map; the starting ground fixes coast and edges | 3 to 7 % of the map drains to dry edges; seeds differ by 9 to 21 % | U1: bending of the plate. U2: edge cells that follow the land | U1: one transform a step. U2: none | U1: medium, and at this map size the same as another uplift rate. U2: small, a rule of our own | **Accept** |
| 13 | **K1 to K4**: lakes keep everything, fill evenly, never erode; nothing makes new ones | Lakes are gone within 100 kyr, as on real land; none are new | K2: fill from the inlets. K4: ice, faults, sinking | Small | K2: medium | **Accept** K1 to K3 (the flicker of filled beds stays open). **K4: M7b**, glaciers |
| 14 | **F3, F4, F5**: towers in pockets; one fan a mouth cell, with fixed roughness; delta slopes | F3 only with creep and slides both off. Smooth deltas: -1.3, -0.7 %. The slopes are those of gravelly deltas | F3: a limit to what a mouth cell takes | None | Small | **Accept.** F3 is a hole in the rule, not an error of a default map; Known limits says so |
| 15 | **R2, R5, R6**: lakes always full; uniform, steady rain that all runs off; erosion reads area | Nothing on the land. The discharges shown, and S46e's river widths, are those of 2.5 times the world's mean runoff share | Rain patterns, runoff, discharge in the river law | | | **M6**, as planned |
| 16 | **E9**: the details of deposition | None at the default `g = 0` | | | | **Accept** (Known limits) |

### Rank 1 in more words

**Two published ways.** Both call a cell a river from a channel area `A_c` up and a hillside below it, and both keep the river law off the hillsides, which ends E1.
- *Hand-over* (TTLEM, Campforts et al. 2017): creep and slides do not act on river cells, and what they bring to one is carried off by the river. Hergarten's words for it: "all hillslope material entering the rivers is immediately excavated without any further effect", a coupling one way.
- *Hergarten's factor* (2020, eq. 16): creep still lays rock on the river cells, and their `K` is multiplied by `sqrt(2 A_c) / dx`, the number of cells a river cell takes rock from, so that it can remove it. Session 2 had `2 sqrt(A_c) / dx`. The text of the paper as saved has lost its root signs; its table 2 decides: the area served is `1.508 A_c^0.478` cells, 4.5 at `A_c` = 10 cells and 13.6 at 100, against 4.5 and 14.1 by `sqrt(2 A_c)` and 6.3 and 20 by `2 sqrt(A_c)` (*source*, **full**, this session's arithmetic).

**Recommended: hand-over.**
- At a steady state every river cell cuts exactly its uplift at every cell size, as `bare` shows today (1.00), and `K` keeps its meaning, so the steady-slope and knickpoint tests stand as they are. Hergarten's own test of his factor leaves a steepness of 1.6 to 2.0 where 1 is expected, and he writes that "it is not clear whether it converges".
- No sediment from the hillsides lies on the beds, so `k_sediment`, which has no source, stops setting how steep channels are (E8).
- The code has the mechanism: creep and debris are handed to lakes and river mouths already (`sim/fixed_cells.hpp`).
- With `g = 0` the river does not feel the hillsides at all. That is what "detachment-limited" assumes of the river's own rock too. With `g > 0` the hillsides' rock could join the load `Q`, which is how Yuan et al.'s law lets a river feel its load; but creep and slides run after the rivers in a step, so AF1's plan has to say how.

**What it will not do.**
- It does not make results independent of the cell size. A hillside must be several cells long to be resolved: with `A_c` = 0.05 km², TTLEM's value, a hillside is about 2 cells of 100 m long and 9 of 25 m. D8's longer rivers on finer cells (rank 9) stay.
- It needs values of its own (rank 2). Without the river law the hillsides are shaped by creep and slides alone, and at an uplift of 1 mm/yr real hillsides are slide-limited (Montgomery & Brandon 2002). How the land looks then is not known before it is built. "Two errors can cancel" (the review's scope) applies: the comparison with real land may get worse before rank 2.
- So the rule should come with a key that is off by default, giving today's results bit for bit, and the default should change in rank 2's step, once, with the new values and the pictures.

**What it should bring,** to be measured by its ladder: channels that cut their uplift at 200, 100 and 50 m; a change of the mean height with each halving that is no larger than between seeds; a 1000 yr step that is converged at 100 m.

### The sea in more words (rank 4)

The rate is not far off: the default land's rivers bring 0.5 km³ per kyr at first and 1.7 at 1 Myr, the sea holds 168 km³, and real shelves and deltas build out at speeds of the same order (Patruno et al. 2015). A small map with a third of sea beside a range that rises by 1 mm/yr loses its sea within about a million years under any rule that keeps a realistic share (an estimate from the runs' volumes). What the model has wrong is the share: of what reaches a mouth it keeps 99.5 %, where coasts off fast, weak ranges keep a fifth to a half (Eel, Waipaoa, western Taiwan) and others half to four fifths.

The fade is not the cause. Without it (`no-fade`, *measured* from `out/accuracy`), 114 km² of the 887 km² of sea are left at 0.5 Myr and 91 at 1 Myr at 100 m, against 5 and 4 with it.

At S32 the user saw 65 and 46 % of the fans' volume leave under two edge rules and chose the present one (0.6 %). A share that leaves at every mouth is a third rule: it does not depend on where the map's edge is, and its value has sources. With half kept the sea would last at most one and a half times as long with the default fade, since a third of the filling is the floor's own rise, and at most twice as long without it; less in so far as the rivers' load grows with time (an estimate, which AF3 measures).

## D3

`PLAN.md`, D3, level 1 asked for "convergence under grid refinement", strictly. Each process meets it on its own test case (the knickpoint, the sine hill, the parabola, the fans). The whole model does not, and by the equations as built it cannot (E1, H2). The wording proposed here, which the user approved and `PLAN.md` now has:

- **Level 1, verification:** analytic solutions, conservation, and convergence of each process on its own test case as cells and steps shrink. Strict, as before.
- **New, for the whole model:** put together, the equations need not have an answer that finer cells approach. The target: at a steady state channels cut their uplift within 5 % at every cell size, and a halving of the cells between 200 and 25 m changes the mean height by less than seeds differ (9 to 21 %). Not met today (channels 1.3 to 2.9 times, +39 and +56 %). Until it is, every result is stated with its cell size, and a study states the change with each halving at a steady state.
- **Level 2, validation,** gains the third kind of measure: rates and time spans against published figures, where landform statistics cannot judge (lakes, deltas, the sea).
- **Rows for what has none:** rock layers (plausibility, like the starting ground); lake filling and deltas (rules that keep the volume; rates within published ranges); uplift and the map's edges (a stated rule and the ledger).

## What was not measured or checked

- What the split of rivers and hillsides gains: measured since, in "AF1: the ladder" below.
- K2 (how a lake fills) and R1 (D8 against spreading routes): nothing in the runs separates them.
- Why the mean height goes on falling after the first balance.
- The real squares: none at 50 or 25 m, and how fast they erode is not known, so kind 2 cannot judge the change with cell size or the hillslopes of a land that rises by 1 mm/yr.
- The costs of methods we do not have are estimates; sources read as abstract or secondary are marked so in the tables.
- Session 3 added two figures of its own: the sea without the fade (*measured*, from the `no-fade` runs' `measures.json`) and the arithmetic on Hergarten's table 2 and on DiBiase & Whipple's range. It read Hergarten 2020 again for rank 1 and no other source.
- Corrected in session 3, comments and documents only: what edge cells do, in `configs/default.toml`, `configs/check-64.toml`, `src/sim/evolution.hpp` (steps 2 and 3), `src/core/config.hpp` and `docs/conventions.md`; the pocket's tower and the lakes' life in Known limits and the cards.

## The user's choice

Made 2026-12-15, one at a time (`PLAN.md`, decision log):

1. **Ranks 1 and 2: build, by hand-over.** Rivers and hillsides on separate cells, then the values set again, before speed step 2. Steps AF1 and AF2 in `IMPLEMENTATION.md`.
2. **Rank 4: build the share that leaves at a mouth,** as a small step after rank 2 and before speed step 2. Step AF3. It replaces the choice of S32 for the default map.
3. **D3: reworded as proposed above** (`PLAN.md`, D3).
4. **Nothing else is built now.** Ranks 3 and 5 to 16 stand as recommended: accepted, measured again with AF1 and AF2, or left to the plains problem, M6, M7b, M10 and the later sediment work.

The drafts of the three steps were approved with the review (2026-12-15); each has a plan session and an execute session. Speed step 2 starts when they are in `main`.

## AF1: the ladder

Step AF1 built rank 1 by hand-over (`src/sim/channels.hpp`, `[erosion] channel_area_m2`, off by default). *Measured* 2026-12-15: the default config with `channel_area_m2 = 50000` and nothing else changed, 5 Myr, seed 1, beside the review's runs of the default (`default`, 5 Myr). Cases and tables: `study_accuracy.py` and `accuracy_cells.py` with `--out out/af1 --only channels`. The values (`k`, `D`, the slide limits) are still those set for the old rule; AF2 set them again and made the rule the default (`af2-values.md`, whose ladder replaces this one for today's default).

**With the key on, this map comes near D3's target from 200 to 50 m.** Averaged over the snapshots from 3 to 5 Myr, channels of every drainage area from 0.1 to 100 km² cut their uplift within 6 % (D3 asks for 5 %), and a halving of the cells changes the mean height by -0.4 and +1.6 %, against 9 to 21 % between seeds. D3 asks for it down to 25 m, which was not run, and the default, with the key off, is far from it.

*Corrected 2026-12-15 (AF2).* This paragraph first said that the target is met, from the medians at 5 Myr below. Those are within 5 % at that snapshot only: at every other one from 1 to 4.5 Myr at least one class is outside, down to 0.69 (50 m, 0.1 to 0.3 km²), because the median follows how much hard rock is at the surface. The mean does not (`docs/plans/af2-plan.md`, Execute notes).

### Mean height

In m, with the channel part / hillside part (Results 3).

| | 200 m | 100 m | 50 m | 100 m, 250 yr |
|---|---|---|---|---|
| default, 1 Myr | 336 (214 / 122) | 438 (291 / 147) | 564 (400 / 165) | 451 (306 / 146) |
| **river cells, 1 Myr** | 335 (183 / 152) | 343 (190 / 152) | 352 (192 / 160) | 346 (195 / 151) |
| default, 5 Myr | 302 (186 / 116) | 418 (257 / 161) | 654 (392 / 262) | 439 |
| **river cells, 5 Myr** | 307 (157 / 150) | 304 (159 / 145) | 308 (155 / 153) | 308 |
| default, mean over 2.5 to 5 Myr | 311 | 431 | 660 | 452 |
| **river cells, mean over 2.5 to 5 Myr** | 315 | 314 | 319 | 318 |

- **Change with each halving,** 200 to 100 and 100 to 50 m: +2 and +3 % at 1 Myr (default +30 and +29 %), -1 and +1 % at 5 Myr (default +39 and +56 %). At 5 Myr neither part grows with finer cells.
- **Time step:** 1000 yr is 1.3 % below 250 yr at 100 m over 2.5 to 5 Myr (default 5 %).
- **Balance:** 0.90 at 1 Myr at all three sizes, and 1.02 to 1.03 at 1.5 Myr. The default gets there after 1.5 to 2.5 Myr, later on finer cells; now the cell size no longer sets the time. The mean still falls slowly after that, by 6 to 9 % from 1.5 to 5 Myr, as the default's does. So that fall does not come from rock on the beds.

### Cut over uplift

Median of `K A^m S / U` at 5 Myr, by drainage area in km², river cells at full uplift (the default: all dry cells).

| Run | to 0.1 | 0.1 to 0.3 | 0.3 to 1 | 1 to 3 | 3 to 10 | 10 to 30 | 30 to 100 |
|---|---|---|---|---|---|---|---|
| default, 100 m | 0.64 | 1.43 | 1.69 | 1.79 | 1.78 | 1.78 | 1.69 |
| river cells, 200 m | 1.03 | 1.01 | 0.98 | 0.97 | 0.95 | 0.98 | 1.04 |
| river cells, 100 m | 1.04 | 0.97 | 0.97 | 0.97 | 0.97 | 0.97 | 0.97 |
| river cells, 50 m | 1.02 | 0.98 | 0.97 | 0.97 | 0.97 | 0.98 | 0.98 |
| river cells, 100 m, 250 yr | 1.04 | 0.96 | 0.98 | 0.97 | 0.97 | 0.97 | 0.99 |

The furthest from 1 is 0.954 (200 m, 3 to 10 km²); the few cells above 100 km² at 50 m (36 of them) have 1.05, on the limit. No class has sediment on its bed (median).

**These are medians over a wide spread, which comes from the rock layers.** Of cells draining 0.1 km² or more, those on soft rock have a median of 1.02, 1.01 and 1.00 (200, 100, 50 m), those on hard rock 0.76, 0.71 and 0.67, and the mean of all is 1.04, 1.02 and 0.99. Single cells lie anywhere from 0.3 to 1.8 (10th to 90th percentile of each kind). With uniform rock (`hard_fraction = 0`, all else the same, 200 m, 5 Myr) the spread is gone: the median is 1.0000 in every class of area, and 90 % of the cells lie between 0.984 and 1.000. So the rule does what it should, and in layered rock no single cell is steady: uplift carries the layers through the surface, hard bands rise while they are cut slowly, and the soft rock beside them is cut faster (the reading of the figures, not followed in time).

### Other measures, 5 Myr

| | default, 200 / 100 / 50 m | river cells, 200 / 100 / 50 m |
|---|---|---|
| relief, m | 1028 / 1470 / 2304 | 969 / 1017 / 975 |
| `ksn` | 45 / 60 / 100 | 34 / 33 / 33 |
| hillslope median | 0.27 / 0.38 / 0.49 | 0.59 / 0.53 / 0.53 |
| hillslope 95th percentile | 0.53 / 0.67 / 0.78 | 0.99 / 0.97 / 0.98 |
| drainage density, 1/km | 0.68 / 0.68 / 0.57 | 0.70 / 0.73 / 0.74 |
| river cells, share of dry cells | | 0.35 / 0.19 / 0.08 |
| handed over, share of what left the map in the last 0.5 Myr | | 0.64 / 0.80 / 0.90 |
| of that, by slides | | 0.12 / 0.17 / 0.31 |
| cut by slides in 5 Myr, 10^9 m3 | 8 / 142 / 516 | 676 / 1309 / 2688 |

- **Channels as steep as real ones:** `ksn` is 33 at 100 m, at the low end of the 32 to 45 of the real squares.
- **Hillslopes are now too steep:** the median is 0.53 at 100 m, where the real squares have 0.20 to 0.35 and S42's values gave the default 0.33 at 1 Myr. The river law no longer lowers them, and 95 % of them stand below 1.0, between the limits of soft rock (0.8) and hard rock (1.5). This is what AF2 is for.
- **Slides still depend on the cell size:** they cut twice as much with each halving, and creep carries less. The sum does not change the mean height, since the rivers take all of it.
- **Kinds change:** of the river cells at the end, 2, 11 and 12 % (200, 100, 50 m) were not river cells 0.5 Myr earlier. Nothing in the tables shows harm from it. How often a cell changes from step to step was not measured.

**Not measured:** other channel areas, other seeds, 25 m cells, `g > 0` over long runs (there a river deposits less than `g` says, and less on finer cells: `src/sim/erosion.hpp`, A DEPARTURE FROM THE PAPER), and the comparison with real land by its own script. AF2 ran all of these but `g > 0` (`af2-values.md`). That the result hardly depends on the cell size was shown for one map and one set of values.
