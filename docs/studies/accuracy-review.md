# Accuracy review

Between S46e and speed step 2 (`IMPLEMENTATION.md`). How accurate the simulation is against real land, where corners were cut, and which of them to fix. It changes no simulation code, config default or frozen definition.

**State: session 1 of 3 (2026-12-15).** Done: every process read in the code, with its section below; the list of shortcuts, as far as reading goes; the runs designed and started. Open, for sessions 2 and 3: the runs' results as a whole, the claims checked against their sources, the cost and difficulty of each more accurate method, the ranking and the recommendations. "First results" below are from the smallest runs only, one seed, and may change.

**What is marked how.** *Measured*: by a run named here. *Read*: from the code or a study of ours. *Not checked*: said from background knowledge, with no source read for this review. Every statement about real land in this session's text is *not checked* unless it cites one of our studies; session 2 checks those that the ranking rests on.

## Decided at the start (user, 2026-12-15)

- **The measure** has three kinds: (1) the change with cell size and time step; (2) S36's and S39's comparisons with real land (`landform.py`); (3) each process's rates and time spans against published figures, since landform statistics cannot judge lakes, deltas or the sea filling up. Figures of kind 3 are marked as read, not measured.
- **Runs:** config values only, release build, up to 2048² (25 m cells), about 10 hours of machine time in all, in `out/accuracy/` (not committed). Nothing at 4096² without asking first.
- **Sessions:** three on Fable. An execute session is added only if a run needs new code, on a branch that is not merged.

## How to run it

    cmake --build --preset release
    tools/.venv/bin/python tools/python/study_accuracy.py --out out/accuracy

64 cases, sorted cheapest first; a finished segment is not run again. Each case is `configs/default.toml` with the keys of one variant replaced (the table under "The runs"), at a number of cells a side (the map keeps its 51.2 km, so 128, 256, 512, 1024 and 2048 cells are 400, 200, 100, 50 and 25 m), a time step and a length. `out/accuracy/<case>/measures.json` holds the measures of `study_sediment.py` at every tenth of the run and those of `landform.py` at its end; `out/accuracy/tables.md` the end values.

The default cases at 200 and 100 m give S43's mean heights again (336.5 and 438.2 m), so the simulation's numbers have not moved since.

## The model in one paragraph

A grid of square cells holds bedrock and sediment. One step of 1000 years: the water of the step's start is found (fill, D8 routing, drainage area); every cell rises by the uplift rate times a fixed map; rivers cut by the stream power law `K A^m S^n` on every dry cell, implicitly; creep moves ground by `D lap(z)`, explicitly; slopes over a limit slide; lakes keep what reached them; the sea keeps what reached it as cones at the river mouths. The exact rules are in the headers of `src/sim`, and `docs/models/` summarises them.

## Process by process

For each: what it computes and assumes, the method, where its values come from, D3's target (`PLAN.md`) and whether it is met. Shortcuts are numbered and listed in the next section (F is for the deltas' fans; D3 always means the decision in `PLAN.md`).

### Initial terrain (`sim/terrain.hpp`, `noise.hpp`)

Eight octaves of gradient noise, each half as long and half as high as the one before, scaled into ±`relief_m`. It assumes nothing physical: D3 asks for plausibility only, and erosion is meant to supply the rest. Its values are free choices. **D3: met.** What matters for accuracy is not its look but what it fixes for the whole run: the coast that the uplift map is made from, the share of sea, and the heights of the map's edge (T3, U2, U3). Three seeds at 200 m end with a mean height of 336, 267 and 281 m (*measured*): the choice of seed alone moves it by about a fifth, which is the scale to hold each shortcut's effect against.

### Fill, routing and discharge (`sim/depressions.hpp`, `flow.hpp`, `drainage.hpp`)

Every depression is full to its spill; each cell sends all its water to one of 8 neighbours (D8); drainage area is a count of cells, and discharge is area times a uniform rain. **D3 (exact on the grid): met.** A second version in Python gives the same bits, and the water balances to 1e-12. Against real land the shortcuts are the usual ones of D8 and of steady rain (R1 to R7). Two of them reach far into other processes: a river has no width or banks, so it cannot split or leave its bed (R4), which is part of why rivers on plains do not merge; and on an even slope a cell's drainage area is a strip one cell wide, so it changes with the cell size (R1, used by E1).

### River erosion and deposition (`sim/erosion.hpp`)

`dz/dt = U - K A^m S^n + (g / N) Q`, solved implicitly down the routing tree (Braun & Willett 2013), with Yuan et al.'s (2019) deposition term, off by default (`g = 0`). **D3 (an established law, verified numerics): met as worded.** The steady slope and the knickpoint speed are tested, and a second version gives the same bits. But D3 also asks for convergence under grid refinement, strictly, and that is **not met**: see E1 and H2. The values: `m = 0.5` and `n = 1` are a common pair, and `n = 1` is what the direct solver needs (E3); `K` was set against real slopes at 100 and 200 m (S42), which is a calibration (E4).

### Rock layers (`sim/geology.hpp`)

Level bins 100 m thick, 40 % of them hard, tilted and folded, with half the `K` on hard rock. A picture of our own making; only `hard_k_factor` has a reason, and that is tuning (S42). D3 has no row for it. With uniform rock the mean height at 200 m is 230 m against 336 (*measured*, G1): a feature without a source moves the result by a third.

### Hillslopes (`sim/diffusion.hpp`)

`dz/dt = D lap(z)`, explicit, on every cell that is not water, rivers' cells included. **D3 (mass-conserving, slope limits): met.** The sine hill and the steady parabola are tested. `D = 0.2 m²/yr` is 20 to 200 times the creep of real soil (0.001 to 0.01; a secondary figure, `diffusion.hpp`) and stands for everything below a cell that moves ground downhill (H1). Its interplay with the rivers is the review's second main finding so far (H2).

### Landslides (`sim/landslides.hpp`)

Ground steeper than its material's limit over one cell is cut to the limit, and the debris runs downhill. **D3 (slope limits, no failure mechanics): met.** The limits have no source and are slopes over a cell, not of a rock face (L1). With `D = 0.2` they hardly act: 0.5 x 10⁹ m³ in 1 Myr at 200 m against 14 x 10⁹ without creep (*measured*, L4).

### Lakes (`sim/lakes.hpp`)

A lake keeps all sediment that reaches it until it is full, each cell rising by the same share of its depth. D3 has it under routing ("lakes: exact on the grid"), which holds; how a lake fills is ours (K1 to K4). Lakes mostly vanish within 200 kyr (S43), and nothing makes new ones.

### Deltas (`sim/deltas.hpp`)

What reaches the sea stays at the mouth as a cone with two slopes. D3 has only "Coasts: qualitative trends", a later milestone. A geometric rule, not a transport model (F1 to F5). The default map's sea is full after 0.4 to 0.6 Myr because nothing carries sediment away and nothing sinks.

### Uplift and edges (`sim/uplift.hpp`, `depressions.hpp`)

Every cell rises at one rate times a map made once from the starting coast. The map's edge cells never move: a dry one stays at the height the noise gave it and is base level for the rivers that reach it; a wet one stays as deep as it began (U2). D3 has no row for either.

### How a step puts them together (`sim/evolution.hpp`)

The processes act one after another, each once, on the water of the step's start. That is first order in the time step (S1): every step size is stable and balances, and none is thereby accurate.

## The shortcuts

*Where* says where it is written down today: a model card, Known limits (`STATUS.md`), or **new** if nowhere as a shortcut. *So far* says how it has been judged.

| # | What the model does | Real land (*not checked*) | Where | So far |
|---|---|---|---|---|
| T1 | Starting ground is noise, alike everywhere | Mountain belts, basins and coasts have causes | card | not measured |
| T2 | A cell takes the noise at its centre; octaves shorter than 2 cells are left out, so maps of 200 m and coarser start smoother | - | card | in the ladder, not separated |
| T3 | The starting ground fixes the coast, the sea's share and the edge's heights for the whole run | - | in part | seeds: mean 336, 267, 281 m |
| R1 | D8: all of a cell's water to one neighbour | Water spreads on slopes and gathers in hollows | card | S39 to S43 |
| R2 | Lakes always full; no evaporation or ground water | Dry climates have closed basins | card | M6 |
| R3 | Across lakes and flats the path is a flood's order with a tiny ε | Flats have channels of their own | card, limits | read |
| R4 | A river has no width, depth or banks: it cannot split, braid, leave its bed or build levees | All of these shape plains and deltas | in part | S39 to S43 |
| R5 | Rain uniform and steady; all of it runs off | Storms and floods do most of the work | card | M6 |
| R6 | Erosion reads drainage area, not discharge | Wetter rivers cut faster | card | M6 |
| R7 | Sea level fixed at 0 | It has moved by 100 m and more in 1 Myr | card | later |
| **E1** | **The river law acts on every dry cell, down to one that drains only itself: no channel head and no hillside beside the river** | Hillsides are tens to hundreds of metres long and are shaped by other processes; channels begin where enough water gathers | **new** | *measured*, below |
| E2 | The whole cell is lowered as its river is: a valley floor is one cell wide | Rivers are metres to tens of metres wide (S46e) | D3 | through H2 |
| E3 | `m = 0.5`, `n = 1`; `n = 1` allows the direct solver | Reported `n` vary, often above 1 | card | run `n2` |
| E4 | `K` set to match real slopes at 100 and 200 m | - | limits | S42 |
| E5 | No threshold of flow below which nothing is cut | Small flows move no rock | in part | not measured |
| E6 | Implicit, first order: stable at any step, smears knickpoints | - | card | step ladder |
| E7 | `g = 0`: rivers put nothing down on land, and their load crosses the map within a step | Valley floors and plains store sediment for long | card | run `g1` |
| E8 | One sediment: no grain size, no pore space; `k_sediment = 2k` and 1 m of cover without a source | Gravel, sand and mud go different ways; deposits take more room than the rock they came from | limits | run `one-material` |
| E9 | With `g > 0`: own cell in `Q`, a held coefficient, a loose tolerance | - | limits | S29, time-step step |
| E10 | Routing, areas and water levels are those of the step's start | - | limits | read |
| G1 | Two kinds of rock in layers of our own making | Rock varies in many ways, with faults | limits | run `one-rock` |
| H1 | `D = 0.2`, 20 to 200 times soil creep, set by tuning | - | limits | runs `no-creep`, `soil-creep` |
| **H2** | **Creep treats a river's cell like any other: what creeps in is laid on the bed, a cell wide, and the river must cut it again** | The same volume enters a river a few metres wide and is carried off | **new** | *measured*, below |
| H3 | Linear, the same on rock and soil, the same everywhere | Soil must first be made; transport grows fast near the limit slope | in part | not measured |
| H4 | Explicit, after the rivers, once a step | - | card | step ladder |
| L1 | Slope limits without a source, measured over one cell | Limits belong to faces, not to 100 m | limits | read |
| L2 | Every cell over its limit fails in every step | Triggers; few large slides move most | limits | read |
| L3 | Runout by a share per cell; differs from the HyLands it cites | - | limits, open | read |
| L4 | With `D = 0.2` slides hardly occur | - | S43 | *measured* |
| K1 | A lake keeps everything that reaches it | Large lakes nearly do | card | read |
| K2 | A lake fills evenly, each cell by the same share of its depth | It fills from its inlets, as a delta | rule in card | read |
| K3 | Lake beds never erode; level a step late; filled beds flicker | - | limits | read |
| K4 | Nothing makes new basins | Ice, faults, slides and sinking do | open | S36 |
| F1 | All that reaches the sea stays at the mouth, as a cone | Waves and currents spread it; mud travels far | card | sea full by 0.4 to 0.6 Myr |
| F2 | Nothing sinks under load or compacts | Deltas sink as they grow | card | the same |
| **F3** | **A mouth whose only sea neighbours are edge cells takes a whole step's sediment on its one cell** | - | limits ("57 m seen") | *measured*: 3 to 38 km |
| F4 | One fan per mouth cell, by straight-line distance; a fixed roughness pattern | - | limits | read |
| F5 | Foreset slope and roughness without a source | - | limits | not measured |
| U1 | Uplift is a rate times a fixed map: no faults, no tilt, no answer to load | The crust rises as rock is taken off it | limits | read |
| **U2** | **Edge cells never move: a dry one is base level at its starting height, a wet one stays as deep as it began** | A map has no edge | rule in card | not measured (no key) |
| U3 | The uplift map is of the starting coast: land that deltas build far out never rises | - | limits | run `no-fade` |
| S1 | Processes one after another, once a step | - | card | step ladder |
| S2 | One step length for all, 1000 yr | - | D6 | step ladder |

## The runs

All at seed 1 unless named, `g = 0`, to 1 Myr at 1000 yr steps unless said.

| Variant | Keys changed | Cells a side | For |
|---|---|---|---|
| `default` | none | 128 to 2048; steps of 250 to 5000 yr at 256 and 512, 250 and 500 at 1024; 5 Myr at 256 to 1024 | both ladders; whether a difference at 1 Myr lasts |
| `bare` | `D = 0`, no slides, uniform rock, `k_sediment = k` | 256 to 2048; steps 500, 5000 at 256, 512 | E1 alone |
| `no-creep` | `D = 0` | as `bare`; 5 Myr at 256 to 1024 | H1, H2, H4 |
| `soil-creep` | `D = 0.01` | 256 to 2048 | H1 at a real soil's value |
| `one-rock` | `hard_fraction = 0` | 256 to 1024 | G1 |
| `one-material` | `k_sediment = k` | 256 to 1024 | E8, H2 |
| `g1` | `g = g_sediment = 1` | 256 to 1024 | E7 |
| `seed2`, `seed3` | `seed` | 256 to 1024 | the yardstick |
| `slides-off` | `sediment_slope = 0` | 256, 512 | L1 to L4 |
| `smooth-deltas` | `roughness = 0` | 256, 512 | F4, F5 |
| `no-fade` | both fades 0 | 256, 512 | U3 |
| `n2` | `n = 2`, `m = 1`, `k = k²/U` (the same steady slopes where the uplift map is 1) | 256, 512 | E3 |

Shortcuts with no key (E1, H2, F3, U2, R1, K2) can only be measured by reading the runs above closely, or by new code in an execute session on a branch that is not merged. Session 2 says which are worth that.

## First results (session 1)

From the cases finished when this was written: all of 200 m, some of 100 m, none finer. Mean height is of dry land at 1 Myr.

| Case | 200 m: mean m | hillslope p50, p95 | `S*sqrt(A)` m | 100 m: mean m | hillslope p50, p95 | `S*sqrt(A)` m |
|---|---|---|---|---|---|---|
| `default` | 336.5 | 0.284, 0.547 | 108.6 | 438.2 | 0.330, 0.647 | 138.9 |
| `no-creep` | 310.7 | 0.414, 0.827 | 83.0 | 381.6 | 0.677, 1.409 | 87.2 |
| `bare`, 5000 yr steps | 200.9 | 0.291, 0.421 | 65.4 | 257.6 | 0.569, 1.004 | 62.4 |
| `soil-creep` | 310.2 | 0.404, 0.805 | 81.3 | | | |
| `one-rock` | 230.4 | 0.235, 0.328 | 81.9 | | | |
| `one-material` | 388.1 | 0.279, 0.509 | 138.6 | | | |
| `g1` | 495.7 | 0.336, 0.622 | 163.8 | | | |
| `n2` | 278.5 | 0.304, 0.464 | 94.0 | | | |
| `no-fade` | 266.7 | 0.374, 0.618 | 94.9 | | | |
| `seed2`, `seed3` | 266.6, 281.4 | | 77.8, 87.4 | | | |
| `slides-off`, `smooth-deltas` | 336.5, 332.2 | | 109.3, 109.7 | | | |
| `default`, 400 m | 264.4 | 0.202, 0.363 | 96.2 | | | |

Time step, mean height at 250, 500, 1000, 2000 and 5000 yr: `default` at 200 m 336.7, 336.4, 336.5, 330.4, 319.9; at 100 m (from 1000 yr) 438.2, 423.4, 419.1. `no-creep` at 200 m (500, 1000, 5000 yr) 310.6, 310.7, 304.8. `bare` at 200 m 202.8, 202.6, 200.9.

**1. The cell size matters in the barest model too (E1).** With no creep, no slides, uniform rock and one material, halving the cells from 200 to 100 m raises the mean height by 28 % and doubles the hillslopes (median 0.29 to 0.57), while the channels keep their steepness (65 and 62 m). The default config gains 30 %. The cause can be read off the law: a cell that drains only itself has `A = dx²`, so at `m = 0.5` its steady slope is `(U/K) / dx`, 0.4, 0.8 and 1.6 at 200, 100 and 50 m, and it stands `U/K = 80 m` above its receiver whatever the cell size. Every halving puts more such steps between a ridge and its river. By this arithmetic the equations as built have no answer that finer cells approach, and only the slide limits and creep bound the slopes; D3's "convergence under grid refinement" would then be out of reach for them as they stand. The runs at 50 and 25 m will show how it goes on.

**2. Creep feeds the rivers' cells, more on finer cells (H2).** `D lap(z)` on the channel cells (drainage of 1 km² or more) of the default map at 1 Myr brings a median of 0.20, 0.60 and 1.42 mm/yr at 400, 200 and 100 m, against 1 mm/yr of uplift (a throwaway script on the runs' last snapshots, not committed). The sediment lying on those cells, a median of 0.25, 0.73 and 1.81 m, is about one step's worth of it. The river must cut that as well as the uplift, so channels are steeper than the law's `U/K` where creep is on, and more so on finer cells. With uniform rock, channels of 1 to 3 km² stand at 92 m at 200 m and 124 m at 100 m, against 75 m without creep (`bare`, 200 m). Creep brings those cells 0.50 and 1.35 mm/yr, and uplift plus half of that, since sediment is cut twice as easily, gives 94 and 125 m. Three things seen before fit it:

- Channel steepness rises with finer cells (96, 109 and 139 m at 400, 200 and 100 m), but not without creep (83 and 87 m).
- The softness of sediment, a value without a source, moves the mean height by 15 % at `g = 0` (`one-material`), since what creeps in is cut as sediment.
- The time step matters mainly with creep on (1000 to 5000 yr at 200 m: -4.9 %, against -1.9 % without creep and -0.8 % `bare`), as it would if what creep lays down in one step is cut in the next; that is not shown yet.

The median over all channel cells hides this in the `one-rock` run (82 m at 200 m), because large rivers on the low ground near the coast, where the uplift map is below 1, pull it down. Session 2 measures it by drainage area and uplift factor at every cell size.

**3. A mouth in a pocket builds towers (F3).** In the `bare` runs single cells in the first two rows inside the map's edge stand 3.1 km high at 200 m and 38 km at 100 m with 5000 yr steps, nearly all of it sediment. Read from where they stand and what they are made of, it is what the delta stage piles on a sea cell left between land and edge cells; the steps in which they grew were not looked at. Known limits has it as "no height limit, 57 m seen". No run with landslides on ends with one, so slides cut them down. The towers hold under 1 x 10⁹ m³ at 200 m and 3.4 x 10⁹ at 100 m, so the mean height is not moved by more than about 1 m, but relief and the hypsometric integral of the `bare` runs are useless, and one step can raise a cell by kilometres.

**4. Sizes of the switchable shortcuts at 200 m,** against the seeds' spread of about a fifth: deposition on (`g1`) +47 %; uniform rock -31 %; `n = 2` -17 %; sediment as hard as rock +15 %; no fade in the uplift map -21 % (of dry land, which is then a different land); creep off or at a soil's value -8 %, with hillslopes half again as steep; slides off and smooth deltas under 1.5 %.

## For sessions 2 and 3

Session 2:
- The full tables once all cases have run, with the 50 and 25 m rungs and the 5 Myr runs; each shortcut's effect in the three kinds of measure, against the seeds' spread.
- H2 by drainage area and uplift factor at every cell size; E1 against the arithmetic above.
- Kind 3: the rates and time spans of our runs (rock leaving the map, the sea filling, lakes' lifetimes, new land, time to a steady balance) beside published figures, each with its source read or marked as not read.
- The claims the ranking will rest on, checked against their sources: the range of `n`, where channels begin, soil creep's `D`, what share of a river's load stays at its mouth, how much the crust rises when rock is taken off.
- The parts of `src/sim` read only through their headers in session 1 (`deltas.cpp`, `flow.cpp`, `depressions.cpp`, `drainage.cpp`, `uplift.cpp`, `geology.cpp`, `terrain.cpp`, `noise.cpp`, and the sweeps of `landslides.cpp`), for anything they do that the headers do not say. Read in full: `evolution.cpp`, `erosion.cpp`, `diffusion.cpp`, `lakes.cpp` and the cut and runout of `landslides.cpp`, with nothing found that their headers leave out. The Python second versions give the same bits as all of these on `check-64`, so a difference from the headers would be in a case those runs do not reach.
- For each shortcut that moves the result: a more accurate method, its cost in time and memory at 1024² and 4096², and its difficulty.

Session 3: the ranked table, a recommendation for each (implement now, accept, or a named later milestone), the model cards and Known limits brought up to date, what to change in D3, and the user's choice of what to fix.
