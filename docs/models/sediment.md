# Model card: sediment (deposition, filling and slope collapse)

Where sediment comes from and where it stays. Deposition by rivers, lake filling, deltas, the two layers and their ledger are described in [`stream-power.md`](stream-power.md), which this card does not repeat. Here: landslides, and what the whole was measured to do (`docs/studies/s43-study.md`). Exact definitions are in the headers (`src/sim/landslides.hpp`, `erosion.hpp`, `lakes.hpp`, `deltas.hpp`).

## Slope collapse

Each step, after creep and before lakes fill:

1. **Limits.** A slope is height over distance to each of 8 neighbours. Sediment stands no steeper than `sediment_slope`; bedrock no steeper than its rock's limit, `soft_rock_slope` or `hard_rock_slope`. Sea, outlet and lake cells never fail.
2. **Cut.** Every cell above its limit is lowered to it, and so are the cells upslope that then stand too high.
3. **Runout.** The debris runs downhill, shared among lower neighbours by slope. A cell with largest slope `S` below `Ls = sediment_slope` keeps the share `1 - (S / Ls)^2` of what arrives (Carretier et al. 2016, as in HyLands, Campforts et al. 2020); a steeper cell keeps none.
4. **Sweeps.** Piles left steeper than the limit settle, cell by cell, up to 10 000 sweeps a step.

Debris reaching a lake adds to its volume, reaching the sea to the delta of that mouth, and an outlet cell takes it off the map. Volume is conserved and counted in the rock ledger. The stage is symmetric under the grid's 8 symmetries bit for bit; `tools/python/check_step.py` is its second version.

| Key | Accepted | Default | Effect |
|---|---|---|---|
| `[landslides] sediment_slope` | 0 to 100 | 0.6 | Limit of sediment and of runout; 0 switches landslides off |
| `[landslides] soft_rock_slope` | 0 to 100 | 0.8 | Limit of soft bedrock |
| `[landslides] hard_rock_slope` | 0 to 100 | 1.5 | Limit of hard bedrock |

**The limits have no source for this map.** Every cell over its limit fails in every step: there is no trigger, no rare large slide and no debris flow. Debris is dropped by a share per cell, so how far it runs depends on cell size, and coarser cells slide much less.

## What the whole does

One map (default config, seed 1), 1 Myr, `g = 0` unless said (`docs/studies/s43-study.md`).

- **Time step:** mean height falls with a longer step: from 500 to 5000 yr by 4.9 % at 200 m and 6.4 % at 100 m (`g = 0`), and by about 7 % at `g = 1`, where exported rock grows by 11 to 15 %. With M4's defaults it was under 0.5 % at `g = 0`; the difference comes mainly from the stronger creep (`D = 0.2`), and partly from `hard_k_factor = 0.5`.
- **Cell size:** mean height 336, 438 and 564 m at 200, 100 and 50 m (1000 yr). Not converged.
- **Where sediment stays:** deltas keep the most, until the sea is full (400 to 600 kyr); then plains stand where it was. Lakes mostly disappear within 200 kyr and later come and go, small.
- **Landslides** cut little (0.5 to 5 x 10^9 m3 in 1 Myr): creep holds most slopes below the limits.
- **Deposition `g = 1`** raises the land (mean +26 % at 100 m) by slowing net erosion; deposits on dry land are a small volume.

## Against real land

Four river-shaped regions and one glaciated, measured by the same code at 100 and 200 m (Copernicus GLO-30), `g = 0`, seed 1.

- **Like real land:** slopes, height, relief and drainage density at 100 m; Hack's exponent at both sizes.
- **Hillslopes** were set to match (S42, `docs/studies/s42-hillslopes.md`, three seeds): the median is 0.9 to 1.1 times the top of the real range and the 95th percentile 0.86 to 0.95 times it. This is a **calibration, not a prediction**.
- **Unlike:** channels are still steeper than real at 100 m (`ksn` 64 against 32 to 45; at 200 m just above, 50 against at most 48); far fewer closed depressions; rivers side by side on the plains where the sea was (S39); at 200 m the hypsometric integral and the length of rivers are just below the range.
- **Open:** concavity cannot be judged, since the real values change with the method at these cell sizes.

## Tests and checks

Landslides: `tests/test_landslides.cpp` and `check_step.py` on `check-64` (by `ctest`). The study and the comparison are scripts, with no pass limit.
