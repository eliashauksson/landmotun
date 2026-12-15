# Measure the plains before building rivers

Research for M4b and M4c (S38), 2026-12-10. It answers the five questions of S38. Question 5 (one receiver, ledger, dependence on `dt` and cell size) is answered per option.

**How this was checked:** separate AI agents read the sources, our code and the arithmetic, and checked the claims in the table near the end. No human has checked them.

Marks: **shows** is a figure, measurement or test in a source. **claims** is a statement without one. **inference** is reasoning or arithmetic by a research agent or the writer, not a literature finding. `C1`, `C2`, ... point to the table "Claims later steps rely on". Costs at 4096² (16.8 million cells) are estimates unless marked measured. On the default 51.2 km map 4096² means 12.5 m cells; at 100 m cells it is a 410 km map.

## Summary

- **No source read shows any method turning many parallel rivers on a plain into one large river in a grid model** (C1). S39 must find the cause, and S40 and S41 are experiments.
- **Where our plains are is not known.** Neither lake beds nor delta ground has been measured as a share of the plains (C2).
- **S40's converging flats may not reach the plains you see.** The method acts on exact flats. Current lakes are exact flats, but dried lake beds carry pits of millimetres to decimetres (C5, C8).
- **Deposition (`g > 0`) is not shown to merge rivers** (C14, C16). It is cheap to try, with `g` and `g_sediment` both set.
- **Hillslopes: start by calibrating what we have.** Channels are about 1.6 to 2.6 times too steep, and at 100 m a one-cell catchment wants a slope of 0.5 on sediment to 5 on hard rock (C31, C32). A channel-head threshold on its own would make hillslopes steeper (C33). Nonlinear creep comes last.
- **Meanders: a Howard & Knutson centreline is simple to write and test** (C42, C44). No source was found that couples it to a one-receiver grid or closes its sediment budget (C50). Our rivers may be too narrow to show bends in the grid (C52).

## 1. Plains rivers: no method is proven, so test the cheap ones first

### What we have

Water on a lake or plateau follows a routing surface that rises by ε = 1e-6 m per step, then D8. On a flat a straight step beats a diagonal one, so paths are strongly axis-aligned. On a cone, D8 gathers water toward the 8 grid directions (C3). By default `g = 0`, and a delta is a cone rising inland at 0.001 (C4).

A lake bed that has filled to its spill is dry ground from the next step. Creep and uplift then leave pits of millimetres to decimetres in it, and the uplift fade tilts coastal beds (C5). `g` acts on such a bed like on any ground, and also changes what reaches a lake (C7).

The map starts with 152.5 km² of lakes, and about 880 km² of former sea is land at 1 Myr (C2). This does not say where the plains are. The former sea includes ground that uplift raised by hundreds of metres. The lake figure counts only the starting lakes, not those that form later, such as sea cut off by deltas. S39 must measure it.

### Options

| Option | What the source shows | One receiver | Ledger | Dependence on `dt`, cell size | Cost at 4096² |
|---|---|---|---|---|---|
| Converging flat routing (Barnes et al. 2014) | Convergent, draining flow on small synthetic flats | yes | no volume moved | no `dt`; geometry only | about 3 to 7 s a call on one core, scaled (C9) |
| Distance-to-outlet routing (our ε, Cordonnier filling, goSPL) | Star pattern with grid-direction branches | yes | none | grid directions | what we pay now |
| Random single receiver (Tzathas 2024) | One side-by-side figure on mountain slopes | yes | none | untested on cell size | small |
| Deposition `g > 0` (Yuan 2019) | Channels wander on a foreland; several still cross it | yes | closes (flux is summed from final heights) | tested at 1 km, 1000 yr; ours differs (C16) | several passes a step (C17) |
| Lateral erosion (Langston & Tucker 2018) | Wider bedrock valleys and moving channels at 10 m cells | yes | slump variant loses volume | rate depends on `dx` | one extra O(N) pass |
| Avulsion rule (single path) | One river by construction | yes | published floodplain rules do not conserve | switching can be faster than our step | cheap per switch |
| Multiple flow (MFD) | Less resolution dependence of valley spacing | no; area or deposit only | conserves if written so | helps cell size | second weight array, about 1.1 GB |
| Roughness on fresh surfaces | Parallel valleys on smooth tilted surfaces | yes | must be volume neutral | untested | one pass |
| Live water or particles (CAESAR-Lisflood, pipe, droplets) | No river-network test | no | varies | tiny time steps | not feasible |

**Converging flats.** A gradient toward lower ground alone gives parallel paths. Adding a gradient away from higher ground makes them converge and still drain (**shows**, on grids of a few cells per side) ([Barnes et al.](https://arxiv.org/abs/1511.04433), C8). The method builds an integer mask used only for flow directions; heights do not change. It needs each flat to have a lower neighbour (C9). The authors **claim** that parallel patterns quickly evolve to convergent ones in nature. No source found tests it after long landscape evolution. **Inference:** it pulls flow toward the middle of a flat, where rivers from the shore can join. The trunk then follows the shape of the flat and may look regular. A long outlet edge still lets water leave in many places.

**Inference:** applied to exact flats, the method works on the filled surface of current lakes, with no tolerance. It would not act on a dried, uneven bed. Treating such a bed as flat needs a tolerance of up to decimetres, which would change routing on real ground. No source covers that.

Our ε flood, FastScape's 1e-8 rise, Cordonnier's filling and goSPL's shortest path all route by distance to the outlet. Cordonnier's filling variant **shows** a star pattern centred on the spill, in one erosion step on an empty synthetic depression ([Cordonnier et al. 2019](https://doi.org/10.5194/esurf-7-549-2019), C10). Carving starts from a pit, so it does nothing on a bed already filled to its spill (inference).

**Random receivers.** [Tzathas et al.](https://hal.science/hal-04525371) draw one lower 4-neighbour at random, weighted by drop, from a number stored per cell. They say straight paths reduce the merging of small streams (C11). For us it would be an untested adaptation to 8 neighbours on flats. It would also break the symmetry under rotations and mirrors that S40 and S41 require, and `check_routing.py` would need the same draws. McDonald's stored momentum (a blog, no physical units) is a related idea: remember the old direction. Neither is recommended now.

**Why channels run parallel.** In a model by [Pelletier et al. 2025](https://doi.org/10.5194/esurf-13-219-2025), major slope-parallel valleys form when small-scale roughness slope over regional tilt is 1, and not when it is 10 or 100 (**shows**, C12). Lower ratios were not run. Their model cuts into an uplifting surface and does not deposit. **Inference:** our smooth delta cones resemble the ratio-1 case, so roughness on fresh deposits might break the pattern. At ratio 10 their figure still looks slope-aligned to the eye, so the roughness may need to be large.

**Deposition.** Yuan et al. use one steepest-descent receiver. They **show** fans that merge and a foreland slope of about 0.0032, and report channels that keep migrating ([Yuan et al. 2019](https://doi.org/10.1029/2018JF004867), C13). In Figure 4b at 10 Myr, two large rivers and at least one medium one cross the foreland separately; the large ones join inside the uplifted block (C14). There is no `g = 0` plain run beside it. They **claim** (supplement not seen) that 100 m and 20 m runs behave alike (C15).

**Inference, derived for our form** (`a = g/N`, own cell included): on nearly flat ground a cell keeps about `g/N` of what arrives, with the cell's blend of `g` and `g_sediment`. For 1000 km² and 100 m cells at `g = 1`, a 20 km path keeps about 0.2 % of the load, and half that at 50 m (C16). This sits badly with Yuan's resolution claim. A river also moves only by raising its bed above a neighbour before the next routing, so the result may depend on `dt`.

**The research agents differ.** One expects `g > 0` to be needed for plains with real slopes and for moving rivers, but not to merge them; on a fan it may keep them apart. Another notes that a large river needs less slope, so its profile could drop below small neighbours and capture them. Only a run can decide.

**Lateral erosion.** Langston & Tucker erode one neighbour on the outside of each D8 turn, or a random side on a straight reach. The curvature is set by the turn and divided by `dx`. Their slump variant removes material from the budget (C18). At 10 to 20 m cells they test bedrock valley widening, not merging (C19). Kwang et al. 2021 report (abstract only) that lateral erosion makes networks dendritic, but over 10 to 15 Myr.

**Avulsion.** [Martin & Edmonds 2022](https://doi.org/10.5194/esurf-10-555-2022) model one river at 500 m cells and 10 yr steps, with a rule for floodplain build-up (C20). They report that real megafans usually have one active channel, with one or several threads and occasional splits. A single river in their model is imposed, not emergent.

**MFD.** [Armitage 2019](https://doi.org/10.5194/esurf-7-67-2019) **shows** that node-to-node MFD cuts resolution dependence of valley spacing and sediment flux. It does not measure rivers on plains. **Inference:** MFD for drainage area on flats splits discharge and works against one large river. MFD for deposition alone would keep surfaces smooth. Landlab can keep single and multiple accumulations side by side.

**Model survey.** FastScape and Landlab build plains with a deposition term. goSPL fills depressions geometrically. CHILD has overbank deposition that decays with distance from the channel, and a meander module. Badlands (summary only) deposits only in closed depressions and offshore in the setup described. CAESAR-Lisflood has no receiver tree, and its manual gives up to 2 million cells. None of the documents read claims single rivers on the resulting flats.

### Measures and real values

Mean junction angles are about 15 to 25° on alluvial piedmonts and 35 to 45° on bedrock, and near 90° along some large valley floors ([Pelletier et al.](https://doi.org/10.5194/esurf-13-219-2025), C21). Their angle is each of the two junction angles θ1 and θ2 taken separately, not their sum, measured along valleys. The piedmonts slope 1 % to several percent, not 0.1 %. No published values were found for plains at 0.001, nor for rivers per transect, confluence spacing or sinuosity there. Parallel rivers are real on incised piedmonts, so "parallel" is not wrong by itself.

### Recommendation

1. In S39, find where the parallel rivers sit: current lakes, dried lake beds, delta ground or other former sea.
2. Use converging flats (S40) only if enough of them cross current lakes.
3. For dry plains, first try existing keys (`g` with `g_sediment`, and `dt`) and a throwaway roughness test. Build nothing larger until one of them moves the measures.
4. Do not use MFD in the solver, live water, or a literal avulsion model.

## 2. Lake and delta surfaces: keep a lowest line, or let flux set the slope

### What we have

A partly filled lake rises in proportion to the room under its water level, which is the depth where nothing rises unevenly. So the old valleys stay at reduced relief. Only a full lake loses them (C5). A delta is a cone around its mouth at one constant slope (C4). With `g = 0` no deposit can give a full basin a slope; once dry, stream power can still cut it and uneven uplift can tilt it (inference).

### Options

| Option | Surface it makes | One receiver | Ledger | Dependence | Cost at 4096² |
|---|---|---|---|---|---|
| Depth-proportional fill (ours) | scaled old relief; flat when full | yes | exact | none | small |
| goSPL fills | small pits: level fill. Large deep pits: depth-weighted, plus an inlet share, then diffused | yes | needs a rescale | reach about √(K·dt) | nonlinear solve; dearest |
| FastScape marine (sea only) | deposit shared out under a 1e-4 shelf, then diffused | tree unchanged; deposit by MFD | closes if edge flux counted | slope per metre | MFD pass plus iterative diffusion |
| Our cone | radial, 0.001 | yes | exact | none | current cost |
| Imposed trunk surface (research agent's proposal) | slopes along and across a trunk line to the spill | yes | exact if one remainder cell | one new shape rule | small |
| Slope set by flux (`g`, or a slope law) | flatter for larger rivers in our law | yes | closes | needs `G`; trapping scales with `dx` | as deposition |
| Path-filling parcels (research agent's proposal) | lobes that move within a step | yes at step end | closes with a remainder rule | parcel count must follow volume | along paths only |
| DeltaRCM | distributaries | no | not checked | steps of hours | not feasible |

**Geometric fills.** In goSPL, only pits that are both large and deep get an inlet share (default 0.10) and diffusion. Its docs **claim** that 0.3 to 0.6 gives visible progradation; no figures or tests were seen ([goSPL](https://gospl.readthedocs.io/en/stable/tech_guide/dep.html), C22). FastScape's 1e-4 surface only sets how much each marine cell receives; a marine diffusion then shapes the deposit (C23). Badlands has a "critical slope" to force deposition on alluvial plains (example 0.001).

**Real slopes: the evidence is mixed.** At a fixed grain size, bankfull slope falls with discharge, about as Q^-0.34 (gravel beds) to Q^-0.39 (sand) (C24). But on the Selenga delta, where grains fine from gravel to fine sand downstream, slope rises with discharge, about as Q^+0.31 ([Dong et al. 2019](https://doi.org/10.1029/2017WR021985), C24). For a diffusive alluvial plain the slope is proportional to the ratio of sediment to water flux ([Whipple notes](https://ocw.mit.edu/courses/12-163-surface-processes-and-landscape-evolution-fall-2004/46e6a8d487656adfc312c6e9eed623cd_5_alluvial_river_profiles.pdf), C25). **Inference:** under uniform erosion and rain that ratio does not change with river size. So one constant topset slope is wrong for some loads, but "larger river, flatter delta" is not general.

**A slope from our own law (inference).** Setting `U = 0` and `dh/dt = 0` in Yuan's equation gives `S*^n = G·Qs / (K·A^(m+1))`, with rain at its mean. `Qs` [m³/yr] is the net upstream erosion. With `Qs = Ū·A` this is `S*^n = G·Ū / (K·A^m)` (C26). For `G = 1`, `Ū = 0.5` mm/yr and `A = 1000 km²` it gives about 0.0016 with bedrock's `K`, and 0.0008 with sediment's, which a sediment plain erodes at. At the default `g = 0` the slope is zero, so a shape rule would need its own `G`. Braun's preprint puts `G` at about 1 to 2.

**Which shapes gather rivers (all inference).** A cone spreads them radially. A flat gives straight paths set by flood order. A surface that depends only on distance to the spill gives spokes. Diffusion smooths toward a fan or ramp and makes no valley. A fill that keeps relief keeps the old valleys. A trunk surface `z_spill + S_long·s + S_cross·d` (s along a trunk, d away from it) would gather rivers on the trunk. It must slope to the spill without making new pits, and it changes the rule that a lake never rises above its water level.

**Avulsion times.** On the Huanghe, a river with an unusually high sediment load, channels switched every 607 ± 121 yr at the fan node and every 7 ± 2 yr near the delta front ([Ganti et al. 2014](https://doi.org/10.1002/2014GL061918), C27). [Jerolmack & Paola 2007](https://sseh.uchicago.edu/doc/Jerolmack_and_Paola_1996.pdf) use one steepest path at 105 m cells and 17 h steps, and switch when the channel stands one depth above the floodplain (C28). Such intervals are shorter than our step. **Inference:** we cannot follow distributaries step by step. Averaged over a step, a fan surface is the honest result.

### Recommendation

Do not change the fills before S39 and the `g` runs. If a new surface is needed, prefer in this order: (1) a topset slope set from each mouth's load by our own law (the smallest change, but still a cone, and not confirmed by real slopes); (2) a full-lake and delta surface that keeps a lowest line along the largest river (untested proposal); (3) path-filling parcels. Leave goSPL's diffusion out: its rescale does not fit our ledger.

## 3. Hillslopes: calibrate channels and hard rock before adding laws

### What we have

Median slope is 0.397 against 0.184 to 0.332 on real land at 100 m, and the 95th percentile 1.44 against 0.48 to 0.69 (C30). Channel steepness `ksn` is 72.7 against 32 to 45 at 100 m, and 77.0 against 30 to 48 at 200 m (C31).

**Why (inference, C32).** The hillslope-channel length `sqrt(D/K)` is 32 m, below every cell size we study. So every cell behaves as a channel. At 100 m, under stream power alone, a cell draining only itself wants a steady slope `U/(K·dx)` of 1.0 on soft bedrock, 5 on hard rock and 0.5 on sediment. Both rock values exceed their landslide limits (0.8 and 1.5). Runs are not steady at 1 Myr, so this is a guide.

### Options

| Option | Effect on slopes | One receiver | Ledger | Dependence | Cost at 4096² |
|---|---|---|---|---|---|
| Raise `K` or lower `U/K` | lowers all stream-power slopes by about one factor | yes | unchanged | none new | none |
| Softer hard rock, lower hard limit | cuts the 95th percentile | yes | unchanged | slides depend on `dx` | more failing cells |
| Larger linear `D` | rounds every cell, also valleys and plains | yes | exact | effective value per `dx` | 1 substep at 100 m up to 2.5 m²/yr (C34) |
| Channel-head area threshold | alone: **steeper** | yes | unchanged | helps `dx` if in m² | negligible |
| Erosion threshold | alone: steeper | yes; closed form at n = 1 | unchanged | none new in `dt` | small |
| Nonlinear creep | acts only near `Sc` | yes | exact if explicit face fluxes | scale dependent; substeps as `dx⁻²` | substeps grow with `D` and the cap (C37) |
| Tzathas hillslope term | more erosion at small areas | yes | exported like river erosion | uses `A` | negligible |
| HyLands stochastic slides | not tested at our steps | runout by MFD | conserves if no fines removed | 20 m, 5 yr used | not estimated |

**Nonlinear creep.** The flux is `q = D·∇z / (1 − (|∇z|/Sc)²)`. The often quoted pair, `D = 0.0032` m²/yr and `Sc = 1.25`, is from one range, the Oregon Coast Range (C35). Other work uses other values (TTLEM: `D` 0.01 to 0.036, `Sc` 0.8 to 1.2). [Ganti et al. 2012](https://efi.eng.uci.edu/papers/efg_124.pdf) **show** that the flux computed from averaged slopes is too low, about a quarter low at 30 m in one steep basin (C36). No value for 100 m cells was found. **Inference:** at our `D`, stability is not the problem. With `S/Sc` capped at 0.95 and `D = 0.01`, one explicit substep is stable at 100 m and 1000 yr. With a larger effective `D` the count grows: about 9 substeps at 0.1 and 81 at 1 m²/yr by our own stability rule (C37). At 25 m cells with `D = 1` and that cap it would pass the limit of 1000 substeps and be refused. An implicit solver (Perron 2011, not read) cannot start from slopes above `Sc` and is not needed here.

**Thresholds.** Below a channel head, uplift must be removed by creep and slides. Over one 100 m cell with one downhill side, the steady creep slope would be `U·dx/D = 10` at our `D`, so slides would cap it (C33). Reaching 0.3 needs `D` of about 0.33 m²/yr. Field channel heads (Tennessee Valley: `A = 1790·tanθ^-1.84` m²) are under 2 cells at slope 0.3 and about 12 cells at 0.1, the low edge of the data ([Montgomery & Foufoula-Georgiou 1993](https://efi.eng.uci.edu/papers/efg_058.pdf), C38). TTLEM used 5 × 10⁴ m², 5 cells at 100 m ([Campforts et al. 2017](https://doi.org/10.5194/esurf-5-47-2017), C39). Both threshold forms solve implicitly on the tree. A smooth form avoids cells flipping between steps. Tzathas's term goes the other way: it adds erosion at small areas, and lowers a head-cell slope by about a quarter with their values (inference).

**Creep size.** Measured `D` is 0.001 to 0.1 m²/yr (C40). `sqrt(D/K) = dx` at 100 m needs 0.1, and three cells needs about 0.9. Such values stand in for unresolved gullies and slides and should be documented as effective.

**Landslide limits.** Our limits are 0.6, 0.8 and 1.5, against a real 95th percentile of 0.48 to 0.69, so hard rock is the clear outlier. Lowering limits cuts the tail and does little to the median (inference). Our debris runout keeps the share `1 − (S/Ls)²` per cell, which matches HyLands for a deposit width of one cell (C55). Graphics methods use a 30° clamp (0.57), chosen by convention.

**What reproduces real slopes?** No source was found that shows any law or combination matching measured slope distributions at 50 to 200 m (C41). Calibration against our own comparison is the only test. With fixed parameters, cell-size dependence will remain, since `U/(K·dx)` halves when `dx` doubles (inference).

### Recommendation

Try in this order, measuring median and 95th percentile at 100 and 200 m after each: (1) `K` (or `U/K`) until `ksn` fits; (2) `hard_k_factor` and the hard-rock limit; (3) linear `D` from 0.1 to 1; (4) only with strong creep, an area threshold of 0.05 to 0.1 km²; (5) nonlinear creep only if strong linear creep spoils valleys and plains. Watch mean height and relief in step (1): they are inside the real range now, and a larger `K` lowers them (inference).

## 4. Meanders: the line is simple, the coupling is new work

### The migration law

The cheapest working form is the one in [meanderpy](https://github.com/zsylvester/meanderpy) and [Paris et al. 2023](https://hal.science/hal-04227965), after Howard & Knutson (C42):

- local rate `R0 = k_l·W·C`, with `C` the curvature [1/m], `W` the width [m], `k_l` a rate [m/yr];
- applied rate `R1 = Ω·R0 + Γ·ΣR0(s−ξ)G(ξ) / ΣG(ξ)`, with `G = exp(−αξ)`, `α = 2·Cf/h`, `Ω = −1`, `Γ = 2.5`, `Cf` about 0.011, `h` the depth [m];
- times `μ^(−2/3)`, with `μ` the sinuosity; points move along the normal.

The linear `R0` is a later simplification: meanderpy says Howard & Knutson's own relation was nonlinear. Two printed texts disagree with the form above. Limaye & Lamb write "Γ and Ω are set to 1 and −2.5", which gives no meander instability. Paris's eq. 4 puts the sinuosity factor on the upstream term only, while their code applies it to the whole rate (C43). Use the code's form.

**Linear theory (inference, checked against the published Ikeda-Parker-Sawai relation).** For a small sine of wavenumber `k`: growth `σ = k_l·W·k²·[Ω + Γα²/(α² + k²)]`, downstream speed `c = k_l·W·Γ·α·k²/(α² + k²)`. The fastest bend has `k = 0.762α` (wavelength 4.12·h/Cf), the neutral one `k = 1.225α` (C44). The example below is `W = 200 m`, `h = 6 m`, `Cf = 0.011`, `k_l = 60 m/yr`: fastest wavelength 2248 m, e-folding time 18 yr. Other friction-law choices in the literature give other wavelengths in `h/Cf`.

With trapezoid weights and point spacing `Δs = W/4`, the discrete line matches `σ` within 0.3 % and `c` within 0.9 % in the example, before time-stepping error. Meanderpy's rectangle weights are off by 13 % in growth (C45). The errors grow for wider, shallower rivers: with trapezoid weights, `c` is off by 7.6 % at `W/h = 100`. In linear theory a finite reach with a fixed inlet keeps no meanders: bends travel out and a straight reach spreads from the inlet. A continuing disturbance at the inlet is needed ([Weiss & Higdon 2022](https://doi.org/10.1017/jfm.2022.131), C46).

### Time scale

A 1000 yr step is about 50 e-folding times of the fastest bend in the example. With a 3-point curvature, explicit substeps are limited to about `Δs²/(2·k_l·W)`: 0.10 yr at `Δs` = 50 m and 0.026 yr at 25 m, so about 10,000 or 38,000 substeps a step (C47). Meanderpy's wider stencil allows substeps about four times longer, but cannot see point-to-point zigzags. [Li & Limaye 2024](https://doi.org/10.1029/2023JF007413) find paths consistent if migration per feedback step is at most 10 % of the width (abstract, C48). Paris use about 0.3 yr.

**The two cost estimates are far apart (C49).** One research agent: 8,000 points, 10⁴ substeps, an O(N) filter and an assumed 20 ns per point, giving 20 to 30 minutes per Myr. Another scales Paris's measured timings (about 4,000 points, 3,300 substeps) to 11 to 14 h per Myr. The totals differ by about 30 times, and the cost per point update by 150 to 190 times. At the first estimate's 8,000 points, Paris's timings give about a day per Myr. Their code also sums up to 1,500 upstream points per point, so the neighbour search alone is unlikely to explain the gap. Neither estimate was measured for us. The first also needs the wider stencil for its substep count at 25 m spacing; with the 3-point one it is about four times dearer (writer's arithmetic).

### Options

| Option | One receiver | Ledger | Dependence | Cost |
|---|---|---|---|---|
| Howard & Knutson line, substepped, written back | yes if rasterised (own design) | none published | line independent of grid | with river length (C49) |
| Fuller flow models (SINOUS; Schwenk's Ikeda-type form) | as above | none | Schwenk Δt 0.2 yr | higher |
| Stored channel polygons (Limaye & Lamb) | not addressed | not tracked | grid independent | grows with history |
| Channel belt (Turowski 2025) | D8 river kept | must be designed | none from the line | O(river cells) |
| Grid lateral erosion (Langston & Tucker) | yes | slump variant loses volume | explicit in `dx` | O(N) |
| CHILD moving mesh | mesh routing | not checked | node spacing about `W` | needs remeshing; not for our grid |
| Procedural networks (Génevaux, Peytavie) | static graph | carving unaccounted | looks only | small |

**Channel belt.** [Turowski et al. 2025](https://doi.org/10.5194/esurf-13-97-2025) give the belt width over time from a lateral transport capacity, bank height, flow depth and channel width, with a fitted constant, and compare with flume and age data (C51). It is not a routing method, and no model was found that couples it to a D8 solver. A form they quote from Camporeale et al. puts the belt at `a·h/(2Cf)` with `a` = 40 to 50. At `h = 3 m` that is about 5 to 7 km for `Cf = 0.011`, or 1.2 to 1.5 km for `Cf = 0.05`. Both are many cells wide.

**Line and grid.** No source was found that keeps a moving line consistent with a one-receiver raster tree, or closes a sediment budget over cut bank, point bar and oxbow (C50). Paris's line never enters the routing. A grid with cells of one channel width records only fragments of bank history; 0.4 widths is closer but still differs from vector tracking where bank strength varies ([Limaye & Lamb](https://doi.org/10.1002/2013JF002854), C53). So history should live with the line.

**A design to test (research agents' inference, none from a source):**

- Rasterise the line as a connected chain. Force each chain cell's receiver to the next, with the bed falling along the line. Fix these before the flood routes the rest. Tributaries then join where they meet the chain.
- Guard against diagonal crossings, receiver cycles and necks closer than a cell (treat as a cut-off).
- Take stream-power slope over line distance, or sinuosity lowers no slope.
- Book swept bank volume minus point-bar volume into the river's flux. Keep each oxbow's void as a store to fill. Count the cutting and filling needed to put a moved line onto a plain.
- Cut-off: two non-neighbouring points within about one to two widths. Paris slow migration near channel ends, which can keep junctions stable.

### Width and real values

The plan assumes a 100 m wide river with bends 10 to 15 cells long. A research agent guesses, **from memory**, that rivers on a 51.2 km map are tens of metres to about 100 m wide (C52). Bends would then be about 3 to 11 cells, and loops mostly a drawn overlay.

For validation (C54): wavelength about 7 to 15 widths ([Leopold & Wolman 1957](https://pubs.usgs.gov/pp/0282b/report.pdf); their summary says 7 to 12); bend radius 2 to 3 widths (abstracts only); migration about `0.057·B^0.75` m/yr for vegetated rivers of width `B` m ([Greenberg & Ganti 2024](https://par.nsf.gov/servlets/purl/10503961)). Their unvegetated fit is `0.20·B^0.71` in the text and `0.196·B^0.808` in the figure (5 against 8 m/yr at 100 m). Both fits are weak (R² about 0.4 to 0.5). `k_l` is not itself a migration rate, so it must be calibrated on a developed line.

### Recommendation

Build the Howard & Knutson line from the equations, with an O(N) recursive filter and a spatial hash for cut-offs. Before choosing substeps or a belt, compute expected widths and time the line. If bends would be a few cells long, a belt in the grid with the line drawn as an overlay is the likely form. Do not count on grid lateral erosion for visible meanders: it was built for valley widening, its authors say it is not meant only for fully meandering channels, and its curvature is a D8 turn divided by `dx`. That it would make no loops is our inference.

## What this means for S39 to S49

Decided by the user, 2026-12-10: proposals 1 to 8 are accepted and written into `IMPLEMENTATION.md` (of proposal 2, the measures; the candidate regions stay here for S39's start). Proposals 9 to 13 wait for S44. S43, S44's review, S47 to S49 stay as drafted, except where proposal 9 adds to S44. At S44 (2026-12-11) M4c was put on hold, so 9 to 13 wait for its start; its steps S45 to S49 are now the drafts C1 to C5 (S45 and later are M4d's), and 9 to 13 below use those names.

1. **S39: split the ground that was lake or sea.** Report river cells and flat area for: current lakes; dried lake beds (including sea once cut off); former sea with sediment (delta); former sea without; the rest. A cell takes the first class that fits. Delta sediment later eroded away will read as "without". Why: the draft marks lake and sea together, and S40 and S41 act on different classes (C2, C5, C8).
2. **S39: add three measures.** The largest river's share of drainage area on each transect; distance between confluences; junction angles over several cells, each of θ1 and θ2 separately (C21). No real values for plains at slope 0.001 were found, so our own real-land measurement is the target. Candidate regions: the Taquari megafan, the plain downstream of such a fan, and the US High Plains as a case of real parallel rivers. Elevation data and licences are still to be chosen.
3. **S40: build only if S39 shows the problem on current lakes.** Converging flats act on exact flats: the filled surface of current lakes, not dried beds with pits of millimetres to decimetres (C5, C8). Reaching dried beds needs a new meaning of "flat", with no source. If S40 is skipped, S41's start decides from S39 alone. If built, the cost is about 3 to 7 s a call at 4096², against 2.67 s for routing now (C9, C6).
4. **S41: start with two experiments.** (a) `g` and `g_sediment` both 0 and both 1, at `dt` 100, 500, 1000 and 5000 yr, at two cell sizes. (b) A throwaway run with volume-neutral roughness on fresh deposit, with roughness slopes from about 1 to 10 times the 0.001 topset. Why: merging by deposition is not shown (C14), trapping falls with finer cells (C16), and roughness tests the one published explanation read (C12). Cost of (a) at 1024²: 58 s against 34.5 s per 100 steps (C17).
5. **S41, option 2 (lakes and deltas fill from inlets): add requirements.** The surface must drain to the spill without new pits, and must either keep a lowest line or take its slope from our law. The second needs its own `G` (C26). Real slopes do not settle the choice (C24).
6. **S41, option 3 (spreading and avulsion): narrow it.** Spreading feeds deposition only, and no literal avulsion rule is built. This changes the approved M4b default, which allows spreading to feed drainage area too. Why: split discharge works against one large river (inference), real switching can be faster than our step (C27), and the published floodplain rules do not conserve volume (C28).
7. **S42: reorder and widen the options.** `K` or `U/K` against `ksn`; then `hard_k_factor` and the hard limit; then larger linear `D`; then a channel head; nonlinear creep last. The draft lacks the first three except lower limits. Set targets for median and 95th percentile separately, and guard mean height and relief (C30 to C34). A channel head comes only with stronger creep, and its test must show that the median slope does not rise.
8. **S42: if nonlinear creep is built, cap `S/Sc` and keep explicit substeps.** The cap sits inside the flux, because river erosion runs first and can leave slopes above `Sc`. Landslides stay as they are, after creep (writer's inference). Choose the cap with `D` and `dx`: at 0.95, `D` = 1 needs about 81 substeps at 100 m and is refused at 25 m (C37).
9. **M4c's start: compute river widths before detailing M4c.** Use a sourced width law (not yet researched) and give the expected bend length in grid cells (C52).
10. **M4c, after proposal 9: centreline or channel belt.** If bends are only a few cells long, build a belt in the grid and draw the line as an overlay. Also make the belt the fallback instead of grid lateral erosion, which `IMPLEMENTATION.md` (M4c, "Why a centreline") names now: that depends on `dx`, can lose volume and was not built for meanders (C18, C19). `PLAN.md` states no fallback; add a decision-log entry. No coupling of a belt to D8 was found, so it is untested too (C50, C51).
11. **C1: set the design defaults.** `Ω = −1`, `Γ = 2.5`, trapezoid weights (C42, C45); a continuing disturbance at the inlet (C46); time the line before choosing substeps (C49); calibrate `k_l` so that a developed line matches the vegetated migration fit (C54).
12. **C1: fix the growth test's numbers.** Periodic line, `W` = 200 m, `h` = 6 m, `Cf` = 0.011, `k_l` = 60 m/yr, 3-point curvature, forward Euler, 45 points per wavelength (`Δs` about 50 m), `dt` = 0.01 yr. A 1 m sine at 2248 m must give `σ` within 1 % and `c` within 1.5 % (computed errors 0.4 % and 0.9 %). A sine at 1000 m must decay. Near the neutral 1399 m the discrete line still grows slightly. At `dt` = 0.1 yr the errors are over 1 % (C44, C45). "Independent of point spacing" needs a stated tolerance too.
13. **C2: allow two steps.** The receiver chain and the sediment budget are original work, as no source for them was found. Save oxbows with the line, since the grid cannot hold their history (C50, C53).

## Claims later steps rely on

"Checked" means: **yes**, a second, separate AI agent verified it in the source, code or arithmetic; **partly**, with the unverified part named; **second-hand**, only through another work; **no**, with the reason. Rows state the claim as it stands after checking.

| # | Claim | Source and place | Checked |
|---|---|---|---|
| C1 | No source read shows a method merging parallel rivers on a plain in a grid model | Search over the sources below | partly: agrees with the research notes; the search was limited |
| C2 | Starting lakes 152.5 km² and 882.7 km² of former sea land at 1 Myr (512²); at 256² deltas keep about 130 × 10⁹ m³ and lakes about 5.4 × 10⁹ m³. These do not show where the plains are: uplift raises former sea floor, and later lakes are not counted | `docs/models/flow-routing.md`, "Lakes are always full"; `docs/studies/time-step.md`, table `g = 0`; `src/sim/uplift.hpp`; `src/sim/deltas.hpp` | yes |
| C3 | ε = 1e-6 m; D8 on ε flats favours straight steps; on a cone D8 gathers flow to the 8 grid directions | `src/sim/flow.hpp`; `docs/models/flow-routing.md`, "D8 grid bias" | yes |
| C4 | Defaults `g = g_sediment = 0`; delta surface `sea + S·(R − d)`, topset 0.001, foreset 0.05 | `configs/default.toml`; `src/sim/deltas.hpp`, SHAPE | yes |
| C5 | A partial lake fill is in proportion to the room, per group. Current lakes are bit-exact flat on the filled surface. Dried beds are uneven: creep and uplift leave pits of mm to dm | `src/sim/lakes.hpp`, FILLING; `src/sim/depressions.hpp`; `STATUS.md`, Known limits | yes |
| C6 | Routing takes 2.67 s at 4096² (measured), beside a 2.47 s fill | `docs/models/flow-routing.md`, "Cost" | yes |
| C7 | In the erosion solve lake cells neither erode nor take the `g` deposit, but they keep river sediment (capture and filling). A filled bed is dry ground afterwards, and `g` acts on it | `src/sim/erosion.hpp`, ONE PASS; `src/sim/lakes.hpp` | yes |
| C8 | Gradient away from higher plus toward lower terrain gives convergent flow that drains; shown on small toy grids | Barnes, Lehman & Mulla 2014 (flats), sect. 2.1, Figs. 1-3 | yes |
| C9 | Same method: integer mask for directions only, works with D8, O(N); 29 s for 10891×13914 cells with 18 % flats on one 2.8 GHz core; needs lower terrain next to the flat. Scaled to 4096²: 3 s at that flat share, about 7 s if mostly flat | Same, sect. 3 and timings, Fig. 4 | yes |
| C10 | Filling variant gives a star pattern at the spill, with branches from 8-connectivity; one 5000 yr step on a synthetic depression | Cordonnier et al. 2019, sect. 2.3.2 and 3.2 (p. 555) | yes |
| C11 | Random lower 4-neighbour weighted by drop, stored draw; straight lines reduce merging of small streams; one figure, mountain slopes, with carving | Tzathas et al. 2024, sect. 4.3 (p. 6), sect. 7.2, Fig. 8 | yes |
| C12 | Major parallel valleys at roughness-to-tilt ratio 1, none at 10 and 100; lower ratios not run; detachment-limited with uplift | Pelletier et al. 2025, sect. 2.3.3, 3.2.3, Figs. 12, 13 | yes |
| C13 | One steepest-descent receiver; 1 km cells, 1000 yr, `G = 1`; foreland slope about 0.0032; fans coalesce; channels migrate | Yuan et al. 2019, Eqs. 11, 13; Table 1; pp. 1357-1359 | yes (movie not viewed) |
| C14 | Several rivers still cross the foreland at 10 Myr; every foreland run has `G = 1` | Same, Fig. 4b (by eye) | yes |
| C15 | Claimed: 100 m and 20 m runs (smaller domain) keep valley spacing and migration frequency | Same, p. 1360 | partly: the claim is as printed; supplement Fig. S1 not seen |
| C16 | On flat ground a cell keeps about `g/N` of arriving flux; 0.2 % over 20 km straight at 1000 km², 100 m, `g = 1` (0.1 % at 50 m) | Derived from `src/sim/erosion.hpp` (`a = g/N`) | yes |
| C17 | `g = 1` takes 58 s against 34.5 s per 100 steps at 1024². The older 4096² figure of 0.8 against 9.5 s is the erosion stage only, not a whole step | `docs/studies/time-step.md`, "Cost"; `docs/studies/s29-measurements.md` | yes |
| C18 | `1/r_c` = 0.23, 0.67, 1.37 over `dx`; a random side on straight reaches; slump variant removes volume; pending volume stored per node | Langston & Tucker 2018, Eq. 13b, p. 7; supplement | yes |
| C19 | Main runs 10 m cells, 600 m domain, 100-200 kyr (also 15 and 20 m); valley widening and channel mobility; lateral erosion falls with cell size; nothing on merging | Same, setup and supplement sect. 3.3 | yes |
| C20 | RiverWalk: one path per step; 500 m, 10 yr; overbank build-up by rule. Real megafans usually have one active channel | Martin & Edmonds 2022, methods, Table 1 | yes |
| C21 | Junction angles 15-25° on piedmonts (slopes 1 % to several %), 35-45° on bedrock; θ1 and θ2 separately. No plain values at 0.001 found | Pelletier et al. 2025, sect. 3.1 | yes |
| C22 | goSPL: large and deep pits get depth weighting plus inlet share (0.10), diffusion and rescale; small or shallow pits get a level fill; 0.3-0.6 claimed to prograde. The page is not consistent with itself | goSPL tech guide, "Partial-fill geometry" (v2026.7.14) | yes |
| C23 | FastScape marine: a 1e-4 shelf sets how much each cell receives by MFD; a marine diffusion then shapes the deposit | `Marine.f90`, lines 58-120 | yes |
| C24 | At fixed grain size `S ∝ Q^-0.344` (gravel) and `Q^-0.394` (sand); Selenga delta against real discharge `S ∝ Q^+0.309` | Dong et al. 2019, Table 2, Eq. 11c, Fig. 6c, sect. 5.1 | second-hand for the two global relations; yes for Selenga |
| C25 | Slope `S = [R/(8·c_w·√Cf)]·Qs/Q`, derived for bedload with a width closure | Whipple, MIT 12.163 notes ch. V, pp. 8-10 | second-hand: lecture notes, primary not read |
| C26 | `S*^n = G·Qs/(K·p^(m+1)·A^(m+1))`; `G` about 1-2 | Derived from Yuan Eq. 11; Braun 2021 preprint citing Guerit et al. 2019 | partly: derivation and examples yes; the `G` range is second-hand |
| C27 | Huanghe avulsions every 607 ± 121 yr (slope break) and 7 ± 2 yr (backwater) | Ganti et al. 2014, sect. 4 | yes |
| C28 | One steepest path; avulsion at one channel depth above the floodplain; 105 m, 17 h; floodplain sediment not conserved | Jerolmack & Paola 2007, text and Table 1 | yes |
| C29 | If one 100 m wide, 20 km path took all the load of 1000 km² eroding 0.5 mm/yr, a 5 m channel would switch up to 50 times per 1000 yr. An upper bound; it does not show that switching is frequent | Arithmetic | yes |
| C30 | Median 0.397 against 0.184-0.332; 95th 1.442 against 0.480-0.689 at 100 m | `docs/studies/time-step.md`, "Against real land again" | yes |
| C31 | `ksn` 72.7 against 32.4-45.0 (100 m) and 77.0 against 29.7-48.1 (200 m) | Same | yes |
| C32 | `K` 1e-5, `D` 0.01, `U` 1 mm/yr, hard factor 0.2, limits 0.6/0.8/1.5; so `√(D/K)` = 32 m and one-cell stream-power slopes 1.0, 5, 0.5 at 100 m | `configs/default.toml`; arithmetic | yes |
| C33 | Without stream power, steady creep slope over one downhill face is `U·L/D`: 10 over 100 m at `D` = 0.01 (5 or 2.5 with two or four faces); slides would cap it | Derivation | yes |
| C34 | Substeps = ceil(4·D·dt/dx²): one at 100 m, 1000 yr up to `D` = 2.5, where a checkerboard no longer decays | `src/sim/diffusion.hpp`, SUBSTEPS | yes |
| C35 | Nonlinear flux law; `D` = 0.0032, `Sc` = 1.25 for the Oregon Coast Range | TTLEM Eq. 5; Roering 1999 Table 1 as cited by Ganti 2012 | second-hand: Roering 1999 not obtained |
| C36 | Averaged slopes underestimate nonlinear flux: about 74 % retrieved at 30 m in one basin | Ganti et al. 2012, Eq. 10, Fig. 5 | yes |
| C37 | `D_eff = D(1+x²)/(1−x²)²`, `x = S/Sc`. At 100 m, 1000 yr, `x` = 0.95: 1, 9, 81 substeps at `D` = 0.01, 0.1, 1 by our rule (`r ≤ 1/4`); 1281 or more at 25 m, `D` = 1, over the limit of 1000 | Derivation; `src/sim/diffusion.hpp` | yes |
| C38 | `A_cr = 1790·tanθ^-1.84` m² (Tennessee Valley, r² 0.68) | Montgomery & Foufoula-Georgiou 1993, Eq. 9 | yes |
| C39 | TTLEM applies stream power only above 5 × 10⁴ m², at 100 and 500 m | Campforts et al. 2017, Eq. 6, Table 1 | yes |
| C40 | `D` 0.001-0.1 m²/yr under natural land use | Same, pp. 48-49, citing five studies | second-hand |
| C41 | No source found shows any law reproducing real slope distributions at 50-200 m | Search | partly: agrees with the research notes; the search was limited |
| C42 | `R0 = k_l·W·C`, `Ω` = −1, `Γ` = 2.5, `α = 2Cf/h`, `μ^(-2/3)`; the linear `R0` is meanderpy's simplification | meanderpy `compute_migration_rate` and README; Paris 2023 Eqs. 2-4, Table 1 | second-hand: the 1981 and 1984 originals not obtained |
| C43 | Limaye & Lamb's wording swaps the weights; Paris Eq. 4 and code place the sinuosity factor differently | Limaye & Lamb p. 3; Paris code `meanders-channel.cpp` | yes |
| C44 | `σ`, `c`, fastest and neutral wavelength; equals Ikeda-Parker-Sawai with `α_IPS = Γ − 1` at `Ω` = −1 | Derivation; Weiss & Higdon 2022, Eqs. 4.2-4.7 | yes |
| C45 | At `Δs` = W/4, `W/h` = 33: trapezoid errors 0.3 % (growth), 0.9 % (speed); rectangle 13 % and 9 %. Larger at larger `W/h` | Script (not committed), run twice | yes |
| C46 | Linear theory, finite reach: a continuing inlet disturbance is needed to keep meanders | Weiss & Higdon 2022, abstract, sect. 4.2, Fig. 12 | yes |
| C47 | Explicit limit about `Δs²/(2·k_l·W)` with 3-point curvature; at `Δs` = 50 m trapezoid weights decay at 0.98× and blow up at 1.05× | Derivation and test runs | yes |
| C48 | Paths consistent if migration per feedback step is at most 10 % of width | Li & Limaye 2024, JGR ES, doi 10.1029/2023JF007413 | partly: publisher's abstract only |
| C49 | Meander cost estimates of 20-30 min and 11-14 h per Myr under different assumptions; Paris's timings at 8,000 points give about a day | Arithmetic; Paris Table 2 | partly: arithmetic yes; neither is a measurement of our code |
| C50 | No source found couples a moving line to a one-receiver raster tree or closes its budget | Search | partly: agrees with the research notes; the search was limited |
| C51 | Belt width over time from lateral capacity, bank height, depth, channel width and a fitted constant; `a·h/(2Cf)`, `a` 40-50 | Turowski et al. 2025, Eqs. 1-4, 43, sect. 2.3, 3 | partly: the Camporeale form is second-hand |
| C52 | Rivers on our map are about tens of metres to 100 m wide | Research agent's estimate | no: from memory. S46e has since researched a width law (`docs/research/s46e-river-width.md`): 66 m for the default map's largest river, 12 m at 3 m³/s |
| C53 | Grid cells of one width record fragments of bank history; 0.4 W is closer but differs where bank strength varies | Limaye & Lamb 2013, Fig. 5 and para. 38-40 | yes |
| C54 | Wavelength 7-15 W (summary 7-12); radius 2-3 W; migration fits | Leopold & Wolman 1957, Fig. 45; 1960; Greenberg & Ganti 2024, sect. 4.1 | partly: radius from abstracts; the unvegetated fit differs between text and figure |
| C55 | Our runout keeps `1 − (S/Ls)²`; HyLands Eq. 12 is `L = dx/(1 − (S/Sc)²)` | `src/sim/landslides.hpp`, RUNOUT; Campforts et al. 2020, p. 3869 | partly: HyLands does not state the deposit width; one cell is our reading |
| C56 | Barnes' flats reference code states no licence; current RichDEM is GPL-3.0. S40 implements from the paper | `r-barnes/Barnes2013-FlatSurfaces`, `r-barnes/richdem` | yes |
| C57 | meanderpy is Apache-2.0; Paris et al.'s code is MIT | Their LICENSE files (Paris at commit f5a8ef3) | yes |
| C58 | fastscapelib-fortran and goSPL are GPL-3.0: ideas only | Their LICENSE files | yes |
| C59 | CHILD: repository says MIT, CSDMS lists GPL v2 | `childmodel/child` LICENSE; CSDMS model page | yes |
| C60 | Tzathas et al.'s code has an Inria licence for non-commercial research and evaluation only: do not copy | `gitlab.inria.fr/landscapes/analytical-terrains`, `LICENSE.md` | yes |

## Sources

Licences are for code. "Ideas only" means never copy. "Read how far" is the research; the claims table says what was checked.

| Source | Link | Code licence | Read how far |
|---|---|---|---|
| Yuan, Braun, Guerit, Rouby, Cordonnier 2019, JGR ES 124:1346 | https://doi.org/10.1029/2018JF004867 | none here | text and figures; no supplement |
| Barnes, Lehman, Mulla 2014, flat surfaces, Comput. Geosci. 62:128 | https://arxiv.org/abs/1511.04433 ; https://doi.org/10.1016/j.cageo.2013.01.009 | reference code: none stated | read |
| Cordonnier, Bovy, Braun 2019, ESurf 7:549 | https://doi.org/10.5194/esurf-7-549-2019 | not checked | read |
| Pelletier et al. 2025, ESurf 13:219 | https://doi.org/10.5194/esurf-13-219-2025 | none | read |
| Langston & Tucker 2018, ESurf 6:1 | https://doi.org/10.5194/esurf-6-1-2018 | Landlab MIT | read with supplement |
| Martin & Edmonds 2022, ESurf 10:555 | https://doi.org/10.5194/esurf-10-555-2022 | not checked | read |
| Armitage 2019, ESurf 7:67 | https://doi.org/10.5194/esurf-7-67-2019 | not checked | read |
| Kwang, Langston, Parker 2021, PNAS 118 | https://doi.org/10.1073/pnas.2015770118 | not checked | abstract only |
| FastScape (fastscapelib-fortran) docs and code | https://fastscape.org/fastscapelib-fortran/ ; https://github.com/fastscape-lem/fastscapelib-fortran/blob/master/src/Marine.f90 | GPL-3.0, ideas only | parts read |
| goSPL documentation | https://gospl.readthedocs.io/en/stable/tech_guide/dep.html | GPL-3.0, ideas only | doc pages |
| Landlab source and docs | https://landlab.readthedocs.io/ | MIT | components read |
| CHILD help and users guide | https://csdms.colorado.edu/wiki/Model_help:CHILD | MIT or GPL v2 (C59) | parts read |
| Badlands | https://badlands.readthedocs.io/en/latest/xml.html | README LGPL-3; a snippet says GPL | XML page; paper not read |
| CAESAR-Lisflood (CLiDE manual OR/14/011) | https://nora.nerc.ac.uk/id/eprint/519558/1/OR14011.pdf | not checked | manual parts |
| RichDEM | https://github.com/r-barnes/richdem | GPL-3.0, ideas only | licence only |
| Dong et al. 2019, WRR 55 | https://doi.org/10.1029/2017WR021985 | none | read |
| Whipple, MIT 12.163 notes ch. V | https://ocw.mit.edu/courses/12-163-surface-processes-and-landscape-evolution-fall-2004/ | none | read |
| Braun 2021, ESurf discussion (preprint) | https://doi.org/10.5194/esurf-2021-76 | none | read |
| Ganti et al. 2014, GRL | https://doi.org/10.1002/2014GL061918 | none | read |
| Jerolmack & Paola 2007, Geomorphology 91:259 | https://doi.org/10.1016/j.geomorph.2007.04.022 | no code seen | read |
| Liang, Voller, Paola 2015 (DeltaRCM), ESurf 3:67 | https://doi.org/10.5194/esurf-3-67-2015 | pyDeltaRCM MIT | read |
| Campforts et al. 2017 (TTLEM), ESurf 5:47 | https://doi.org/10.5194/esurf-5-47-2017 | not checked | read |
| Campforts et al. 2020 (HyLands), GMD 13:3863 | https://doi.org/10.5194/gmd-13-3863-2020 | not checked | parts read |
| Ganti, Passalacqua, Foufoula-Georgiou 2012, JGR 117 | https://doi.org/10.1029/2011JF002181 | none | read |
| Roering, Kirchner, Dietrich 1999, WRR 35:853 | https://doi.org/10.1029/1998WR900090 | none | not obtained |
| Montgomery & Foufoula-Georgiou 1993, WRR 29:3925 | https://efi.eng.uci.edu/papers/efg_058.pdf | none | read |
| Theodoratos, Seybold, Kirchner 2018, ESurf 6:779 | https://doi.org/10.5194/esurf-6-779-2018 | none | read |
| Grieve et al. 2016, ESurf 4:627 | https://doi.org/10.5194/esurf-4-627-2016 | none | parts read |
| meanderpy (Sylvester) | https://github.com/zsylvester/meanderpy | Apache-2.0 | code and README |
| Limaye & Lamb 2013, JGR ES 118:2421 | https://doi.org/10.1002/2013JF002854 | none | read |
| Weiss & Higdon 2022, J. Fluid Mech. 938:A11 | https://doi.org/10.1017/jfm.2022.131 | article CC BY | read |
| Schwenk, Lanzoni, Foufoula-Georgiou, JGR ES | https://doi.org/10.1002/2014JF003252 | not checked | read |
| SINOUS documentation (Howard) | https://csdms.colorado.edu/csdms_wiki/images/Documentation_for_Meander_Evolution_Model.pdf | none found, read only | read |
| Turowski et al. 2025, ESurf 13:97 | https://doi.org/10.5194/esurf-13-97-2025 | article CC BY | read |
| Li & Limaye 2024, JGR ES | https://doi.org/10.1029/2023JF007413 | article CC BY-NC-ND | abstract only |
| Leopold & Wolman 1957, USGS PP 282-B | https://pubs.usgs.gov/pp/0282b/report.pdf | none | read |
| Leopold & Wolman 1960, GSA Bulletin 71:769 | https://doi.org/10.1130/0016-7606(1960)71[769:RM]2.0.CO;2 | none | abstract only |
| Greenberg & Ganti 2024, EPSL 634 | https://par.nsf.gov/servlets/purl/10503961 | none | read |
| Paris, Guérin, Collon, Galin 2023, ACM TOG 42(6) | https://hal.science/hal-04227965 ; https://doi.org/10.1145/3618350 ; https://github.com/aparis69/Meandering-rivers | MIT | paper and code |
| Tzathas, Gailleton, Steer, Cordonnier 2024, CGF 43(2) | https://hal.science/hal-04525371 ; https://doi.org/10.1111/cgf.15033 | Inria, non-commercial (C60) | read |
| Cordonnier et al. 2016, CGF 35(2); Schott et al. 2023, 2024, ACM TOG | https://doi.org/10.1111/cgf.12820 ; https://doi.org/10.1145/3592787 ; https://doi.org/10.1145/3658200 | 2023 code MIT; others none or not checked | read |
| Génevaux et al. 2013; Peytavie et al. 2019 | https://www.cs.purdue.edu/homes/bbenes/papers/Genevaux13ToG.pdf ; https://www.cs.purdue.edu/homes/bbenes/papers/Peytavie19CGF.pdf | no code seen | read |
| Mei, Decaudin, Hu 2007; McDonald 2023 blog | https://inria.hal.science/inria-00402079 ; https://nickmcd.me/2023/12/12/meandering-rivers-in-particle-based-hydraulic-erosion-simulations/ | blog code unlicensed | paper read; blog summary |

Not read, though often cited: Ikeda, Parker & Sawai 1981; Howard & Knutson 1984; Davy & Lague 2009; Garbrecht & Martz 1997; Parker et al. 2007; Perron 2011.
