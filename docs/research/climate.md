# Climate research and trials for M6

2026-12-26. M6 is the climate milestone in `IMPLEMENTATION.md`. It covers
temperature, wind and the rain that mountains shape and that feeds the rivers.
Nothing in the program has changed. Section 8 says what is decided.

Four AI agents each read sources for one question. A fifth, the writer, ran
the trials and compared the claims marked checked with the saved texts.
No human has checked the sources. Notes, scripts, worlds and source texts
are in `out/climate/` (not committed).

**Shows** means the source gives a figure, measurement or test. **Claims**
means it makes the statement without one. **Inference** means an agent or
the writer reasoned it out or did the arithmetic.

A kyr is 1000 years. Steepness is river slope times the square root of the
area draining through the cell. Unless specified, we measure it on river
cells draining 1 to 100 km². Relative rain divides rain by its land mean.

## Summary

The wettest hills ended 15 to 18 % lower under predominantly west winds.
The large valleys looked much the same from above. To detect the effect,
reverse the winds and compare river steepness in the same places.

The approved plan puts rain in both cutting and deposition. In strong rain
shadows (dry areas downwind of mountains), the river solver then failed.
Using rain in cutting alone worked and came closer to measured rivers.
A gentler solver took every failed world to 500 kyr with a few lines
in the trial copy.
Evaporation will strengthen the contrast and calls for a new default rain.

## 1 The program today

Rain sets discharge (water flowing past a point per unit time), hence river
width and valley floors. All rain runs off into rivers. Cutting depends on
drainage area, so rain shapes the ground only through the valley floors.
Rain is uniform at 1 m a year.

`IMPLEMENTATION.md` approves rain in both cutting and deposition at M6.
Section 6 gives grounds to reconsider. `PLAN.md` asks for rain shadows that
visibly reshape valleys, a single ridge tested against a known answer and
a rule for recalculating rain.

| Land at 500 kyr, 102.4 km square, 100 m cells | Seed 1 | Seed 2 | Seed 3 |
|---|---:|---:|---:|
| Maximum height (m) | 1029 | 1132 | 1191 |
| Mean height (m) | 252 | 242 | 235 |
| Height below which 90 % lies (m) | 525 | 533 | 539 |

## 2 Where the rain falls

**Inference.** Use the full linear theory (LT) of Smith & Barstad 2004 on
fixed 800 m cells. Calculate several winds, replace negative rain for each
with zero, sum and scale to the user's mean over land.

In LT, rising ground lifts air and forms cloud. Wind carries it during two
delays as cloud turns to rain and rain falls. Descending air dries behind
the ridge. A Fourier transform splits terrain into waves of different
lengths. One formula describes the response to each. Badlands and a
FastScape extension use LT. goSPL omits the air wave response.

Hergarten & Robl's LFPM (2022) tracks vapour as rain depletes it, accounting
for water entering and leaving. It targets distances of hundreds of kilometres.

An agent calculated rain on section 1's worlds. Triples follow seed order
1 / 2 / 3 throughout. Background rain falls even without mountains.
West winds come from many directions, 80 % within 45° of west. Half even
combines equal shares of uniform rain and west winds.

| Setting | Value unless varied |
|---|---|
| Wind speed | 15 m/s |
| Conversion and fall delays | 1000 s each |
| Background | 1 mm/h |

| Model | Driest twentieth, relative | Wettest twentieth, relative | Land without rain |
|---|---|---|---|
| LT, one wind | 0 / 0 / 0 | 2.48 / 2.23 / 2.61 | 18 / 17 / 21 % |
| LT, one wind, background 4 mm/h | 0.49 / 0.41 / 0.42 | 1.50 / 1.47 / 1.62 | 0 % |
| LT, west winds | 0.10 / 0.14 / 0.11 | 2.14 / 2.07 / 2.27 | 0 % |
| LT, half even | 0.55 / 0.57 / 0.55 | 1.57 / 1.53 / 1.63 | 0 % |
| LFPM | 0.86 / 0.87 / 0.87 | 1.16 / 1.15 / 1.20 | 0 % |

**Shows (K1).** Dominica has a deep shadow despite very little vapour loss.

| Dominica | Measurement |
|---|---|
| Peaks | 1.4 km, nearly 6 m a year |
| Downwind coast | Under 0.2 m a year |
| Passing vapour lost to rain | Under 0.5 % |

The authors suggest descending air, mixing with dry air or stable air
that resists lifting. **Inference.** Depletion alone in LFPM misses an
important cause at our scale. LT includes descent but was designed for
conditions unlike Dominica's tropical showers. About 13 % of vapour rains
out across our map. We could neglect depletion here.

**Claims (K2).** LT lacks a full water budget. Removing negative rain adds
water, so the mean needs correcting. Scaling also suppresses any increase
in total rain as mountains grow. Section 8 treats that as a choice.

**Shows (K3).** LT loses accuracy when height h approaches 0.45 U/N,
where U is wind speed and N measures air stability. Typical conditions
allow the tested tops, but slow winds or very stable air can put them
outside the linear range. LT cannot divert blocked air around mountains.

| Check | Result |
|---|---|
| Extra water after clipping, one wind | 16 to 23 % |
| Height at onset of nonlinear effects in K3 | 750 m |
| Tops considered for LT applicability | 750 to 1100 m |
| 800 m versus 100 m cells | 0.002 mm/h rms difference against 1.27 mm/h variation |
| Sea at edge versus terrain fading over 50 km | 0.18 to 0.29 rms difference in relative rain |
| NumPy time per direction | About 8 ms |
| Step at 4096² | About 10 s |

The root mean square (rms) is the square root of the mean squared values.
The choice beyond the boundary matters far more than cell size. Start the
fade from an interior strip because edge cells never rise. Background rain
controls contrast most strongly. Sources settle neither the fraction of
annual rain shaped by hills like ours nor the time cloud and rain drift.
Both affect contrast.

| Triangular ridge, 500 m high, 15 km half-width | 2002 preprint | Agent |
|---|---|---|
| Slope without waves or delays | 15 mm/h | 15.06 mm/h |
| Near summit with both | About 3 mm/h | 2.92 mm/h |

The agent also derived exact formulas for tests. The MIT package
`orographic-precipitation` overpredicts rain by a factor of 2.3 at 10 km
wavelength, ruling it out as a reference. Suspected misprints concern
Paik & Kim (2021), equation 10, and the uplift factor in Barstad & Smith
(2005), table 2.

## 3 How rain acts on rivers

**Shows and documentation (K4).** FastScape, LFPM, Landlab, goSPL,
Badlands and CIDRE all allow discharge to replace area. Sum area weighted
by runoff relative to today's 1 m a year. This preserves units and constants.
Uniform rain at that rate reproduced today's result bit for bit.

Yuan et al. (K5) put water in both terms. A drier river also deposits more
of its load. **Inference.** Two calculations gave these slopes at balance
with our constants, relative to slopes under normal rain.

| Rain multiplier | Both terms | Cutting only |
|---|---:|---:|
| 1/2 | ×1.82 | ×1.41 |
| 2 | ×0.61 | ×0.71 |
| 1/5 | ×4.8 | ×2.2 |
| 1/50 | ×106 | ×7.1 |

**Shows (K6).** Using water brings steepness measurements into agreement
across different rain rates. A power describes how slope changes when
rain multiplies, for example doubling rain multiplies slope by 2 raised
to that power.

| Evidence | Sample | Annual rain |
|---|---|---|
| Himalaya | 142 basins | 0.72 to 5.9 m |
| Andes | 1694 river pairs | 0.25 to 6 m |

| Law | Rain power for slope | Slope power in erosion |
|---|---:|---:|
| Measured rivers | About -0.45 to -0.5 | Near 2 |
| Our cutting only | -0.5 | 1 |
| Our two terms | About -0.8 | 1 |

The different slope powers make this evidence suggestive. **Shows (K7,
K8).** Rain near river heads lowers a range most. The divide between
basins shifts toward the dry side, usually more slowly than rivers adjust.
Models and a laboratory study support the shift (laboratory abstract only).

**Inference.** Recalculate every step. It is affordable and needs no
separate schedule. No source tests the interval.

| Calculation | Interval or result |
|---|---|
| LFPM and goSPL | Every step |
| Badlands example | Every 5 kyr |
| Agent's small model | Every 50 kyr matched every step in quality. Every 200 kyr lagged. |
| Change on our worlds in 10 kyr | 0.004 to 0.009 of mean rain |

Keep area for river starts (50 000 m²) and valley floor widening (1 km²).
Storms and erosion thresholds require a slope power above 1, so leave
them out of M6. Set a rain
minimum (trials used 0.2 of mean rain). At balance erosion equals uplift.
Check steepness to detect climate in slopes and heights.

## 4 Temperature, evaporation and lakes

Evaporation would require more rain to preserve today's runoff. Another
option ties the cutting constant to a reference runoff. Choose explicitly.

| Sea-level annual mean | Runoff fraction at 500 mm/year | At 1000 mm/year | At 1500 mm/year | Rain for 1 m/year runoff |
|---|---|---|---|---|
| 0 °C | 0.34 | 0.64 | 0.76 | 1.36 m/year |
| 10 °C | 0.12 | 0.41 | 0.58 | 1.63 m/year |
| 20 °C | 0.03 | 0.17 | 0.34 | 2.05 m/year |

Subtract 6 °C per km of elevation from the user's annual sea-level mean
and add the ice-age change. Measured annual cooling near the ground ranges
from 3.9 to 5.8 °C per km. Summer cooling with height is stronger.

Annual runoff is P − E. Use rain P and evaporation E in mm a year and
temperature T in °C. Turc's curve uses
`E = P / (1 + (P/E0)^3)^(1/3)`. The agent fitted the evaporation scale
`E0 = 366 + 18.2 T + 0.92 T²` in mm a year to Langbein (1949), figure 1.
The fit covers -1 to 27 °C. Turc favoured power 3 (K9).

| Runoff check | Error |
|---|---|
| Power 3, 22 North American basins from the same report as the figure | 63 mm/year rms, +12 mm/year mean |
| Usual power 2 | 69 mm/year too much |
| Dry basins | Factor of two to three |
| Applying a multi-basin curve through climate change in one basin (K10, Shows) | 26 % mean |

At uniform 1 m a year and 10 °C, the spatial effect alone would lower
peaks by an estimated 4 to 8 % (unsimulated). Evaporation deepens shadows.
With half even, the driest and wettest twentieth go from relative rain
of 0.55 and 1.6 to relative runoff of 0.2 and 2.2.

Cap lake losses at the water received to keep the ledger balanced.
Lowering levels requires a second fill and routing pass and could wait.

| Lake check | Result |
|---|---|
| Uniform rain, 10 °C | First overflow stops at 500 to 700 mm/year, half at 350 to 550 mm/year |
| Uniform 1 m/year through 15 °C | All overflow |
| West winds, 1 m/year | At most 6 % of land drains to lakes without overflow |
| Seed 3, former bay of 975 km² | Level would fall below sea level under about 400 to 500 mm/year |

## 5 Ice ages, snow and glaciers: what M6 should prepare

Pass on temperature by height and time, rain before evaporation and a
separate runoff field. Seasonal temperature swings can wait for M7 and
glacier settings for M7b.

Temperature could vary linearly with the sea-level cycle. Make the rain
response adjustable. The model rule comes from Greenland, while western
North America grew wetter. With rain held constant, cooling raises runoff.

| Coldest stage | Change |
|---|---|
| Agent's choice at lowest sea | 6 °C colder |
| Sources (K11) | 3 to 12 °C colder, global cooling 4.5 ± 0.9 °C |
| Models (K12) | About 7 % less rain per °C of cooling |
| Combined at 1 m/year and 10 °C initially | Runoff falls to 0.6 times its initial value |

**Inference from K13 and calculated melting.** Glaciers need cold or
very wet settings. Seasonal snow is easier to represent.

| Conditions | Result |
|---|---|
| Ice starting at 1000 m, annual swing ±10 °C, 1 m/year | Sea-level mean about -2 °C |
| Same, 3 m/year | About +1 to +4 °C |
| Sea-level mean 10 °C, 1 to 1.6 m/year, peaks 1.2 km | No ice even with 6 °C cooling |
| Wet coasts at 58 to 68° N | Observed glaciers start near 1.1 km |
| 1000 m, local annual mean 4 °C, swing ±10 °C | 39 % of rain falls as snow |

## 6 Our trials

Even large rivers retain the rain pattern. Before changing erosion, we
applied rain to S57 worlds at 500 kyr and accumulated water downstream.
Each entry gives the ranges across three seeds of the 5th and 95th
percentiles of river cell discharge divided by discharge under uniform rain.

| Rain | 10 to 100 km² | Over 100 km² |
|---|---|---|
| West winds | 0.32 to 0.34 and 2.16 to 2.27 | 0.46 to 0.82 and 1.77 to 1.96 |
| Half even | 0.66 to 0.67 and 1.58 to 1.63 | 0.73 to 0.91 and 1.38 to 1.48 |
| One wind | 0.00 to 0.05 and 2.35 to 2.60 | 0.24 to 0.64 and 1.94 to 2.43 |

A disposable copy cut by water using section 2's LT settings. Uniform
rain matched S57 bit for bit. Trials used S57's start and defaults with
these settings unless specified.

| Setting | Value |
|---|---|
| Width, seed, cells | 102.4 km, seed 1, 200 m |
| Step and duration | 1000 yr, 500 kyr |
| Rain grid and update | 800 m, every 10 kyr |
| Wind, delays, background | 15 m/s, 1000 s each, 1 mm/h |
| Scaled annual land mean and relative minimum | 1 m/year, 0.2 |

### 6.1 With both terms today's solver fails but gentler passes work

| Rain and relative minimum | Both terms | Cutting only |
|---|---|---|
| Half even | Finished | Finished |
| West winds, 0.2 | Failed between 400 and 410 kyr | Finished |
| West winds, 0.4 | Failed between 460 and 470 kyr | Untried |
| West winds, 0.02 | Failed between 240 and 250 kyr | Untried |
| One wind, 0.2 | Failed between 380 and 390 kyr | Finished |

The solver repeats until heights settle, reporting failure after 100
passes. **Inference.** The paper proves convergence for deposition factor
`g` up to 1. Here `g` divided by relative rain exceeds 1 wherever rain
falls below average. The program allows up to 5000 yr.

Shorter steps failed too. Today's solver failed between 410 and 420 kyr
at 5000 yr and between 440 and 450 kyr at 500 yr despite settling within
22 passes throughout the first 10 kyr tried at 500 yr. Traces showed
incoming sediment alternating between excess and deficit in small dry
streams. In the slowest, draining 3 cells, swings shrank only 1.6 % per
pass.

| Logged 10 kyr stretches | Maximum passes |
|---|---|
| Uniform | 7 |
| Cutting only | 7 or 8 |
| Both | 10 to 27 |

| Retry of failed step at minimum 0.4 | Maximum passes |
|---|---|
| Both, 500 yr | 43 |
| Both, 250 yr | 13 |
| Cutting only, 1000 yr | 7 |

On 2026-12-26 the gentler solver took all runs with both terms to
500 kyr, at 200 m from the last save before failure. Each pass halved the
incoming sediment update.
Convergence remains unproven.

|Winds, minimum|Cells (m), seed|Step (yr)|Span (kyr)|Passes/step (mean, max)|
|---|---|---|---|---|
|West,0.4|200,1|1000|400–500|8.5,11|
|West,0.2|200,1|1000|400–500|11.3,13|
|West,0.02|200,1|1000|200–500|13.3–18.9,22|
|One,0.2|200,1|1000|300–500|11.8–11.9,14|
|West,0.2|100,2/3|1000|400–500|9.3/10.9,13|
|One,0.2|100,2|1000|400–500|9.5,11|
|West,0.02|100,3|1000|400–500|13.4,16|
|West,0.2|200,1 / 100,3|5000|400–500|12.3/11.8,13|

At 100 m both seeds resumed cutting-only worlds. Today's solver failed
within 10 kyr on both.

At 70 % seed 3 (100 m) failed between 440 and 450 kyr. Each full pass
multiplied that stream's error by -1.8, requiring a share w below
2 / (1 + 1.8), about 0.7. **Inference.** The factor may grow with
`g`/relative rain, requiring smaller shares on drier land.

Uniform rain took 9.1 versus 6.3 passes/step. After one step heights
differed from today's by up to 10 cm in individual cells (0.4 mm rms).
**Inference for M6 planning.** Gentler passes need stricter stopping
criteria and change bits. Limiting them to uneven rain preserves today's
worlds.

### 6.2 What uneven rain does to the hills (cutting only)

Wet hills lost height. Hills attracted above-average rain, so most ended
lower. Hills are 800 m blocks above 200 m in the uniform world. Rank by
trial rain and compare identical locations. Parentheses give uniform
results.

| Rain | Relative rain, dry / wet quarters | Dry mean (m) | Wet mean (m) | Peak (m) |
|---|---|---|---|---|
| Half even | 0.88 / 1.48 | 298 (290) | 453 (500) | 918 (1005) |
| West winds | 0.80 / 1.88 | 305 (287) | 422 (497) | 855 (1005) |
| West winds, seed 2, 100 m | 0.92 / 1.84 | 298 (286) | 454 (540) | 873 (1132) |
| West winds, seed 3, 100 m | 0.82 / 2.04 | 332 (303) | 459 (561) | 1036 (1191) |
| One wind | 0.49 / 2.05 | 374 (321) | 366 (442) | 911 (1005) |

| Wind | Wet height | Dry height | Wet steepness | Dry steepness |
|---|---|---|---|---|
| West winds | -15 to -18 % | +4 to +10 % | -18 to -20 % | -3 to +6 % |
| One wind | -17 % | +17 % | -20 % | +16 % |

Half even with both terms strengthened the effect somewhat. Wet hills
averaged 438 against 499 m and the peak reached 892 m.

Both terms strengthened the effect more than cutting alone. From above,
worlds still looked nearly alike. Heights differed from uniform by
56 m rms with west winds and 66 m with one wind. The same comparison used seed 1, 200 m cells
and 500 kyr. Today's solver ran the first 300 to 400 kyr, then the
gentler solver took over.

|Rain, both terms|Wet height|Dry height|Wet steepness|Dry steepness|Peak|
|---|---|---|---|---|---|
|West winds|-19 %|+8 %|-27 %|+2 %|815 m (1005)|
|One wind|-22 %|+21 %|-23 %|+18 %|903 m (1005)|

**From above the worlds look nearly alike.** Heights differ by 32 to
55 m rms. Main valleys, plains and coastline keep their positions.
River shape alone falls short of the plan's visibility goal. Colour,
snow or vegetation could reveal the shadow.

### 6.3 The same world with the wet side swapped

Reversing winds reveals the effect locally. Comparing map halves misses
it because scattered mountains each have their own wet and dry sides.

Both pairs used seed 1, 200 m cells, identical starts and 500 kyr.
Pair A prescribed twice as much rain on the left then reversed the halves
without modelling wind. Pair B reversed west winds to east winds.
A finished with both terms because relative rain stayed above roughly 0.65.

The first comparison takes the natural logarithm (ln) of left steepness
divided by right for 10 km² basins, using area raised to 0.45 here.

| Pair | Uniform | First | Reversed | Half difference |
|---|---|---|---|---|
| A cutting | 0.00 | -0.17 | +0.22 | -0.20 |
| A both | 0.00 | -0.30 | +0.33 | -0.31 |
| B cutting | 0.00 | -0.02 | +0.03 | -0.02 |

Both A comparisons reverse sign. The agent's proposed cutoff of 0.25
would miss even A with cutting alone.

Comparing 137 matching hill blocks of 6.4 km shows that in all three pairs
wetter places tend to be gentler and lower. Parentheses span the 5th to 95th percentiles
from resampling blocks, which are partly dependent. Correlation measures
how closely changes track each other, with -1 indicating perfect opposite
movement.

| Pair | Rain ratio | Steepness power | Height power | Steepness correlation |
|---|---|---|---|---|
| A cutting | 0.49 to 1.95 | -0.31 (-0.34 to -0.28) | -0.25 | -0.85 |
| A both | 0.49 to 1.95 | -0.45 (-0.48 to -0.42) | -0.36 | -0.91 |
| B cutting | 0.63 to 1.61 | -0.30 (-0.33 to -0.26) | -0.21 | -0.77 |

At 500 kyr the response reaches roughly 60 % of balance (-0.5 cutting,
about -0.8 both). At 300 kyr cutting alone gave -0.24. Use B's local
steepness power for the wind check. The -0.30 result covers one seed.

## 7 What real land shows, and how to check the milestone

Strong shadows occur at our heights with steady moist winds and a coastal
crest. Near 1 km elevation, rain peaks at the crest or up to about 10 km
before it. An agent measured public gauge averages for 1981 to 2010.

| Region | Wettest / driest gauge | Annual decline downwind |
|---|---|---|
| Kohala, Hawaii | 9.4 | 1470 to 269 mm within 10 km past crest |
| Santa Lucia, California | 3.7 | About 44 km |
| Puerto Rico | 3.4 | 2523 to 737 mm in about 20 km |
| Oregon Coast Range | 1.9 | Most within about 12 km |
| Appalachian Plateau | 1.3 | No shadow |

Use gauges. Global maps flatten Kohala's ratio to 3.2 in CHELSA and
1.7 in WorldClim. After the triangular ridge, test Puerto Rico's 47
gauges around 18.20° N, 66.45° W and Oregon for a weak shadow. CHELSA
(CC0) and US gauges permit repository storage. WorldClim forbids it.

Real valleys give no target magnitude. In 13 of 14 measured squares
wetter basins were steeper (12 clearly), reversing the balanced prediction
because mountains attract rain. Only Kohala followed it (27 basins).
Kauai, Puerto Rico and Andes studies support a rain effect (K6, K14).
Western Ghats, Sierra Nevada and global studies find little (K15).

| Chance difference in ln steepness at 500 kyr | Maximum |
|---|---|
| Uniform map halves, three seeds, 100 m cells, 10 km² basins | 0.25 (factor 1.28) |
| Same start, only step changed, one seed | 0.13 |

**Inference.** Replace the agent's halves comparison with matching
locations under reversed winds from identical starts (§6.3). Expect the
wetter side to become lower and gentler and the dry side higher and
steeper. Fixed river start area prevents a change in valley count.

## 8 Decisions M6 needs

These recommendations are the writer's inferences. **Decided so far:** on
2026-12-26 the user chose rain in both cutting and deposition (1), against
the recommendation, a main wind with adjustable spread (2) and an
adjustable even share fitted to Puerto Rico's gauges (3) and, against the
recommendation, that mountains raise the total (4). M6 also gets
temperature and evaporation as recommended (5), and as its last step a
climate that follows the sea-level cycle (6). The check is the recommended
one (7), except that the gauges are those of Oregon and Santa Lucia. Puerto
Rico's cannot test a share that is fitted to them.

For (4) the writer measured the mean rain on land over the rain without
mountains, with section 2's settings on S57's worlds (three seeds). All
trials in section 6 were scaled to a fixed mean instead.

| Rain | Start | 500 kyr |
|---|---|---|
| West winds | 1.44 to 1.72 | 1.28 to 1.45 |
| Half even | 1.22 to 1.36 | 1.14 to 1.23 |

It falls through a run because land spreads to drier places.

1. **Should rain affect cutting alone or also deposition?** Choose cutting
   alone for current steps, solver and closer agreement with measurements.
   This departs from Yuan and the approved default in `IMPLEMENTATION.md`.
   The later test in section 6.1 removes the solver as a reason against both terms.
   The effect is about two thirds as strong and deposition ignores rain.
2. **How many winds?** Give the main wind adjustable spread. One direction
   gives the clearest shadow (wet hills 17 % lower, dry 17 % higher) but
   leaves about a fifth rainless before applying a minimum.
3. **What fraction falls evenly?** Make it adjustable and set the default
   with Puerto Rico's gauges. No source settles it. Half even gives a
   wettest to driest twentieth ratio near 3 against 3.4 between gauges.
   West winds alone give 15 to 21.
4. **Can mountains increase total rain?** Redistribute the user's annual
   total to preserve the chosen mean.
5. **Include temperature and evaporation?** Use annual means and raise
   default rain to retain 1 m/year mean runoff. Cap lake losses at inflow
   and defer falling levels.
6. **Follow M4f's sea-level cycle?** Add adjustable coupling as the last
   step of M6.
7. **What should pass?** Replace visual valley change with the ridge,
   Puerto Rico gauges and matching locations under reversed winds (§6.3).
   Display rain or runoff in the app to show the shadow.

## 9 Left out and not known

The trials used one landscape at 200 m resolution unless specified.
S57 settings excluded sinking ground, changing sea level (M4f) and
evaporation. Rain outside the map rests on assumptions.

Other omissions include storms, thresholds, blocked air, windless showers,
vapour depletion, recycled evaporated water, vegetation, rain weakening
rock (a proposed cause of Kohala's shape) and falling lake levels.

## Claims

Checked means the writer read the saved passage. Agent means only an
agent read it.

| ID | Claim | Source and place | Checked |
|---|---|---|---|
| K1 | Vapour loss cannot explain Dominica's shadow. | Smith et al. 2012 introduction, Minder et al. 2013 | Yes |
| K2 | LT lacks a full water budget. | Smith, Barstad & Bonneau 2004 §2 | Yes |
| K3 | Nonlinear effects grow from Nh/U = 0.45. | J13.5 §4 | Yes |
| K4 | Discharge replaces area. | Hergarten & Robl 2022 eq. 2, four documentation sets below, Carretier et al. 2016 (CIDRE) | First yes, rest Agent |
| K5 | Water affects both terms. | Yuan et al. 2019 eqs. 6 and 11 | Yes |
| K6 | Water aligns steepness. | Adams et al. 2020, Leonard et al. 2023 | Yes |
| K7 | Headwater rain reduces height differences most. | Roe et al. 2003 table 2 | Yes |
| K8 | Divides shift dryward. | Anders et al. 2008 fig. 2, He et al. 2024, Bonnet 2009 abstract | First two yes, last Agent |
| K9 | Turc preferred 3, possibly 2. | Andréassian & Sari 2019 appendix A1 | Yes |
| K10 | Changing climate gives 26 % mean error. | Reaver et al. 2022 fig. 3b | Yes |
| K11 | Peak glaciation cooled Earth by 4.5 ± 0.9 °C. | Annan et al. 2022 | Yes |
| K12 | Cooling cuts rain about 7 % per °C. | Seguinot et al. 2018 eq. 6, Lai & Anders 2021 §2.4 | Yes |
| K13 | Rain and summer warmth determine glacier onset. | Ohmura et al. 1992 p. 401 | Yes, table recalculated |
| K14 | Erosion increases with rain on Kauai and runoff in Puerto Rico. | Ferrier et al. 2013 abstract, Moore et al. 2024 | Agent |
| K15 | Rain has little erosion effect. | Mandal et al. 2014, Riebe et al. 2001, Mishra et al. 2019 | Yes, abstracts |

## Sources

| Source | Link | Read |
|---|---|---|
| Smith & Barstad 2002 AMS 6.4 | [PDF](https://ams.confex.com/ams/pdfpapers/62756.pdf) | Full |
| Smith, Barstad & Bonneau 2004 AMS J14.2 | [PDF](https://ams.confex.com/ams/pdfpapers/76934.pdf) | Full |
| Barstad, Smith & Smolarkiewicz AMS J13.5 | [PDF](https://ams.confex.com/ams/pdfpapers/77033.pdf) | Full |
| Barstad & Smith 2005 J. Hydrometeorol. 6, 85 | — | Parts |
| Hergarten & Robl 2022 Geosci. Model Dev. 15, 2063 | [Paper](https://doi.org/10.5194/gmd-15-2063-2022) | Most |
| Paik & Kim 2021 Hydrol. Earth Syst. Sci. 25, 2459 | [Paper](https://doi.org/10.5194/hess-25-2459-2021) | Most |
| orographic-precipitation (MIT) | [Repo](https://github.com/fastscape-lem/orographic-precipitation) | Code |
| Documentation | [goSPL](https://gospl.readthedocs.io), [Badlands](https://badlands.readthedocs.io), [FastScape](https://github.com/fastscape-lem/fastscapelib-fortran), [Landlab](https://github.com/landlab/landlab) | Parts, ideas only where GPL |
| Smith et al. 2012 Bull. Am. Meteorol. Soc. 93, 1567 | — | Parts |
| Minder et al. 2013 J. Atmos. Sci. | — | Parts |
| Yuan et al. 2019 J. Geophys. Res. Earth Surf. | — | Full |
| Carretier et al. 2016 Earth Surf. Dynam. 4, 237 | [Paper](https://doi.org/10.5194/esurf-4-237-2016) | Parts |
| Adams et al. 2020 Sci. Adv. | — | Full |
| Leonard et al. 2023 Sci. Adv. | — | Full |
| Roe et al. 2003 J. Geophys. Res. 108, 2315 | — | Full |
| Anders et al. 2008 Geology 36, 479 | — | Full manuscript |
| He et al. 2024 Nat. Rev. Earth Environ. | — | Parts |
| Andréassian & Sari 2019 Hydrol. Earth Syst. Sci. 23, 2339 | [Paper](https://hess.copernicus.org/articles/23/2339/2019/) | Appendix |
| Langbein et al. 1949 USGS Circular 52 | [PDF](https://pubs.usgs.gov/circ/1949/0052/report.pdf) | Parts, figure by eye |
| Reaver et al. 2022 Hydrol. Earth Syst. Sci. 26, 1507 | [Paper](https://hess.copernicus.org/articles/26/1507/2022/) | Parts |
| Seguinot et al. 2018 Cryosphere 12, 3265 | [Paper](https://tc.copernicus.org/articles/12/3265/2018/) | Parts |
| Lai & Anders 2021 Earth Surf. Dynam. 9, 845 | [Paper](https://esurf.copernicus.org/articles/9/845/2021/) | Parts |
| Annan et al. 2022 Clim. Past 18, 1883 | [Paper](https://cp.copernicus.org/articles/18/1883/2022/) | Parts |
| Ohmura et al. 1992 J. Glaciol. | [Paper](https://doi.org/10.3189/S0022143000002276) | Parts |
| Moore et al. 2024 AGU Advances | [Paper](https://par.nsf.gov/servlets/purl/10495984) | Parts |
| Ferrier et al. 2013 GSA Bulletin | — | Abstract |
| Mandal et al. 2014 EGU2014-6656 | [PDF](https://opac.geologie.ac.at/ais312/dokumente/EGU/EGU2014-6656.pdf) | Abstract |
| Riebe et al. 2001 Geology | — | Abstract and start |
| Mishra et al. 2019 PLoS ONE | [Paper](https://doi.org/10.1371/journal.pone.0211325) | Abstract |
| NOAA NCEI normals 1981 to 2010, Copernicus GLO-30 | — | Measured |
| Global rain data | [CHELSA V2.1](https://chelsa-climate.org), [WorldClim 2.1](https://worldclim.org) | Measured |

The four files in `out/climate/notes/` list over sixty additional sources.

## Not obtained

The main LT paper, Smith & Barstad 2004, was unavailable in full.
Five open texts repeat its equations, two by the same authors. Obtain
the paper through a library before fixing the tests.

Other gaps include the main Kohala river paper, the full texts of Bonnet
2009 and Leonard & Whipple 2021, Rolland 2003, Oudin et al. 2005 and
Tucker & Bras 2000.

The search found no LT test on irregular hills around 1 km high, supported
annual fraction following LT, recalculation rule or passing value for
the effect of a shadow on valleys.
