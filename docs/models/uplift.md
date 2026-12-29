# Model card: what moves the ground

How fast the rock under each cell rises or sinks. Exact definition: `src/sim/uplift.hpp` (UPLIFT MAP, THE FADE, THE BROAD PATTERN, THE HOLLOWS, RISE). What rivers and slopes then do to the ground is in [`stream-power.md`](stream-power.md). Sinking exists since S61 and is on by default since S64.

## Purpose

Rivers wear mountains down and fill the sea with what they carry. Something has to raise the land again, and something has to make room for the sediment, or the sea fills up. The model doesn't compute the forces that do this. It prescribes them, as most landscape models do: a map says how much of one rate each cell gets, and the rate is the world's uplift, 1 mm a year by default.

## The rule

In a step of `dt` years a cell moves by `U * dt * factor`. The factor lies from -1 to 1. It comes from the uplift map, which is made once from the starting ground and is then part of the world: saved, loaded and never changed by a run. Above 0 the cell rises, below 0 it sinks. Only the bedrock moves; the sediment on it rides along and keeps its thickness, and so do the rock layers in it.

- **The edge of the map.** A dry cell on an outlet edge never rises, since it is the base level of the rivers that reach it. It does sink where its factor is below 0. Otherwise it stays behind as a wall beside ground that sinks: up to 390 m high after 500 kyr in the trials.
- **Sea cells** move by their factor, and the sea's level doesn't follow the ground: it is 0 m, or what the sea's curve gives (`sea-level.md`). Ground above the level of a step is land in that step. Ground at or below it is sea, if water from the sea reaches it.
- **Lakes.** The bed moves with its own cells and the water level with the cell the lake spills over, so a lake gets deeper where its bed sinks faster than its spill.
- **The rate** can change during a run ("Uplift" on the bar, or a command). It scales rising and sinking alike, so at 0 nothing moves.
- **A world with no map** (a file saved before S31) rises by `U * dt` on every cell that is neither sea nor on an outlet edge.

## The two ways to make the map

`[uplift] sinking_share` chooses. Each way ignores the other's keys.

**The fade** (share 0, the default until S64): nothing sinks. With `n` the distance in cells from a cell's centre to the nearest centre of the other kind (sea or land; sea as found by the boundary rules of `depressions.hpp`), `s = n * dx - dx / 2` inland of the coast and the same below 0 at sea, the factor is `clamp((s + offshore) / (inland + offshore), 0, 1)`: 1 from `fade_inland_m` inland, 0 from `fade_offshore_m` out to sea, straight between. The distance is exact Euclidean (Felzenszwalb & Huttenlocher), so the fade has no grid pattern. With both widths 0 it is 1 on land and 0 on sea.

**The broad pattern** (share above 0, S61; the default since S64, with a share of 0.5): the starting ground is smoothed with a Gaussian of `smoothing_m`, mirrored at the map's edges. With `s` the smoothed height over the sea:

    factor = min(s / full_rise_height_m, 1)                      where s >= 0
    factor = sinking_share * max(s / full_sinking_depth_m, -1)   where s < 0

On cells of 25 m and smaller (with the default 6 km) the smoothing works on square blocks of cells, at most 1/120 of the smoothing length wide, with straight lines between their centres (THE BLOCK, `src/sim/uplift.hpp`, S64). That changes the smoothed ground by at most 2e-5 of the range of its heights in the test, and larger cells not at all.

So high ground rises in full, ground at the height of the sea stays, and deep ground sinks at `sinking_share` times the rate. The pattern looks at heights only, not at what is sea, so part of the starting land and sea floor changes sides (on seed 1, 14 % of the starting land sinks and 21 % of the starting sea floor rises).

**Hollows inland don't sink** (S64a). Ground that starts at or below 0 m, but isn't sea, gets a factor of at least 0. Else a deep hollow would sink for as long as the world runs, and on some maps rivers never fill it. Only the start counts: a bay that a falling sea cuts off started as sea and goes on sinking, and so does low land beside a hollow that starts above 0 m.

## Values

| Key | Accepted | Default | From |
|---|---|---|---|
| `rate_m_per_yr` | finite, ≥ 0 | 0.001 | a fast range; the starting value of a new world |
| `fade_inland_m`, `fade_offshore_m` | finite, ≥ 0 | 2000, 5000 | chosen (S31) |
| `sinking_share` | 0 to 1 | 0.5 | the default since S64: with 1 mm of uplift that is 0.5 mm a year, ordinary beside active mountains (0.2 to 1.6 measured). At 1 mm a year the sea got deeper without end in the trials |
| `smoothing_m` | finite, ≥ 0 | 6000 | the user's choice among trial worlds: broad enough that the pattern doesn't copy the starting coast |
| `full_rise_height_m` | finite, > 0 | 100 | chosen with it; no source |
| `full_sinking_depth_m` | finite, > 0 | 200 | chosen with it; no source |

The trials, the measured rates and their sources are in [`sinking-ground.md`](../research/sinking-ground.md), sections 4 and 5.

## What it gives

Seed 1, 102.4 km, 200 m cells, a fixed sea, 1000 yr steps, share 0.5: 43 % of the map sinks. The sea covers 39 % of the map at 100 kyr and 27 % at 500 kyr (30.5 % before S63a's marshes), where the same world without sinking keeps 5 %.

- **Cell size and step.** The pattern is in metres. A wave of 3.2 km keeps the same share of its height at 100 and 400 m cells to within 0.6 %. In the trials with a changing sea steps from 500 to 5000 yr gave the same sea within half a percent of the map.
- **Its bits.** A mirrored or turned map gives the mirrored or turned factors bit for bit, since both ways of making the map have a fixed order of adding.
- **The ledger** books what rises as an input and what sinks as an output of its own ("out: sinking"), both as intended by the rule, so a cell that doesn't move as it should shows up.
- **Its cost** is paid once, when a map is made: next to nothing at 4096² (S64, 8 threads). A new map takes 3.2 s on 51.2 km and 2.5 s on 10 km, against 3.5 and 3.2 s with nothing sinking. On 102.4 km, where the blocks have two cells a side, it takes about 5 s. A step's uplift costs the same.

## Limits

- **The pattern is fixed for the whole run.** No faults, no half-grabens, no uplift that moves on.
- **The ground doesn't answer to weight.** Neither sediment nor erosion bends the crust, and sediment isn't pressed together under its own load.
- **Sinking follows the uplift rate.** It has no rate of its own: a world with less uplift also sinks less.
- **A large hollow inland takes hundreds of thousands of years to fill,** and then is a very flat plain with many side-by-side rivers. Seed 6 (102.4 km, 100 m cells) starts with 878 km² of hollows, down to -701 m: 262 km² of lake is left there at 400 kyr, 24 km² at 497. Without the rule it was 384 km². On seeds 11, 36 and 52 the rule leaves 11 to 13 km² of lakes, up to 24 m deep, that weren't there without it (200 m cells); why is not known. Of seeds 1 to 60 it matters on two or three maps of 102.4 km (6, 60 and a little on 42) and on none of 51.2 km, judging by the maps that start with over 3 % of hollows; the others weren't run (`docs/plans/s64a-plan.md`, What was tried, 5).
- **The factor jumps at a hollow's shore,** from 0 to that of the low ground beside it, by 0.41 at most on seed 6. No trench was seen beside the large hollows. Tiny hollows near the coast can stand up to 86 m above the sea floor that sank around them (four of 67 by more than 20 m). Their tops lie 77 to 116 m down, so they are small islands while the sea is lowest, the highest for about a third of each cycle.
- **Hills on the map's edge** that no river wears down stay, since they never rise and hardly erode (up to 288 m above the ground beside them in the trials).
- **The coast of plains that sink has more small ponds and islands** than one that stays. Marshes (S63a; `stream-power.md`, Marshes) hold most of it closed: with a sea that moves 11 to 13 ponds of at most 1 km² are left for every 100 km of coast at 497 kyr, 30 to 37 without marshes and 2 to 5 without sinking (three seeds, 100 m cells). With a fixed sea it is 3, 39 and 2 (seed 1, 200 m cells, 500 kyr).
- **The smoothing is slow on fine cells if the map's two cell counts share no suitable divisor,** as with a prime number of cells: the blocks must divide both. A count such as 4096 has all it needs.

## Tests

| What is checked | Where |
|---|---|
| The fade: exact distances against brute force, a straight coast, mirror and transpose bit for bit, no fade | `tests/test_uplift.cpp` |
| The broad pattern: a slope by hand, a wave that keeps its share, all eight turns bit for bit, a very long smoothing, the choice of the blocks, a slope and all eight turns with blocks, blocks against single cells, refusals, the same bits on 1 to 8 threads | `tests/test_uplift.cpp`, `tests/test_parallel.cpp` |
| Hollows inland: by hand with and without a channel to the sea, a cell at exactly 0 m, low land in deep sea, a run in which only the sea floor sinks | `tests/test_uplift.cpp` |
| The rise of every kind of cell, ground without rivers sinks by speed times time, ledger, saved and continued runs, snapshots with and without the map | `tests/test_uplift.cpp` |
| A lake whose exit sinks, and no lake left a rounding deep | `tests/test_lakes.cpp` |
| Second version of the map | `tools/python/check_uplift_map.py`, on `check-64` as it is (109 hollow cells held), not square, with a smoothing longer than the map, and smoothed in blocks |
| Second version of a step on ground that sinks | `tools/python/check_step.py`, on `check-64` and on `sinking_edge.py`'s ground, whose lake spills onto an outlet cell that sinks |
