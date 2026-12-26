# Model card: the sea's level

How high the sea stands at each moment. Exact definition: `src/core/sea_level.hpp` (THE CURVE) and `src/sim/evolution.hpp` (THE LEVEL OF A STEP). What the level then does to water is in [`flow-routing.md`](flow-routing.md), to rivers and deltas in [`stream-power.md`](stream-power.md). It exists since S62 and is off by default.

## Purpose

For the last 800 000 years the sea has gone down by about 120 m and up again in cycles of about 100 000 years, as ice sheets grew and melted. While it is low, rivers run out over the dry shelf, cut into it and carry their sediment to the deep edge. While it comes back, it floods what they built. A sea that never moves is filled in from the coast instead: on seed 1 with sinking ground it shrinks from 39 to 31 % of the map in 400 000 years, while a sea that moves keeps 41 to 43 %.

## The rule

The level is a function of the world's time and four numbers, which a new world takes from `[sea]` of its config and then keeps. With `t` the time in years since the start of the current cycle:

    level = -fall_m * t / fall_yr                             while it falls
    level = -fall_m * (fall_yr + rise_yr - t) / rise_yr       while it rises
    level = 0                                                 while it stays high

and then the cycle starts over. It never stands above 0, which is where a world begins. The ground's heights keep their meaning: 0 m is always the sea at its highest. The world saves the four numbers but not the level, which follows from the time.

- **One level for each step,** the one at its end. It decides what is sea, how lakes fill and drain, where rivers end and how high deltas are built. So in every saved world the coast and the deltas fit the sea of that moment.
- **Land and sea** change sides by the old rule: a cell is sea if it lies at or below the level and water from the sea reaches it. Ground that the sea leaves is land from that step on, with the sediment that lies on it. A hollow that is cut off becomes a lake.
- **The edge of the map.** A dry cell on an outlet edge is the base level of its rivers at its own height. So once the sea has left an edge, rivers there no longer follow it down.
- **Rock** isn't moved by the sea, so the rock ledger has no line for it.

## Values

| Key | Accepted | Default | From |
|---|---|---|---|
| `fall_m` | finite, ≥ 0 | 0 (the sea stays at 0) | 120 is meant for the later default (S64): four published records reach about -125 m |
| `fall_yr` | finite, > 0 | 80 000 | with the next two a cycle of 100 000 years; the records fall for about 90 000 |
| `rise_yr` | finite, > 0 | 10 000 | the records |
| `high_yr` | finite, ≥ 0 | 10 000 | the present high sea has lasted about 7000 years. Without it plains had no time to form: about 1 % of the land at high sea, 3 to 5 % with it |

The records, the trials and their sources are in [`sinking-ground.md`](../research/sinking-ground.md), sections 3 and 5.

## What it gives

Sea in % of the map, 7000 years after each rise (S62, 102.4 km, steps of 1000 yr, `sinking_share` 0.5, a fall of 120 m):

| kyr | 97 | 197 | 297 | 397 | 497 |
|---|---|---|---|---|---|
| Seed 1, 200 m cells | 43.4 | 42.2 | 41.6 | 41.3 | 41.1 |
| Seed 2, 100 m cells | 48.4 | 48.8 | 49.4 | 49.7 | 49.6 |
| Seed 3, 100 m cells | 54.3 | 54.6 | 55.0 | 55.3 | 55.5 |
| Seed 1, a fixed sea | 39.3 | 36.5 | 34.9 | 33.5 | 30.9 |

At its lowest the sea covers 20 to 22 % on seed 1, 32 to 33 on seed 2 and 38 to 39 on seed 3.

- **The step's length** hardly matters: 41.0 % at 497 kyr with 500 years and 41.1 at 495 kyr with 5000, on seed 1. Steps that divide the three lengths meet the curve's corners exactly. Others turn up to one step late: with 3000 years the sea stays at most 4 m above its lowest level.
- **Cost.** With a fixed sea none. At 4096², a sea that had just dropped made a step 11 to 17 % longer in the trial and 12 % in the finished program, all of it in the rivers' passes. Over 500 kyr seed 1 took 3 % longer.

## Limits

- **A made-up curve.** Real cycles differ in length and depth, and fall in jerks. A measured curve isn't read.
- **No tides, waves or currents.** Deltas and coasts are shaped by rivers alone.
- **The crust doesn't answer** to the weight of the water, and sediment isn't pressed together when it falls dry.
- **Thin terraces, drowned flats and walls of 20 to 40 m under water** stay where the sea passed, since nothing under water moves sediment on.
- **The views draw a sea at 0 m.** Until S63 the app, `lmcli tile` and `lmcli detail` refuse a world whose sea moves.

## Tests

| What is checked | Where |
|---|---|
| The curve by hand, a fixed sea, refusals; the sea leaves a ramp and comes back; level and ground moved together; deltas built at the level of their step; the ledger over a cycle; saved and continued runs | `tests/test_sea_level.cpp` |
| Fill, lakes and routing with the sea at -60 m; a fan at another level | `tests/test_depressions.cpp`, `tests/test_flow.cpp`, `tests/test_deltas.cpp` |
| Water made at another level is not used | `tests/test_evolution.cpp` |
| The saved curve and the file's version; refusals in the app and in `lmcli tile` | `tests/test_snapshot.cpp`, `tests/test_world_files.cpp`, `tests/CMakeLists.txt` |
| Second version of the curve, the water and a step while the sea falls and while it rises | `tools/python/check_routing.py`, `tools/python/check_step.py`, on `check-64` with a fall of 120 m |
