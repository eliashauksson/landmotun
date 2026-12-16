# AF2: the tuned values set again

With rivers and hillsides on separate cells (`[erosion] channel_area_m2`, AF1), S42's values no longer fit: hillslopes come out too steep, and creep's `D = 0.2 m²/yr` is above every published value. This study searches the values again with the rule on (`IMPLEMENTATION.md`, M4d, AF2; `docs/plans/af2-plan.md`).

**State: draft, session 1 of 2 (2026-12-16).** The search and six candidates are done. **No candidate meets every target at 5 Myr.** The recommended one misses the hillslope target alone, at 200 m. The user has not chosen a set yet, and no default has changed. The chosen set's ladders (time step, `k_sediment = k`, seeds at 50 m, cells down to 25 m) belong to session 2.

## How to run it

    cmake --build --preset release
    tools/.venv/bin/python -I tools/python/study_values.py --stage a      # then b, c, more, candidates

Finished segments are not run again. Each run is `out/af2/base.toml` (a copy of `main`'s `configs/default.toml` when the step began) with the searched keys replaced. A stage writes `out/af2/tables-<stage>.md`, which has more measures than the tables here. `out/` is not committed.

## The targets, in the user's order

| | Target |
|---|---|
| a | The mean of cut over uplift (`K A^m S / U`) is 0.90 to 1.10 in every class of drainage area from 0.1 to 100 km², and a halving of the cells changes the mean height by less than 9 %. Both are averaged over the second half of the run |
| b | `ksn` inside the range of the real squares: 32 to 45 at 100 m, 30 to 48 at 200 m |
| c | Hillslope median at most 1.2 times the top of the real range, 95th percentile at most 1.3 times: 0.416 and 0.907 at 100 m, 0.303 and 0.789 at 200 m |
| d | Mean height (251 to 1048 m) and relief (about 650 to 2750 m) inside the real range |
| e | Among sets that meet all four, the lowest `D` |

A set is ranked by the first target it misses, then by how far.

**(a) is not the plan's first wording.** That one took the median at the end of the run, within 5 %. AF1's own ladder fails it at every snapshot but the last, because in layered rock the median follows the share of hard rock that happens to be at the surface. The user approved the mean over time, within 10 %, on 2026-12-15. D3's own 5 % is stricter. The stage tables say which sets meet that too.

**(c) is an upper bound only.** It is S42's target, which was set when slopes were too steep.

## Reading the tables

Seed 1, 1000 yr steps, 2 Myr, read at the end. The columns a to d give the worst measure over its limit, so up to 1.00 is met. Paired figures are at 200 / 100 m. `limit` is the slide limit on soft rock. It stands for a level of three:

| limit | sediment | soft rock | hard rock |
|---|---|---|---|
| 0.8 (today) | 0.6 | 0.8 | 1.5 |
| 0.6 | 0.45 | 0.6 | 1.0 |
| 0.45 | 0.35 | 0.45 | 0.7 |
| 0.35 | 0.28 | 0.35 | 0.57 |
| 0.3 | 0.25 | 0.3 | 0.5 |

`k` is in 1e-5 (`k_sediment` is always 2 `k`), `hard` is `hard_k_factor`, `D` is in m²/yr. Every run of the search balances within 3 % at 2 Myr.

## Stage A: creep and the slide limits

20 sets at 50 000 m².

| Channel area m² | D | limit | k | hard | a | b | c | d | misses | ksn | hillslope median | 95th pct. | mean m | relief m |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 50 000 | 0.4 | 0.45 | 1.25 | 0.5 | 0.53 | 0.98 | 1.09 | 0.91 | c | 35.1 / 33.2 | 0.33 / 0.31 | 0.58 / 0.60 | 275 / 278 | 866 / 901 |
| 50 000 | 0.4 | 0.6 | 1.25 | 0.5 | 0.54 | 0.97 | 1.16 | 0.88 | c | 35.1 / 33.6 | 0.35 / 0.33 | 0.61 / 0.63 | 285 / 289 | 897 / 927 |
| 50 000 | 0.4 | 0.8 | 1.25 | 0.5 | 0.56 | 0.98 | 1.19 | 0.87 | c | 34.9 / 33.1 | 0.36 / 0.34 | 0.70 / 0.77 | 289 / 296 | 957 / 969 |
| 50 000 | 0.2 | 0.45 | 1.25 | 0.5 | 0.51 | 0.95 | 1.46 | 0.87 | c | 34.7 / 34.1 | 0.44 / 0.42 | 0.70 / 0.70 | 290 / 291 | 911 / 937 |
| 50 000 | 0.01 | 0.45 | 1.25 | 0.5 | 0.55 | 0.98 | 1.49 | 0.84 | c | 34.2 / 33.0 | 0.45 / 0.45 | 0.70 / 0.70 | 300 / 303 | 940 / 960 |
| 50 000 | 0.036 | 0.45 | 1.25 | 0.5 | 0.66 | 0.95 | 1.49 | 0.84 | c | 34.2 / 34.0 | 0.45 / 0.45 | 0.70 / 0.70 | 300 / 310 | 958 / 1006 |
| 50 000 | 0.1 | 0.45 | 1.25 | 0.5 | 0.54 | 0.98 | 1.49 | 0.85 | c | 34.9 / 33.2 | 0.45 / 0.45 | 0.70 / 0.70 | 297 / 294 | 944 / 964 |
| 50 000 | 0.2 | 0.6 | 1.25 | 0.5 | 0.55 | 0.97 | 1.72 | 0.83 | c | 34.3 / 33.4 | 0.52 / 0.48 | 0.84 / 0.90 | 303 / 308 | 938 / 1006 |
| 50 000 | 0.2 | 0.8 | 1.25 | 0.5 | 0.55 | 0.96 | 1.88 | 0.79 | c | 34.1 / 33.7 | 0.57 / 0.52 | 0.94 / 1.00 | 320 / 321 | 1056 / 1075 |
| 50 000 | 0.01 | 0.6 | 1.25 | 0.5 | 0.41 | 0.99 | 1.98 | 0.75 | c | 34.5 / 32.9 | 0.60 / 0.60 | 1.00 / 1.00 | 334 / 333 | 1091 / 1093 |
| 50 000 | 0.036 | 0.6 | 1.25 | 0.5 | 0.42 | 0.97 | 1.98 | 0.76 | c | 34.2 / 33.5 | 0.60 / 0.60 | 1.00 / 1.00 | 329 / 332 | 1082 / 1072 |
| 50 000 | 0.1 | 0.6 | 1.25 | 0.5 | 0.41 | 0.98 | 1.98 | 0.79 | c | 34.2 / 33.1 | 0.60 / 0.60 | 1.00 / 1.00 | 321 / 317 | 1046 / 1030 |
| 50 000 | 0.1 | 0.8 | 1.25 | 0.5 | 0.45 | 0.99 | 2.63 | 0.73 | c | 34.1 / 32.9 | 0.80 / 0.74 | 1.26 / 1.38 | 343 / 345 | 1083 / 1153 |
| 50 000 | 0.036 | 0.8 | 1.25 | 0.5 | 0.44 | 0.99 | 2.64 | 0.69 | c | 34.3 / 32.8 | 0.80 / 0.80 | 1.50 / 1.50 | 367 / 365 | 1156 / 1211 |
| 50 000 | 0.01 | 0.8 | 1.25 | 0.5 | 0.54 | 0.99 | 2.84 | 0.68 | c | 34.3 / 32.9 | 0.86 / 0.80 | 1.50 / 1.50 | 378 / 372 | 1176 / 1186 |
| 50 000 | 0.4 | 0.3 | 1.25 | 0.5 | 1.01 | 0.98 | 0.94 | 0.96 | a | 35.3 / 33.0 | 0.28 / 0.28 | 0.50 / 0.50 | 265 / 262 | 819 / 829 |
| 50 000 | 0.1 | 0.3 | 1.25 | 0.5 | 1.09 | 0.97 | 0.99 | 0.92 | a | 34.4 / 33.6 | 0.30 / 0.30 | 0.50 / 0.50 | 272 / 274 | 872 / 878 |
| 50 000 | 0.036 | 0.3 | 1.25 | 0.5 | 1.09 | 0.98 | 0.99 | 0.93 | a | 34.7 / 33.1 | 0.30 / 0.30 | 0.50 / 0.50 | 274 / 271 | 906 / 902 |
| 50 000 | 0.01 | 0.3 | 1.25 | 0.5 | 1.09 | 0.99 | 0.99 | 0.92 | a | 34.4 / 32.8 | 0.30 / 0.30 | 0.50 / 0.50 | 273 / 273 | 888 / 900 |
| 50 000 | 0.2 | 0.3 | 1.25 | 0.5 | 1.16 | 0.96 | 0.99 | 0.93 | a | 34.4 / 33.8 | 0.30 / 0.30 | 0.50 / 0.50 | 269 / 271 | 868 / 870 |

- Only (c) and, narrowly, (a) part the sets. `ksn` and the mean height are in the real range everywhere.
- **The slide limit sets the hillslope.** With `D` up to 0.1 the median is at or near the soft rock's limit. Creep lowers it clearly only from `D = 0.2` up, and even `D = 0.4` does not bring today's limits inside (c).
- The lowest limits meet (c) at every `D`. They miss (a) in one class: rivers of 0.1 to 0.3 km² at 100 m cut 0.884 to 0.899 of their uplift, where 0.90 is asked.
- 200 m cells decide (c): the real median there is at most 0.252, and every hillside is one cell long.

## Stage B: a larger channel area

The three best of A.

| Channel area m² | D | limit | k | hard | a | b | c | d | misses | ksn | hillslope median | 95th pct. | mean m | relief m |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 100 000 | 0.4 | 0.45 | 1.25 | 0.5 | 0.96 | 0.96 | 1.21 | 0.90 | c | 34.8 / 33.7 | 0.37 / 0.35 | 0.61 / 0.65 | 278 / 285 | 859 / 892 |
| 100 000 | 0.4 | 0.6 | 1.25 | 0.5 | 1.11 | 0.97 | 1.30 | 0.87 | a, c | 34.2 / 33.5 | 0.39 / 0.38 | 0.67 / 0.74 | 290 / 304 | 916 / 942 |
| 100 000 | 0.4 | 0.8 | 1.25 | 0.5 | 1.36 | 0.93 | 1.35 | 0.84 | a, c | 34.3 / 34.7 | 0.41 / 0.40 | 0.79 / 0.80 | 298 / 317 | 938 / 982 |
| 200 000 | 0.4 | 0.45 | 1.25 | 0.5 | 3.35 | 0.96 | 1.35 | 0.85 | a, c | 34.2 / 33.8 | 0.41 / 0.40 | 0.69 / 0.70 | 296 / 306 | 907 / 930 |
| 200 000 | 0.4 | 0.6 | 1.25 | 0.5 | 4.58 | 0.97 | 1.51 | 0.79 | a, c | 34.9 / 33.4 | 0.46 / 0.45 | 0.81 / 0.85 | 319 / 335 | 957 / 985 |
| 200 000 | 0.4 | 0.8 | 1.25 | 0.5 | 5.28 | 0.95 | 1.62 | 0.74 | a, c | 35.5 / 34.0 | 0.49 / 0.49 | 0.92 / 0.96 | 340 / 363 | 1103 / 1106 |

A larger area makes the hillsides longer. With creep in charge they get steeper, so (c) gets worse. The small rivers now cut more than their uplift: at 200 000 m² by 23 to 53 % in the 0.1 to 0.3 km² class.

## More: five sets between the tried values

| Channel area m² | D | limit | k | hard | a | b | c | d | misses | ksn | hillslope median | 95th pct. | mean m | relief m |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 100 000 | 0.01 | 0.3 | 1.25 | 0.5 | 0.71 | 0.97 | 0.99 | 0.92 | none | 34.4 / 33.3 | 0.30 / 0.30 | 0.50 / 0.50 | 274 / 277 | 895 / 900 |
| 100 000 | 0.2 | 0.3 | 1.25 | 0.5 | 0.77 | 0.97 | 0.99 | 0.93 | none | 34.3 / 33.4 | 0.30 / 0.30 | 0.50 / 0.50 | 271 / 271 | 868 / 847 |
| 100 000 | 0.4 | 0.3 | 1.25 | 0.5 | 0.75 | 0.96 | 0.99 | 0.96 | none | 34.2 / 33.7 | 0.30 / 0.29 | 0.50 / 0.50 | 261 / 265 | 815 / 845 |
| 50 000 | 0.4 | 0.35 | 1.25 | 0.5 | 0.74 | 0.97 | 1.01 | 0.94 | c | 34.9 / 33.3 | 0.31 / 0.29 | 0.54 / 0.55 | 272 / 267 | 868 / 843 |
| 200 000 | 0.01 | 0.3 | 1.25 | 0.5 | 1.60 | 0.94 | 0.99 | 0.90 | a | 34.6 / 34.5 | 0.30 / 0.30 | 0.50 / 0.50 | 279 / 288 | 883 / 911 |

- `D = 0.01`, limit 0.3, at 100 000 and 200 000 m²: at 50 000 m² this set missed (a) because its small rivers cut too little, and a larger area changes just that class. At 100 000 m² it meets every target at 2 Myr. At 200 000 m² it overshoots.
- `D = 0.4`, limit 0.35: between a set that missed (c) and one that missed (a). It misses (c) by 1 %.
- `D = 0.2` and `D = 0.4` at 100 000 m², limit 0.3: the first set that met all, with more creep. Both meet all at 2 Myr too.

## Stage C: `k` and the hard rock

Stage C took the two best of all sets searched by then, so one is from More and not from A or B as the plan says.

| Channel area m² | D | limit | k | hard | a | b | c | d | misses | ksn | hillslope median | 95th pct. | mean m | relief m |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 50 000 | 0.4 | 0.45 | 1 | 0.5 | 0.56 | 0.90 | 1.16 | 0.76 | c | 42.5 / 40.6 | 0.35 / 0.34 | 0.62 / 0.64 | 329 / 334 | 1108 / 1068 |
| 100 000 | 0.01 | 0.3 | 1.25 | 0.7 | 0.52 | 1.03 | 0.99 | 1.02 | b, d | 32.7 / 31.6 | 0.30 / 0.30 | 0.50 / 0.50 | 249 / 247 | 773 / 766 |
| 50 000 | 0.4 | 0.45 | 1.25 | 0.7 | 0.37 | 1.03 | 1.09 | 1.07 | b, c, d | 32.7 / 31.5 | 0.33 / 0.32 | 0.52 / 0.55 | 236 / 241 | 763 / 787 |
| 50 000 | 0.4 | 0.45 | 1.5 | 0.5 | 0.52 | 1.14 | 1.06 | 1.06 | b, c, d | 28.6 / 28.4 | 0.32 / 0.30 | 0.55 / 0.57 | 237 / 239 | 776 / 756 |
| 100 000 | 0.01 | 0.3 | 1.5 | 0.5 | 0.81 | 1.15 | 0.99 | 1.04 | b, d | 29.2 / 28.2 | 0.30 / 0.30 | 0.50 / 0.50 | 242 / 252 | 800 / 849 |
| 50 000 | 0.4 | 0.45 | 1.25 | 0.35 | 1.08 | 0.91 | 1.08 | 0.78 | a, c | 37.2 / 35.7 | 0.33 / 0.31 | 0.66 / 0.65 | 329 / 322 | 1129 / 1105 |
| 100 000 | 0.01 | 0.3 | 1 | 0.5 | 1.31 | 0.93 | 0.99 | 0.78 | a | 42.1 / 41.7 | 0.30 / 0.30 | 0.50 / 0.50 | 326 / 324 | 1041 / 1008 |
| 100 000 | 0.01 | 0.3 | 1.25 | 0.35 | 1.98 | 0.93 | 0.99 | 0.80 | a | 35.8 / 34.8 | 0.30 / 0.30 | 0.50 / 0.50 | 323 / 314 | 1112 / 1033 |

Today's `k = 1.25e-5` and `hard_k_factor = 0.5` stay the best, on seed 1. More erosion (`k = 1.5e-5`, `hard = 0.7`) takes `ksn` below the real range at 100 m or at both sizes, and the mean height with it. Less erosion (`k = 1.0e-5`, `hard = 0.35`) gives a higher land well inside (b) and (d), but at `D = 0.01` the small rivers then cut 13 to 20 % too little.

## The candidates, to 5 Myr

The three sets that met every target in the search: 100 000 m², limit 0.3, `k = 1.25e-5`, `hard = 0.5`, with `D` 0.01, 0.2 and 0.4. Each ran on three seeds at 200 and 100 m, and on seed 1 at 50 m. (a) is averaged over 3 to 5 Myr.

**None of them meets every target at 5 Myr.** A column up to 1.00 is met. `a` is given on 200 and 100 m, so that the seeds compare, and with 50 m beside it.

| D | seed | a, 200 and 100 m | a, with 50 m | b | c | d | misses |
|---|---|---|---|---|---|---|---|
| 0.01 | 1 | 1.07 | 1.42 | 0.95 | 0.99 | 0.98 | a |
| 0.01 | 2 | 1.08 | | 1.03 | 0.99 | 0.97 | a, b |
| 0.01 | 3 | 1.03 | | 1.20 | 1.06 | 0.98 | a, b, c |
| 0.2 | 1 | 1.02 | 1.42 | 0.96 | 0.99 | 0.99 | a |
| 0.2 | 2 | 1.12 | | 1.00 (just over) | 0.99 | 0.98 | a, b |
| 0.2 | 3 | 1.25 | | 1.07 | 0.99 | 1.01 | a, b, d |
| 0.4 | 1 | 1.03 | 1.42 | 0.96 | 0.99 | 1.02 | a, d |
| 0.4 | 2 | 0.98 | | 1.06 | 0.99 | 1.01 | b, d |
| 0.4 | 3 | 1.05 | | 1.05 | 0.99 | 1.06 | a, b, d |

Mean cut over uplift in the two classes of small rivers:

| | 0.1 to 0.3 km², at 200 / 100 / 50 m | 0.3 to 1 km², at 200 / 100 / 50 m |
|---|---|---|
| `D = 0.01`, seed 1 | 0.991 / 0.945 / 0.906 | 0.970 / 0.893 / 0.8582 |
| `D = 0.2`, seed 1 | 0.985 / 0.941 / 0.909 | 0.984 / 0.898 / 0.8581 |
| `D = 0.4`, seed 1 | 0.989 / 0.945 / 0.908 | 0.976 / 0.897 / 0.8579 |
| seeds 2 and 3, all `D` | 0.939 to 0.972 / 0.899 to 0.918 | 0.942 to 0.977 / 0.875 to 0.903 |

- **(a) fails in the small rivers, and more on finer cells.** Larger rivers stay within 10 % but for one figure (1.104 at 30 to 100 km², 50 m, `D = 0.01`). The other half of (a) holds: the mean height changes by at most 3 % with a halving.
- **The low slide limits look like the reason, but that is not shown.** `D` hardly matters. In the search, at 50 000 m² and `D = 0.4`, the cut of the smallest class at 100 m rises with the limit: 0.899 at 0.3, 0.926 at 0.35, 0.964 at 0.45. And AF1's set, with today's limits, stays within 6 % at 5 Myr on all three cell sizes.
- **Low limits are not the whole reason.** The 0.1 to 0.3 km² class falls with finer cells in AF1's set too (1.05, 1.00, 0.94), so that set may reach 0.90 at 25 m. Session 2's run at 25 m should look at this class.
- **The search was too short to see it.** At 2 Myr on seed 1 the same class stood at 0.923 to 0.929 at 100 m, inside the 10 %.
- **`ksn` depends on the seed:** 34 to 35 on seed 1, 31 to 33 on seed 2, 27 to 32 on seed 3. The old rule with the old values differs between seeds too (64, 50 and 52 at 100 m, at 1 Myr), so this is the land of the seed and not these sets. The search saw seed 1 alone.
- **The mean height is at the foot of the real range:** 237 to 261 m, where the lowest real square has 251 m.
- **The hillslope match is the limit itself.** The median is 0.29 to 0.32 because soft rock may stand at 0.3. It says little about whether the hillsides are right. At 200 m it is above every real square (0.163 to 0.252) and passes by the factor 1.2 alone.
- **The hillsides look artificial.** In the hillshades at 100 m (`out/af2/hillshades-512.png`) the three have flat faces with zigzag edges along the grid, most at `D = 0.01`. The two maps with today's limits do not, and the three sets below show little of it.
- Balance at 5 Myr is 0.983 to 1.018. No run reached the sweep limit. 19 of the 210 snapshots hold a tower at a river mouth (`STATUS.md`, Open questions); relief is measured without them.

## Three more candidates

Since sets that miss only (c) rank above the three, the user had three of them run the same way (2026-12-16): 50 000 m², `D = 0.4`, limits 0.45, 0.6 and 0.8 (today's). Beside them, AF1's set: 50 000 m² with today's values (`D = 0.2`, limit 0.8), which has seed 1 only.

| limit | seed | a, 200 and 100 m | a, with 50 m | b | c | d | misses |
|---|---|---|---|---|---|---|---|
| 0.45 | 1 | 0.71 | 1.29 | 0.95 | 1.11 | 0.97 | a, c |
| 0.45 | 2 | 1.08 | | 1.01 | 1.12 | 0.98 | a, b, c |
| 0.45 | 3 | 1.02 | | 1.18 | 1.08 | 1.01 | a, b, c, d |
| 0.6 | 1 | 0.65 | 1.07 | 0.95 | 1.18 | 0.93 | a, c |
| 0.6 | 2 | 0.74 | | 1.07 | 1.19 | 0.96 | b, c |
| 0.6 | 3 | 0.65 | | 1.16 | 1.13 | 0.98 | b, c |
| **0.8** | 1 | 0.60 | **0.81** | 0.96 | 1.20 | 0.91 | c |
| 0.8 | 2 | 0.67 | | 1.05 | 1.21 | 0.94 | b, c |
| 0.8 | 3 | 0.58 | | 1.11 | 1.15 | 0.97 | b, c |
| AF1's set | 1 | 0.59 | 0.59 | 0.98 | 1.96 | 0.83 | c |

Their smallest rivers (0.1 to 0.3 km²), where (a) is decided, on seed 1:

| | 200 m | 100 m | 50 m |
|---|---|---|---|
| `D = 0.4`, limit 0.45 | 1.032 | 0.929 | 0.871 |
| `D = 0.4`, limit 0.6 | 1.037 | 0.970 | 0.893 |
| `D = 0.4`, limit 0.8 | 1.038 | 0.984 | 0.919 |
| `D = 0.2`, limit 0.8 (AF1's) | 1.052 | 0.998 | 0.941 |

- **The higher the slide limit, the better (a) holds,** at every cell size. This is now seen at 5 Myr too. Why is still not shown.
- **Limit 0.45 fails (a)** at 50 m, and at 100 m on seeds 2 and 3.
- **Limit 0.6 fails (a) by 0.007 in one class at 50 m** (0.893, 0.90 asked), and meets it at 200 and 100 m on all three seeds.
- **Limit 0.8 meets (a)** at all three cell sizes, and at 200 and 100 m on all three seeds.
- **All three miss (c) at 200 m only.** AF1's set misses it at 100 m too (median 0.53, 0.416 allowed).
- **By the order, `D = 0.4` with limit 0.8 is the best set that has been run to 5 Myr.** Only it and AF1's set keep (a) on all three cell sizes, and it misses (c) by 20 % where AF1's misses it by 96 %.
- With limit 0.45, seed 1's last snapshot at 100 m holds a tower 9.7 km high at a river mouth, with a lake behind it (it shows in the hillshades). Of the six candidates' 420 snapshots, 49 hold one.

## Recommendation (Claude, not decided)

**50 000 m², `D = 0.4`, today's slide limits (0.6 / 0.8 / 1.5), `k = 1.25e-5`, `hard_k_factor = 0.5`:** `a50-k1.25-d0.4-h0.5-s0.8`. Against today's default it changes two values, `channel_area_m2` from 0 to 50 000 and `D` from 0.2 to 0.4.

On seed 1 it meets (a), (b) and (d), and misses (c) at 200 m alone, by 20 %. What it costs:

- **`D` is further from the published values** (0.0001 to 0.016 in the field, up to 0.1 in other models). The order puts (e) last, and no set with `D` at 0.1 or less comes near (c) without the low limits that break (a): `D = 0.1` has 1.98 at limit 0.6.
- **`ksn` is below the real range on seeds 2 and 3** (31 and 29 at 100 m, 32.4 asked), as with every candidate. `k = 1.0e-5` would give room (`ksn` 41 at limit 0.45), but it was searched on seed 1 only.
- **At 25 m (a) may fail:** the smallest rivers fall from 0.984 to 0.919 between 100 and 50 m. Session 2's run at 25 m will show it.
- **D3's own 5 % is not met** by this set or any other candidate. Session 2 takes up D3's wording.

## Not checked

- Why the small rivers cut less than their uplift under low limits.
- Any set but the six candidates and AF1's at 5 Myr; any set but the six on seeds 2 and 3; 50 m cells on seeds 2 and 3.
- Other time steps, `k_sediment = k`, and 25 m cells: session 2, for the chosen set.
