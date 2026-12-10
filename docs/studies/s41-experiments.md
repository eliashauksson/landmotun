# S41: the two experiments before building

Run on 2026-12-10, release build, on the development machine. The measures are S39's (`s39-plains.md`, `tools/python/landform.py`); the cases are in the docstring of `tools/python/study_deposition.py`.

## How to run it

    cmake --build --preset release
    tools/.venv/bin/python -I tools/python/study_deposition.py [--rough-lmcli out/s41/lmcli-rough]

32 runs, about 50 GB under `out/s41/runs/`. `--rough-lmcli` needs a binary with the throwaway patch below, built and then reverted; it is not in the code. Without it, only (a) runs.

## Target

Set at the start (user, 2026-12-10), on the default config at 100 m and 1 Myr:

1. River cells on low ground on straight reaches of 1 km: from 15 % to **8 % or less**, and the mean over seeds 1 to 3 from 22 % to **10 % or less**.
2. Crossings per 10 km do not rise (3.9 now).
3. The largest river's share stays at 48 % or more.

## Finding

**Roughness on the delta surface straightens fewer rivers at every time step without adding crossings. Deposition on land (`g = 1`) does about as well at 1000 yr but not at other steps, and adds crossings.** Neither makes rivers merge much more. The baseline repeats S39's runs: 15 %, 3.86 crossings and 56 % at the config's seed, and its numbers for seeds 2 and 3.

| 100 m, 1 Myr, 1000 yr | straight %, seeds 1 / 2 / 3 | mean | crossings per 10 km, mean of 3 |
| --- | --- | --- | --- |
| now (`g = 0`) | 15 / 19 / 31 | 22 | 3.56 |
| `g = g_sediment = 1` | 8 / 14 / 13 | 12 | 4.28 |
| roughness 1 | 7 / 18 / 24 | 16 | 3.24 |
| roughness 3 | 8 / 17 / 16 | 14 | 3.34 |
| roughness 10 | 10 / - / - | - | - |
| real plains | 0 to 14 | | 1.0 to 1.9 |

- **The straight lines depend strongly on the time step,** which S39 did not see (it ran 1000 yr). At 100 m and 1 Myr, 100, 500, 1000 and 5000 yr give 39, 23, 15 and 20 %. At 100 yr long parallel diagonals cover the slopes above the plains: 23 % of river cells off low ground are straight, against 5 % at 1000 yr. Why shorter steps give straighter rivers was not established.
- **Most are former sea.** At 100 yr, 97 % of the straight river cells (low ground or not) were sea earlier in the run; at 500, 1000 and 5000 yr, 82 to 86 %. River cells on ground never sea are straight at 3 to 6 % at every step. So the cause is S39's delta cones, including those since uplifted out of "low ground". (From a throwaway analysis of the same snapshots, not in the script.)
- **Deposition on land (a)** helps only at some steps: straight 42, 26, 8 and 16 % at 100, 500, 1000 and 5000 yr, and 33 to 58 % at 200 m. At the config's seed and step it meets the first number but raises crossings from 3.9 to 5.4. Exported rock still grows with the step (309 to 390 km3 from 500 to 5000 yr, +26 %, as the time-step step found). No step was refused (at most 11 passes); a run takes about 30 % longer.
- **Roughness (b), ratio 3,** at 100, 500, 1000 and 5000 yr gives 6, 9, 8 and 10 %, so the pattern's dependence on the step mostly goes. At 200 m: 40 to 19 % (1000 yr) and 42 to 15 % (100 yr). Mean height and exported rock hardly change. At 1 Myr low ground changes by up to 11 % (seed 2, ratio 1); at 600 kyr by up to 17 % (the same case), and lakes differ much: 27.8 to 2.6 km2 with the config's seed at 1000 yr, 35.4 to 5.0 km2 on seed 3, but little at 100 and 500 yr (31.9 to 32.9, 27.6 to 24.7). The patch's cost cannot be told from the run times, which were taken with several runs side by side (1573 and 1371 s at 100 yr, 58 and 64 s at 5000 yr).
- **Targets:** roughness 1 and 3 meet 1 for the config's seed and meet 2 (mean of 3) and 3. **The seed mean of 10 % is missed** (14 to 16 %).
- **What is left** on seeds 2 and 3 with roughness is long straight reaches across the middle of wide filled bays; 390 of 407 straight low-ground cells (seed 3) and 384 of 462 (seed 2) are delta. They may be creases where the cones of two mouths meet (inference, not checked).
- **Merging:** the largest river's share rises a little with roughness (56 to 63 or 71 %, 76 to 77 or 78 %, 68 to 73 or 75 %) and crossings stay near where they were. Roughness bends rivers; it does not gather them. **M4b's check, fewer rivers side by side, is not moved by either experiment.**
- **Read the straight share with care for roughness:** noise at the cell's own size forces changes of direction, which is what the measure counts. Sinuosity over 5 km also rises, at the config's seed and ratio 3 from 1.335 to 1.405, a little above the real plains' 1.29 to 1.37.

## Recommendation

**Build the roughness as S41's method, at ratio 3, and treat merging as a step of its own** (method 2 or 3). Ratio 3 is the one checked across time steps and cell sizes. It is not one of the step's methods 1 to 3, it is S38's "roughness on fresh surfaces", and the step text called experiment (b) not a feature: this is the user's decision.

- **What it gives:** straight rivers on former sea floor down to about the level of ground never sea at the config's seed, and little dependence of that on the step.
- **What it does not give:** the seed target (14 % against 10 %), or fewer rivers side by side.
- **What building it takes:** a change to the SHAPE definition (`sim/deltas.hpp`) and its second version (`step_fills.py`, with the same hash bit for bit), a config key in every file of `configs/` (0 keeps today's bits), a `check_step.py` case and the model card.
- **The step's symmetry test** ("symmetric under rotations and mirrors") can only hold for the rule given the offsets: a test would have to supply them, turned with the ground. Offsets hashed from the cell index do not turn with it.

Method 1 is not recommended: it depends on the step, adds crossings and costs about 30 % more time.

## By eye

The user compared the saved worlds at 1 Myr and 100 m in the app (2026-12-10), without and with roughness 3: at 1000 yr the rough one looks a little better but still has some straight lines; at 100 yr the difference is big, with a few longer diagonals left.

## The throwaway patch

In `apply_deltas` (`src/sim/evolution.cpp`): `fill_deltas` is given the bedrock lowered by a fixed offset per cell, so fans come to rest at the cone plus the offset. The offset is uniform in ±`ratio * topset_slope * dx` (ratio 1: ±0.1 m at 100 m), from a hash of the cell index; the ratio is read from `LM_ROUGH`. Only sediment is written, with the volume `fill_deltas` places, so the ledger closes as before. With ratio 0 the fields are bit-identical to `main`'s. Apply with `git apply` on the commit that adds this file:

    diff --git a/src/sim/evolution.cpp b/src/sim/evolution.cpp
    index 5b59cf0..a30c486 100644
    --- a/src/sim/evolution.cpp
    +++ b/src/sim/evolution.cpp
    @@ -3,11 +3,13 @@
     #include <algorithm>
     #include <cmath>
     #include <cstddef>
    +#include <cstdlib>
     #include <limits>
     #include <optional>
     #include <stdexcept>
     #include <utility>
     
    +#include "core/rng.hpp"
     #include "core/units.hpp"
     #include "sim/deltas.hpp"
     #include "sim/depressions.hpp"
    @@ -419,8 +421,17 @@ void apply_lakes(World& world, const PreparedStep& step, StepReport& report) {
     // (sim/deltas.hpp).
     void apply_deltas(World& world, PreparedStep& step, const BoundaryConfig& boundary,
                       const DeltaConfig& delta, StepReport& report) {
    -    const DeltaFill filled = fill_deltas(step.mouths, step.fill(), boundary, delta,
    -                                         world.bedrock, world.sediment);
    +    // THROWAWAY (S41 experiment b), never merged: the fans see the bedrock lowered
    +    // by a fixed offset per cell, so they come to rest at the cone plus it.
    +    const char* env = std::getenv("LM_ROUGH");
    +    const double amplitude =
    +        (env ? std::atof(env) : 0.0) * delta.topset_slope * world.bedrock.dx();
    +    Field2D<double> seen = world.bedrock;
    +    for (std::size_t c = 0; c < seen.size(); ++c) {
    +        seen.values()[c] -= amplitude * (2.0 * u64_to_unit_double(splitmix64_mix(c + 1)) - 1.0);
    +    }
    +    const DeltaFill filled =
    +        fill_deltas(step.mouths, step.fill(), boundary, delta, seen, world.sediment);
         report.delta_m3 = filled.placed_m3;
         report.delta_export_m3 = filled.export_m3;
         // The ledger takes what the fans keep off its outputs, so its terms there

The plan said to add volume-neutral noise to each step's fresh deposit. That would random-walk and be capped by the small deposit of one step, so it was changed to the fixed offset. Lake fills have no roughness.

## Not tested

- Methods 2 (fills from the inlets) and 3 (spreading deposits).
- Roughness together with deposition, on lake fills, or with a correlated (not white) noise.
- Roughness at ratios other than 1, 3 and 10, and at 50 m.
- One set of rates, one map size in km. Every run's rock and water ledgers closed (`lmcli` fails otherwise).

## (a) Deposition on land

### 1000 kyr

| case | straight 1 km % | the same off low ground % | crossings per 10 km | largest river's share % | sinuosity | low ground km2 | lakes km2 | mean height m | exported km3 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| g0-dt100-n512 | 39 | 23 | 3.84 | 72 | 1.326 | 213 | 0.3 | 650.6 | 489 |
| g1-dt100-n512 | 42 | 24 | 4.31 | 65 | 1.132 | 181 | 0.8 | 721.1 | 305 |
| g0-dt500-n512 | 23 | 4 | 4.14 | 68 | 1.353 | 212 | 1.5 | 651.2 | 488 |
| g1-dt500-n512 | 26 | 4 | 6.00 | 57 | 1.152 | 180 | 3.8 | 720.4 | 309 |
| g0-dt1000-n512 | 15 | 5 | 3.86 | 56 | 1.335 | 210 | 1.4 | 650.3 | 490 |
| g1-dt1000-n512 | 8 | 3 | 5.43 | 57 | 1.247 | 179 | 8.6 | 716.8 | 322 |
| g0-dt5000-n512 | 20 | 10 | 3.61 | 63 | 1.275 | 213 | 7.2 | 649.2 | 494 |
| g1-dt5000-n512 | 16 | 8 | 4.98 | 62 | 1.252 | 182 | 32.7 | 695.7 | 390 |
| g0-dt100-n256 | 42 | 37 | 3.34 | 64 | 1.260 | 227 | 0.7 | 597.0 | 628 |
| g1-dt100-n256 | 56 | 39 | 4.30 | 65 | 1.151 | 191 | 0.1 | 697.8 | 366 |
| g0-dt500-n256 | 44 | 33 | 4.26 | 63 | 1.189 | 229 | 2.2 | 597.8 | 626 |
| g1-dt500-n256 | 58 | 30 | 3.61 | 69 | 1.170 | 190 | 0.1 | 698.5 | 365 |
| g0-dt1000-n256 | 40 | 24 | 3.85 | 59 | 1.231 | 229 | 1.6 | 597.0 | 628 |
| g1-dt1000-n256 | 52 | 22 | 3.67 | 70 | 1.159 | 190 | 0.4 | 697.7 | 367 |
| g0-dt5000-n256 | 29 | 26 | 4.07 | 65 | 1.284 | 230 | 6.2 | 595.6 | 633 |
| g1-dt5000-n256 | 33 | 21 | 4.47 | 55 | 1.248 | 193 | 13.4 | 685.8 | 405 |
| g0-dt1000-n512-seed2 | 19 | 6 | 3.08 | 76 | 1.298 | 369 | 3.5 | 511.1 | 738 |
| g1-dt1000-n512-seed2 | 14 | 6 | 3.24 | 73 | 1.249 | 335 | 14.1 | 611.5 | 475 |
| g0-dt1000-n512-seed3 | 31 | 5 | 3.75 | 68 | 1.254 | 428 | 4.1 | 568.1 | 397 |
| g1-dt1000-n512-seed3 | 13 | 3 | 4.17 | 69 | 1.243 | 372 | 35.4 | 642.3 | 237 |

### 600 kyr

| case | straight 1 km % | the same off low ground % | crossings per 10 km | largest river's share % | sinuosity | low ground km2 | lakes km2 | mean height m | exported km3 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| g0-dt100-n512 | 49 | 20 | 5.21 | 58 | 1.235 | 192 | 31.9 | 491.0 | 158 |
| g1-dt100-n512 | 44 | 20 | 6.48 | 43 | 1.233 | 118 | 0.7 | 529.5 | 100 |
| g0-dt500-n512 | 25 | 3 | 4.82 | 57 | 1.283 | 199 | 27.6 | 490.0 | 158 |
| g1-dt500-n512 | 18 | 3 | 6.98 | 42 | 1.349 | 115 | 1.9 | 528.7 | 102 |
| g0-dt1000-n512 | 13 | 5 | 4.80 | 55 | 1.364 | 192 | 27.8 | 490.7 | 159 |
| g1-dt1000-n512 | 10 | 2 | 6.61 | 37 | 1.295 | 108 | 4.2 | 526.9 | 108 |
| g0-dt5000-n512 | 13 | 10 | 3.84 | 50 | 1.342 | 205 | 26.8 | 485.8 | 160 |
| g1-dt5000-n512 | 12 | 6 | 6.77 | 44 | 1.289 | 123 | 20.1 | 510.1 | 135 |
| g0-dt100-n256 | 44 | 35 | 3.28 | 64 | 1.253 | 253 | 0.6 | 452.6 | 216 |
| g1-dt100-n256 | 57 | 38 | 6.07 | 55 | 1.175 | 135 | 0.1 | 515.2 | 122 |
| g0-dt500-n256 | 46 | 29 | 3.69 | 64 | 1.243 | 261 | 1.5 | 451.7 | 216 |
| g1-dt500-n256 | 53 | 27 | 6.43 | 40 | 1.204 | 134 | 0.4 | 515.6 | 121 |
| g0-dt1000-n256 | 38 | 23 | 3.98 | 66 | 1.232 | 257 | 0.8 | 451.7 | 216 |
| g1-dt1000-n256 | 37 | 20 | 5.61 | 36 | 1.239 | 132 | 0.2 | 514.9 | 123 |
| g0-dt5000-n256 | 31 | 25 | 4.21 | 62 | 1.309 | 255 | 3.0 | 450.9 | 218 |
| g1-dt5000-n256 | 25 | 22 | 4.27 | 56 | 1.260 | 136 | 9.8 | 507.2 | 139 |
| g0-dt1000-n512-seed2 | 9 | 7 | 3.32 | 76 | 1.386 | 365 | 3.6 | 414.0 | 262 |
| g1-dt1000-n512-seed2 | 10 | 7 | 4.28 | 64 | 1.331 | 286 | 42.7 | 485.3 | 138 |
| g0-dt1000-n512-seed3 | 17 | 5 | 4.79 | 61 | 1.331 | 317 | 35.4 | 457.3 | 104 |
| g1-dt1000-n512-seed3 | 10 | 3 | 4.07 | 65 | 1.336 | 159 | 12.6 | 515.0 | 69 |

## (b) Roughness on the delta surface

### 1000 kyr

| case | straight 1 km % | the same off low ground % | crossings per 10 km | largest river's share % | sinuosity | low ground km2 | lakes km2 | mean height m | exported km3 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| g0-dt1000-n512 | 15 | 5 | 3.86 | 56 | 1.335 | 210 | 1.4 | 650.3 | 490 |
| g0-dt1000-n512-rough1 | 7 | 3 | 3.52 | 71 | 1.375 | 210 | 2.5 | 651.3 | 487 |
| g0-dt1000-n512-rough3 | 8 | 2 | 3.82 | 63 | 1.405 | 210 | 1.9 | 651.8 | 486 |
| g0-dt1000-n512-rough10 | 10 | 3 | 3.42 | 71 | 1.362 | 211 | 2.4 | 651.7 | 486 |
| g0-dt1000-n512-seed2 | 19 | 6 | 3.08 | 76 | 1.298 | 369 | 3.5 | 511.1 | 738 |
| g0-dt1000-n512-seed2-rough1 | 18 | 6 | 2.89 | 78 | 1.284 | 327 | 2.4 | 520.8 | 736 |
| g0-dt1000-n512-seed2-rough3 | 17 | 6 | 3.25 | 77 | 1.307 | 359 | 3.1 | 513.9 | 736 |
| g0-dt1000-n512-seed3 | 31 | 5 | 3.75 | 68 | 1.254 | 428 | 4.1 | 568.1 | 397 |
| g0-dt1000-n512-seed3-rough1 | 24 | 2 | 3.30 | 73 | 1.251 | 405 | 3.4 | 574.7 | 395 |
| g0-dt1000-n512-seed3-rough3 | 16 | 2 | 2.95 | 75 | 1.282 | 427 | 1.9 | 568.0 | 396 |
| g0-dt100-n512 | 39 | 23 | 3.84 | 72 | 1.326 | 213 | 0.3 | 650.6 | 489 |
| g0-dt100-n512-rough3 | 6 | 3 | 3.57 | 67 | 1.436 | 210 | 0.4 | 652.5 | 484 |
| g0-dt500-n512 | 23 | 4 | 4.14 | 68 | 1.353 | 212 | 1.5 | 651.2 | 488 |
| g0-dt500-n512-rough3 | 9 | 3 | 3.03 | 70 | 1.371 | 209 | 0.7 | 652.5 | 484 |
| g0-dt5000-n512 | 20 | 10 | 3.61 | 63 | 1.275 | 213 | 7.2 | 649.2 | 494 |
| g0-dt5000-n512-rough3 | 10 | 5 | 3.49 | 67 | 1.264 | 211 | 6.5 | 649.7 | 492 |
| g0-dt100-n256 | 42 | 37 | 3.34 | 64 | 1.260 | 227 | 0.7 | 597.0 | 628 |
| g0-dt100-n256-rough3 | 15 | 20 | 3.99 | 69 | 1.313 | 229 | 0.2 | 598.4 | 625 |
| g0-dt1000-n256 | 40 | 24 | 3.85 | 59 | 1.231 | 229 | 1.6 | 597.0 | 628 |
| g0-dt1000-n256-rough3 | 19 | 21 | 3.32 | 69 | 1.303 | 233 | 1.2 | 599.4 | 621 |

### 600 kyr

| case | straight 1 km % | the same off low ground % | crossings per 10 km | largest river's share % | sinuosity | low ground km2 | lakes km2 | mean height m | exported km3 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| g0-dt1000-n512 | 13 | 5 | 4.80 | 55 | 1.364 | 192 | 27.8 | 490.7 | 159 |
| g0-dt1000-n512-rough1 | 2 | 2 | 3.42 | 67 | 1.408 | 185 | 9.1 | 487.3 | 158 |
| g0-dt1000-n512-rough3 | 3 | 3 | 3.49 | 68 | 1.434 | 175 | 2.6 | 488.7 | 159 |
| g0-dt1000-n512-rough10 | 5 | 3 | 3.65 | 64 | 1.428 | 187 | 6.5 | 486.8 | 158 |
| g0-dt1000-n512-seed2 | 9 | 7 | 3.32 | 76 | 1.386 | 365 | 3.6 | 414.0 | 262 |
| g0-dt1000-n512-seed2-rough1 | 7 | 7 | 2.92 | 79 | 1.383 | 303 | 2.4 | 425.2 | 267 |
| g0-dt1000-n512-seed2-rough3 | 5 | 6 | 4.08 | 63 | 1.418 | 324 | 2.6 | 421.4 | 266 |
| g0-dt1000-n512-seed3 | 17 | 5 | 4.79 | 61 | 1.331 | 317 | 35.4 | 457.3 | 104 |
| g0-dt1000-n512-seed3-rough1 | 11 | 2 | 4.01 | 71 | 1.358 | 314 | 37.6 | 459.7 | 104 |
| g0-dt1000-n512-seed3-rough3 | 12 | 3 | 3.74 | 76 | 1.364 | 306 | 5.0 | 455.0 | 105 |
| g0-dt100-n512 | 49 | 20 | 5.21 | 58 | 1.235 | 192 | 31.9 | 491.0 | 158 |
| g0-dt100-n512-rough3 | 5 | 3 | 5.11 | 61 | 1.422 | 177 | 32.9 | 494.1 | 157 |
| g0-dt500-n512 | 25 | 3 | 4.82 | 57 | 1.283 | 199 | 27.6 | 490.0 | 158 |
| g0-dt500-n512-rough3 | 6 | 2 | 3.25 | 64 | 1.485 | 178 | 24.7 | 492.3 | 157 |
| g0-dt5000-n512 | 13 | 10 | 3.84 | 50 | 1.342 | 205 | 26.8 | 485.8 | 160 |
| g0-dt5000-n512-rough3 | 10 | 4 | 3.96 | 55 | 1.239 | 197 | 8.9 | 483.3 | 160 |
| g0-dt100-n256 | 44 | 35 | 3.28 | 64 | 1.253 | 253 | 0.6 | 452.6 | 216 |
| g0-dt100-n256-rough3 | 16 | 20 | 3.85 | 70 | 1.331 | 259 | 1.3 | 452.8 | 215 |
| g0-dt1000-n256 | 38 | 23 | 3.98 | 66 | 1.232 | 257 | 0.8 | 451.7 | 216 |
| g0-dt1000-n256-rough3 | 19 | 20 | 3.13 | 69 | 1.320 | 259 | 1.1 | 453.3 | 212 |
