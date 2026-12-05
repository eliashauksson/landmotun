# Model card: landscape evolution (uplift, stream power and hillslope diffusion)

Code: `src/sim/evolution.hpp` (the step, stream power, the rock ledger), `src/sim/diffusion.hpp` and `src/sim/commands.hpp`. The headers hold the exact definitions. This card summarises them. Routing and drainage have their own card, `flow-routing.md`.

## Purpose

How the ground changes over thousands to millions of years: uniform uplift, rivers cutting down (stream power law) and soil creep (linear diffusion):

    dz/dt = U - K * A^m * S^n + D * lap(z)

**It is detachment-limited and has no sediment.** Rock that is eroded or creeps into water leaves the system. There is no deposition, no moving water and no time shorter than a step. The three terms are applied one after another within a step, not solved together.

## One step

1. **Base level** (sea and outlet cells) is found from the ground at the start of the step. If erosion runs, that ground is also filled, routed (D8) and its drainage area found.
2. **Uplift:** every cell that is not base level rises by `U * dt`.
3. **Erosion:** implicit, down the routing tree, receivers first (Braun & Willett 2013). With `b` the receiver's new height, or its water surface from the start of the step if it is lake or sea, `d` the distance to it (`dx` or `sqrt(2) * dx`) and `z_up` the height after uplift:
   - `n = 1`: `F = K * dt * A^m / d`, `z = (z_up + F * b) / (1 + F)`.
   - Other `n`: `x = z - b` solves `x + G * x^n = x_up`, `G = K * dt * A^m / d^n`, by Newton's method inside a bracket.
   - No erosion on base-level cells, on lake cells, or where `z_up <= b`. A cell is never raised, nor lowered below `b`.
4. **Diffusion:** explicit fluxes between 4-neighbours, all taken from the heights at the start of the substep. Substeps are `ceil(4 * D * dt / dx^2)`, at least 1, more than 1000 refused. Sea, outlet and lake cells are fixed at their water surface (a dry outlet cell at its ground). Nothing crosses the map's edge.

Commands that change uplift or rain act between steps.

## Quantities and parameters

| Quantity | Unit | Note |
|---|---|---|
| Height | m | Only `bedrock` changes; `sediment` must be 0 |
| Drainage area `A` | m² | Erosion uses area, not discharge, so rain has no effect on it until M6 |
| Slope `S` | none | Drop to the receiver's base over the D8 distance |
| Rock ledger | m³ | In: uplift, diffusion from fixed cells. Out: erosion, diffusion into fixed cells |

| Key | Accepted | Default config | Effect |
|---|---|---|---|
| `[time] dt_yr` | finite, > 0 | 1000 | Length of a step, years (365.25 days) |
| `[uplift] rate_m_per_yr` | finite, ≥ 0 | 0.001 | `U`; starting value of a new world |
| `[erosion] k` | finite, ≥ 0 | 1e-5 | `K`, in m^(1 − 2m) per year whatever `n` is; 0 switches erosion off |
| `[erosion] m` | 0 to 2 | 0.5 | Area exponent |
| `[erosion] n` | 0.5 to 4 | 1 | Slope exponent |
| `[hillslope] diffusivity_m2_per_yr` | finite, ≥ 0 | 0.01 | `D`; 0 switches creep off. About 0.001 to 0.01 on temperate soil-covered slopes (secondary figures, see `diffusion.hpp`) |

The accepted values are defined in `parse_config` (`src/io/config.cpp`). A step whose numbers would overflow, or whose diffusion needs more than 1000 substeps, is refused whole. `K`, `m`, `n` and `D` belong to the run's config; uplift and rain belong to the world.

## Steady state

Where uplift balances erosion and creep is small, each eroding cell satisfies, for any step size,

    S = (U / K)^(1/n) * A^(-m/n)

so `theta = m/n` is the concavity and `(U / K)^(1/n)` the steepness. With the default `K`, `U`, `m` and `n` and no creep, `theta = 0.5` and `S * sqrt(A) = 100 m`; with the default creep channels are steeper, by an amount that depends on cell size (Valid range). The same relation holds for the discrete scheme exactly, so it is independent of `dt`; it does depend on which receivers and areas the grid gives.

## Valid range

From the time-step and resolution study (`docs/studies/s27-timestep-resolution.md`): one map, the default rates, 1 Myr.

- **Cell size:** accepted is any grid the config accepts. Run in the study: 200, 100 and 50 m. **Results depend on cell size** and are not converged: mean dry height 305, 393 and 558 m (the last still rising). `theta = m/n` holds at all three.
- **Creep and cell size:** without creep the channel steepness `S * sqrt(A)` is the theoretical 100 m at all three sizes; with the default `D` it is 106, 121 and 165 m.
- **Without creep** height still grows with finer cells (mean 295, 346, 399 m), and so does drainage density.
- **Time step:** statistics at 1 Myr agree with those of dt = 100 yr within about 1 % up to 5000 yr at 200 m and 2000 yr at 100 m (relief, which rests on two cells, within 2 %). 10 000 yr at 100 m or finer gives clearly different maps. At 50 m no step below 1000 yr was run.
- **Stable is not accurate:** every step size ran with finite heights and a closing ledger.
- Not compared with real landscapes, and no other `K`, `U`, `m`, `n`, `D`, seed or boundary was studied.

## Tests and checks

| What is checked | Where |
|---|---|
| Uplift, commands, refusals, ledger, saved and continued runs bit for bit | `tests/test_evolution.cpp` |
| Erosion by hand, lake and spill rules, bounds, very large steps | `tests/test_evolution.cpp` |
| Steady state: `K * A^m * ((z - b)/d)^n = U` on every eroding cell, six (k, m, n, dt) cases on a 32 × 24 map, within a rounding allowance | `tests/test_evolution.cpp` |
| Knickpoint: the cut length grows by `K * A^m * dt` a step; error shrinks as `dt` and `dx` shrink (L1 order about 0.5, position order about 1) | `tests/test_evolution.cpp` |
| Newton: hand case, sweep over many decades, agreement with the direct formula near n = 1 | `tests/test_evolution.cpp` |
| Diffusion: decay of a sine hill (discrete factor; continuum rate at second order in `dx`), steady parabola `U x (L - x) / (2D)` under uplift, symmetry bit for bit, closed edges, lakes, sea, ledger | `tests/test_diffusion.cpp` |
| One whole step against a second version in Python, bit for bit, at n = 1, 2, 0.5 and with several substeps | `tools/python/check_step.py`, run by `ctest` on `check-64` |
| Fill, routing and drainage of an eroded map against Python | `tools/python/check_routing.py`, run by `ctest` after a 10 000 yr run |

**The rock ledger** compares the change in volume with what went in and out. Its limit allows only for rounding (derived in the headers). It catches a height that changed without being recorded, not a wrong formula.

## Limits

- First order in `dt`. Large steps stay stable but smear knickpoints: **stable is not the same as accurate** (Campforts & Govers 2015).
- D8 gives one receiver per cell, with its grid bias (`flow-routing.md`).
- Each step uses the water of its start, so a lake's level follows its spill one step late. A river mouth below a lake level raised by uplift has not been tested.
- Lake cells never erode. Under uplift, a lake whose spill erodes faster than uplift raises it disappears, since the lake bed rises and the spill does not.
- Base level is neither uplifted nor eroded: the sea bed stays still and coasts do not move outward.
- No sediment, deposition, landslides or slope limit. Creep into the sea or a lake is gone.
- Diffusion raises hollows on dry land, and that material becomes `bedrock`.
- A water surface can give rock back to a shore cell that erosion brought below it within the step; the ledger counts it as an input.
- `D` is the same everywhere, and so are `U` and `K`.
- Not compared with real landscapes.

## Cost

Release (`-O3`) on the development machine (i7-1165G7, 4 cores / 8 threads), default config, after the speed step, from 10-step runs: one step takes about 0.06 s at 512², 0.23 s at 1024² and 1.0 s at 2048². At 1024² the fill and the routing, which run side by side, take about 0.13 s of it, erosion 0.04 s, drainage 0.02 s and diffusion 0.013 s. Erosion, drainage and diffusion run on one thread. At `n = 2` the erosion stage is about 4× slower (S24).

## References

- J. Braun and S. D. Willett, *Geomorphology* 180–181, 2013: the implicit solver and the stack.
- A. D. Howard, *Water Resources Research* 30, 1994, and K. X. Whipple and G. E. Tucker, *J. Geophys. Res.* 104, 1999: the stream power law.
- W. E. H. Culling, *J. Geology* 68, 1960: hillslope diffusion.
- B. Campforts and G. Govers, *J. Geophys. Res. Earth Surface* 120, 2015: numerical diffusion in stream power solvers.

These references are given from background knowledge and were not checked against the publications.
