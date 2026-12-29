# More kinds of rock, old faults and granite: what is known, and how we could build it

Research for the third large-scale milestone (`IMPLEMENTATION.md`, Later milestones), 2026-12-26. Steps, values and a check await drafting after M4f. Only the list in section 1 was decided with the user. Sections 3 to 8 offer proposals for the plan session. No design has been approved.

**How this was checked:** Four AI agents each read sources for one question. Another AI agent, the writer, read our code and compared the claims marked yes with saved source texts. A sixth agent then checked this document against the notes, the sources, our code and the arithmetic, and 25 points were corrected. No human has checked the sources. The user asked for sources and our code only. No world was simulated for this research. Measurements of our worlds use S57's saved worlds. Notes, scripts and source texts are in `out/rock/` (uncommitted).

**Shows** means a source gives a measurement, figure or test. **Claims** means it makes a statement without one. **Inference** marks reasoning or arithmetic by the agents or writer. R1, R2 and so on refer to the claims table.

`k` measures how easily rivers cut rock. Each layer multiplies it by a factor up to 1, with 1 for the weakest rock. River steepness corrects slope S for drained area A, here `S * sqrt(A)`. A kyr is 1000 years. Uplift, the rise of the ground, at 1 mm a year gives 1 km in a million years. Defaults are that uplift, 100 m cells, 1000 yr steps and 500 kyr runs.

## Summary

- **Rivers show the rock today, hillsides barely do.** Real ground with a clear contrast shows both. Creep, slow downhill soil movement, probably smooths away the difference here. Giving each rock its own rate of creep (its hillside rate) probably matters more than adding values of `k`. That is untested.
- **Expect rivers mostly 1.5 to 4 times as steep on strong rock** within a region. Factors of hundreds mix climates and regions or measure laboratory strength.
- **River evidence distinguishes about three classes.** Five types make sense if they also differ on hillsides, in valley floors and in how they form layers.
- **A short history could give the rock at any depth.** Undo layers' deformation by folds (bends) and faults (breaks with displacement), accounting also for granite bodies. This needs no extra number per cell.
- **Test whether valleys follow old faults.** If faults show, it should be in where valleys run and in strong rock, not in how steep they are. No proposed rock reaches the contrast that caught main rivers in the one model tested.
- **Flat layers carry the greatest risk.** Level layers are a special case for our river law with slope exponent `n = 1`, untested here.
- **Place features near the surface.** A default run exposes at most the top 500 m, about 350 m at the usual rate.
- **Try five small tests before drafting steps.** Most need settings alone.
- **Check the hillsides first of all.** The recommended main check asks for hillsides at least 1.3 times as steep on the strongest rock as on the weakest, against 1.0 to 1.1 today.

## 1 What the milestone should do

Decided with the user on 2026-12-26.

- Give about five rocks distinct properties.
- Know the rock at every point and depth in three dimensions and let its properties govern erosion.
- Show the rock in cliffs, flat tops, long ridges, straight fault valleys and granite massifs (large mountain blocks).
- Let the seed pick the rock country by default and the user change it at map creation.
- Let users draw a line on the map to see a cut through the layers below. Placement and appearance await mockups.
- Include old faults that shift and weaken rock before the run. Moving faults belong to later work.
- Preserve saved worlds and account for all rock without loss or creation. Exclude caves and overhangs.

The writer proposed computing rock by rule, starting with flat layers, folded ridges, faulted country and granite highland, with one main kind per map. These drew no objection but received no individual decisions. Checks on seeds 1 to 3 need to specify country or risk comparing different kinds.

## 2 What today's program does

Noise folds layers 100 m thick tilted 3 degrees. A hash, a repeatable choice by layer number, makes 40 % hard (factor 0.5) and the rest soft. Saved worlds depend on the frozen definition in `src/sim/geology.hpp`.

**Measured** on S57's 102.4 km worlds at 100 m cells after 500 kyr. Hillsides drain under 1 km², lie outside low ground and have under 1 m of sediment (loose material). Ratios divide hard by soft. Explained variance measures how much of the spread around the mean follows rock type. (R1)

| Measure | Seed 1 | Seed 2 | Seed 3 |
| --- | --- | --- | --- |
| Median hillside slope, soft | 0.257 | 0.268 | 0.271 |
| Median hillside slope, hard | 0.258 | 0.293 | 0.272 |
| Hillside ratio | 1.00 | 1.09 | 1.00 |
| River steepness ratio, 1 to 10 km² | 1.44 | 1.51 | 1.40 |
| River steepness ratio, 10 to 100 km² | 1.45 | 1.52 | 1.34 |
| River variance explained, 1 to 10 km² | 13 % | 15 % | 11 % |
| River variance explained, 10 to 100 km² | 27 % | 33 % | 19 % |
| Second agent, other method, hillside ratio | 1.01 | 1.09 | 1.00 |
| Second agent, hillside variance explained | 0.2 % | 1.1 % | 0.3 % |
| Second agent, river ratio, 1 to 100 km² | 1.40 | 1.53 | 1.36 |
| Second agent, river variance explained | 14 % | 18 % | 11 % |

Relative to the surrounding 6.1 km mean, hard rock stands 10 to 15 m higher than soft amid a spread of 79 to 82 m. Sliding the rock map sideways breaks the link with terrain yet gives hillside ratios reaching 1.04, 1.08 and 1.04 at the 95th percentile. Today's hillside ratio clears chance on seed 2 only.

**Inference.** Rivers cut from 50 000 m² drained area upwards. Upslope of that threshold only landslides and creep act. Our creep rate `D = 0.4 m²/yr` also represents gullies and small slides. Creep alone adds 0.25 slope per 100 m from a ridge on either rock. Few slopes reach the slide limits of 0.8 soft and 1.5 hard.

Since S55 added gravel transport, the balanced steepness ratio for factor f is `R = (0.4 + 1/f) / 1.4`, where 0.4 represents `g k / k_sediment`. Thus 0.5 gives 1.71 instead of 2. Our worlds show only 1.34 to 1.52, probably because hard rock is not in balance: in earlier runs, before gravel, rivers cut it more slowly than the ground rose (section 8). To work backwards use `f = 1 / (1.4 R - 0.4)`.

`is_hard_rock` silently counts every factor below 1 as hard. This affects slide limits, valley floor widening, finer terrain roughness (detail), the hardness overlay and legend, and the probe card. Review also `[geology]`, `[landslides]`, `[valley_floors]` and duplicate Python definitions in `step_case.py`, `check_step.py` and `step_*.py`.

The river solver `split_step` and gravel rule `cut_rock` already descend through layers asking for factors by layer number. More factors fit the solver. It lacks boundaries crossing layers, such as faults and granite roofs (upper surfaces).

## 3 How different the rocks are

### 3.1 How fast rivers cut them

Compare steepness at equal erosion. Strong over weak gives `(k_weak/k_strong)^(1/n)` (R2). Most published ratios of cutting rates assume n about 1.3 to 4.4. Copying them at our n of 1 exaggerates differences.

| Within-region comparison, strong over weak | Steepness ratio | Basis (R3, R4) |
| --- | --- | --- |
| Pyrenees, granite over sandstone and shale (fine layered rock) | 1.9 to 2.3 | Means 129 and 68, medians 109 and 48 |
| Pyrenees, limestone over sandstone and shale | 1.1 | Regional comparison |
| Western Scotland, quartzite (hardened quartz sandstone) over other rock | 1.5 to 6.0 | 3.2 at 40 km² |
| South-east Brazil, rhyolite (volcanic rock) over fine sediment | 2.7 to 3.1 | Assumes `k` from strength |
| Anti-Atlas, quartzite over granite and sediment | About 2 to 2.5 | Plot reading |
| Peru and Bolivia, old hard rock over young sediment | 6 to 12 | Upper extreme, ratio worked out from fitted values |

Laboratory strength and worldwide lists span up to five orders of magnitude (a factor of 100 000). Regions and climates differ, and in a laboratory mill the wear rate varies 63-fold within one sandstone. These ranges give poor guidance within a map.

Most sources put loose sediment first for ease of cutting, then shale and mudstone (hardened mud), then most other rocks, finally quartzite. Climate, joints (cracks) and weathering (breakdown in place) reorder the middle. Pyrenean limestone resembles sandstone and shale but limestone is steep in dry, rapidly rising country. Granite ranks strongest worldwide and in the Pyrenees, weakest in hot humid Brazil.

**Proposal.** Middle ranks are judgement calls. With three types try 1 / 0.35 / 0.2.

| Type | Factor (range) | Ratio with gravel | Confidence |
| --- | --- | --- | --- |
| Shale, mudstone | 1 | 1 | High for weakest |
| Sandstone | 0.6 (0.32 to 0.78) | 1.5 | Low |
| Limestone | 0.4 (0.19 to 1) | 2.1 | Low, climate can reverse rank |
| Granite, gneiss and schist (the last two altered by heat or pressure) | 0.3 (0.12 to 0.54) | 2.7 | Medium against soft sediment, low against limestone |
| Quartzite, very massive rock (few breaks) | 0.2 (0.06 to 0.32) | 3.9 | High for strongest, medium for value |

**Inference.** At 1 mm a year the smallest rivers, which are the steepest, begin to exceed the 1.5 slide limit below factor 0.216. Treat 0.2 as roughly the practical floor. Equal shares at unchanged `k` give about 1.7 times today's steepness. Refit `k` and expect rock mix alone to change map heights.

### 3.2 Hillsides and cliffs

**Measured** in ten real squares 12 to 25 km wide, taking the largest fall to a lower neighbour per horizontal distance at 100 m cells from 30 m heights data. Selected results follow. Agent-selected, one square per setting. Climate and uplift vary. (R5)

| Square and rock | Median slope | 99th percentile |
| --- | --- | --- |
| Waipaoa, New Zealand, weak mudstone | 0.25 | 0.72 |
| Appalachian Plateau, flat sandstone and shale | 0.26 | 0.62 |
| Crete, limestone | 0.31 | 0.79 |
| Oregon Coast Range, sandstone and siltstone (cemented silt) | 0.36 | 0.75 |
| Marlborough, schist and greywacke (hard grey sandstone) | 0.44 | 0.85 |
| San Gabriel Mountains, California, granitic rock and gneiss | 0.41 | 0.84 |
| Huangshan, thought to be granite (the rock map used says otherwise) | 0.55 | 1.11 |
| Book Cliffs, sandstone over shale | 0.16 | 0.87 |
| Grand Canyon, flat strong and weak layers | 0.47 | 1.71 |

**Shows.** The strongest evidence against the plan comes from two New Zealand ranges on different strong rocks. Their commonest slopes are 32 and 33 degrees, almost the same. Both stand at the steepest angle that landslides allow, though one rises many times faster. **Claims.** The authors put this down to dense fractures near the surface, which even out the rocks. (R6) So rock may show least where slopes stand at their slide limit.

**Inference.** Try slide limits of 0.7 for weak mudstone, 0.8 to 1.0 for most rocks, 1.0 for limestone, 1.0 to 1.2 for granite and 1.5 to 2.0 for cliff makers like massive sandstone and basalt (volcanic rock). The 1.2 rests on Huangshan alone. San Gabriel, whose rock is confirmed, is no steeper than Marlborough's schist. Limits alone look insufficient. S42 found no effect from the hard limit at `D = 0.2`. AF2 at 100 m raised median hillside slope from 0.34 to 0.52 by reducing D from 0.4 to 0.2. (R7)

Real soil creep differed less than twofold between two rocks side by side. No published D by rock for 100 m cells turned up. Try D in m²/yr of 0.7 weak, 0.4 middle, 0.2 to 0.3 granite and 0.05 to 0.1 cliff makers. Use one shared rate across each cell pair to conserve rock.

**Untested inference.** Creep rounds rims. In balance the maximum slope change per cell is uplift times cell size divided by D, giving 0.25 at 0.4 and 1.0 at 0.1. A one-cell cliff therefore needs about 0.1 or less at this spacing.

Real cliffs retreat about 0.1 to 4 m per 1000 yr (the 4 from an abstract that was not saved). Our smallest rivers move a step 1.7 m on hard rock to 3.4 m on soft per 1000 yr, without the slowing by gravel. At factor 0.2 it would be 0.7 m. That probably covers retreat speed without another rule. Whether intervening rims follow remains open. We still miss blocks falling from a strong cap (top layer) and steepening the same rock below to 20 to 30 degrees against 10 without a cap at similar erosion. (R8)

### 3.3 Valley floors, gravel, limestone

The clearest study shows floors 2 to 3 times wider on weak rock. Himalayan work found no independent effect. Extend today's two widening rates, 2.5 times apart, to one per rock. (R9)

Tumbling tests show weak sedimentary rock (formed from sediment) wearing down about 35 to 90 times faster than volcanic and metamorphic rock (changed by heat or pressure), over 500 times faster than quartzite. Try sending weak rock mostly out as mud. Guessed mud shares are 0.9 weak, 0.3 to 0.5 middle and 0.1 quartzite. Counting mud leaving in the rock ledger warrants a separate step after the first version. (R10)

Three Crete catchments (areas draining to one outlet) lose 40 to 90 % of runoff into limestone. **Inference.** A loss of 70 % acts like factor 0.55, and the measured range like 0.77 to 0.32. Only the catchment that loses 90 % is mostly limestone. A river factor and slope limit could represent limestone without dry valleys, closed basins or springs. Drop limestone first if necessary. (R11)

Keep four values per type initially, covering river cutting, hillside movement, slide limit and floor widening. Omit soil-derived creep, block size and limestone dissolving.

### 3.4 Old faults

How much easier crushed rock is to cut has not been measured directly. In eastern Tibet `k` is about twice as high within 15 km of major faults, most of them active (Kirkpatrick et al. 2020). A law assumed by Roy et al. gives 1.7 to 55 times. In a model main rivers followed a straight 140 m weak strip at cohesion (how firmly rock holds together) reduced at least 30-fold but failed at threefold. The paper's law implies about 5.5 and 1.7 times the cutting rate respectively. Intermediate values went untested. (R12)

Scottish rivers near old faults show no slope difference. In one of three areas in Marlborough, New Zealand, rivers run at 71 ± 33 degrees, closer to inactive faults at 55 ± 12 degrees than active ones at 33 ± 17 degrees. In the other two areas both kinds of fault run almost alike. (R13)

**Inference.** Multiply the neighbouring factor by 2 to 5, capped at 1. Quartzite gains up to 5 times, granite 3.3, limestone 2.5, sandstone 1.7 and shale nothing. None reaches the 5.5 that caught main rivers, so whether our faults steer them is open.

## 4 Building the rock

Landscape evolution models found in the search store layers or surfaces (Landlab, CHILD, goSPL, Badlands, CIDRE, terrainbento). Geological history software Noddy and terrain graphics work by Paris et al. (2019) instead undo events youngest first, independently at each point. (R14)

**Proposal.** Save a few kB of actual event parameters alongside the seed for compatibility. Include layer types and thicknesses, tilt, folds, faults and granite. Retain today's rule for existing saves. Start new `offset_m` at zero and accumulate only vertical ground movement. All structures then follow uplift and M4f sinking together.

Remove that movement at lookup. Check granite first using one formula per roof with the base below erosion. Next undo faults youngest first by reversing vertical displacement above each fault plane. Undo folds and tilt and consult the layer table. Ignore horizontal slip. Dip (inclination from horizontal) costs no extra storage. With 500 m of erosion, the most in a default run, the surface line shifts sideways 289 m at 60 degrees or 420 m at 50 degrees.

**Trial outside the program.** The solver needs the next boundary down. An agent's walk matched direct event reversal at all 4 000 000 points. Shared shape formulas limit this test to traversal. One pass over 4096 × 4096 cells on 8 threads with 14 and 40 faults took 0.4 to 1.3 s against today's 10.3 s per step (measured with the processor at half its clock; the trial's clock was not noted). Two runs differed considerably. Nobody timed 100 faults. Advancing by one representable number below a boundary rounded back onto it in 65 % of cases, risking an endless loop. Advance 1e-6 m instead. (R15)

**Inference.** The same rule draws the cut in the app. One query for each pixel needs no new data and should take far under a second for 1000 × 400 pixels.

Porous sandstone measurements suggest crushed widths about 10 to 100 m each side for faults 10 to 40 km long. Testing cell centres leaves angle-dependent gaps. A continuous cell chain gave the right path value at ten angles from 0 to 45 degrees without erosion. (R15)

| Option at 4096 × 4096 | Extra storage | Trade-off |
| --- | --- | --- |
| Rule | None per cell | Preferred with inclined faults |
| Block 4 km deep at 25 m vertically | 2.7 GB | Layers jump 25 m, whole program today 3.59 GiB |
| 20 surfaces | 1.3 to 2.7 GB | Store boundaries |
| 20 surfaces every eighth cell | 21 MB | Later for user drawings or real maps |
| Vertical faults in existing field | None for faults | Least work, upright cuts, granite needs a field |

Fall back to vertical faults if traversal proves too difficult in the solver and Python equivalent.

| Seed input | Agent measurements from open North American maps unless indicated (R16) |
| --- | --- |
| Thickness | Greatest thickness of each unit, lognormal (bell-shaped on a log scale) around 97 m, 5th to 95th percentiles 6 to 1400 m. Proposed cuts 40 to 1000 m |
| Next layer changes strength | 42 % |
| Faults longer than 10 km | Median spacing 3 to 7 km |
| Direction | Standard deviation of 14 to 38 degrees around the dominant direction |
| Dip, abstract only | Most often 40 to 50 degrees, sideways slip 80 to 90 degrees |
| Largest shift, published fit for inactive faults | About `0.05 L^0.93` m for L in m, 500 m at 20 km, at most a tenth of the length. Single faults of this size scatter over 3 to 4 orders of magnitude |
| Fold axes (lines along bends) | Spacing 6 km in Montana, 16 km on Colorado Plateau, repeat distance roughly twice spacing |
| Granite bodies over 3 km across | Median diameter 5 to 6 km, 5 % exceed 13 to 25 km |
| Granite centres | 7 to 11 km apart |

Unsourced choices include fold heights of 200 to 1500 m and 10 to 40 faults in faulted country. Roof depths lack guidance. At 1 mm a year over 500 kyr at most 500 m or five average layers wear away, about 350 m at the usual rate. A roof 1 km down stays buried. At 100 m cells layers thinner than about 80 m never show steps. Give strong layers at least 100 m.

## 5 The four kinds of rock country, and real places

| Proposed kind | Appearance | Place | Rate compared with ours |
| --- | --- | --- | --- |
| Flat layers including gentle tilts | Flat tops, steps, branching valleys | Appalachian Plateau, Blue Nile gorge | Plateau about 30 times slower (measured further north on it), gorge cuts 120 to 320 m per million years |
| Folded ridges | Parallel long ridges enclosing valleys | Valley and Ridge, Pennsylvania | About 50 times slower |
| Faulted country | Straight valleys and range edges, abrupt rock changes | Southern Gulf of Corinth | Near ours (second-hand), faults active |
| Granite highland | Rounded unlayered upland, steep rim | Sila, Calabria | Uplift about 0.5 to 1.0 mm a year, near ours. The plateau itself wears down at only 0.09 to 0.13 (second-hand) |

Allow gentle tilts and enough fault displacement to put old hard rock beside soft basin deposits. One kind simplifies real 50 to 100 km squares, often containing several. Area shares are unknown. Our eroding ground loses about 0.7 mm a year. In slower places compare only ratios between rocks, and only for rivers. Slow hillsides can show more contrast than fast ones. Granite needs weak neighbours to stand out, only 4 to 11 % steeper than Pyrenean metamorphic rock such as schist or gneiss.

The Appalachian Plateau square shows no cliffs at 100 m despite flat layers. **Inference.** Canyons need thick layers, strong contrast and deep cutting. A change travels upstream 50 km in about 0.46 million years on soft rock, 0.91 at half `k` and 2.3 at a fifth, up to roughly twice as long with deposition (material settling). Strong rock still adjusts at 500 kyr. Flat layers never settle as 100 m passes in 0.1 million years. Sample several times.

Macrostrat (CC BY 4.0) worked on one 51 km square. USGS state maps cover the USA, licence unchecked.

## 6 How to check it

The same script on Spain's Betic hills gives schist over young sediment ratios of 2.20 for hillsides and 2.00 for rivers, explaining 13.8 % and 21 % respectively. Faster uplift in schist ranges contributes, and this land wears down 3 to 35 times more slowly than ours, which can raise the hillside contrast. Displacing the rock map gives a hillside ratio of 1.41 and 3.2 % by chance (95th percentile). (R1)

- **A, main.** Across three seeds require strongest over weakest median hillside slope at least 1.3 and explained variance at least 5 %. Today's 1.01 / 1.09 / 1.00 and 0.2 / 1.1 / 0.3 % fail clearly. Where rock lies in a few large blocks, as in faulted or granite country, 1.3 alone can be chance, so both conditions are needed.
- **B, provisional.** In folded country aim for river direction strength (0 no alignment, 1 parallel) at least 0.20 against 0.06 to 0.07 today and 0.04 to 0.33 in real squares, none yet measured in folded country. In faulted country require twice as many large-river cells within 200 m of faults as after shifting faults. Two has no field basis.
- **C, guard.** Require river steepness ratio at least 1.8. At n of 1 this largely repeats the input.

Before fixing thresholds download rock maps and measure Valley and Ridge, Sila and the saved Appalachian square.

## 7 What to try first

None of these tests had run when this was written. All five ran on 2026-12-29: `docs/studies/rock-trials.md`.

| Test | What it needs | What it answers |
| --- | --- | --- |
| 1. Nearly upright rock | Settings only, `dip_deg = 89`, `fold_amplitude_m = 0`, `layer_thickness_m = 286000` (bands about 5 km wide), 51.2 km at 200 m cells, 2 million years or more, `hard_k_factor` 0.5, 0.3, 0.2. Check first that the seed gives both kinds of band | On rivers draining 1 to 30 km², late in the run, ratios within about 10 % of 1.71, 2.67, 3.86 support using the formula. Compare two moments: at factor 0.2 a river may still be adjusting |
| 2. Flat layers and creep | Settings only, two 512 × 512 maps at 100 m, seed 1, `dip_deg = 0`, `fold_amplitude_m = 0`, D of 0.4 and 0.1 | Do cliffs and flat tops need low creep? |
| 3. Flat layers and spacing | Settings only, same 51 km at 256, 512 and 1024 cells per side | More height or steepness drift than at 3 degrees suggests tilt of 0.5 to 2 degrees or thick layers |
| 4. Weak zones | A world made with layers 10 km thick and `hard_k_factor` 0.1, then 0.3. A new small script that writes snapshots (`lmio.py` only reads them) puts soft chains at 0, 20 and 45 degrees into its `geology_offset_m`. Then 500 kyr | Do rivers follow equally at each angle? |
| 5. Strong contrast | Settings only, 512 × 512 cells, 500 kyr, hard `k` one fifth of soft, slide limits farther apart | Passing A suggests that no separate hillside rates are needed (one world, where A needs three). If the hillside ratio stays near 1.1 while the river ratio rises, creep is probably the cause |

## 8 What to watch in the steps

- Where boundaries slope less than rivers at `n = 1`, steepness has no fixed relation to `k`. Nearly vertical steps at boundaries may depend on solver method. Today's 3 degrees exceeds most larger river slopes, and the folds never level the layers. Rivers that run along the layers still meet level boundaries. (R17)
- Hard rock depends on the cell size. The rate at which rivers cut, divided by the uplift, has a median of 0.76, 0.71 and 0.67 on hard rock at 200, 100 and 50 m cells, against 1.02, 1.01 and 1.00 on soft (`docs/studies/accuracy-review.md`, before rivers carried gravel). Stronger contrasts may amplify this drift, and they move hard rock further from balance. Step duration matters little with layers (`docs/studies/time-step.md`).
- Overflow checks cap factors at 1, so shale bounds fault weakness.
- For identical boundary choices across computers avoid `sin`, `exp` and `tan` each step. Use polynomials, square roots and existing noise.
- Match C++ and Python rules and extend colours and labels in overlay, legend and probe card.
- Recheck S42 and AF2 hillside targets. AF2 found flat faces with zigzag edges with slide limits of 0.25 to 0.5, most at low D, and not with today's limits.
- Refit `k` together with `k_sediment` or gravel ratio once across all additions.
- Later vertical fault motion fits the rule. Horizontal motion transfers columns between cells and needs stored layers.

Open for planning are how many different river factors the roughly five types get (five or three), country order, separate `k` by country and whether to include mud.

## Claims later steps rely on

| # | Claim | Source and place | Checked |
| --- | --- | --- | --- |
| R1 | River signal, negligible hillside signal, Betic figures | `out/rock/scripts/`, S57 and real square | Two agents measured S57, one Betics |
| R2 | Steepness ratio `(k_weak/k_strong)^(1/n)` | Perne 2017 Eq. 4 | Yes |
| R3 | Pyrenean steepness | Bernard IV.5.1 | Yes |
| R4 | Scotland 1.5 to 6.0, Andes 6 to 12, Brazil 2.7 to 3.1, Anti-Atlas 2 to 2.5 | Jansen 2010 abstract, Leonard 2023 Fig. 5C, Haag 2025, Clementucci 2022 | Scotland yes, the others by agent, Anti-Atlas read off a plot |
| R5 | Ten squares at 100 m | `out/rock/scripts/q2_rock_slopes.py`, Copernicus GLO-30 | Agent measured |
| R6 | Modes 32 and 33 degrees | Clarke & Burbank 2010 | Yes |
| R7 | Hard limit ineffective at D 0.2, halving D steepens slopes | `docs/studies/s42-hillslopes.md`, `docs/studies/af2-values.md` stage A | Yes, S42 predates AF1 river-cell limit |
| R8 | Cap gives 20 to 30 degrees against 10 | DiBiase 2018 | Yes |
| R9 | Weak floors 2 to 3 times wider, Himalayan exception | Schanz & Montgomery 2016 Table 3, Clubb 2023 | Yes, Himalaya by agent |
| R10 | Wear ratio 35 to 90 | O'Connor 2014 Fig. 7 | Yes for weak 0.541 per km, strong by agent |
| R11 | Crete loses 40 to 90 % | Ott 2019 | Yes |
| R12 | Capture at 30-fold cohesion reduction, fails at threefold. `k` twice as high near faults in Tibet | Roy 2016 Eq. 13, Figs. 7 and 8, Kirkpatrick 2020 Fig. 3B | Yes |
| R13 | Fault and river directions, Scottish slopes | Duvall 2020 Table 1, Jansen 2010 Table 3 | Directions yes, Scotland by agent |
| R14 | Reverse event order | Wellmann 2016, Paris 2019 §4 | Agent, writer saw Paris folds and faults |
| R15 | Walk agreement, 0.4 to 1.3 s, angle independence | `out/rock/scripts/q3_rock_rule.cpp` | Agent outside program |
| R16 | Structure sizes | Macrostrat, USGS, `out/rock/scripts/q3_*.py`, Lathrop 2022 shift, Basili & Tiberti 2025 dip | Agent counts, Lathrop yes (Table 1), dip abstract |
| R17 | Flat boundaries at n of 1 | Perne 2017 Eq. 5, Mitchell & Yanites 2021 excluded 1 | Yes |

## Sources

| Source | Link | Read |
| --- | --- | --- |
| Perne et al. 2017, Earth Surf. Dynam. 5, 85 | https://doi.org/10.5194/esurf-5-85-2017 | Nearly full |
| Mitchell & Yanites 2021, Earth Surf. Dynam. 9, 723 | https://doi.org/10.5194/esurf-9-723-2021 | Parts |
| Bernard, Edinburgh doctoral thesis, Pyrenees | https://era.ed.ac.uk/bitstreams/f806183a-fe9d-445d-a5bb-7ab6620ba0e2/download | Parts of IV |
| Jansen et al. 2010, Journal of Geology | https://doi.org/10.1086/651273 | Parts |
| Haag et al. 2025, Science Advances 11, eadr2610 | https://doi.org/10.1126/sciadv.adr2610 | Most |
| Leonard et al. 2023, Science Advances 9, eadd8915 | — | Manuscript parts |
| Clementucci et al. 2022, EGU Anti-Atlas | — | Slides |
| Turowski et al. 2023, Earth Surf. Dynam. 11, 979, sandstone scatter | https://doi.org/10.5194/esurf-11-979-2023 | Reading tool answers only |
| Stock & Montgomery 1999, five orders | — | Search excerpt |
| Peifer et al. 2021, Earth Surf. Dynam. 9, 167, humid Brazil | https://doi.org/10.5194/esurf-9-167-2021 | Reading tool answers only |
| Ott 2020, Geophys. Res. Lett. 47, worldwide | https://doi.org/10.1029/2020GL088649 | Most |
| Ott et al. 2023, Earth Surf. Dynam. 11, 247, limestone | https://doi.org/10.5194/esurf-11-247-2023 | Discussion and conclusions |
| Ott et al. 2019, J. Geophys. Res., Crete | — | Preprint parts |
| Clarke & Burbank 2010, Earth Planet. Sci. Lett. 297 | https://escholarship.org/uc/item/3mx2x3wm | Parts |
| Hurst et al. 2013, J. Geophys. Res., creep on two rocks | — | Parts |
| DiBiase et al. 2018, Earth Planet. Sci. Lett. 504, 163 | https://par.nsf.gov/servlets/purl/10098655 | Parts |
| McCarroll 2019, thesis, cliff retreat | https://digitalcommons.usu.edu/etd/7667 | Abstract |
| Wang & Willett 2021, Earth Surf. Dynam. 9, 1301, cliff retreat | https://doi.org/10.5194/esurf-9-1301-2021 | Parts |
| Stołowe Mountains 2024, Geomorphology, cliff retreat | https://doi.org/10.1016/j.geomorph.2024.109314 | Abstract, not saved |
| Schanz & Montgomery 2016, Geomorphology 258, 58 | — | Parts |
| Clubb et al. 2023, Himalayan floors | — | Parts |
| O'Connor et al. 2014, Geol. Soc. Am. Bull. | — | Parts |
| Roy et al. 2016, J. Geophys. Res. Earth Surf. 121, 1911 | https://doi.org/10.1002/2015JF003662 | Most |
| Kirkpatrick et al. 2020, Geology, faults in eastern Tibet | https://doi.org/10.1130/G48179.1 | Main text |
| Duvall et al. 2020, Earth Surf. Dynam. 8, 177 | https://doi.org/10.5194/esurf-8-177-2020 | Parts |
| Wellmann et al. 2016, Geosci. Model Dev. 9, 1019, Noddy | https://doi.org/10.5194/gmd-9-1019-2016 | Parts, ideas only (GPL) |
| Paris et al. 2019, ACM Trans. Graph. | https://doi.org/10.1145/3342765 | Sections 3 and 4 |
| Barnhart et al. 2018, Landlab layers, MIT | https://doi.org/10.21105/joss.00979 | Source code |
| Schueller et al. 2013, J. Struct. Geol. 52, 148, crushed widths | — | Parts |
| Lathrop et al. 2022, Front. Earth Sci. 10, 907543 | https://doi.org/10.3389/feart.2022.907543 | Parts |
| Basili & Tiberti 2025, Geophys. J. Int. | https://doi.org/10.1093/gji/ggaf158 | Abstract |
| Gallen et al. 2023, Nature Geosci., Calabria | https://doi.org/10.1038/s41561-023-01185-4 | Parts |
| Gani et al. 2007, GSA Today 17(9), Blue Nile | https://geosociety.org/gsatoday/archive/17/9/pdf/i1052-5173-17-9-4.pdf | Parts |
| Reuter 2005, Vermont thesis, Appalachian rates | https://uvm.edu/~cosmolab/people/reuterj/reuterms_thesis.pdf | Parts |
| Macrostrat (CC BY 4.0) | https://macrostrat.org | Data |
| USGS State Geologic Map Compilation, Data Series 1052 | https://doi.org/10.5066/F7WH2N65 | Data |

## Not obtained

Full texts closed or refused. Abstracts only for Zondervan et al. 2020 (High Atlas, closest match for several rocks' river values in one range), Forte et al. 2016 and Yanites et al. 2017 (layered landscape models) and Ward 2019 (valleys along tilted layers). Also unavailable were Duszyński et al. 2019 (cliff retreat review), Stock & Montgomery 1999, Cruden et al. 2017 (granite shapes) and Galin et al. 2019 (terrain modelling review).

No search result gave hillside rates by rock near 100 m cells, cell-size tests in layered rock, granite roof depths under old terrain, granite height above surrounding land or area shares for flat, folded and faulted land. Not searched for: old faults hardened by mineral filling, which would speak against always making them weak.
