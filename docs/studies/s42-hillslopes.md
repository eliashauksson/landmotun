# S42: hillslopes

Run on 2026-12-10, release build, on the development machine. The measures are defined in `tools/python/landform.py`, the variants in `tools/python/study_hillslopes.py`.

## How to run it

    cmake --build --preset release
    tools/.venv/bin/python -I tools/python/study_hillslopes.py
    tools/.venv/bin/python -I tools/python/study_hillslopes.py \
        --variants before chosen before-seed2 chosen-seed2 before-seed3 chosen-seed3

The first makes every variant and writes `out/s42/tables.md`; the second writes `tables-subset.md` and draws `out/s42/hillshades-512.png` and `-256.png` (figures are drawn only for 8 variants or fewer). Elevation tiles come from `out/s36/dem/` (downloaded if missing). A variant is `configs/default.toml` with `k`, `k_sediment`, `hard_k_factor`, `hard_rock_slope`, `D` and the seed all set by the script; everything else is the config's. Each runs 1 Myr at 1000 yr steps, `g = 0`, at 100 m (512 cells) and 200 m (256).

## Targets, set at the start (user)

Against the four unglaciated regions of S36, at both cell sizes:

- hillslope median (S39's measure) at most 1.2 × the top of the real range: ≤ 0.416 at 100 m, ≤ 0.302 at 200 m
- hillslope 95th percentile at most 1.3 × the top: ≤ 0.907 and ≤ 0.789
- mean height and relief inside the real range (100 m: 251 to 1048 m and 653 to 2771 m; 200 m: 251 to 1047 m and 641 to 2739 m)

## The result

**Chosen** (user): `k = 1.25e-5`, `k_sediment = 2.5e-5`, `hard_k_factor = 0.5`, `D = 0.2` m²/yr. Before: 1e-5, 2e-5, 0.2, 0.01. The landslide limits are unchanged. No code changed, so the stages of the plan that needed new laws (a channel head, nonlinear creep) were not built.

All targets are met on seeds 1, 2 and 3 at both cell sizes. Values for seeds 1 / 2 / 3:

| | 100 m before | 100 m chosen | 200 m before | 200 m chosen |
| --- | --- | --- | --- | --- |
| hillslope median | 0.472 / 0.454 / 0.444 | 0.330 / 0.317 / 0.335 | 0.464 / 0.341 / 0.486 | 0.284 / 0.245 / 0.274 |
| hillslope 95th percentile | 1.462 / 1.446 / 1.488 | 0.647 / 0.661 / 0.664 | 1.147 / 1.326 / 1.282 | 0.547 / 0.524 / 0.536 |
| mean height m | 652 / 514 / 568 | 438 / 364 / 371 | 599 / 444 / 519 | 336 / 267 / 281 |
| relief m | 1550 / 1773 / 1671 | 1285 / 1368 / 1334 | 1511 / 1731 / 1635 | 1163 / 956 / 1071 |
| channel steepness `ksn` | 72 / 39 / 57 | 64 / 50 / 52 | 76 / 37 / 56 | 50 / 36 / 40 |

Real: `ksn` 32 to 45 at 100 m, 30 to 48 at 200 m.

## The stages, seed 1

Hillslope median and 95th percentile, mean height and `ksn`, at 100 m / 200 m. "×k" scales both `k` and `k_sediment`; `hf` is `hard_k_factor`, `hs` the hard-rock landslide limit (1.5 where not said).

| variant | change from before | median | p95 | mean m | ksn | targets |
| --- | --- | --- | --- | --- | --- | --- |
| before | | 0.472 / 0.464 | 1.46 / 1.15 | 652 / 599 | 72 / 76 | missed |
| k2.5 | ×2.5 | 0.518 / 0.368 | 1.46 / 1.03 | 373 / 313 | 39 / 36 | missed |
| k3 | ×3 | 0.475 / 0.317 | 1.43 / 0.92 | 311 / 261 | 32 / 28 | missed |
| hf0.5 | ×2.5, hf 0.5 | 0.378 / 0.213 | 0.82 / 0.43 | 182 / 151 | 20 / 20 | height |
| k1.5-hf0.5-hs0.8 | ×1.5, hf 0.5, hs 0.8 | 0.564 / 0.343 | 0.80 / 0.70 | 321 / 258 | 36 / 31 | median |
| d0.1 | the same, D 0.1 | 0.397 / 0.291 | 0.76 / 0.58 | 350 / 269 | 44 / 37 | met |
| d0.3 | the same, D 0.3 | 0.277 / 0.234 | 0.55 / 0.45 | 384 / 286 | 57 / 43 | met |
| d1.0 | the same, D 1 | 0.179 / 0.164 | 0.34 / 0.31 | 427 / 312 | 76 / 55 | met |
| k1.25-d0.2-hs0.8 | ×1.25, hf 0.5, D 0.2, hs 0.8 | 0.329 / 0.284 | 0.65 / 0.55 | 439 / 337 | 64 / 50 | met |
| **chosen** | ×1.25, hf 0.5, D 0.2 | 0.330 / 0.284 | 0.65 / 0.55 | 438 / 336 | 64 / 50 | met |

`out/s42/tables.md` has every variant.

## What each lever did

- **`K` alone** brings `ksn` into range at about ×2.5 but hardly moves the slopes at 100 m: hard rock's steady slope stays above its landslide limit.
- **Softer hard rock** lowers both slope measures, and acts like more `K`: with `K` at ×2.5 the land falls below the real range.
- **The hard-rock limit** cuts the 95th percentile when creep is weak. With `D = 0.2` it changes nothing (last two rows), so it was left at 1.5.
- **Creep** is what brings the median down. It raises mean height and `ksn`.

## Why not `D = 0.1`

It was the smallest creep that met the targets on seed 1, and its `ksn` is in range at both sizes. On seeds 2 and 3 its mean height at 200 m (213 and 224 m) is below the real range.

## Rivers on low ground

S41b's measures, which `K` and `D` also reach. Seeds 1 / 2 / 3:

| | before | chosen |
| --- | --- | --- |
| straight share, 100 m (1 km reaches) % | 7.7 / 17.3 / 16.3 | 4.6 / 16.7 / 21.2 |
| straight share, 200 m (2 km reaches) % | 5.3 / 11.2 / 16.5 | 8.6 / 20.2 / 19.0 |
| crossings per 10 km, 100 m | 3.82 / 3.25 / 2.95 | 3.55 / 3.03 / 2.82 |
| largest river's share %, 100 m | 63 / 77 / 75 | 73 / 79 / 73 |

**At 200 m the straight share rose on all three seeds.** At 100 m it is mixed, and crossings and the largest river's share moved little or for the better. The straight share is also noisy: two variants with equal slopes (`hs0.8` and `chosen`, seed 1, 100 m) give 9.5 and 4.6 %.

## Cost

The diffusion substeps are `ceil(4·D·dt/dx²)`. At 1000 yr steps: 1 at 100 and 50 m, 2 at 25 m, 6 at 12.5 m; 26 at 12.5 m with 5000 yr steps. Ten 1000 yr steps of `lmcli run` at 4096² (12.5 m) took 76.7 s with the old values and 88.4 s with the new (diffusion 3.2 and 14.4 s), peak memory about 3.0 GB in both.

## Limits

- **A calibration, not a prediction.** The values were chosen to give these slopes. `D = 0.2` is far above field values (0.001 to 0.1 m²/yr in S38's research) and stands for gullies and slides below the cell size.
- **Only 100 and 200 m.** The steady slope of a cell that drains only itself is about `U/(K·dx)`, and what creep does goes as `D/dx²`; at other cell sizes the match was not measured.
- **Thin margins:** the 200 m median is 1.13 × the top on seed 1 (limit 1.2), and mean height at 200 m on seed 2 is 267 m (floor 251).
- **Channels** remain steeper than real at 100 m (and on seed 1 at 200 m, 50 against at most 48). `ksn` was not a target.
- **Maps are lower and smoother** than before, and rock layers show less.
- **Not rerun:** the other measures of S36's comparison (hypsometry, drainage density, concavity, Hack), `g > 0`, other time steps, finer cells, and timing at large maps. S43 does these.
- **Old worlds:** `hard_k_factor` is world state, so a saved world keeps 0.2. The app's Load also takes `K` and `D` from the snapshot, so there an old world runs as before. `lmcli run --from` with the new config gives it the new `K` and `D` on 0.2 rock, a pairing that was not tested.
- The ledger closed within its rounding limit in every segment of every run.
