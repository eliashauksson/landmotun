# Model card: sediment (deposition, filling and slope collapse)

Where sediment comes from and where it stays. Deposition by rivers, lake filling, deltas, the two layers and their ledger are described in [`stream-power.md`](stream-power.md), which this card does not repeat. Here: landslides, and what the whole was measured to do (`docs/studies/s43-study.md`). Exact definitions are in the headers (`src/sim/landslides.hpp`, `erosion.hpp`, `lakes.hpp`, `deltas.hpp`).

## Slope collapse

Each step, after creep and before lakes fill:

1. **Limits.** A slope is height over distance to each of 8 neighbours. Sediment stands no steeper than `sediment_slope`; bedrock no steeper than its rock's limit, `soft_rock_slope` or `hard_rock_slope`. Sea, outlet and lake cells never fail.
2. **Cut.** Every cell above its limit is lowered to it, and so are the cells upslope that then stand too high.
3. **Runout.** The debris runs downhill, shared among lower neighbours by slope. A cell with largest slope `S` below `Ls = sediment_slope` keeps the share `1 - (S / Ls)^2` of what arrives (Carretier et al. 2016, as in HyLands, Campforts et al. 2020); a steeper cell keeps none.
4. **Sweeps.** Piles left steeper than the limit settle, cell by cell, up to 10 000 sweeps a step.

**Debris that reaches a river cell goes down the river within the step** (by default, `[erosion] channel_area_m2` above 0): river cells take no debris and do not fail (`stream-power.md`, Rivers and hillsides). With `g` above 0 it is part of the river's load and can be laid down on the way; landslides then come before the rivers in a step. With the channel area at 0 it comes to rest on the first river cell it reaches. The rule looks at slopes only and knows no river: at a river's slope a cell keeps over 99 % of what arrives, and the river must cut it again, as it must cut what creep lays on its bed (`stream-power.md`, Limits). Then, and without creep, at 50 m cells, slides move a third of the uplifted rock, 4 m of debris lie on the river cells and they cut 2.4 times their uplift once steady (`docs/studies/accuracy-review.md`).

Debris reaching a lake adds to its volume, reaching the sea to what its mouth shares out between its delta, the marshes (only where ground sinks) and what leaves the map, and an outlet cell takes it off the map. Volume is conserved and counted in the rock ledger. The stage is symmetric under the grid's 8 symmetries bit for bit; `tools/python/check_step.py` is its second version.

| Key | Accepted | Default | Effect |
|---|---|---|---|
| `[landslides] sediment_slope` | 0 to 100 | 0.6 | Limit of sediment and of runout; 0 switches landslides off |
| `[landslides] soft_rock_slope` | 0 to 100 | 0.8 | Limit of soft bedrock |
| `[landslides] hard_rock_slope` | 0 to 100 | 1.5 | Limit of hard bedrock |

**The limits have no source for this map,** and they are slopes over one cell, not of a rock face: real hillsides stop steepening at 30 to 34 degrees (0.58 to 0.67) on 10 m data, and slopes read lower on coarser cells (Montgomery & Brandon 2002, read for the accuracy review). Every cell over its limit fails in every step: there is no trigger, no rare large slide and no debris flow. Debris is dropped by a share per cell, so how far it runs depends on cell size, and coarser cells slide much less.

## What the whole does

[S57 defaults](../studies/s57-values.md) (the default until S64, with a fixed sea and nothing sinking), 51.2 km, 2 Myr, 1000 yr steps. On seeds 1–3 mean height rose 1.2–3.7 % per halving from 200 to 50 m. At 200/100 m on seed 1, 500 yr steps stayed within 0.4 %, 5000 yr gave −0.4/+1.3 %. At 1000 yr steps slides cut 8, 57 and 294 × 10⁹ m³ on seed 1 at 200, 100 and 50 m (0, 2 and 9 % of hillside delivery).

On the default map of that time the sea shrank to 20.1 % at 100 kyr, 3.1 % at 500 kyr and 0.2 % at 600 kyr.

AF2 erosion settings until S57 (`docs/studies/af2-values.md`, `g = 0` unless specified). See `stream-power.md`, Valid range, for resolution and balance across defaults.

- **Cell size and time step** change the mean height little: by at most 3.6 % with a halving of the cells, and by 1 % from 250 to 1000 yr.
- **Where sediment stays:** deltas keep the most, nearly half of what reaches the sea, until the sea is nearly full (600 kyr to 1 Myr; `docs/studies/af3-coast.md`); then plains stand where it was. On ground that sinks (the default since S64) marshes keep about 1 % of the rest (`stream-power.md`, Marshes). Of the starting map's 130 to 165 km² of lakes, 1 to 4 km² are left after 200 kyr (200 to 50 m cells); later lakes come and go, mostly small, 30 km² at most. Nothing makes new basins.
- **Landslides** cut 99, 406 and 1256 x 10^9 m3 in 5 Myr at 200, 100 and 50 m, 1, 4 and 13 % of what the hillsides hand to the rivers. Creep carries the rest. With `D` of 0.1 or less, slopes stand at the limits.
- **Sediment's `K`** hardly matters: as hard as rock, the mean height is 1 to 2 % lower. Little sediment lies on the rivers' beds.
- **Deposition `g = 1`** raised the land (mean +26 % at 100 m) by slowing net erosion, with the default before AF2 (`docs/studies/s43-study.md`). In S53 the rivers carried hillside rock and both erodibilities doubled from pre-S57 defaults, which keeps the rivers' steepness: the land is 2 to 4 % lower at 500 kyr, and sediment is 4 to 5 % thicker on average (`docs/studies/s53-load.md`). Fans in lakes on top of that change the mean height and the mean sediment by at most 1.5 % (`docs/studies/s54-lakes.md`).

## Against real land

Four river-shaped regions and one glaciated, measured by the same code at 100 and 200 m (Copernicus GLO-30). Ours: `g = 0`, three seeds, 5 Myr.

- **Like real land** at 100 m: height, relief, median slope, drainage density, and Hack's exponent.
- **Hillslopes** were set to match (S42, then AF2): the median is 0.95 to 0.99 times the top of the real range at 100 m, but 1.38 to 1.45 times at 200 m, where every hillside is one cell long. The 95th percentile is 1.09 to 1.18 times it. This is a **calibration, not a prediction**.
- **Channels** are as steep as the gentlest real ones: `ksn` 34, 31 and 29 on seeds 1 to 3 at 100 m, against 32 to 45. Before AF2 they were too steep (64 at 1 Myr).
- **Unlike:** far fewer closed depressions; rivers side by side on the plains where the sea was (S39); at 100 m rivers are 4 to 8 % shorter for their area than the shortest real ones, and the hypsometric integral is at the foot of the range or below (0.26 to 0.30 against 0.29 to 0.40).
- **Open:** concavity cannot be judged, since the real values change with the method at these cell sizes.
- **Rates** (accuracy review, against published figures): rock leaves the land at 0.66 to 0.77 mm/yr once steady (three seeds), the rate of a fast range of weak rock, which is what an uplift of 1 mm/yr and this `K` ask for. Lakes last as long as real ones. The sea fills about as fast as real shelves build out (measured before AF3, when it kept all that reached it; it keeps half now).

## Tests and checks

Landslides: `tests/test_landslides.cpp` and `check_step.py` on `check-64` (by `ctest`). The study and the comparison are scripts, with no pass limit.
