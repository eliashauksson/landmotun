# Model card: flow routing and lakes

Code: `src/sim/depressions.hpp`, `src/sim/flow.hpp`, `src/sim/drainage.hpp`, with the water ledger in `src/core/ledger.hpp`. The headers hold the exact, frozen definitions. This card summarises them.

## Purpose

Where rain goes on fixed ground: the sea, the lakes, each cell's drainage area and the discharge through it. Erosion (M3) is to use the drainage area and the drainage order.

**It is a steady state, not moving water.** It has no time, velocity, depth of flowing water, floods or waves. The accuracy target (D3 in `PLAN.md`) is "exact on the grid": the results are exactly what the rules below give, and water balances. That says nothing about how close the rules are to nature.

## Method

Every step connects a cell to its 8 neighbours. Edges do not wrap around.

1. **Outlets, sea and base level.** Water leaves the map only at cells on outlet edges. **Sea** is ground at or below 0 m that connects to an outlet cell through such ground. **Base level** is the sea cells and the outlet cells.
2. **Fill** (Priority-Flood in tiles; Barnes, Lehman & Mulla 2014, Barnes 2016). The **filled surface** is the lowest height water must reach at a cell to find a way to base level. `lake_depth = filled - z`, except that it is 0 on sea. Each tile is flooded alone, and a small graph joins them. Heights are copied exactly, so lakes are flat and the tiles don't show.
3. **Routing surface** (after Priority-Flood+ε). Made from the filled surface: only cells without a lower filled neighbour, and those next to needing it, are solved, in pools that do not read each other. With `L` the lowest value among its neighbours, a cell gets `z` if `z > L`, else `L + ε`, with `ε = 1e-6 m`; these equations have one solution. Every cell that is not base level then has a strictly lower neighbour.
4. **Receivers** (D8; O'Callaghan & Mark 1984). Each cell passes all its water to the neighbour with the steepest slope on the routing surface. Diagonal distances are `sqrt(2) * dx`. Among equal slopes, the lowest cell index wins. A base-level cell is its own receiver: flow ends there.
5. **Stack** (Braun & Willett 2013, section 2). An order that holds every cell once, each after its receiver. Walked backwards, it visits every cell before its receiver.
6. **Drainage.** The number of upstream cells (the cell included) is summed along the stack. Then:

        area      = count * (dx * dx)                       m^2
        discharge = area * (rain_m_per_yr / 31557600)       m^3/s

   31 557 600 s is a year of 365.25 days. All rain runs off: there is no evaporation or infiltration.
7. **Water ledger.** Rain on all cells (in) against the discharge of all base-level cells (out), added up separately with compensated (Neumaier) summation. Storage does not change.

Receivers are chosen on the routing surface, so they can differ from steepest descent on the ground.

## Quantities

| Quantity | Unit | Note |
|---|---|---|
| Filled surface, routing surface, lake depth | m | The routing surface is for routing only (see Resolution) |
| Drainage area | m² | `lmcli` and the app show km² |
| Discharge | m³/s | Long-term mean for steady, uniform rain |
| Rain | m/yr | Depth of water per year |

## Parameters

| Key | Accepted | Effect |
|---|---|---|
| `[boundary] west`, `east`, `south`, `north` | `"outlet"` or `"closed"`, at least one `"outlet"` | Where water can leave. West is `i = 0`, south is `j = 0`. |
| `[climate] rain_m_per_yr` | finite, ≥ 0 | Scales all discharge. It changes no lake, sea or flow direction. |

The accepted values are defined in `parse_config` (`src/io/config.cpp`); this table and the app's help table (`src/io/settings_help.cpp`) copy them. A fully closed map is rejected, since without evaporation its water has nowhere to go.

The sea's level is 0 m unless the world's sea moves ([`sea-level.md`](sea-level.md)); it comes from the caller and is kept with the fill. ε is part of the definition (`lm::routing_epsilon_m`) and not a setting.

## D8 grid bias

D8 can send water in only 8 directions, and sends all of a cell's water one way.

**On a plane** (away from the edges):

- Every cell takes the same direction, so flow lines are parallel and straight, and water never spreads or gathers.
- If the true downslope direction is within 22.5° of a grid axis, flow follows the axis; beyond that, the diagonal. The direction is therefore wrong by up to 22.5°.
- To lose the same height, the D8 path is up to 1.082 times (`1 / cos 22.5°`) as long as the true downslope path.

**On a cone**, water should leave the apex evenly in all directions. Measured in S21 with a temporary program (not committed): 10 000 m high at the apex, falling 0.01 m per metre outwards, `dx` = 100 m, all edges outlets, no sea or lakes. The drainage area crossing a circle half way from the apex to the edges was counted in 5° sectors. Edge cells have no direction and are left out of the direction errors.

| | 512² | 1024² |
|---|---|---|
| Direction error against the radial direction, mean / largest | 10.8° / 22.6° | 10.8° / 22.6° |
| Largest / smallest sector, as a multiple of an even share | 2.03 / 0.23 | 1.87 / 0.21 |
| Share crossing in the 8 sectors centred on grid directions (even: 11.1 %) | 21.3 % | 20.7 % |

The largest error is slightly above the plane's 22.5°, which need not hold on a curved surface. Water gathers towards the 8 grid directions and thins out between them: the smallest sectors were the two centred 20° and 25° from an axis. Doubling the cell count, with the circle twice as many cells in radius, changed this little. Only this cone was measured.

**On the default map** (512², S21, same program), the share of cells flowing each way, in percent. Base-level cells are left out.

| Cells | N | NE | E | SE | S | SW | W | NW | N+E+S+W |
|---|---|---|---|---|---|---|---|---|---|
| Dry ground (157 220) | 13.3 | 11.3 | 14.9 | 11.4 | 14.1 | 11.2 | 13.9 | 9.8 | 56.2 |
| Lakes (15 252) | 17.3 | 3.8 | 15.7 | 4.0 | 21.8 | 4.9 | 28.5 | 4.0 | 83.3 |

Even shares would be 12.5 each. One map cannot separate D8's bias from the terrain's own, so the dry-ground row is a description, not a measure of bias.

**Paths across lakes are much more biased, by construction.** On a flat, ε adds the same rise on a diagonal step as on a straight one. For the same drop, the straight step is shorter and so steeper, and it wins whenever a straight neighbour is as low as any diagonal one. Among equal slopes, the lowest index wins. Why the four straight shares differ as much as they do was not examined. Paths across a lake or a plateau say nothing about how water would move there.

Multiple-flow-direction methods (e.g. Freeman 1991) and D∞ (Tarboton 1997) spread flow over more than one neighbour and reduce this bias. They are not implemented. M3 is to keep D8, because its implicit stream-power solver (Braun & Willett 2013) works down the tree that one receiver per cell gives.

## Lakes are always full

- There is no evaporation until M6, so every depression holds water up to the height where it spills. This is closest to a humid climate. In a dry one, many real basins hold a small lake or none.
- Lake levels do not depend on `rain_m_per_yr`, not even with zero rain.
- In the steady state lakes and sea store nothing new: what flows in flows out.
- Ground below 0 m that is cut off from the sea is a lake, not sea.
- The default map (default seed, 51.2 km, four outlets):

  | Grid | Lake cells | Lake area | Largest depth |
  |---|---|---|---|
  | 512² | 5.82 % | 152.5 km² | 81.4 m |
  | 2048² | 6.40 % | 167.9 km² | 85.1 m |
  | 4096² | 6.44 % | 168.9 km² | 85.2 m |

  The depressions come from noise terrain (see `terrain-noise.md`), not from any geological process.

## Resolution and valid range

**Accepted** is any grid the config accepts: 2 to 16384 cells per side, with any positive width.

**Claimed meaningful: cells of about 25 to 200 m** (the regional range, D1). There a river is narrower than a cell, and a line carrying discharge is a reasonable picture of it. Below that, hillslope flow that does not spread, one-cell rivers and permanently full lakes become poor approximations. This range is a judgement from `PLAN.md`: routing on static terrain has **not been compared with real landscapes**, nor its drainage areas between cell sizes. Eroded maps were compared with real land at 100 and 200 m (`sediment.md`), and between 200, 100 and 50 m, with no convergence (`docs/studies/s43-study.md`).

On the default 51.2 km map, 512² has 100 m cells and 2048² has 25 m cells, the lower end of the range. The 4096² grids that were timed have 12.5 m cells, outside it: they test cost, not realism.

**The routing surface's slopes on flats are not physical.** ε sets them to about `ε / dx` (1e-8 at 100 m). Erosion must take slopes from the ground, not from this surface.

**How much ε adds:**

- The largest amount by which the routing surface lies above the filled surface, on the default map: 0.05 mm at 512², 0.20 mm at 2048², 0.40 mm at 4096². It grew about in step with the cells per side. At 16384² that suggests about 1.6 mm (an estimate, not run).
- Ground that is above a flat by less than ε keeps its own height.
- Adding ε must change a height. From 2^34 m (about 1.7e10 m) it rounds away, and `route_flow` throws.

## Reproducibility and verification

- The rules fix every result bit for bit in IEEE double arithmetic without fused multiply-add. Neither surface depends on the order the floods take cells in; ties in D8 go to the lowest index.
- **Debug and release** gave bit-identical fields in S21: bedrock, filled surface, lake depth, routing surface, receivers, drainage area and discharge on the default map at 512². Other compilers and CPU architectures have not been tried.
- **Second definition.** `tools/python/check_routing.py` computes the fill, routing and drainage again in Python, without a priority queue or a stack, from the header comments. It compares six fields bit for bit, and printed `OK` on both 64² maps in debug and release (S20; `configs/check-64.toml` again in S21). It has not been run on larger grids.

  | Map | Sea cells | Lake cells | Below 0 m, not sea | Closed edge cells | D8 ties |
  |---|---|---|---|---|---|
  | `configs/check-64.toml` (west closed, 1.3 m/yr) | 1095 | 553 | 278 | 62 | 83 |
  | Default settings at 64² | 1391 | 134 | 5 | 0 | 107 |

  Deliberate breakages of D8's tie-break, of the order of operations in the area, and of ε each made the check fail (S20). No breakage was aimed at the filled surface there; a C++ test compares it with a slow reference. The check does not cover ground less than ε above a flat (a C++ test does).
- **Water balance.** The relative residual of the ledger was 0 on five grids in S18 (default settings at 384², 512², 2048² and 4096², and a 384 × 320 map with a closed edge), and again at 512² in S21. `lmcli route` fails above 1e-12. With plain summation instead of compensated, it failed at 512² (2.07e-12) and 4096² (1.17e-10).
- **No unexplained sinks.** Flow ends only at base level. On the default map at 512², 2048² and 4096², the stack held every cell once, every cell that is not a root had a receiver lower on the routing surface, and every root was base level (S17).

## Tests

Run with `ctest --preset debug` and `ctest --preset release`.

| What is checked | Test file |
|---|---|
| Hand-made grids: single and nested pits, pit beside an outlet, a low outlet cell, plateau, diagonal gap, closed edges, outlet corners, single rows and columns | `tests/test_depressions.cpp` |
| Sea: connected, also diagonally; a cut-off basin is a lake; all-sea map | `tests/test_depressions.cpp` |
| Properties on 64 × 64 terrain, including a bit-for-bit match with a slow reference computed from the definition; bad input; lake depth in snapshots | `tests/test_depressions.cpp` |
| Every rule on generated terrain, with the routing surface bit for bit against a version without a queue and the stack against a recursive one | `tests/test_flow.cpp` |
| Tilted planes, √2 diagonals, D8 ties, plateau, filled lake, cut-off basin, sea, closed edges, tiny drops, ground just above a flat, a 200 000-cell river, same result twice, flow directions, snapshots, bad input | `tests/test_flow.cpp` |
| Area grows linearly down a ramp; a symmetric cone drains symmetrically; the ledger closes on terrain; every field follows its definition; zero rain; bad input; snapshots | `tests/test_drainage.cpp` |
| Compensated sums and the ledger's residual | `tests/test_ledger.cpp` |
| The floods' queue against a queue of (level, index); the filled and the routing surface against floods in which every cell goes through that queue, on terraces, new and stepped maps, random ground, plateaus, single rows and a basin below the sea; the same results with 1, 2, 3 and 8 threads | `tests/test_parallel.cpp` |

`ctest` runs `check_routing.py` on `configs/check-64.toml`, as generated and after a 10 000 yr run (tests `python: check_routing.py on check-64` and `... on a run of check-64`). For any other config, run it by hand. A change of definition goes into the headers first, then into the script from the headers.

## Cost

Release (`-O3`) on the development machine (i7-1165G7, 4 cores / 8 threads, mains power), default settings (51.2 km), `lmcli route` without `--save`, median of 5 runs (3 at 2048² and above), after speed 2c and before speed step 3a. Seconds. Fill then ran beside routing and order (the receivers, donors and stack), so the stages add up to more than the wall time. Since 3a they run in turn, each on all threads; a step's times with it are below the table.

| Grid | Terrain | Fill | Routing | Order | Drainage | `route` wall time | Peak memory | Wall time before the speed steps (S28) |
|---|---|---|---|---|---|---|---|---|
| 512² | 0.027 | 0.016 | 0.017 | 0.005 | 0.002 | 0.05 | 31 MiB | 0.22 |
| 1024² | 0.096 | 0.052 | 0.051 | 0.015 | 0.007 | 0.18 | 107 MiB | 0.91 |
| 2048² | 0.44 | 0.15 | 0.15 | 0.059 | 0.025 | 0.72 | 412 MiB | 3.70 |
| 4096² | 1.87 | 0.55 | 0.53 | 0.22 | 0.10 | 2.96 | 1.65 GiB | 15.42 |

- Terrain rows, the receivers, the drainage counts (one piece of the stack per task: PIECES OF THE STACK, `src/sim/flow.hpp`) and the app's texture arrays are computed on all threads. Since speed step 3a the fill (THE FILL IN TILES), the routing surface (THE ROUTING SURFACE IN POOLS, both in `src/sim/floods.hpp`), the donors and the stack are too. In a step at 4096² from 60 kyr on the same machine, with its clock held at 2.35 GHz, the fill took 0.42 s instead of 1.04, the routing surface and receivers 0.27 instead of 1.31, the order 0.32 instead of 0.49.
- The flood of a tile sets a cell whose ground is above a neighbour's level without a queue, and queues only cells that still have a neighbour not set (ONE FLOOD, `src/sim/floods.hpp`; speed 2b, when both surfaces were whole floods): tried in Python at 512² and 1024², 45 % (routing) and 30 % (fill) of the cells that are not base level on a new map, 5 to 11 % on evolved ones.
- The queue is a radix heap. Before it, at 4096² (S20, `perf`), a binary heap took about 40 % of each flood.
- The results alone take 18 bytes per cell (fill), 24 (routing) and 20 (drainage). `route` was not run at 16384²; scaled from 4096², it would peak at about 22 GiB (an estimate).

## Outputs

| Where | Content |
|---|---|
| `lmcli route <config>` | The largest ε lift, the water ledger (with the outflow split into sea and other outlet cells), the largest area and discharge, and the time per stage (`routing` is the routing surface, `order` the receivers, donors and stack). Exits with 1 if the ledger does not balance. |
| `--save <file>` | A snapshot with `drainage_area_m2`, `discharge_m3_s` and `lake_depth_m` |
| `--save <file> --routing` | Also `filled_m`, `routing_surface_m` and `receiver_index` (a cell's receiver as `j * nx + i`) |
| `lmcli run ... --save <file> --routing` | All six water fields, for the ground and rain at the end of the run |
| The app | Sea and lakes in 2D and 3D, rivers above a drainage-area threshold in both, log drainage area in 2D, and the probe (lake depth, area, discharge, flow direction). Save writes the same three fields as `--save`. |

All of these are **derived state**: they follow from the ground, the boundary and the rain. Loading a snapshot ignores the saved fields and computes them again.

## Limits

- D8 grid bias, above all across lakes and flats. No flow spreading on hillslopes: on an even slope a cell's drainage area is a strip one cell wide, so it changes with the cell size.
- A river's length is counted along D8 steps, so the same river is longer on finer cells. On maps eroded by the river law alone, the path to a point draining 10 km² is 5.6, 6.5, 7.3 and 7.8 km long at 200, 100, 50 and 25 m cells, and there are 0.70 to 0.94 km of channel per km² (`docs/studies/accuracy-review.md`).
- Water and the sea pass between two cells that touch only at a corner, so a ridge one cell thick on a diagonal holds nothing back.
- Rivers are one cell wide in the routing, with no width or depth. Their width and depth follow from the discharge (WIDTH LAW and DEPTH LAW in `src/core/river_shape.hpp`), for the 3D view and for the valley floors ([`valley-floors.md`](valley-floors.md)); the routing sees neither.
- Lakes are always full. No evaporation, infiltration, groundwater or storage.
- Rain is uniform and steady, so there are no floods or seasons, and all of it runs off. Of the world's rain on land 35 to 40 % reaches rivers (from summaries, not checked), so the discharges, and the 3D view's river widths, are those of 2.5 times the mean share. Average rain does not give average erosion (D6 in `PLAN.md`), which matters from M3.
- The sea is level everywhere, and has one level for a whole step ([`sea-level.md`](sea-level.md)).
- The 3D view's way of drawing rivers and shores has its own limits (`HISTORY.md`, S19).
- Snapshots saved before S16 hold no `[boundary]`, and those before S18 no `[climate]`: Load then keeps the panel's terrain, boundary and climate settings and says so. Config files exported before then are rejected until the missing tables are added by hand. The user decided to leave this as it is (2026-11-30).
- The app was not run at 16384² with routing.

## References

- J. F. O'Callaghan and D. M. Mark, "The extraction of drainage networks from digital elevation data", *Computer Vision, Graphics, and Image Processing* 28, 1984: D8.
- R. Barnes, C. Lehman and D. Mulla, "Priority-flood: An optimal depression-filling and watershed-labeling algorithm for digital elevation models", *Computers & Geosciences* 62, 2014: the flood of a tile, and ε.
- R. Barnes, "Parallel Priority-Flood depression filling for trillion cell digital elevation models on desktops or clusters", *Computers & Geosciences* 96, 2016: the fill in tiles.
- J. Braun and S. D. Willett, "A very efficient O(n), implicit and parallel method to solve the stream power equation governing fluvial incision and landscape evolution", *Geomorphology* 180–181, 2013: the stack.
- A. Neumaier, 1974: the compensated summation used by the ledger.
- T. G. Freeman, "Calculating catchment area with divergent flow based on a regular grid", *Computers & Geosciences* 17, 1991, and D. G. Tarboton, "A new method for the determination of flow directions and upslope areas in grid digital elevation models", *Water Resources Research* 33, 1997: alternatives not used here.

These references are given from background knowledge and were not checked against the publications.
