# S30: lakes that fill, against M3's "lake cells never erode"

## What was run

The default map (`configs/default.toml`: 512 x 512 cells of 100 m, seed 1, all edges outlets, k = 1e-5, m = 0.5, n = 1, g = 0, D = 0.01 m2/yr, uplift 1 mm/yr), 300 000 years in steps of 1000 years, saved every 50 000 years. Two builds of the release `lmcli`: `main` (S29, lake cells take nothing) and the S30 branch (lakes keep what reaches them). Lake numbers come from `tools/python/study_lakes.py`, which fills the saved ground the way `sim/depressions.hpp` says (the run's snapshot does not hold the fill).

## Result

| time (kyr) | main: lakes | main: area km2 | main: volume m3 | S30: lakes | S30: area km2 | S30: volume m3 |
|---:|---:|---:|---:|---:|---:|---:|
| 50 | 145 | 25.4 | 3.1e8 | 435 | 8.0 | 2.4e5 |
| 100 | 26 | 3.5 | 2.2e7 | 183 | 3.1 | 1.2e5 |
| 150 | 1 | 0.01 | 2.9e3 | 26 | 0.61 | 1.5e4 |
| 200 | 0 | 0 | 0 | 5 | 0.09 | 8.8e2 |
| 250 | 0 | 0 | 0 | 1 | 0.03 | 2.7e2 |
| 300 | 0 | 0 | 0 | 0 | 0 | 0 |

- On `main`, lakes keep their full depth until their spills are cut down, so at 50 kyr the map holds 3.1e8 m3 of water in 145 lakes.
- With S30, what the rivers bring fills each lake to its spill within the first steps. At 50 kyr the same map has 8 km2 of lakes (a third of the area) holding under 0.1 % of the volume. Those are many small, young lakes, which the next steps fill or drain: they are made as uplift and spill erosion cut new pits.
- The sediment the lakes keep is large at first: 1.0e9 m3 of sediment at 50 kyr (against 1.9e7 on `main`, where nothing is put down with g = 0), falling to 7.5e7 m3 by 300 kyr as rivers cut it out again. The mean ground height is 0.5 to 1 m higher than on `main` throughout.
- Both runs end without lakes at 300 kyr; S30 gets there about 100 kyr later in lake count (26 lakes at 150 kyr against 1) but with almost no volume.

## What this changes in the known limit

"Lake cells never erode" still holds while a cell is water. What changed is that lakes no longer persist at their original depth: they fill, become dry land, and erode.

## Not checked

One map, one seed, g = 0 only. Whether the larger sediment store at 50 kyr is the right size is not checked against anything outside the model.
