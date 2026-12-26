# Ground that sinks, and a sea level that changes: what others do, and what our trials gave

Research and trials for M4f, the second large-scale milestone in `IMPLEMENTATION.md`, for the plan session of 2026-12-25. This continues `valley-floors.md` without repeating it.

**How this was checked:** Four AI agents each read sources for one question. A fifth, the writer, ran the trials and compared the claims marked checked with the saved texts. No human has checked the sources. The user viewed pictures of the worlds and made the decisions in section 6. Notes, scripts, worlds and source texts are in `out/sinking/` (not committed).

**Shows** means a source gives a figure, measurement or test. **Claims** means it makes a statement without one. **Inference** means reasoning or arithmetic by an agent or the writer. K1, K2 and so on refer to the claims table.

At 1 mm a year the ground moves 1 km in a million years. A kyr is 1000 years. High sea and low sea mean the highest and lowest levels in a cycle.

## Summary

- **The sea loses ground twice over.** Sediment fills the water from below and the sea floor itself rises. After 500 kyr only 5 to 9 % of three maps was sea.
- **Others prescribe both.** Nearly every model takes a map of rates that may be below 0, and one height of the sea for each step (sections 2 and 3). We do the same.
- **Sinking makes room for sediment.** The chosen pattern lets broad low areas sink by up to 0.5 mm a year. Changing sea level exposes the river plains and floods them again. On seeds 2 and 3 the sea gained about one percentage point between the first and fifth high seas.
- **The rivers cut faster as the sea falls.** By high sea many wide valley floors have narrowed or drowned. Doubling the widening rates brings the floors back, but puts one of two seeds just outside the limit for straight rivers.
- **A similar area of water can hide a very different coast.** At 100 m cells we counted seven long sea arms around the Marlborough Sounds. Only one trial world had one, 5.4 km long, hanging on a single cell.

## 1 The problem

We measured the program after S57 on a square 102.4 km across, 1024 × 1024 cells of 100 m, with steps of 1000 yr.

| Seed | Sea at 0 kyr, % of map | 200 kyr | 500 kyr |
|---|---:|---:|---:|
| 1 | 46 | 19 | 5 |
| 2 | 49 | 29 | 9 |
| 3 | 56 | 36 | 5 |

Sediment accounts for two thirds of the filling and the sea floor's rise for one third. Nothing creates fresh space. The uplift map multiplies the rate of ground rise by factors between 0 and 1, and sea level stays fixed.

## 2 How others make ground sink

Nearly everyone sets the motion in advance, often with successive maps of rates. Negative rates sink the ground. CHILD calls any vertical motion uplift and offers 13 patterns. CIDRE also prescribes motion. FastScape takes an array of rates in metres a year. Each goSPL event has a start, end and rate map. Badlands events specify total displacement, the distance moved (K1).

**Inference.** This makes room at a known rate without extra computing cost. Each cell can still send all its flow to one neighbour, its receiver. Widths specified in metres survive a change of cell size. The ground has no response to the weight placed on it.

A basin is a low area that collects sediment. Divide the volume supplied by the volume of room made over the same interval to get F (Wild et al. 2025, part 2, Eq. 5, K2). Below 1 the basin is starved, with space to spare. Above 1 it fills and sends sediment onward. GravelScape uses our river law but divides flow among all lower neighbours. **Shows** (K3) below F = 1.25 its plains become so flat that hollows and lakes appear and a separate rule fills them.

- **Shows** (K4) Pechlivanidou et al. 2022 prescribed a rift, where the ground pulls apart, over 60 × 40 km with cells of about 50 m. The largest basins stayed partly empty where faults, breaks along which rock moves, made room faster than sediment arrived.
- **Shows** (K5) Hergarten 2024 used stream power (erosion driven by flow and slope) with sediment deposition and one receiver on 6000 × 6000 cells. All ground above the fault sank at 0.5 mm a year, including the edges. Rivers on that side took irregular paths and often switched course.
- **Shows** (K6) Yan et al. 2020 give a possible later pattern for a half-graben, a basin sinking along one fault. Sinking peaks midway along the fault and vanishes at both tips and 5 to 20 km across the basin. Such basins are 12 to 50 km long.

**Agents' estimates.** The weight of sediment bends the rocky plate little on a 51 km map if its elastic thickness (the thickness that resists bending) is at least 10 km. On a 102 km map a weak plate bends appreciably, but assumptions beyond the edges change the answer by up to a factor of 2.3. Bending mostly deepens the prescribed pattern. Compaction, the squeezing of buried sediment, shortens a 100 m fill by 1 to 4 %. Computing fault slip in rock that deforms elastically takes at least seven inputs plus plate bending. The search found no graphics paper that lets ground sink.

**Inference.** If half the sediment stays and sea covers a third of our map, the floor needs to sink about 0.6 to 0.8 mm a year on average. A smaller sea needs more. Rock escaping over edges or staying on plains reduces the need. The estimate ignores both losses and the moving coast. Our trials needed less.

## 3 How others change the sea level

Every model that could be read uses one level per step, calculated or taken from a table by joining adjacent values with straight lines (linear interpolation). It finds the shore, river mouths and river end heights afresh. In the two implementations examined, `sequence` and FastScape, the shore stays put within a step (K7).

**Agent's calculation** from four published records (K8) puts sea level over the last 800 kyr at roughly 0 to -125 m. A typical 100 kyr cycle has a slow fall of about 90 kyr and a rapid rise of about 10 kyr. Means range from -46 to -64 m. The sea spent only 9 to 20 % of the time above -20 m. Today's coast is unusual. Cycle sizes before about 1.2 million years ago are disputed. Two open tables carry CC BY 4.0 licences, Berends et al. 2021 (3.6 million years) and Miller et al. 2020 (K9).

**Inference.** A straight sawtooth (a linear fall and rise) between 0 and -120 m reproduces the range, mean and spread reasonably well. Its mean is -60 m and its standard deviation, a measure of spread around the mean, is 35 m against 33 m in two of the records. A cosine curve lingers at both extremes, spending 27 % above -20 m against the sawtooth's 17 %.

**Shows** (K10) a river cuts during a fall if the newly exposed ground is steeper than its bed. On equal or gentler slopes it maintains or raises the bed. Slope is vertical change divided by horizontal distance. Our sea floor from 0 to -120 m has median slope 0.08. Real inner shelves, the shallow seabed nearest shore, average 0.002 (K11). Our rivers draining 10 to 1000 km² slope 0.002 to 0.04, so they cut. Initially a 120 m fall shifts our shore by 1.5 to 2.4 km on average.

**Inference.** Estimated distance the effect of a fall travels upstream in 100 kyr by catchment (area draining into the river).

| Catchment, km² | Rock, km | Sediment, km |
|---|---:|---:|
| 10 | 3 | 6 |
| 100 | 11 | 20 |
| 1000 | 38 | 68 |

Our implicit river calculation uses the bed heights at the end of the step. It weakens the travelling signal. An agent's formula gives these losses after 100 kyr in rock at 100 km², with 100 m cells and a 100 kyr cycle.

| Step, yr | Signal lost |
|---|---:|
| 1000 | 28 % |
| 5000 | 67 % |

Campforts et al. 2017 **shows** similar loss at 100 m cells (K12). A repeating sea level alone creates no room on average. Polanco et al. 2024 **shows** in Badlands that bending of the crust creates space near the mouth. Without bending the delta, sediment built out from the mouth, extends farther seaward (K13). In one set of runs Soutter et al. **shows** no cutting at the shore for falls of 0 to 30 m and most cutting for the largest falls (K14).

## 4 What real land shows

Sinking sustains seas beside rising mountains. The Gulf of Corinth is still deep after receiving an average of 1.1 mm of sediment a year at one drill site over roughly the last 750 kyr (K15).

| Setting | Sinking, mm a year | Evidence |
|---|---:|---|
| Outer Marlborough Sounds | 0.3 or less | K16 |
| Adjacent Wairau | 0.2 to 0.8 | Clark et al. 2011, read by an agent only |
| Ganga plain at mountain front | 0.3 to 1.6 | K17 |
| Quiet cratons (stable continental interiors) | 0.02 to 0.03 | Allen & Armitage, read by an agent only |

**Inference.** Beside active mountains 0.5 mm a year is ordinary. **Shows** (K17) faster sinking holds gravel nearer the mountains. On the Ganga plain gravel ends within 20 km of the front at 1.4 to 1.6 mm a year and after 28 to 45 km at slower rates.

**Shows** (K11) sediment filling valleys cut at low sea averages 28 m thick on quiet coasts and 50 m on active ones. Most catchments are much larger than ours. Coastlines gain length as the measuring scale shrinks. Fractal dimension measures that tendency, with 1 for a smooth line. Across 11 503 shore pieces worldwide the commonest value is about 1.2, with sandy shores near 1 and rocky ones at 1.3 or more (K18).

We chose New Zealand's Marlborough Sounds (41.3° S, 174.0° E), where the sea drowned river valleys untouched by glaciers beside a gravel river on a sinking plain. The hills sink too. Streams occupied the valleys until about 12 kyr ago and the present coast dates back about 7 kyr (K16). We measured a 102.4 km square from Copernicus GLO-30 heights (5.6).

## 5 Our trials

A temporary patch allowed negative uplift factors. Before each step we moved all ground opposite to the sea-level change. With sinking off and sea level at 0 the world matched S57 bit for bit. Unless specified we used S57 defaults, a 102.4 km square, seed 1, 200 m cells, 1000 yr steps and 500 kyr.

### 5.1 What sinks

| Fixed sea level unless indicated | Sea at 500 kyr, % of map |
|---|---:|
| S57 | 5 |
| Starting coast, maximum sinking 0.5 / 1 / 2 mm a year | 22 / 27 / 34 |
| Broad pattern, maximum 0.5 mm a year | 31 |
| Changing sea alone, without a pause (5.2), high / low sea in last cycle | 15 / 0 |

With the broad pattern sea area was still slowly declining from 39 % at 100 kyr. We smoothed starting heights with a Gaussian, a bell-shaped weighting of nearby ground, at 6 km. Smoothed heights of 100 m and above get full rise (1 mm a year), 0 m gets no motion and -200 m and below get full sinking. On seed 1, 43 % of the map sinks, including 14 % of starting land. Of the starting sea floor 21 % rises.

### 5.2 The sea cycle

Starting high at 0 m, the sea falls 120 m in 80 kyr, rises in 10 kyr and holds at 0 m for 10 kyr before repeating. Without the pause plains covered about 1 % of land at high sea. With it they covered 3 to 5 %. We sampled high sea 7 kyr after the rise ended, about the duration of the present high stand.

### 5.3 Three patterns with that cycle

| Measurement | Starting coast, 1 mm a year | Broad, 1 mm a year | Broad, 0.5 mm a year (chosen) |
|---|---:|---:|---:|
| Sea at 97 / 497 kyr, % | 46.6 / 43.8 | 44.1 / 43.3 | 43.3 / 41.0 |
| Sea at 480 kyr (low), % | 17.4 | 26.5 | 19.6 |
| Deepest ground at 97 / 497 kyr, m | -887 / -1228 | -903 / -1303 | -854 / -930 |
| Land carrying over 10 m of sediment, high / low sea, % | 4.7 / 26.2 | 3.8 / 15.1 | 5.1 / 20.6 |

Following the starting coast restored the same coastline every high sea. At 1 mm a year the sea kept deepening.

### 5.4 Other seeds with the chosen settings

| Seed, 100 m cells | Sea at 97 / 297 / 497 kyr, % | Low sea at 480 kyr, % |
|---|---:|---:|
| 2 | 48.5 / 49.3 / 49.6 | 32.8 |
| 3 | 54.3 / 55.0 / 55.4 | 39.4 |

### 5.5 Time step with the chosen settings

| Step, yr | Last high reading, kyr | High sea, % | Low sea, % |
|---|---:|---:|---:|
| 500 | 497 | 41.1 | 19.6 |
| 1000 | 497 | 41.2 | 19.7 |
| 2000 | 496 | 41.4 | 19.5 |
| 5000 | 495 | 40.8 | 19.8 |

Sea area varied little. Floor widths depended on the step (5.8).

### 5.6 High sea compared with Marlborough

Crook divides shore length measured with 200 m boxes by length measured with 6.4 km boxes. Arms are narrow stretches of sea at least 5 km long. Room is the share of river cells draining at least 10 km² with space on the ground and slope for braiding, where a river splits and rejoins around bars of sediment.

| 100 m cells | Sea, % | Crook | Arms | Room, % | Rivers per 10 km of low ground |
|---|---:|---:|---:|---:|---:|
| Marlborough | 52 | 3.0 | 7 (longest 40 km) | 27 | 3.7 |
| Chosen, seed 2 | 50 | 1.39 | 0 | 0.3 | 4.3 |
| Chosen, seed 3 | 55 | 1.36 | 0 | 0.5 | 3.0 |

The trial script joined sea cells over four neighbours (simulation uses eight) and merged arms across one or two land rows. [S60](../studies/s60-sea.md) found crook 1.48 and 1.45 on chosen seeds 2 and 3, with 0 and 1 arms (5.4 km). Marlborough had 7 arms at 200 m. The four sinking-hill trials gave crook 1.60 to 1.79 and still 0 or 1 arms.

Room reached about 5 % halfway through a fall at 440 kyr. Compare Crook only at equal cell sizes. Smaller cells increase it (Marlborough gives 2.7 at 200 m).

### 5.7 Sinking coastal hills

| 200 m cells | Sea, % | Crook | Arms |
|---|---:|---:|---:|
| Marlborough | 51 | 2.7 | 6 |
| Four seed 1 trials sinking more hills, final | 57 to 69 | 1.57 to 1.71 | 0 or 1 |

The likely limit is valley width. We measured across valleys 20 m above rivers draining 20 to 300 km². Our median is the smallest the cells can show.

| Cell size | Marlborough median | Our median |
|---|---:|---:|
| 100 m | 1000 m | 200 m |
| 200 m | 1200 m | 400 m |

### 5.8 M4e's valley floors narrow

Part 1 of M4e's check asks for floors at least 100 m wide along 30 to 60 % of large rivers (100 to 300 km²).

| 100 m cells | S57 | Chosen, 440 kyr | 480 kyr | 497 kyr |
|---|---:|---:|---:|---:|
| Seed 2 | 58 % | 10 % | 15 % | 3 % |
| Seed 3 | 47 % | 4 % | 25 % | 8 % |

During a fall rivers cut about twice as fast (seed 1 median 0.9 to 1.15 against 0.5 mm a year). Faster cutting narrows floors. High sea also covers the flatter lower reaches.

| Both `[valley_floors]` widening rates doubled, 500 kyr | Seed 2 | Seed 3 |
|---|---:|---:|
| Part 1 | 42 % | 44 % |
| Part 4, slope, room and gravel for braiding (at least 15 %) | 25 % | 20 % |
| Part 2, straight rivers on low ground averaged over time (at most 5 %) | about 5.2 % | about 4.6 % |
| Part 2 with current rates | 4.3 % | 4.0 % |

Three of seven part 2 readings were 10 kyr early. Part 3 went unmeasured. Four times today's rates overshot part 1 (80 %, seed 1, 200 m cells, 497 kyr).

| Step, yr | 500 | 1000 | 2000 | 5000 |
|---|---:|---:|---:|---:|
| Part 1 at low sea, seed 1, 200 m cells, current rates | 23 % | 19 % | 18 % | 10 % |

### 5.9 The map's edge

S57 fixes dry edge cells in place. Where surrounding ground sank they formed a wall at 279 places at 497 kyr, median height 101 m above sea and up to 394 m above adjacent ground. Letting them sink brought their median to 24 m below sea. Edge hills beyond river erosion persisted up to 288 m.

### 5.10 Shallow lakes

Sinking alone dotted a fifth to a third of the sinking plain with lakes. Shortening steps mainly reduced depth.

| Lake share of sinking plain | 1000 yr | 500 yr | 250 yr |
|---|---:|---:|---:|
| First world | 33 % | 31 % | 30 % |
| Second world | 21 % | 21 % | 17 % |

**Inference.** The persistent coverage points to routing through one receiver per cell. Most vanish as seas fall. Fewer return at high sea.

S61 (2026-12-26). Ponds ≤1 km² within 2 km of sea per 100 km of coast (seed 1, 200 m cells, kyr):

| Sinking | Fixed(500) | Falling(440) | Low(480) | High(497/500) |
|---|---|---|---|---|
| Off | 1.7 ||||
| On | 38.9 | 1.2 | 0.8 | 12.6/16.6 |

100 m cells, doubled valley floor widening rate, seeds 2/3: high(497) 35.6/24.2, low 0.8/1.5. Lake coverage (nonmarine land): 1.2% → 0.2–0.3% at high sea.

Since S63a, marshes offset sinking on low ground, cutting pond counts at high sea from 30–37 to 11–13 (three seeds, 100 m cells), as explained with limits in [Marshes](../models/stream-power.md#marshes) in the model card.

## 6 What was decided, and what was left out

On 2026-12-25 the user chose both together, the broad pattern with adjustable maximum sinking initially 0.5 mm a year and the cycle in 5.2. Edge cells sink with the ground and still cannot rise. Coastal hills stay out of the sinking area. Both features become defaults at milestone end. Saved worlds continue as before. Report the coast alongside Marlborough without a target. Apply all four M4e checks to the new default.

Left out were faults, half-grabens, changes of pattern through time, plate bending, compaction and a measured sea curve. Underwater diffusion (spreading sediment down slopes) has published rate coefficients spanning orders of magnitude and would take an estimated 40 to 400 small steps per 1000 yr at 100 m cells. Also excluded were sharing deposits with adjacent cells, splitting flow (violates one receiver per cell), evaporation and closed basins with no outlet.

The result still lacks waves, cliffs, beaches, lagoons, glaciers and climate varying with sea level. Sinking follows no fault.

## 7 What to watch in the steps

- An agent tested our delta rule in a small separate model. Sediment volume balanced. Falling sea left thin terraces (remnants of older surfaces) without a staircase. Rising sea left flat drowned delta tops beyond erosion, hollows on the plain and occasional underwater walls 20 to 40 m high. S57 worlds also have such walls.
- **Inference from our law.** A river can maintain its bed on sinking dry land only if sinking is slower than `g` (the river deposition factor) times mean net erosion across its catchment. This holds across cell sizes and steps.
- **Inference.** The volume ledger balances when rise includes its sign. Separate entries for rise and sinking make both visible.
- Record the stopping point in the cycle when judging appearance. Whole cycles end at high sea.
- Untested were seed 1 at 100 m cells, 50 m cells, runs beyond 500 kyr and both the ledger and `check_step.py` on sinking ground.

## Claims later steps rely on

| # | Claim | Source and place | Checked |
|---|---|---|---|
| K1 | Models prescribe vertical motion | CHILD Users Guide sect. 14, goSPL, Badlands and FastScape documentation, Carretier et al. 2016 sect. 3.3 (CIDRE) | Yes except CIDRE by agent |
| K2 | Supply divided by room sets filling threshold at 1 | Wild et al. 2025 part 2 Eqs. 4 and 5, part 3 Fig. 3a | Agent, writer verified ratio and growth over time in part 3 |
| K3 | GravelScape develops hollows below 1.25 | Wild et al. 2025 part 1 sect. 4.3, Fig. 5 | Yes |
| K4 | Rapid fault motion leaves large basins underfilled | Pechlivanidou et al. 2022 Figs. 4, 7, 10 | Yes |
| K5 | One receiver permits frequent river switches on sinking ground | Hergarten 2024 sects. 3 to 5 | Yes |
| K6 | Half-graben sinking fades toward fault ends and away from fault | Yan et al. 2020 method | Yes for shape, sizes by agent |
| K7 | One sea level per step | `sequence` and FastScapeLib source, Badlands documentation | Agent, Badlands yes |
| K8 | Recent cycles span about 125 m, earlier sizes disputed | Spratt & Lisiecki 2016, Bintanja & van de Wal 2008, Miller et al. 2020, Berends et al. 2021 data files, Clark et al. 2025 for dispute | Agent |
| K9 | Two tables licensed CC BY 4.0 | Zenodo 3793592, PANGAEA 923139 | Yes |
| K10 | Relative slopes govern cutting during falls | Muto et al. 2016 | Yes |
| K11 | Inner shelf slopes and valley fill thicknesses | Wang et al. 2019 | Yes |
| K12 | Numerical loss at 100 m cells | Campforts et al. 2017 Fig. 6 | Agent |
| K13 | Bending makes room near mouths | Polanco et al. 2024 | Yes |
| K14 | Small falls gave no shore cutting in one series | Soutter et al. EarthArXiv preprint 2498 | Yes |
| K15 | Corinth drill site received 1.1 mm a year | McNeill et al. 2019 | Yes for rate |
| K16 | Marlborough sinking and drowning ages | Nicol 2011 | Yes for rate, ages by agent |
| K17 | Ganga sinking rates and gravel extent | Dingle et al. 2016 | Yes |
| K18 | Most frequent shore dimension about 1.2 | Boffetta et al. 2008 | Yes |

## Sources

| Source | Link | Read |
|---|---|---|
| CHILD Users Guide | — | Section 14 |
| Carretier et al. 2016, Earth Surf. Dynam. 4, 237 | https://doi.org/10.5194/esurf-4-237-2016 | Parts |
| goSPL documentation | https://gospl.readthedocs.io | Parts |
| Badlands documentation | https://badlands.readthedocs.io | Parts |
| FastScapeLib Fortran, documentation and source | https://github.com/fastscape-lem/fastscapelib-fortran | Parts, ideas only (GPL) |
| `sequence` source | https://github.com/sequence-dev/sequence | Some modules |
| Wild et al. 2025, parts 1 to 3, Earth Surf. Dynam. 13, 875, 889 and 907 | https://doi.org/10.5194/esurf-13-875-2025, https://doi.org/10.5194/esurf-13-889-2025, https://doi.org/10.5194/esurf-13-907-2025 | Parts 1 and 2 in full, selections from part 3 |
| Pechlivanidou et al. 2022, Front. Earth Sci. 9, 748276 | https://doi.org/10.3389/feart.2021.748276 | Methods, results, discussion |
| Hergarten 2024, Earth Surf. Dynam. 12, 1315 | https://doi.org/10.5194/esurf-12-1315-2024 | Sections 3 to 5.3 |
| Yan et al. 2020, Basin Research 32, 68 | https://eprints.whiterose.ac.uk/id/eprint/145169/ | Method, table 2 |
| Wickert 2016, Geosci. Model Dev. 9, 997 (plate bending) | https://doi.org/10.5194/gmd-9-997-2016 | Parts |
| Forte 2026, preprint (fault slip) | https://doi.org/10.5194/egusphere-2026-4659 | Parts, unreviewed |
| Spratt & Lisiecki 2016, Clim. Past 12, 1079 | https://cp.copernicus.org/articles/12/1079/2016/ | Full and data |
| Bintanja & van de Wal 2008, Nature 454, 869 | — | Data only |
| Miller et al. 2020, Sci. Adv. 6, eaaz1346 | https://doi.pangaea.de/10.1594/PANGAEA.923139 | Data and licence |
| Berends et al. 2021, Clim. Past 17, 361 | https://doi.org/10.5194/cp-17-361-2021 | Data and licence |
| Clark et al. 2025, Science 390, eadv8389 | — | Manuscript excerpts |
| Muto et al. 2016, J. Geol. Soc. 173 | https://nagasaki-u.repo.nii.ac.jp/record/2058/files/JGS173_837.pdf | Parts |
| Campforts et al. 2017, Earth Surf. Dynam. 5, 47 | https://esurf.copernicus.org/articles/5/47/2017/ | Parts |
| Polanco et al. 2024, Earth Surf. Dynam. 12, 301 | https://esurf.copernicus.org/articles/12/301/2024/ | Parts |
| Soutter et al., EarthArXiv preprint 2498 | https://eartharxiv.org/repository/object/2498/download/5097/ | Most, unreviewed |
| Wang et al. 2019, Sedimentology 66, 2134 | https://doi.org/10.1111/sed.12596 | Manuscript excerpts |
| McNeill et al. 2019, Sci. Rep. 9, 3116 | https://doi.org/10.1038/s41598-019-40022-w | Parts |
| Nicol 2011, N. Z. J. Geol. Geophys. | https://doi.org/10.1080/00288306.2010.523079 | Parts |
| Dingle et al. 2016, Am. J. Sci. | https://doi.org/10.2475/08.2016.03 | Manuscript excerpts |
| Boffetta et al. 2008 | https://arxiv.org/abs/0712.3076 | Parts |
| Clark et al. 2011, on the Vernon Fault and Big Lagoon (Wairau) | — | Parts |
| Allen & Armitage, chapter on cratonic basins | — | Parts |
| Copernicus GLO-30, four Marlborough tiles | Read by `tools/python/compare_real_land.py` with its notice | Measured |

## Not obtained

Access was blocked or limited to abstracts for Yuan et al. 2019 on marine FastScape and Swenson & Muto 2007.

The search found no source giving a sinking rate to maintain sea on a 50 to 100 km map, the dependence of filling on cell size and time step with one receiver, measured valley depths for rivers draining 10 to 3000 km² on steep narrow shelves like ours, sea or lake fractions in 100 km squares, or river counts by sinking rate.
