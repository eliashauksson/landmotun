# Model card: sediment (deposition, filling and slope collapse)

Where sediment comes from and where it stays. Deposition by rivers, lake filling, deltas, the two layers and their ledger are described in [`stream-power.md`](stream-power.md), which this card does not repeat. Here: landslides, and what the whole was measured to do (S36, `docs/studies/s36-sediment-real-land.md`). Exact definitions are in the headers (`src/sim/landslides.hpp`, `erosion.hpp`, `lakes.hpp`, `deltas.hpp`).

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

One map (default config, seed 1), 1 Myr (`docs/studies/time-step.md`; S36's own numbers were made before rivers split a step between materials).

- **Time step:** at `g = 0` mean height at 1 Myr agrees within 0.5 % from 500 to 5000 yr. At `g = 1` within 2 % at 200 m and 4 % at 100 m, but exported rock grows by up to a quarter with the longer step.
- **Cell size:** mean height 597, 650 and 696 m at 200, 100 and 50 m (1000 yr). Landslide volume roughly doubles from 200 to 100 m.
- **Where sediment stays:** deltas keep the most, until the sea is full (600 to 800 kyr); then plains stand where it was. Lakes mostly disappear within 200 kyr and later come and go.
- **Deposition `g = 1`** raises the land (mean +10 % at 100 m) by slowing net erosion; deposits on dry land are a small volume.

## Against real land

Four river-shaped regions and one glaciated, measured by the same code at 100 and 200 m (Copernicus GLO-30).

- **Like real land:** Hack's law, and hypsometry at 200 m and `g = 0`.
- **Unlike:** the median hillslope is 1.2 to 2.6 times too steep and the 95th percentile 2 to 3 times; fewer closed depressions; flat plains with almost level channels where the sea was.
- **Open:** concavity cannot be judged, since the real values change with the method at these cell sizes.

A likely reason for the steep slopes, not tested: stream power acts on every cell, also those that drain only themselves, which stand at a slope of about `(U/K)/dx` (S27), and creep at the default `D` is too weak to round them at 100 m.

## Tests and checks

Landslides: `tests/test_landslides.cpp` and `check_step.py` on `check-64` (by `ctest`). The study and the comparison are scripts, with no pass limit.
