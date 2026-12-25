# AF3: the sea keeps a share

With AF2's default a river mouth shut in beside the map's edge built towers up to 13 km high and rows of sand mounds, and the sea was full after 0.4 to 0.6 Myr. AF3 (`IMPLEMENTATION.md`, M4d; `docs/plans/af3-plan.md`) ends a fan that has no sea left to spread to, and lets a share of what reaches a mouth leave the map (`[delta] kept_share`, 0.5 by default). The rules are in `src/sim/deltas.hpp`, THE SHARE and FILL.

**In short (2026-12-16).** No tower and no heap is left in the simulated cells in any step looked at. The 3D view still showed sand mounds along delta fronts, made by the ground it draws between the cells, until S46g mended that the same day (below, The mounds that are drawn). Where no fan is shut in, a share of 1 gives the old results bit for bit. With a share of 0.5 the sea lasts about half as long again, not for good. The mean height and the rivers' cut hardly move.

## How to run it

    cmake --build --preset release
    mkdir -p out/af3
    git show 33a1ba7:configs/default.toml > out/af3/base.toml
    tools/.venv/bin/python -I tools/python/study_coast.py --config out/af3/base.toml

It needs `out/af3/lmcli-before`, the release `lmcli` of commit 10b8b2c. AF2 cannot run the rules enabled by default since S57. Runs are kept in `out/af3/` and not made again; `out/` is not committed. The script's docstring defines every measure. All runs: the pre-S57 default, 100 m cells (512²) unless said otherwise, 1000 yr steps. "Before" is AF2's default.

## Bit for bit

Each step of a "before" walk was also made by the new build at a share of 1 from the same start, and all fields, scalars and ledger lines were compared.

| Walk | Steps | With no fan shut in | Of them the same |
|---|---|---|---|
| `check-64` (64²) | 200 | 195 | 195 |
| Seeds 1 to 6, first 120 steps | 720 | 645 | 645 |
| Seed 1, first 300 steps | 300 | 245 | 245 |
| Seed 1, 150 steps from 500 kyr | 150 | 127 | 127 |
| Seed 1, 150 steps from 2 Myr | 150 | 128 | 128 |

Every step with a shut-in fan differs, as it should. Seed 1's first 120 steps are in two rows, so there are 1400 different steps, 1247 of them without a shut-in fan.

## Heaps

Groups of touching cells that were sea at the start of a step and end it more than 20 m above it; first 120 steps.

| Seed | Before | Share 1, from the same starts | Share 1 | Share 0.5 |
|---|---|---|---|---|
| 1 | 6: 32, 45, 33, 38, 78 and 2460 m | none | none | none |
| 2 | 2: 25 and 34 m | none | none | none |
| 3 | 1: 29 m | none | none | none |
| 4 | none | none | none | none |
| 5 | 1: 22 m | none | none | none |
| 6 | 1: 70 m, 39 cells, at 16 kyr | none | none | none |

In these walks and those of the next section, all 79 steps with a heap or a tower have a shut-in fan when the new build makes them, and every heap reached the row beside the map's edge. So the rule that was changed made all of them, the bay of seed 6 that looks most like the user's picture included. There are 11 heaps here and 10 in the count made before this step (`STATUS.md` at AF2), which was by a throwaway script; the difference was not looked into.

## Towers

Counted step by step as in AF2 (a cell more than 500 m above the usual top).

| Seed 1, from | Steps | Before: with a tower | With a heap | Highest | Share 0.5: towers and heaps |
|---|---|---|---|---|---|
| 0 | 300 | 15 | 23 | 4.4 km | none |
| 500 kyr | 150 | 23 | 23 | 11.1 km | none |
| 2 Myr | 150 | 22 | 22 | 13.5 km | none |

AF2 gave 13 for the first row.

## The sea over time

Cells at or below 0 m that are no lake, % of the map, the map's edge included.

| Share | Seed | Cell m | 0 | 100 | 200 | 300 | 400 | 500 | 600 | 800 | 1000 kyr |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 1 | 200 | 33.9 | 15.7 | 7.9 | 3.2 | 0.4 | 0.4 | 0.4 | 0.3 | 0.3 |
| 0.5 | 1 | 200 | 33.9 | 19.7 | 13.1 | 7.7 | 5.3 | 1.4 | 0.4 | 0.3 | 0.3 |
| 1 | 2 | 200 | 38.2 | 24.4 | 14.6 | 6.0 | 3.7 | 3.0 | 1.7 | 1.0 | 0.5 |
| 0.5 | 2 | 200 | 38.2 | 25.9 | 20.0 | 10.7 | 7.0 | 2.3 | 1.1 | 0.8 | 0.6 |
| 1 | 3 | 200 | 43.7 | 31.3 | 21.8 | 13.1 | 2.9 | 1.7 | 0.8 | 0.7 | 0.5 |
| 0.5 | 3 | 200 | 43.7 | 33.6 | 27.9 | 20.0 | 16.1 | 10.8 | 3.0 | 2.0 | 0.5 |
| 1 | 1 | 100 | 33.8 | 16.5 | 9.1 | 3.7 | 0.2 | 0.2 | 0.2 | 0.2 | 0.2 |
| 0.5 | 1 | 100 | 33.8 | 19.8 | 12.9 | 8.4 | 5.6 | 2.9 | 0.2 | 0.2 | 0.2 |
| 1 | 2 | 100 | 38.2 | 24.6 | 13.1 | 3.7 | 0.9 | 0.7 | 0.6 | 0.4 | 0.3 |
| 0.5 | 2 | 100 | 38.2 | 26.1 | 20.3 | 13.3 | 9.2 | 4.0 | 2.1 | 1.3 | 1.0 |
| 1 | 3 | 100 | 43.7 | 30.5 | 20.9 | 13.7 | 3.3 | 2.6 | 0.3 | 0.3 | 0.3 |
| 0.5 | 3 | 100 | 43.7 | 34.2 | 27.7 | 20.1 | 16.5 | 11.5 | 3.2 | 2.6 | 0.7 |

On seed 1 at 100 m, what is left from 600 kyr on is edge cells only. Half the load does not give twice the time: the sea floor also rises by itself under the uplift map. At 200 m cells seed 2 has slightly less sea with the share of 0.5 than with 1 at 500 to 800 kyr; by then the two worlds have different coasts and rivers.

## Where the load went

Over 1 Myr, 100 m cells, % of what reached the mouths. "Off the edge" is what fans put on edge cells or, shut in, had no sea left for.

| Share | Seed | Reached the mouths, km³ | Kept | Off the edge | Let go by the share | Fans shut in |
|---|---|---|---|---|---|---|
| 1 | 1 | 179 | 78.2 | 21.8 | 0 | 309 |
| 0.5 | 1 | 292 | 44.6 | 5.4 | 50.0 | 216 |
| 1 | 2 | 227 | 70.8 | 29.2 | 0 | 200 |
| 0.5 | 2 | 356 | 42.4 | 7.6 | 50.0 | 147 |
| 1 | 3 | 287 | 78.9 | 21.1 | 0 | 211 |
| 0.5 | 3 | 449 | 47.2 | 2.8 | 50.0 | 100 |

More reaches the mouths at 0.5 because there is a sea, and so mouths, for longer. A share of 1 no longer keeps nearly everything (99.5 % over 500 kyr before AF3, with the defaults of S41b): once the sea is nearly full most fans are shut in.

## Mean height and the rivers' cut

Seed 1, 5 Myr, averaged over the second half as in AF2. The last columns are the cut over the uplift by drainage area.

| Build | Cell m | Mean height m | 0.1–0.3 km² | 0.3–1 | 1–3 | 3–10 | 10–30 | 30–100 |
|---|---|---|---|---|---|---|---|---|
| Before | 200 | 283.5 | 1.038 | 0.996 | 1.004 | 1.031 | 0.976 | 1.045 |
| Share 0.5 | 200 | 279.4 | 1.049 | 1.009 | 1.009 | 1.027 | 1.011 | 1.051 |
| Before | 100 | 289.5 | 0.984 | 0.979 | 1.011 | 1.040 | 0.975 | 1.060 |
| Share 0.5 | 100 | 287.9 | 0.981 | 0.976 | 1.007 | 1.015 | 0.974 | 1.070 |

The mean height is 1.4 and 0.6 % lower, and grows by 3.0 % from 200 to 100 m cells (2.1 % before), inside AF2's 3.6 %. The cut moves by up to 0.035. AF2's reading of D3 stands.

## The mounds that are drawn

Found by the user in 3D after the step was built. On steep delta fronts the 3D view shows a row of mounds, one per cell. The cells there are flat. The drawn ground (`src/detail/ground.hpp`, THE CURVED PIECES) keeps every cell's mean height and has no step at the cell borders. Where a land cell at 1 m lies beside sea 60 m deep, its seaward side falls towards the sea floor, and the rest of it bulges up to keep the mean.

- A straight front with land at 2 m, by the formula: the highest drawn point is 6 m beside sea 20 m deep, 11 m beside 45 m and 17 m beside 80 m. Corners go higher.
- A real front (seed 1, 75 kyr, 100 m cells, `lmcli detail` at level -4, cells 212..236 x 54..72): 27 land cells beside sea over 25 m deep, none higher than 1.9 m, are drawn with tops of 12 m (median) and 27 m (most).
- Whole maps (six seeds, share 0.5, 25 to 100 kyr; the curved pieces alone, without noise and SHORES): 71 to 243 of the 714 to 1751 sandy coast cells under 4 m are drawn over 10 m high, the highest at 65 m. With a share of 1 it is much the same (142 to 310, seeds 1 to 3, 50 to 200 kyr). AF3 neither made nor changed this; it came with S46.
- In the cells themselves, over the first 100 steps of six seeds, no cell that was sea at the start of a step ends it more than 4 m above the median land within 3 cells. Coast cells 4 to 8 m above it do occur: old delta ground that has risen since.

The scripts were throwaway ones (`out/af3/mounds/`, not committed).

Mended by S46g (2026-12-16; DEEP WATER in `src/detail/ground.hpp`), without changing a cell: at the front above no shore cell is drawn more than 1.5 m above the dry cells around it (25.5 m before, with noise and SHORES), and on the six seeds at 25, 50 and 100 kyr at most 3.2 m (25 to 77 m before, with 102 to 386 shore cells a map more than 5 m above).

## Not measured

- 50 and 25 m cells, other time steps, and seeds 2 to 6 beyond 1 Myr. The shut-in rule was tested at two cell sizes on hand-made bays (`tests/test_deltas.cpp`).
- Steps after the first 120 on seeds 2 to 6 were not looked at one by one.
- Whether the coasts look right is for the eye, and no real delta was compared.
