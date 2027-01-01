# Model card: landscape evolution (uplift, stream power, deposition, hillslope diffusion, lakes, deltas and marshes)

Code: `src/sim/evolution.hpp` (the step, the two layers, the rock ledger), `src/sim/erosion.hpp` (stream power and deposition), `src/sim/diffusion.hpp`, `src/sim/geology.hpp` (rock layers), `src/sim/channels.hpp` (rivers and hillsides on separate cells), `src/sim/lakes.hpp`, `src/sim/deltas.hpp`, `src/sim/fan.hpp` (the fans of both), `src/sim/marshes.hpp` and `src/sim/commands.hpp`. The headers hold the exact definitions. This card summarises them. Routing and drainage have their own card, `flow-routing.md`; slope collapse, and what S36 measured of the whole model, are in `sediment.md`.

## Purpose

How the ground changes over thousands to millions of years: uniform uplift, rivers cutting down (stream power law) and putting sediment down again (Yuan et al. 2019), and soil creep (linear diffusion):

    dz/dt = U - K * A^m * S^n + (g / N) * Q + D * lap(z)

`Q` is the sum of `U - dz/dt` by rivers over the `N` cells of a cell's catchment, the cell included, plus what the hillsides handed to the rivers there (Rivers and hillsides), in metres of height over one cell. With `g = 0` (both materials') the law is detachment-limited: nothing is put down. Bedrock and sediment have their own `K` and `g` (below), and bedrock's `K` changes with its rock layer (Rock layers). Lakes and the sea keep what is brought to them (steps 6 to 8). There is no moving water and no time shorter than a step. Uplift, rivers and creep are applied one after another within a step, not solved together.

## One step

This is the order with both `g` at 0, or without river cells. A step with river cells and either `g` above 0 takes creep and landslides before the rivers (Rivers and hillsides): 1, 2, 5, 3, 4, 6, 7, 8.

1. **Base level** (sea and outlet cells) is found from the ground at the start of the step and the sea's level at its end ([`sea-level.md`](sea-level.md)). If erosion runs, that ground is also filled, routed (D8) and its drainage area found.
2. **Uplift:** every cell moves by `U * dt` times its factor in the uplift map (`uplift.md`), down where that is below 0. Outlet cells that are not sea do not rise, but they sink. A world with no map (a file saved before S31) rises by `U * dt` on every cell that is not base level, sea included.
3. **Rivers:** implicit, down the routing tree, receivers first (Braun & Willett 2013). With `b` the receiver's new height, or its water surface from the start of the step if it is lake or sea, `d` the distance to it (`dx` or `sqrt(2) * dx`), `z_up` the height after uplift, `a = g / N`, `q` what arrives from the donors (the sum of `z_up - z` over the cells strictly upstream) and `h = z_up + a * q / (1 + a)`, the height with deposition but no erosion. In a step with river cells and either `g` above 0, `q` also holds what the hillsides handed to those cells, and `h = z_up + a * (q + handed) / (1 + a)` with what they handed to the cell itself:
   - `n = 1`: `F = K * dt * A^m / (d * (1 + a))`, `z = (h + F * b) / (1 + F)`.
   - Other `n`: `x = z - b` solves `x + G * x^n = h - b`, `G = K * dt * A^m / (d^n * (1 + a))`, by Newton's method inside a bracket.
   - Where `h <= b` there is no erosion and `z = h`. Otherwise `z` lies between `b` and `h`.
   - No erosion and no deposit on base-level cells and lake cells; a lake cell passes `q` on. Where lake cells pass it on to a cell that is not a lake cell (the lake's exit), the lake keeps as much of it as it has room for (`sim/lakes.hpp`, RIVER CAPTURE); the rest joins the exit's flux.
   - With `g > 0`, `q` depends on the new heights of the cells upstream, so the sweep is repeated (Gauss-Seidel) until no height changes by more than 1e-5 of the larger of `U * dt` and the first pass's largest change (Yuan et al. use `U * dt` alone, which asks for ever more as `U` goes to 0). 100 passes without that refuse the step. Where the load of a cell swings back from one pass to the next, the next pass starts from about where the swing will settle (THE SWING, `sim/erosion.hpp`; speed step 3b): fewer passes on large maps, and a result nearer to the exact one. With both materials' `g` at 0 there is one pass.
   - **Two materials:** `g` above is the cell's own, fixed for the whole step from the sediment `s` it starts with: with `c = min(1, s / 1 m)`, the bedrock value plus `c` times (sediment's value minus bedrock's). Without the gravel rule, `K` is that of the material being cut: sediment's down to the foot of the cover, then the rock layers'.
   - **A step through several materials without the gravel rule** is split in time at each boundary where `K` changes: from the top, an implicit step takes `(z_top - z_B) / (F * (z_B - b))` of `dt` (`F * (z_B - b)^n` for other `n`, with `F` there standing for `G`) to end at the boundary `z_B`; if that is less than what is left, the solve goes on from `z_B` with the next material over the rest. With one `K` all the way down this is the solve above. With deposition (`g > 0`) the split is made once a step, without deposition, the first time a pass solves the cell; its end gives one equivalent `F`, which every later pass keeps in the solve above. A split made anew in each pass moved heights several times as far as the deposit or the receiver did, and the passes were refused. Without it a cell kept its first `K` for the whole step and results depended strongly on `dt` (S36). The rule is ours; the 1 m of `g`'s blend is arbitrary. A split step cuts a little further than one implicit step of the same length, and where `F` is large a cell under a harder cover can end slightly below a bare one.
4. **Layers:** the ground is `bedrock + sediment`. Rivers and creep take sediment first, then bedrock, and whatever they put down is sediment. Only uplift raises bedrock.
5. **Diffusion:** explicit fluxes between 4-neighbours, all taken from the heights at the start of the substep. Substeps are `ceil(4 * D * dt / dx^2)`, at least 1, more than 1000 refused. Sea, outlet and lake cells are fixed at their water surface (a dry outlet cell at its ground). Nothing crosses the map's edge. Creep into a lake cell is added to the lake's volume, and what does not fit leaves.
6. **Lakes fill:** after diffusion, each lake takes what the rivers brought it and what creep gave it, up to its room, and every cell of it rises by the same fraction of its depth (`sim/lakes.hpp`). With `lake_topset_slope` ≥1e-6 and THE LOAD the rivers build fans into it first (Fans in lakes).
7. **Deltas:** what rivers and creep brought to the sea is placed around each river mouth (below).
8. **Marshes:** where low ground sank in step 2, some of the mud that the deltas let go makes up for it (below). On by default since S64, as ground sinks.

Commands that change uplift or rain act between steps.

## Rivers and hillsides

On by default since AF2 (`channel_area_m2 = 50000`; 0 switches it off). A dry cell that drains at least that area at the start of the step is a **river cell**, as is a cell covered by a valley floor for this step. Any other dry cell is a **hillside cell**, and each has its own processes (exact rules: `src/sim/channels.hpp`):

- Rivers (step 3) cut and deposit on river cells only. A hillside cell only rises.
- Creep (step 5) and landslides change hillside cells only. A river cell is fixed at its ground; no creep leaves it, even where it is the higher.
- What creep and slides bring to a river cell goes down the river within the step: lakes on the way take what they have room for, the sea's deltas get what reaches a mouth, and the rest leaves the map. How it goes depends on `g`:
  - **With both `g` at 0** nothing is laid down on land. The rock goes down after the landslides, in a walk of its own, and the rock ledger has a line for it.
  - **With either `g` above 0** (S53, default since S57) it is part of the rivers' load, `Q`, which they can lay down. The hillsides then go first in the step: uplift, creep, landslides, rivers, lakes, deltas. The ledger counts it with what the rivers deliver.

So with `g = 0` a river cell in balance cuts its uplift and nothing else (measured with uniform rock: 1.0000 times), whatever `D` and the cell size are. The split is that of TTLEM (Campforts et al. 2017, Eq. 6), where rivers "instantaneously excavate all material entering rivers from adjacent hillslopes". Where we differ or cut corners:

- **One way.** Hillsides feel the river, the river never feels the hillsides: their rock does not slow it, steepen it or bury it, however much there is. Litwin et al. (2025) find hillside sediment in channels physically reasonable, and call keeping it out adequate where a one-way coupling is what is wanted. That is so with `g = 0`. With `g` above 0 the rock is in the load, so it does steepen the river and can bury its bed. Before S53 it was not, and `g` did less than it says, the less the finer the cells: results with river cells and `g > 0` from before S53 do not carry over.
- **With `g` above 0 the hillsides see their rivers as uplift left them,** before the step's cut. A face beside a river can so end a step above the landslide limits, by up to that cut.
- **TTLEM multiplies the uplift of hillside cells by the density of rock over that of soil;** here a volume of sediment is the volume of rock it came from.
- **Hergarten (2020) keeps creep on every cell in his own example** and scales `K` instead; he notes that this is not needed with a split.
- **A cell's kind can change from step to step** where its area is close to the limit; it keeps the ground it has.
- **Plains and filled lake beds are hillside cells** wherever less than the limit drains through them, so only creep and slides lower them.
- The area from which a river starts is one number for the whole map. Real channels begin at 0.0001 to 0.01 km², depending on slope, rock and climate.

## Gravel on river beds

With `[erosion] gravel_scale_m` at least 0.01 m (S55, default 1 m) a river that cuts down keeps a thin cover of gravel and cuts the rock under it. Without it, step 3 cuts sediment first and rock only once all of it is gone, so a river under net lowering runs on bare rock. The law is SPACE's (Shobe et al. 2017): of the stream power, a share `exp(-H / H*)` gets through a cover of thickness `H` to the rock, and the rest moves sediment:

    dH/dt = D - Ks * A^m * S^n * (1 - exp(-H / H*))        rock cut per time = Kr * A^m * S^n * exp(-H / H*)

with `Ks` and `Kr` the `K` of sediment and of the rock at hand, `D = (g / N) * Q` the deposit, and `H*` the key. SPACE's `V / r` is our `g`. Exact rules: `src/sim/gravel.hpp`.

- **Solved implicitly.** SPACE's own scheme takes the slope of the step's start and needs steps of years. Here the slope is that of the step's end, as everywhere in this model. For that slope the cover's equation has an exact solution over the step, which gives one equation in the cell's new height with exactly one root, found by Newton's method inside a bracket, which only bisects after 20 iterations. What gets through the cover cuts down through the rock layers one after another. The solution scheme is ours.
- **Only on river cells, and only with `g` or `g_sediment` above 0,** since a cover needs rock that the river can lay down. In any other step the key does nothing, and `lmcli run` says so. Hillside cells never see the river law.
- **Steady rivers** have the slope and the gravel of the paper (Steady state), at any step length.
- **`H*` has no measured value.** The published tests take 1 m, and so do M4e's runs. The gravel's thickness is proportional to it.
- **One thickness for the whole cell.** The cell is 100 m wide and the river a few metres, so this is a mean over ground the river does not touch. Since S56 a river can keep a floor of its own width ([`valley-floors.md`](valley-floors.md)), but its gravel still counts for the whole cell.
- **Gravel here is only sediment on a river's bed:** it has no grain size, so nothing sorts it, and no river is too weak for its largest stones.

In S55 at 500 kyr rivers over the braiding line have a median of 0.35 to 0.42 m of gravel on three seeds, about 0.5 m on soft rock and 0.25 to 0.29 m on hard rock, against 0.00 m without the rule (`docs/studies/s55-gravel.md`). Where rivers run dead straight, they do so a little more often with it; why is not known.

## Rock layers

Bedrock is made of level bins `layer_thickness_m` thick, each hard with probability `hard_fraction` (by a hash of its number) and soft otherwise. The bins are tilted `dip_deg` towards the compass bearing `dip_direction_deg` and folded by one octave of gradient noise. On hard rock bedrock's `K` is multiplied by `hard_k_factor`; on soft rock it is `K`. A river that cuts through the foot of a layer goes on at the next layer's factor within the same step (above), while uplift carries rock and layers together. Landslides take the layer at the surface at the start of the step. Rivers' incision is the only process it affects: sediment's `K`, both `g`, creep and deltas are the same everywhere. The layers are made when a world is generated and saved with it.

This is a geometric picture, not a geological history: there are two kinds of rock, no faults, no unconformities, folds of one wavelength, and independent layers (real sequences repeat). Contrasts in `K` of about one order of magnitude between rock units are reported for real landscapes (from background research, not checked against the publications for this project). **The layer defaults have no source**: they were chosen so that hard rock shows on the default map. The factor is the exception: 0.5, a contrast of 2, was set with `K` and `D` against real hillslopes (S42, `docs/studies/s42-hillslopes.md`) and stayed the best when they were set again (AF2, `docs/studies/af2-values.md`); before S42 it was 0.2.

## Deltas

A mouth is a sea cell, not an outlet cell, next to a cell that is not sea; what arrives straight at an outlet cell leaves the map. Its volume is what the rivers delivered there plus what creep and slides moved into it. **Of that volume a fan keeps the share `kept_share`, 0.5 by default, and the rest leaves the map in the same step** (AF3), as the mud does that a real sea carries away, but for what marshes take of it on ground that sinks (Marshes). Real coasts keep a quarter to four fifths of a river's load near its mouth, and those off fast ranges of weak rock a fifth to a half (`docs/studies/accuracy-review.md`, Results 11). The share is of everything that reaches the mouth, creep and debris from the shore beside it included. Mouths are filled one at a time, the largest first. Each fan is a surface of revolution around its mouth, in straight-line distance: inside the shoreline radius `R` it rises inland at `topset_slope`, outside it falls at `foreset_slope` to meet the sea floor. `R` is the one at which the volume between that surface and the ground equals the volume that is kept. The fan covers only sea cells (but see "While the sea rises" below) reached from the mouth through cells it already covers, the last one partly. Outlet cells join a fan like other sea cells, but the fan does not spread onward from them, and what its surface holds over them leaves the map; they keep their ground. An edge cell counts as no deeper than the cell the fan reached it from (the first to reach it, not always the one straight inside): the sea floor is taken as flat there, since the edge cells never fill. A cell raised above sea level is land at the next step, and sea cut off by a delta is then a lake.

**A fan that is shut in ends** (AF3). Where deltas and the map's edge close a bay in, a fan can cover all the sea it can reach before its volume is used up, with only edge cells ahead. It then ends at its flat top, at most `topset_slope` times its length above the sea, plus the roughness, and what it could not place leaves the map. This holds at every share and needs no height in metres. Before AF3 that volume raised all the bay's cells together without limit: towers of up to 13 km on single cells and rows of sand mounds along the coast (`docs/studies/af3-coast.md`).

**While the sea rises** a fan also goes on over land (S65a): dry cells beside it that lie below its own surface and are neither the map's edge nor under a lake (THE BACKFILL, `sim/fan.hpp`). In a step of 1000 years the default sea rises by 12 m and drowns the lower end of a valley. The delta fills it to a few metres above the new sea, and where it stopped at the new shoreline it dammed the river's bed behind it: on the default map up to 346 ponds were drawn, and hardly any lasted longer than a step. Now it is up to 66 (`docs/plans/s65a-plan.md`). The rock is the river's own, and a full bay still ends at its flat top. While the sea stands or falls nothing changes: there the same rule makes more ponds, as the fans keep damming small rivers beside them. **A fan falls away from its mouth on every side,** where a real river's bed would rise inland behind its delta. So a bed that rises at the slope `s` still holds a pond behind a delta of height `H`, of depth `H * t / (s + t)` with `t` the topset slope, in place of `H`.

**Rough surfaces** (S41b). A smooth cone leads the rivers on the new land straight down it, side by side. So the fans see every cell lowered by a fixed offset of its own, uniform within `±roughness * topset_slope * dx` (±0.3 m at the defaults and 100 m cells), from a hash of the cell index (ROUGHNESS, `sim/fan.hpp`). A filled cell lies at the cone plus its offset; the volume is unchanged, the offsets do not add up over the steps, and nothing new is saved. The pattern is the same on every map of the same size. On the default map of S41b (before S42) at 100 m, 1 Myr, it cut the river cells on low ground on straight 1 km reaches from 39 to 6 % at 100 yr steps and from 15 to 8 % at 1000 yr, but rivers do not merge more for it (at 5000 yr it is 10.3 %). Lakes can differ much: at 600 kyr and 1000 yr steps there were 2.6 km2 of them against 27.8 km2 with smooth fans, little changed at 100 and 500 yr steps (`docs/studies/s41-experiments.md`). Part of that measure's drop may be the cell-sized noise itself, which forces changes of direction. **The offset's size has no source**: 3 was the ratio checked across time steps and cell sizes.

This is a geometric rule, not a transport model: there are no waves, currents, tides, compaction or sinking under a delta's weight, one grain size, and the whole volume of a step settles at once. The topset slope 0.001 is near the delta-plain slope used as a default in the Sequence model (8e-4; from background research, not re-checked). **The foreset slope 0.05 has no source**: it was chosen to be much steeper than the topset and still resolved by 100 m cells (5 m of drop a cell). Against published deltas (Patruno et al. 2015, read for the accuracy review) both slopes are those of gravelly deltas: foresets of sandy deltas reach 2.7 degrees and ours is 2.9, and the plains of large deltas are some 60 times flatter than our 0.06 degrees.

## Marshes

On ground that sinks (`[uplift] sinking_share` above 0; the default since S64) the plains that deltas build sink too, by up to 0.5 m in a step of 1000 yr, and lie within decimetres of the sea. Rivers and fans lay sediment down only where they pass. About half of the plain drains only itself (48 % in the trial), so nothing makes up for its sinking, and every cell that goes under is a pond. Since S63a the mud does it (MARSHES, `sim/marshes.hpp`): after the deltas, every cell that is not base level and has at least 1 m of sediment is raised by what it sank in this step, but never to more than 0.5 m above the sea.

- **The mud** is what the deltas let go in the same step, `1 - kept_share` of what reaches the mouths. What the marshes don't need leaves the map as before, and nothing is kept for the next step. If there is too little, every cell gets the same part of its need. So at `kept_share = 1`, or without a river that reaches the sea, there are no marshes.
- **They keep up with any sinking,** at any step length, and do no more: a pond that is already deep stays as deep as it is. They follow the level of a sea that moves.
- **Two constants, both chosen:** 0.5 m above the sea and 1 m of sediment. A top of 1 m gives nearly the same coast, and a least sediment from nothing to 10 m changes the count by about one pond for every 100 km. Real salt marshes keep up with several mm a year if the water carries enough mud (Kirwan et al. 2010, known from its summary only). Sinking here is at most 0.5 mm a year with the default uplift and a share of 0.5.

**What it does** (102.4 km, 100 m cells, `sinking_share` 0.5, a sea that falls by 120 m, valley floors that widen twice as fast as with the default of that time; for every 100 km of coast at 497 kyr, 7000 years after the sea has risen; ponds and islands of at most 1 km², ponds within 2 km of the sea):

| Seeds 1, 2, 3 | Ponds | Of them 0.5 m deep or more | Islands |
|---|---|---|---|
| Nothing sinks | 3.3, 4.5, 1.8 | 0.3, 0.6, 0.1 | 5.3, 10.1, 4.8 |
| Without marshes | 36.8, 36.2, 30.0 | 2.0, 4.6, 4.3 | 18.6, 19.9, 20.7 |
| With marshes | 12.5, 12.3, 10.5 | 1.3, 2.9, 2.8 | 13.6, 11.0, 8.7 |

The Marlborough Sounds have 11 ponds at the same cell size, but they are drowned hills and not a plain. With a sea that stays at 0 (seed 1, 200 m cells, 500 kyr) 39 ponds become 3, and the sea covers 27 % of the map and not 30.5. The marshes take about 1 % of the mud, 2.5 % in the hungriest step. The rule costs 0.06 s of a step of 5.4 s at 4096².

**Limits.** It is a rule for the result and not for how a marsh grows: no tides, waves, plants or peat, and no pressing together.
- **The mud goes anywhere.** It is shared over the whole map, so low ground far from the sea, or a lake below the sea's level, gets mud that no tide would bring. In the worlds above at most 1 % of the cells it raises lie more than 5 km from the sea.
- **Right after the sea has risen** there were more ponds, 12 to 23 for every 100 km, which rivers and deltas filled within 7000 years, with marshes or without. Since S65a deltas fill them during the rise: from the same worlds at 480 kyr (S64's default, seeds 1 to 3) 490 kyr has 6.7, 8.6 and 6.6, against 15.4, 19.1 and 11.4 with the rule before, and 497 kyr as many as before.
- **Longer steps help less:** at 5000 yr 20 ponds become 18, as the moment that is counted is one step after the rise (seed 1, 200 m cells). At 500 and 1000 yr it is 10 to 6 and 12 to 8.

## Fans in lakes

With `[delta] lake_topset_slope` at least 1e-6 (S54, default 0.001) a river that enters a lake builds a fan into it, as a delta in the sea: the same surface around the inlet, with the lake's surface in the place of the sea's, `lake_topset_slope` for its top and `foreset_slope` for its front. So a filled lake leaves a bed that slopes away from its inlets, and rivers on it bend and join instead of crossing it in straight lines.

- **What it is built from.** A lake takes as much of the rivers' flux as before, at most the room under its water in one step. That is shared among the cells where rivers enter, by what each brings, and the largest builds first. Creep and debris from the shores still fill the lake level, after the fans.
- **Fans stand above the water** near their inlets, so a lake can hold more rock than its volume, and its last water takes more steps to fill. There is no limit on the height.
- **Smooth,** without the deltas' roughness: with it more small pools stayed (the plan's trial).
- **Only with river cells and `g` or `g_sediment` above 0.** In any other step what reached each inlet is not known when the lakes fill, so they fill level, and `lmcli run` says so.

This is the deltas' geometric rule again, with its limits. It knows nothing of the exit: fans slope away from their inlets and not towards it, so pools stay in far corners and between fans. An inlet can stand metres above its lake (10 m at most in the trial), and the river above it then ponds and fills up in the next steps. In S54 at 500 kyr 0.7 to 1.9 % of the rivers on dried lakes are dead straight, against 6.1 to 16.0 % with level lakes (three seeds, 100 m cells); at steps of 500 yr it is 5.0 % and at 200 m cells 18.4 % (`docs/studies/s54-lakes.md`). A lake that got all it has room for can end a rounding error short of full and is then water for one step more. The slope 0.001 is the deltas'; no value for lakes was looked for.

## The uplift map

Which share of the uplift each cell gets, and where ground sinks, is in [`uplift.md`](uplift.md). By default (since S64) it follows the starting ground smoothed over 6 km: high ground rises in full, and deep ground sinks at up to half the rate. With `sinking_share` 0 it fades from 1 at 2000 m inland of the starting coast to 0 at 5000 m out to sea, and nothing sinks.

## Quantities and parameters

| Quantity | Unit | Note |
|---|---|---|
| Height | m | `bedrock` and `sediment`; `sediment` is never negative. No porosity: a volume of sediment is the volume of rock it came from |
| Drainage area `A` | m² | The river law uses area, not discharge. Since S56 rain acts on erosion all the same, through valley floors: it sets the rivers' width and depth, from which floors grow, and the cells under a floor are cut with the big river's area. With both `[valley_floors]` rates at 0 rain has no effect on it until M6 |
| Slope `S` | none | Drop to the receiver's base over the D8 distance |
| Rock ledger | m³ | Storage: both layers. In: uplift, diffusion from fixed cells. Out: sinking, what rivers deliver to base level, diffusion into fixed cells, and what hillsides handed to rivers that reached base level, less what lakes, deltas and marshes keep |

| Key | Accepted | Default config | Effect |
|---|---|---|---|
| `[time] dt_yr` | finite, > 0 | 1000 | Length of a step, years (365.25 days) |
| `[uplift] rate_m_per_yr` | finite, ≥ 0 | 0.001 | `U`; starting value of a new world |
| `[uplift] fade_inland_m` | finite, ≥ 0 | 2000 | Distance inland of the starting coast from which the map is 1; only shapes a new world, as do the next five keys |
| `[uplift] fade_offshore_m` | finite, ≥ 0 | 5000 | Distance out to sea from which the map is 0 |
| `[uplift] sinking_share` | 0 to 1 | 0.5 | Fastest sinking, as a share of `U`. 0: nothing sinks and the two distances above make the map; above 0 the three keys below do (`uplift.md`) |
| `[uplift] smoothing_m` | finite, ≥ 0 | 6000 | Length over which the starting ground is smoothed |
| `[uplift] full_rise_height_m` | finite, > 0 | 100 | Smoothed height from which the ground rises in full |
| `[uplift] full_sinking_depth_m` | finite, > 0 | 200 | Smoothed depth below the sea from which it sinks in full |
| `[erosion] k` | finite, ≥ 0 | 1.5e-5 | `K` of bedrock, in m^(1 − 2m) per year whatever `n` is; erosion is off with this and `k_sediment` both 0 |
| `[erosion] k_sediment` | finite, ≥ 0 | 4.2e-5 | `K` of sediment, set in S64 (`docs/studies/s64-values.md`). The ratio of 2.8 to soft rock's has no source |
| `[erosion] m` | 0 to 2 | 0.5 | Area exponent |
| `[erosion] n` | 0.5 to 4 | 1 | Slope exponent. 1 allows the direct solver and is a convenience: field data mostly give more, near 2 (Harel et al. 2016; `docs/studies/accuracy-review.md`) |
| `[erosion] g` | 0 to 10 | 1 | Deposition coefficient on bare bedrock, no unit. Yuan et al. cite estimates of order 1 or more for natural systems (their section 2, by way of a personal communication) |
| `[erosion] g_sediment` | 0 to 10 | 1 | The same on sediment; deposition is off with both 0 |
| `[erosion] channel_area_m2` | finite, ≥ 0 | 50000 | Drainage area in m² from which a dry cell is a river cell (above); 0 is off: every process acts on every dry cell. It should be several cells' area: on cells of 224 m or more every dry cell is a river cell at the default, and creep and slides do nothing. 50 000 fitted best of 50 000, 100 000 and 200 000 (AF2) |
| `[erosion] gravel_scale_m` | 0 to 100 | 1 | `H*`, the thickness of gravel at which 1/e of a river's power gets through to the rock, m. 0, and anything below 0.01: off, rock is cut only once all sediment is gone. Only acts with river cells and `g` or `g_sediment` above 0. Needs `k_sediment` above 0. No measured value (above) |
| `[delta] topset_slope` | 1e-6 to 1 | 0.001 | Rise inland of a delta's surface above its shoreline |
| `[delta] foreset_slope` | 1e-6 to 10 | 0.05 | Fall of a delta's front beyond its shoreline |
| `[delta] roughness` | 0 to 10 | 3 | Offsets of the surface a delta is laid to, in units of `topset_slope * dx`; 0 gives smooth cones |
| `[delta] kept_share` | 0 to 1 | 0.5 | Share of what reaches a mouth that its delta is built with; the rest leaves the map, or builds marshes where ground sinks. 1 keeps all that the deltas have room for |
| `[delta] lake_topset_slope` | 0 to 1 | 0.001 | Slope of the top of the fans that rivers build into lakes. 0, and anything below 1e-6: lakes fill level. Only acts with river cells and `g` or `g_sediment` above 0 |
| `[geology] layer_thickness_m` | finite, > 0 | 100 | Thickness of a layer's bin, m |
| `[geology] hard_fraction` | 0 to 1 | 0.4 | Share of the bins that are hard; 0 gives uniform rock |
| `[geology] hard_k_factor` | above 0, at most 1 | 0.5 | Factor on bedrock's `K` on hard rock; 1 gives uniform rock |
| `[geology] dip_deg` | 0 to 89 | 3 | Tilt of the layers |
| `[geology] dip_direction_deg` | 0 to 360 | 135 | Compass bearing they dip towards, clockwise from north |
| `[geology] fold_amplitude_m` | finite, ≥ 0 | 150 | Scale of the folds (at most 0.71 of it) |
| `[geology] fold_wavelength_m` | finite, > 0 | 15000 | Wavelength of the folds |
| `[hillslope] diffusivity_m2_per_yr` | finite, ≥ 0 | 0.4 | `D`; 0 switches creep off. About 0.001 to 0.01 on temperate soil-covered slopes (secondary figures, see `diffusion.hpp`). The default is an **effective** value, which also stands for gullies and small slides below the cell size (S42, AF2). It is above every published value the accuracy review found, 25 times the highest measured on soil: 0.0001 to 0.016 measured on soil, 0.01 to 0.1 in other models |

The accepted values are defined in `parse_config` (`src/io/config.cpp`). A step whose numbers would overflow, or whose diffusion needs more than 1000 substeps, is refused whole. `K` and `g` of both materials, `m`, `n`, the channel area, the gravel scale, `D`, the delta slopes, `roughness`, `kept_share` and `lake_topset_slope` belong to the run's config; uplift, rain, the uplift map and the rock layers belong to the world (`[geology]` only shapes a new one).

## Steady state

Without gravel, where uplift balances erosion and creep is small, each eroding cell satisfies, for any step size,

    S = ((1 + g) * U / K)^(1/n) * A^(-m/n)

so `theta = m/n` is the concavity and `(U / K)^(1/n)` the steepness. With the default `K`, `U`, `m` and `n` and no creep, `theta = 0.5` and `U / K = 67 m` on soft rock. With `channel_area_m2 = 0` creep makes channels steeper, by an amount that depends on cell size: what creeps into a river's cell is then laid on its bed, and the river must cut that too (Limits). Deposition makes every steady slope `(1 + g)^(1/n)` times as steep. With river cells that holds where the hillsides hand the rivers all of their uplift; in general `K * A^m * S^n = U + g * Q / N`, with `Q` the load. `K` and `g` here are those of what the channel is cut in: bedrock's on bare rock (times its layer's factor, so hard rock stands `factor^(-1/n)` times as steep), sediment's under a cover that is never used up. The same relation holds for the discrete scheme exactly, so it is independent of `dt` and, for `g`, of cell size; it does depend on which receivers and areas the grid gives.

With gravel on river beds a steady river that is handed all of its hillsides' uplift satisfies (Shobe et al. 2017, their Eqs. 18 and 21)

    Ks * A^m * S^n = (g + Ks / Kr) * U        H = H* * ln(1 + g * Kr / Ks)

At the defaults (`Ks = 2.8 K`, `g = 1`, `H* = 1 m`), gravel thickness is independent of drainage area. Soft rock carries 0.31 m and hard rock 0.16 m (`Kr = 0.5 K`). For `n = 1`, `S * A^m = (g * K / Ks + K / Kr) * U / K`. Thus `S * sqrt(A)` is 90 m on soft rock and 157 m on hard. From S57 to S64, at `Ks = 2.5 K`, it was 0.34 and 0.18 m, 93 and 160 m. Without gravel, cutting each step’s deposit at the rock’s `K` gives 2 and 4 times `U / K`. At `Ks = 2 K`, S55 and S56 had 0.41 and 0.22 m, with steepness factors 1.5 and 2.5. Taking three quarters of S54’s `K` preserved soft-rock steepness.

## Valid range

**[Today's default](../studies/s64-values.md)** (S64: sinking ground, a moving sea) at 2 Myr, 51.2 km, seeds 1–3, 1000 yr steps. At 100 m cells everything lies within the measured ranges. Drainage classes average within 10 % of steady incision, after dividing `K A^m S / U` by 1.357 on soft rock and 1.179 on hard, seed 2 only just (1.092). At 200 m median hillslopes exceed the limit by 32/35/40 %. At 50 m rivers of 30 to 100 km² on seed 2 cut 1.12 times the steady rate; why is not known. All of these are read at the end of a high sea, as the snapshots lie whole cycles apart; rivers cut faster while the sea falls, and that was not measured here. Steps of 500 yr (seed 1, 200 and 100 m) keep the mean height within 0.5 %. **Steps of 5000 yr fit worse than before S64:** at 100 m the mean height is 6.3 % higher, and rivers of 10–30 and 30–100 km² cut 1.42 and 1.75 times the steady rate; why is not known.

**[S57 defaults](../studies/s57-values.md)** (until S64) at 2 Myr, 51.2 km, seeds 1–3, 1000 yr steps. From 200 to 100 to 50 m, each halving raised second-half mean height 1.2–3.7 %. Export/uplift was 0.99–1.02. Drainage classes from 0.1 to 100 km² averaged within 10 % of steady incision after dividing `K A^m S / U` by 1.4 on soft rock and 1.2 on hard. River steepness and heights matched measured ranges at 100 and 200 m. Median hillslopes exceeded the 200 m limit by 25/18/22 %.

On seed 1 at 200 and 100 m, 500 yr steps changed mean height by at most 0.4 %, 5000 yr steps by −0.4 % and +1.3 % respectively. At 100 m the latter gave 1.19 and 1.26 times steady incision for 10–30 and 30–100 km². S57 skipped 25 m and 250 and 2000 yr steps.

**AF2 erosion settings (default until S57)**, `g = 0`, from 200 to 50 m on three seeds to 5 Myr, and to 25 m and at steps of 250 to 5000 yr on seed 1 (`docs/studies/af2-values.md`, The chosen set). "Averaged" is over 2.5 or 3 to 5 Myr. The figures of the studies before AF2 are of other defaults, with the rule below off.

- **Balance:** what leaves the map at 1 Myr is 0.92 of what uplift adds, and all of it from about 1.5 Myr, at every cell size. The mean height then falls slowly, by about a tenth to 5 Myr.
- **Cell size:** accepted is any grid the config accepts. The mean height, averaged, is 284, 290 and 292 m at 200, 100 and 50 m, and grows by 0.8 to 3.6 % with a halving on three seeds and down to 25 m, where the seeds differ by 8 to 12 %. `ksn` is 34 at every cell size (seed 1).
- **Channels cut their uplift** (the mean over river cells, averaged) within 5 % in rivers that drain 1 to 30 km², from 200 to 50 m on three seeds. **Rivers of 0.1 to 0.3 km² fall behind as cells shrink:** 0.99 to 1.04 of their uplift at 200 m, 0.87 to 0.92 at 50 m. Why is not known. At 25 m, at 2 Myr, rivers above 10 km² cut 1.2 to 1.6 times their uplift, in a few short steep steps; whether that lasts was not run. So D3's 5 % for the whole model (`PLAN.md`) is not met. Single cells vary widely as rock layers pass through; with uniform rock the median is 1.00.
- **Time step:** 1000 yr gives the mean height of 250 yr within 1 %. 2000 and 5000 yr give 3 to 4 % less, and their largest rivers at 100 m cut 13 and 21 % over their uplift. No step above 5000 yr was run; with one material and the values before S42, 10 000 yr at 100 m or finer gave clearly different maps (S27).
- **Slides** still depend on the cell size: they cut 3 to 4 times as much with each halving, 1 to 13 % of what reaches the rivers from the hillsides.
- **With the rule off** (`channel_area_m2 = 0`, and `D = 0.2`: the default before AF2) results depend on cell size and do not converge: once steady the mean height is 302, 418 and 654 m at 200, 100 and 50 m, channels cut 1.3, 1.8 and 2.9 times their uplift, and the land balances after 1.5 to 2.5 Myr. Creep lays hillside rock on the river's cell, where the river must cut it again, and the river law on every cell has no answer that finer cells approach (Limits). The time step matters more too: 1000 yr is 5 % below 250 yr at 100 m. `docs/studies/accuracy-review.md` has the figures.
- **At `g = 1`** (rule off, S43) the mean height falls by about 7 % from 500 to 5000 yr, and exported rock grows by 11 to 15 %. With the rule on, `g = 1` was run to 500 kyr with `k` doubled, which keeps the steepness (S53, `docs/studies/s53-load.md`): the land is 2 to 4 % lower, and the passes settle in at most 11.
- **Stable is not accurate:** every step size ran with finite heights and a closing ledger.
- **Deposition passes:** the paper proves that they converge for `g ≤ 1` (`n = 1`) for its own grid form; that proof does not carry over to the form used here as it stands, so convergence rests on the cases tried. Since loads that swing are corrected (speed step 3b) fewer settings are refused: of 1400 random ones on `check-64` (`g` 0.5 to 10, both `K` 1e-6 to 1e-2, steps of 1000 to 300 000 yr, `n` 0.5 to 4, with and without gravel) 79, against 228 before. In 77 of them the sediment is at least ten times harder than the rock; the other two have one `K`, `g = 10` and steps of 300 000 yr. Four of the 79 ran before. Thin layers are harder: with layers of 0.5 m, sediment five times harder than the rock and steps of 20 000 yr, 43 of 144 settings are refused (57 before), all of them with gravel.
- Compared with real landscapes (`sediment.md`). S42 varied `K`, `D` and the seed; AF2 also the channel area, `hard_k_factor` and the slide limits; the accuracy review one thing at a time (creep, slides, the layers, the sediment's `K`, `g = 1`, `n = 2`, the fade, the seed). No other `U`, `m` or boundary was studied.

## Tests and checks

| What is checked | Where |
|---|---|
| Uplift, commands, refusals, ledger, saved and continued runs bit for bit | `tests/test_evolution.cpp` |
| The uplift map, rising and sinking | `uplift.md`, Tests |
| Erosion by hand, lake and spill rules, bounds, very large steps | `tests/test_evolution.cpp` |
| Steady state: `K * A^m * ((z - b)/d)^n = U` on every eroding cell, six (k, m, n, dt) cases on a 32 × 24 map, within a rounding allowance | `tests/test_evolution.cpp` |
| Knickpoint: the cut length grows by `K * A^m * dt` a step; error shrinks as `dt` and `dx` shrink (L1 order about 0.5, position order about 1) | `tests/test_evolution.cpp` |
| Newton: hand case, sweep over many decades, agreement with the direct formula near n = 1 | `tests/test_evolution.cpp` |
| Deposition: a short channel and a raised cell by hand, ledger with creep and with uplift stopped at n = 1, 0.5, 2, sediment never negative, split runs, the pass limit | `tests/test_deposition.cpp` |
| Steady state with deposition: `K * A^m * ((z - b)/d)^n = (1 + g) * U` at g = 1, n = 1 and 2, cells of 200 and 100 m | `tests/test_evolution.cpp` |
| River and hillside cells: which cells, each process alone, the steady slope of a river between creeping hillsides and the parabola beside it at two cell sizes, what is handed over, a lake and a mouth on the way, symmetry, ledger, split run, off when 0 | `tests/test_channels.cpp`; `check_step.py` on `check-64` |
| The hillsides' rock in the load (`g > 0`): `(1 + g) * U` on a line of river cells and `U + g * Q / N` in a valley with creep, at two cell sizes, n = 1 and 2; a plain that builds up below a mountain front to its steady slope; a refused step leaves the world as it was; symmetry, ledger, split run | `tests/test_channels.cpp`; `check_step.py` on `check-64` |
| Gravel on river beds: one cell against 100 000 short steps of SPACE's equations, through up to three rock layers; the steady slope and gravel on soft and hard rock, at two cell sizes, n = 1 and 2 and steps of 500 and 5000 yr; next to no gravel as `g` goes to 0; thick sediment as without the rule; a step through a layer boundary against 1000 short ones; ledger at two cell sizes, symmetry, split run, threads, refusals, the same bits when off | `tests/test_gravel.cpp`; `check_step.py` on `check-64` |
| Two layers: rivers and creep take sediment first; at g = 0 the ground with creep agrees with the one-layer step of M3 within rounding | `tests/test_deposition.cpp` |
| Deltas: area of a fan on a flat floor against volume over depth, and a coast turned 45° (area, shoreline length), at 100 and 50 m cells; volume kept and what leaves at edge cells; the share at two cell sizes; fans shut in on one cell, in a bay and among scattered sea cells, at two cell sizes; order of mouths; with roughness, the cone plus the offsets at two cell sizes, turning with the ground and not adding up; islands and cut-off sea; over land while the sea rises, by hand up a valley, beside a full bay and at the map's edge; the pond behind a delta with the sea falling and rising, at two cell sizes; ledger on a terrain map | `tests/test_deltas.cpp`, `tests/test_sea_level.cpp`; `check_step.py` on `check-64`, and for deltas over land only on the step of the default at 84 kyr (`--expect-delta-backfill`) |
| Marshes: ten single cells by hand at two sea levels and with too little mud; a plain that sinks for 10 kyr, by hand at two cell sizes and three step lengths; the grid's 8 symmetries; none without mud or sinking; the ledger in every step, with mud that runs short and a sea that moves; split run, threads | `tests/test_marshes.cpp`, `tests/test_parallel.cpp`; `check_step.py` on `check-64` |
| Fans in lakes: the cone of one inlet under the grid's 8 symmetries; two equal inlets that meet halfway; the volume, at two cell sizes; two pools with one exit; creep that fills level after fans; what enters each lake cell; ledger at two cell sizes, split run, the same bits at slope 0 and without the load; no lake left a rounding deep | `tests/test_lakes.cpp`, `tests/test_channels.cpp`; `check_step.py` on `check-64` |
| Diffusion: decay of a sine hill (discrete factor; continuum rate at second order in `dx`), steady parabola `U x (L - x) / (2D)` under uplift, symmetry bit for bit, closed edges, lakes, sea, ledger | `tests/test_diffusion.cpp` |
| Two materials: a step that stays in a cover or cuts through it, by hand at n = 1 and 2; one step through a cover or a layer boundary against 1000 short ones; the steady slope of each, sediment softer and harder, cells of 100 and 50 m; ledger and split runs with differing values; equal values keep the bits of one material (the earlier tests) | `tests/test_materials.cpp`, `tests/test_geology.cpp` |
| Rock layers: the lookup, uplift carrying them, dip and folds; one step by hand on hard and soft rock; the steady slope on hard rock at n = 1 and 2; layers that are all soft keep uniform rock's bits; ledger, split run, snapshots | `tests/test_geology.cpp` |
| One whole step against a second version in Python, bit for bit, at n = 1, 2, 0.5, with several substeps, at g = 1 and 2, at g = 1 from a ground with sediment at n = 1 and 0.5, with two materials, with rock layers at n = 1 and 2, and with thin layers at n = 1 and 0.5 | `tools/python/check_step.py`, run by `ctest` on `check-64` |
| Fill, routing and drainage of an eroded map against Python | `tools/python/check_routing.py`, run by `ctest` after a 10 000 yr run |

**The rock ledger** compares the change in volume with what went in and out. Its limit allows only for rounding (derived in the headers). It catches a height that changed without being recorded, not a wrong formula.

## Limits

- First order in `dt`. Large steps stay stable but smear knickpoints: **stable is not the same as accurate** (Campforts & Govers 2015).
- **With `channel_area_m2 = 0` the river law acts on every dry cell,** down to one that drains only itself: there is no channel head and no hillside beside a river. Real channels begin at 100 to 10 000 m² and the law fits rivers from 0.1 to 5 km² up. With the law alone a cell that drains only itself has the slope `(U / K) / dx`, twice as steep on cells half as wide, and maximum relief depends on the grid (Kwang & Parker 2017). With strong creep this fades on fine cells, where creep carries the hillsides.
- **With `channel_area_m2 = 0` creep treats a river's cell like any other.** What creeps in is laid on the bed, a cell wide, and the river must cut it again; a real river is metres wide and carries it off. At 100 m, cells draining 3 to 10 km² get 2 mm/yr from creep, twice their uplift, and cut 1.8 times their uplift once steady. Finer cells get more, since the same volume is spread over a narrower cell. A known fault of this kind of model (Hergarten 2020; Litwin et al. 2025). Slides do the same where creep is weak (`sediment.md`). It was the main cause of the change with cell size, part of the time step's effect, and the reason why sediment's `K` moved the result by 15 to 21 %; with the rule on that is 1 to 2 %. (All figures here with `D = 0.2`.)
- D8 gives one receiver per cell, with its grid bias (`flow-routing.md`).
- Each step uses the water of its start, so a lake's level follows its spill one step late. A river mouth below a lake level raised by uplift has not been tested.
- Lake cells never erode while they are water. A lake keeps the sediment that reaches it, each cell rising by the same fraction of its depth, or as fans (Fans in lakes); a lake that fills to its spill is dry at the next step and erodes then (`sim/lakes.hpp`). Under uplift, a lake whose spill erodes faster than uplift raises it disappears, since the lake bed rises and the spill does not.
- Outlet cells that are not sea are neither uplifted nor eroded: a dry cell of the map's edge keeps the height the noise gave it, or sinks where the map is below 0, and is base level for the rivers that reach it (3 to 7 % of the default map's area drains to such cells). Sea cells are moved by the map and not eroded. So an edge cell under the sea rises, where the map's factor is above 0, until it is above the sea's level, and then stands still. Where the sea moves (`sea-level.md`), an edge cell also falls dry when the sea drops below it, and moves with the map again once the sea is back. The coast moves out through uplift and through deltas.
- Landslides are described in `sediment.md`. Outlet cells take no sediment: what rivers or creep bring to them is gone.
- Marshes have their limits in their section.
- Deltas (above): besides the share, only what a fan puts on the one row of edge cells, or has no sea left for, leaves the map; nothing is counted for ground beyond it. On the default map (seeds 1 to 3, 100 m, 1 Myr; `docs/studies/af3-coast.md`) the sea lets go 50 % of what reaches its mouths, loses another 3 to 8 % over the edge, and keeps the rest. More leaves late in a run, when most fans are shut in: with a share of 1 the fans keep 71 to 79 % over 1 Myr.
- A world saved before AF3 keeps the towers and sand mounds it was saved with; slides and creep lower them slowly.
- Land built by a delta rises by the uplift map's factor of its cell, which was made from the starting coast.
- **The sea.** With today's default (S64) it falls and rises and low ground sinks, so it lasts. On maps of 102.4 km it keeps 95 to 103 % of its size at 97 kyr (seeds 1 to 3, to 497 kyr; 92 to 105 % on seeds 4 to 7, and 92 to 95 % on seed 1 to 2 Myr). On the default map (51.2 km, seed 1) it still shrinks slowly, at high sea from 27.5 % of the map at 97 kyr to 21.3 at 497 and 19.7 at 997 kyr. The rest of this point is of defaults where nothing sinks. On the S57 default map the sea covered 20.1 % at 100 kyr, 3.1 % at 500 kyr and 0.2 % at 600 kyr (edges only). AF3 showed that the share delays filling. On AF3’s default map the sea (initially 34 %, 168 km³) is 20 % at 100 kyr, 13 % at 200, 2.9 % at 500 and only the edge cells (0.2 %) from 600 kyr; on two other seeds 3 and 2 % are left then. With a share of 1 it is full after 0.4 to 0.6 Myr. Part of the filling is the sea floor's own rise under the uplift map (a third, measured with the default before AF2). Real coasts also sink, by up to some mm a year, and the sea stands about 130 m lower in every ice age; both are in the default since S64 (`uplift.md`, `sea-level.md`).
- Straight-line distance: land in front of a mouth casts no shadow beyond its own cells.
- D8 gives a river one cell to arrive in, so each fan is centred on one cell, and the centre jumps when the river changes course.
- The deltas were not compared at different time steps or cell sizes in whole runs, and not with real deltas.
- **Deposition builds dams on level ground** (S53). A river lays its rock on its own cells only, one cell wide, and on the bed of a filled lake it runs dead straight. So it builds straight dams there, mostly under half a metre high and some over 10 km long, with shallow water between them (`docs/studies/s53-load.md`). Real rivers leave such a bed and spread over the plain. With fans in lakes (`lake_topset_slope`) the bed is not level, and no dam of 1 km or more is left in the seven worlds measured (`docs/studies/s54-lakes.md`).
- **Gravel on river beds** (S55) is limited as its section says: one thickness over the whole cell, no grain size, a scale nobody has measured. A step can still be refused where sediment is harder than rock (seen once: five times harder, layers of 0.5 m, 20 000 yr).
- Deposition departs from the paper in one point: `Q` includes the cell's own erosion (`erosion.hpp` says why).
- Stopped at the tolerance, the passes can leave a cell passing on a slightly negative flux, and the cell that receives it can end very slightly below its base.
- Diffusion raises hollows on dry land; that material becomes `sediment`.
- A water surface can give rock back to a shore cell that erosion brought below it within the step; the ledger counts it as an input.
- `D` is the same everywhere, and so is sediment's `K`.
- Hard rock steepens slopes by `factor^(-1/n)`, bounded only by its landslide limit (and creep): on the pre-S57 default map after 5 Myr (100 m, seed 1) the median hillslope on bare hard rock is 0.34 and on soft rock 0.35, so creep evens it out.
- There are two kinds of bedrock (hard and soft) and one of sediment; sediment has no grain size, and what a river carries is not sorted by it.
- Hillslopes come near real ones at 100 m because `D`, `K`, `hard_k_factor` and the channel area were set to make them so, and are too steep at 200 m (`sediment.md`).
- No run is quite steady at 1 Myr (Valid range).

## Cost

In [S57](../studies/s57-values.md#time-and-memory), a full step took a median of 6.45 s with the old default and 10.27 s with the new one (about 59 % longer, 42 to 66 % across pairs). Erosion alone took 0.83–1.01 s and 4.03–4.37 s per step, respectively. Peak memory rose from 3.25 to 3.59 GiB. We alternated defaults for three pairs of runs on mains at half CPU clock speed, each starting with two steps from S56’s evolved world of 4096² cells of 100 m.

Release (`-O3`) on the development machine (i7-1165G7, 4 cores / 8 threads), default config (with one material, before S33), after the speed step, from 10-step runs: one step takes about 0.06 s at 512², 0.23 s at 1024² and 1.0 s at 2048². At 1024² the fill and the routing, which run side by side, take about 0.13 s of it, erosion 0.04 s, drainage 0.02 s and diffusion 0.013 s. Erosion, drainage and diffusion ran on one thread then. At `n = 2` the erosion stage is about 4× slower (S24). Since S29 (on battery, not comparable with the figures above), 300 steps at 512² take 20.1 s at `g = 0` and 30, 43 and 51 s at `g` = 0.1, 1 and 2, with about 4, 8 and 10 passes a step on average.

With S43 defaults (`lmcli run`, generate included, mains power): 100 steps at 1024² take 37 s (66 s at `g = 1`), peak 0.3 GiB; 10 steps at 4096² take 89 s, of which creep's 6 substeps are 15 s, peak 2.9 GiB. AF2's default (the channel area and `D = 0.4`) takes 0.40 s a step at 1024², where the one before takes 0.30 s (each from its own land at 1 Myr, 20 steps, on mains, by turns): 0.06 s of it is the hand-over, the rest mostly slides and the river law.

Since speed 2c (release, mains) erosion, its flux, the hand-over's walk and the drainage counts run on all threads, one piece of the stack per task (PIECES OF THE STACK, `src/sim/flow.hpp`): a piece is made of whole river trees, so the gain is smaller where one tree holds much of the map. Since S64 the erosion also shares large trees between threads and skips the cells where nothing happens (`src/sim/river_stack.hpp`): while the sea is low the rivers join on the dry shelf, and one tree held 25 % of the river cells of a 4096² map at 60 kyr. With speed 2c’s defaults, `lmcli run` with its start and one snapshot, medians of three: 100 steps at 1024² take 15 s (17 s at `g = 1`), peak 0.31 GiB; 10 steps at 4096² take 41 s, peak 3.2 GiB. Of a 4096² step of about 3 s on a new map, erosion is 0.33 s, the hand-over 0.14 s and drainage 0.13 s.

Gravel on river beds (S55; M4e's rules, two steps at 4096² from an evolved world, medians of three, the processor held to half its clock): the erosion takes 3.29 s a step with it and 2.14 s without, a whole step 8.05 and 7.00 s, peak 3.34 GiB both.

## References

- M. L. Kirwan et al., *Geophys. Res. Lett.* 37, 2010, doi 10.1029/2010GL045489: how fast a sea salt marshes can keep up with (its summary only, for S63a).
- J. Braun and S. D. Willett, *Geomorphology* 180–181, 2013: the implicit solver and the stack.
- C. M. Shobe, G. E. Tucker and K. R. Barnhart, *Geosci. Model Dev.* 10, 4577–4604, 2017, doi 10.5194/gmd-10-4577-2017: SPACE, gravel over rock (read for S55).
- X. P. Yuan, J. Braun, L. Guerit, D. Rouby and G. Cordonnier, *J. Geophys. Res. Earth Surface* 124, 2019, doi 10.1029/2018JF004867: deposition and its solver (read for S29).
- A. D. Howard, *Water Resources Research* 30, 1994, and K. X. Whipple and G. E. Tucker, *J. Geophys. Res.* 104, 1999: the stream power law.
- W. E. H. Culling, *J. Geology* 68, 1960: hillslope diffusion.
- B. Campforts and G. Govers, *J. Geophys. Res. Earth Surface* 120, 2015: numerical diffusion in stream power solvers.

- B. Campforts, W. Schwanghart and G. Govers, *Earth Surf. Dynam.* 5, 47–66, 2017: TTLEM, rivers and hillsides on separate cells (read for AF1).
- S. Hergarten, *Earth Surf. Dynam.* 8, 367–377, 2020, and D. G. Litwin, L. C. Malatesta and L. S. Sklar, *Earth Surf. Dynam.* 13, 277–293, 2025: hillside rock on the river's cell and the change with cell size.
- J. S. Kwang and G. Parker, *Earth Surf. Dynam.* 5, 807–820, 2017: the river law without diffusion.
- M.-A. Harel, S. M. Mudd and M. Attal, *Geomorphology* 268, 184–196, 2016: `n` and `m / n` from field data.

Hergarten, Litwin et al., Kwang & Parker and Harel et al. were read in full for the accuracy review, which gives the passages (`docs/studies/accuracy-review.md`).

The others, apart from Yuan et al. and Campforts et al. 2017, are given from background knowledge and were not checked against the publications.
