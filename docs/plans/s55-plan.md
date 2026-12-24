# S55 plan: Gravel on the river bed

Planned by: Opus 5.6, 2026-12-24
Estimated time: building about 40 minutes, checks about 2 hours, the user's look not counted (S54: the same building time, checks about 1 hour; here the study has a longer world of 50 m cells; all of it takes about twice as long while the laptop holds the processor to half its clock)
Approved by user: 2026-12-24

## Goal
A river that cuts down keeps a thin cover of gravel. Rock is cut under the cover, by the share `exp(-H / H*)` of the stream power that gets through a cover of thickness `H` (SPACE, Shobe et al. 2017), and no longer only once all sediment is gone. It is off by default until S57, and then every bit stays as it is. The step: `IMPLEMENTATION.md`, "S55: Gravel on the river bed".

## Decided at the start
- **`H*` is 1 m (user, 2026-12-24),** after the comparison page (`out/s55/look.html`): the value of the published tests; no measured one was found. Hard rock then keeps about 0.25 to 0.29 m of gravel, under the 0.3 m of part 4. 1.5 m, which brings most of it over (0.38 m on seed 1), was turned down.
- **`V/r` is our `g`.** SPACE's deposition is `V Q_s / Q` with `Q = r A` (Eqs. 11 and 31). With `A = N dx^2` that is `(V/r) / N` times the flux in metres over one cell, which is our `g / N`; its flux holds the cell's own share too, as ours does. Porosity and wash load are 0 here, as everywhere in the program.
- **Only river cells in a step that carries THE LOAD** (Claude's choice, as for S54's fans). Hillside cells never see the river law. In any other step the key does nothing, and `lmcli run` says so.
- **One config key, `[erosion] gravel_scale_m`** (Claude's choice): `H*` in metres, 0 to 100, below 0.01 counts as 0, which is today's rule. Named after gravel because "cover" is taken: `full_cover_m` and THE TWO MATERIALS (`sim/erosion.hpp`) use it for how much sediment sets a cell's `g`. That rule stays.
- **M4e's runs take `k = 1.875e-5` and `k_sediment = 3.75e-5`** (S54: 2.5e-5 and 5e-5). A steady river's steepness is `U (g / k_sediment + 1 / k)` with the cover, `U (1 + g) / k` without (at `n = 1`), so with `k_sediment = 2 k` and `g = 1` it falls from `2 U / k` to `1.5 U / k` on soft rock. Three quarters of `k` keeps S54's steepness there. On hard rock it is `2.5 U / k` against `4 U / k`, so rivers there are less steep than in S54, by a sixth. S57 sets the values for good.
- **Accepted with this plan (user, 2026-12-24):** a step at 4096^2 takes about 19 % longer with the cover on, over the tenth that M4e allows without asking. Straight rivers rise as "What was tried first", 2, shows: part 3 is at its limit, and part 2 is missed on seed 3.

## Conventions touched
- **The river rules** (`sim/erosion.hpp`: ONE PASS, THE COLUMN, THE SPLIT, THE HELD COEFFICIENT, PASSES) and **TWO LAYERS** (`sim/evolution.hpp`): a river's change can no longer be split into the layers from its height alone.
- "A new process or material that rivers cut must be added to the column": the rock layers are now walked in two places, THE SPLIT and THE GRAVEL COVER.
- **THE LOAD** (`sim/channels.hpp`): what changes when a step carries it.
- **The rock ledger and its limit;** the world is changed whole or not at all.
- **Rules that exist twice:** `step_erosion.py` and `check_step.py`; what `ctest` requires them to reach.
- **Config keys:** every file in `configs/`, and older snapshots get 0. The key belongs to the run, not to the world.
- **Constants copied into Python:** `tests/test_python_copies.cpp`.
- Not touched: frozen definitions, routing, snapshot version, world state, lakes, deltas, landslides, creep, the 2D and 3D views.

## What was tried first
A throwaway copy of the program, `out/s55/src` (program `out/s55/lmcli`, switched on by `LM_COVER=<H*>`), scripts in `out/s55/scripts`. Not committed. Its last form is this plan's, expression by expression.

**1. One river in Python** (`line.py`), 3.2 km long, handed all its hillsides' uplift. The steady slope (Shobe et al. 2017, Eq. 18) and gravel depth (Eq. 21) come out to 1e-9 or better at steps of 100, 500, 1000 and 5000 yr, cells of 200 and 100 m, `n` = 1 and 2, soft and hard rock: 0.41 and 0.22 m at `H* = 1` m. This is exact by construction: for a cover that does not change, the step's equation is the steady one, whatever the step. Through rock layers of 10 m (`layers.py`), against steps of 100 yr, the river's height is off by at most 0.8, 1.9 and 8.4 % at 500, 1000 and 5000 yr and the gravel by 0.02, 0.05 and 0.1 to 0.3 m on average: an error that grows evenly with the step, as for any implicit step. No jump, and 5 passes throughout.

**2. The check's worlds** (1024^2, 100 m, 1000 yr, 500 kyr), S54 -> this plan at `H* = 1` m:

| | Asked | Seed 1 | Seed 2 | Seed 3 |
|---|---|---|---|---|
| Gravel under river cells from 10 km^2 over the braiding line, median | 0.3 m, each | 0.00 -> **0.35 m** | 0.00 -> **0.42 m** | 0.00 -> **0.39 m** |
| ... on soft / hard rock | | 0.48 / 0.25 m | 0.48 / 0.27 m | 0.51 / 0.29 m |
| Part 4 with S56's floors on top (pair A of its trial) | 15 %, each | **26.3 %** | **29.1 %** | **24.2 %** |
| Part 1, floors | 30 to 60 % (S56) | 2.4 -> 2.8 % | 1.5 -> 2.0 % | 1.9 -> 2.2 % |
| Part 2, straight on low ground | at most 5 %, each | 2.4 -> 3.9 % | 2.4 -> 3.3 % | 5.6 -> **22.2 %** |
| ... without river cells under water | | 2.5 -> 4.2 % | 2.3 -> 3.8 % | 3.1 -> 4.6 % |
| Part 3, straight on dried lakes, mean over times | at most 5 % over all pairs | 1.8 -> 3.9 % | 0.7 -> 6.4 % | 1.9 -> 5.4 % |
| Dams of 1 km or more | none | 0 | 0 | 0 |
| Mean height of the land | | 240 -> 233 m | 222 -> 218 m | 222 -> 209 m |
| `ksn` | | 26.3 -> 25.5 | 23.9 -> 23.9 | 25.6 -> 23.2 |

- **Gravel: met on every seed.** Hard rock stays under 0.3 m in most places.
- **Part 3 is at its limit, not safely met:** 4.94 % over 14 pairs of seed and time (S54: 1.7 % over 12). Chance moves a seed by several points: with an earlier form of the solve, whose worlds differ by less than 1e-6 m after a few steps, seeds 2 and 3 gave 2.1 and 4.2 %.
- **Part 2 is missed on seed 3.** The bay of about 900 km^2 near (72, 50) km, which S54's plan saw close by 505 kyr, closes before 500 kyr here, and rivers cross its water in straight lines.
- **Straight rivers rise on all kinds of low ground,** also where there never was a lake (2.8 -> 4.2, 2.5 -> 3.4, 3.2 -> 5.0 % at 500 kyr). It comes with the cover itself, not with the new `k`: with S54's `k` seed 1 has 3.8 % in part 2 and 2.9 % in part 3. What in the cover does it is not known.

**3. Other steps and cells,** seed 1:

| | 500 yr | 1000 yr | 5000 yr | 50 m cells | 200 m cells |
|---|---|---|---|---|---|
| Gravel over the line, median (soft / hard) | 0.35 m (0.48 / 0.26) | 0.35 m (0.48 / 0.25) | 0.37 m (0.51 / 0.27) | 0.34 m (0.49 / 0.25) | 0.36 m (0.48 / 0.26) |
| Part 2 (S54 ->) | 4.9 -> 6.1 % | 2.4 -> 3.9 % | 5.1 -> 5.6 % | 0.1 -> 1.1 % | 20.2 -> 21.8 % |
| Part 3 (S54 ->) | 5.0 -> 6.8 % | 1.8 -> 3.9 % | 2.0 -> 1.5 % | 0.1 -> 0.3 % | 18.4 -> 24.7 % |

The gravel's depth hardly depends on the step or the cell.

**4. Cost at 4096^2** (two steps from an evolved world, on mains): the erosion's stage 2.07 -> 3.29 s a step, all stages 6.73 -> 8.04 s, so **about 19 % longer** (17 % in a second pair, run while the processor was held to half its clock). Peak memory stays at 3.34 GiB. The first form's erosion took 4.24 s. What helped: two calls of the maths library an evaluation instead of five, and a coarser stopping test. Worlds without the cover pay nothing.

**5. Bits and ledger:** without the switch the copy gives S54's world bit for bit. With it the ledger closes in every segment.

## Approach
**One equation a cell.** In a step with cover, a river cell's unknown is its new height over its base, `x`. The slope is that of the step's end, as in every implicit step here. For that slope the stream power on sediment, `e`, and the deposit, `D`, are constant over the step, so the cover's equation `dH/dt = D - e (1 - exp(-H / H*))` has an exact solution (Shobe et al. 2017, Eq. 32). What does not reach sediment gets through to the rock, `leak`, and cuts down through the rock layers one after another. Height, cover and rock then give one equation in `x`. Its left side rises by at least 1 per metre at any `k`, `g` and `H*`, so it has exactly one root.

**Why the passes settle.** THE HELD COEFFICIENT is there because THE SPLIT, made anew each pass, can move the height by more than its inputs moved. This equation cannot: with `k <= k_sediment` the height moves by less than the base and the deposit do, also where softer rock lies below. So nothing is held, and the layers are looked at in every pass.

**Each pass solves a cell to 1e-3 of `x`,** starting from its last height. That is enough: the passes only end once no height moves by more than today's tolerance, and by then each solve is a last, tiny Newton step. In later passes most cells need a single evaluation. *One Newton step and no more* in later passes was tried and is wrong: from steps of 5000 yr on, some cells jump back and forth and the step is refused.

**Where it can still be refused:** the passes are only sure to settle while `k <= k_sediment`. With sediment five times harder than rock a step of 20 000 yr was refused, one of 5000 yr was not. It is the only refusal among 24 hard cases on small maps with layers of 0.5 m (`n` 0.5, 1 and 2, `g` 1 and 4, `H*` 0.01 to 10 m, steps of 1000 to 20 000 yr). The other 23 took at most one or two passes more than today's rule, and their ledger closed. On the check's seed 1 steps of up to 100 000 yr take 5 to 10 passes.

**The rock cut comes out of the erosion** beside the height, and the layers take it directly: `bedrock` falls by the cut, and sediment is what is left up to the new height. So the volume is conserved whatever the solve's error.

Dropped:
- *SPACE's own scheme* (Landlab's too): the slope of the step's start, explicit. It needs steps of years.
- *THE SPLIT with a share of the power for each material:* it stays two solves in a row, so the held coefficient would have to stay, and the cover's thinning within a step would be lost.
- *A special path for thick sediment:* no faster in the trial.

### THE GRAVEL COVER, the rule
For each river cell `c` of a step that carries THE LOAD, with `H* = gravel_scale_m` at least 0.01, in place of THE COLUMN, THE SPLIT and THE HELD COEFFICIENT. `a`, `b`, `d` and `h_dep` are ONE PASS's, `s` is the sediment at the start of the step and `load = q_in[c] + handed[c]`. If `h_dep <= b`, `h = h_dep` and `cut = 0`, as today. Else, with

    F     = (k_dt_sediment * pow(area_m2[c], m)) / d        for n = 1, / pow(d, n) else
    open  = exp(-s / H*)
    r(j)  = (k_dt / k_dt_sediment) * layer j's factor       (1 for uniform rock)

at a height `x` above `b`:

    e     = F * x                                           for n = 1, F * pow(x, n) else
    de    = F                                               for n = 1, F * n * pow(x, n - 1.0) else
    D     = a * (load + ((h_up - b) - x))
    y     = (e - D) / H*
    y <= 40:  p = expm1(y) / y  (1 at y = 0);  t = ((e / H*) * p) * open
              leak  = H* * log1p(t)
              dp    = (expm1(y) + 1) / expm1(y) - 1 / y     (0.5 + y / 12 for |y| < 1e-4)
              dleak = H* * (t / (1 + t)) * (de / e + dp * (de + a) / H*)
    y > 40:   t = (log(e / H*) + (y - log(y))) - s / H*;    leak = H* * t for t > 40, else H* * log1p(exp(t));
              dleak alike, with dp = 1 - 1 / y
    e = 0:    leak = dleak = 0
    cut   = leak taken down the layers of THE COLUMN from the top of the rock: a layer of thickness w
            under r uses up w / r of it while r * (what is left) > w; the last one gives r * (what is left)
    f     = ((x + (b - h_up)) - D) + ((e - leak) + cut)
    slope = 1 + a + de - (1 - r) * dleak                    (r of the last layer reached)

`x` starts at `h[c] - b`, or at `h_dep - b` where that is not between 0 and `h_dep - b`. The iteration is SLOPE EXPONENT's bracketed Newton iteration on `f`. It stops at `|next - x| <= 1e-3 * next`, in every pass. Then `h = b + next`, clamped to `b` and `h_dep` as today, and `cut = max(cut + (r * dleak) * (next - x), 0)`.

The exact order of the operations is that of `solve_covered` in `out/s55/src/src/sim/erosion.cpp`; the header is written so that Python can follow it bit for bit. `log_phi`'s other branches there are never used and go.

## Steps

### 1. `src/sim/gravel.hpp`, `gravel.cpp` (new)
- The rule THE GRAVEL COVER with its reasons, the steady state it gives (Eqs. 18 and 21) and what it departs from SPACE in (slope at the step's end).
- `struct CoveredCell` (what the equation needs, plain numbers and the rock layers) and `CoveredHeight solve_covered(const CoveredCell&, double start_m)` with the new height over the base, the rock cut, the iterations and whether it converged. No grids, so that tests can call it.
- `min_gravel_scale_m = 0.01`, `max_gravel_scale_m = 100`, `gravel_tolerance = 1e-3`, `full_exponent = 40`.

### 2. `src/sim/erosion.hpp`, `erosion.cpp`
- `ErosionLaw` gets `double gravel_scale_m = 0.0` and `std::span<double> rock_cut = {}` (metres, one per cell, written for every river cell). Refused before `surface` changes: a scale that is not finite, negative or over the largest; a scale without `handed`, without `k_dt_sediment > 0`, or with a `rock_cut` of another size.
- `run_pass`: a river cell takes THE GRAVEL COVER. `held` then keeps `F`.
- Header: ONE PASS, THE HELD COEFFICIENT and PASSES say what a step with cover does. No expression changes for any other step.

### 3. `src/sim/evolution.hpp`, `evolution.cpp`
- `PreparedStep` gets the `rock_cut` field, made in `hillsides_first` only for a step with cover.
- `layer_erosion`: a river cell whose cut is above 0 takes `rock = min(bedrock - cut, h)`, `sediment = h - rock`, `bedrock = rock`. TWO LAYERS says so, and ITS LIMIT gets the term `hs(h_up) + hs(|h_up| + rise) + 2 hs(bedrock) + hs(h)`. The rounding of these few operations is derived anew by the executor; if it needs more, the limit gets it.
- `ONE STEP` 0 (refusals) and 3 (the cover).

### 4. The key
`src/core/config.hpp` (`ErosionConfig::gravel_scale_m`, starts at -1 as `channel_area_m2` does; `bool keeps_gravel() const`), `src/io/config.cpp` (schema, range, `format_config`, `check_config`, `parse_stored_config`: 0 without it), `config.hpp`'s comment, `settings_help.cpp`, `apps/landmotun/settings_controls.cpp`, `configs/default.toml` and `check-64.toml` (0.0). `parse_config` refuses a scale of 0.01 or more with `k_sediment = 0`: gravel would never be taken. `apps/lmcli/run_command.cpp` prints one line with the scale, and "not in this run, which needs river cells and g above 0" where that holds.

### 5. The second version: `step_case.py`, `step_erosion.py`, `check_step.py`
From the headers, not from the C++. New counts and flags: `--expect-gravel` (river cells that cut rock and end with sediment), `--expect-gravel-hard` (the same on hard rock), `--expect-gravel-layers` (a leak that crosses a layer), `--expect-gravel-thick` (`y` or `s / H*` above 40). `test_python_copies.cpp` gets the constants.

### 6. `tests/CMakeLists.txt`, cases of `check_step.py` with cover
River cells at `g` = 1 from the deposition run, at `n` = 1 and 2; on the rock layers' ground with the two materials; on thin layers of 0.5 m; with landslides, creep and lake fans. Together they must reach all four flags. `drive_world.py` with river cells also with cover.

### 7. The study
- `landform_valleys.py`: `gravel_depths(cells)`: river cells from 10 km^2 over the braiding line, the median sediment and the share of `GRAVEL_M` or more, for all, soft and hard rock. `check_valleys.py` holds it on a made-up valley.
- `study_valleys.py`: `RULES` gets the three values above; the new measure stands beside the check; part 2 is as before.
- `docs/studies/s55-gravel.md` (main session): the check, gravel by rock, other steps and cells, the land (mean height, `ksn`, hillslopes), ledger, time and memory at 4096^2.

### 8. Documents (main session)
`docs/conventions.md`, `docs/models/stream-power.md` (the law, the steady state it was tested against, limits: one gravel depth over the whole cell, `H*` not measured anywhere, no grain size), `README.md`, `STATUS.md`, `HISTORY.md`, S55 and S56 in `IMPLEMENTATION.md`, `docs/research/valley-floors.md`'s note V5.

## Numerics
- Heights, cover, cut and flux in metres over one cell; IEEE double, no fused multiply-add. `exp`, `expm1`, `log`, `log1p` and `pow` from the C library, as Python calls them.
- **Same bits as today:** every step with the key below 0.01, without river cells or with both `g` at 0. All pinned hashes stay.
- **Conservation:** the sediment is what is left up to the new height, so no error of the solve can create or lose rock.
- Passes: at most 9 a step in the trial's worlds, of 100 allowed.

## Tests
New file `tests/test_gravel.cpp`; the `Line` of `tests/test_channels.cpp` moves to a header both use, and carries bedrock and sediment.
- **One cell against the equations:** `solve_covered` against 100 000 small explicit steps of SPACE's Eqs. 5 and 6 at the slope it found: cover and cut within 1e-4 m, for a bare bed, a thin and a thick cover, more and less supply than power, and through three layers.
- **Steady state:** `K_s A^m S^n = (g + k_sediment / k) U` and `H = H* ln(1 + g k / k_sediment)` within 1e-6, on soft and hard rock, cells of 200 and 100 m, `n` = 1 and 2, steps of 500 and 5000 yr.
- **Next to no sediment, no gravel:** at `g` = 1e-3 the cover is 5e-4 m and the slope the bare rock's within 1e-3.
- **Thick sediment:** with 200 `H*` of it a step gives today's height within 1e-6 m, and cuts no rock.
- **A hard layer under gravel:** one step of 1000 yr through a layer boundary against 1000 of 1 yr, soft into hard and hard into soft, within a bound taken from the trial's `layers.py`.
- **Whole steps** on ground with layers, lakes, fans, creep and slides: the ledger closes at two cell sizes; a saved and continued run is the same world; a refused step changes nothing; the 8 symmetries within 1e-9 m on ground without lakes; the same bits for any number of threads.
- **Off:** key 0, 0.005, or a step without THE LOAD give today's bits.
- Config: range, missing key, older snapshots, `k_sediment = 0`.
- **Must not change:** every other test and every pinned hash.

## Done when
1. The debug build and all of `ctest` pass, and `ctest --preset tsan`.
2. `speed_compare.py bits` against `main`'s `lmcli`: no case differs (the key off).
3. The built program gives the trial's `P-n1024-s1` at 50 kyr bit for bit, in every field.
4. `study_valleys.py --rules --spread --out out/s55/study`: rivers from 10 km^2 over the line have a median cover of 0.3 m or more on each seed, and the tables of "What was tried first" come out again.
5. The gravel's median at steps of 500, 1000 and 5000 yr, and at 50, 100 and 200 m cells, is in the study.
6. Time and peak memory of a 4096^2 step with and without the cover, given to the user.
7. The user has looked at a world with the cover in the app. The 3D view tints sediment already, so there may be little to see before S58; the look page shows the rest.

Reviews: `reviewer`, and `/code-review high`, as numerics change.

## Risks
- **The worlds do not come out bit for bit.** The order of the operations is the first suspect; compare one step on `check-64` between the copy and the new program.
- **Python differs in the last bit** in `expm1` or `log1p`. Both call the C library; if one of them does not, the rule is written with the function that both share.
- **A test bound does not hold.** Stop and report; no bound is loosened without a reason that the notes give.
- **A long step is refused more often** than today. The trial's cases (`out/s55/quick/`, `ref-*` and `thin-*`) are run again with the built program, and a `ctest` case holds a step of 20 000 yr with cover on thin layers.

## Out of scope
Valley floors and part 4 as a whole (S56). Spreading the gravel over the floor's width instead of the cell. Grain sizes, porosity. The default values (S57). Any look of gravel in 3D (S58). Seed 3's closing bay and part 2's way of counting rivers under water (Open questions).

## Execute notes

**2026-12-24, the build.** Built within 37 minutes, and nothing in the plan had to change. What differs from its text:
- The key's limits are in `src/core/config.hpp`, since the config and `keeps_gravel()` need them.
- ITS LIMIT gets `hs(h_up) + hs(|h_up| + rise) + hs(bedrock) + hs(new sediment)`: how the rock itself was rounded does not matter, as sediment is what is left above it.
- `--expect-gravel-thick` became `--expect-gravel-log` and `--expect-gravel-log-cover`, one for each path of the logarithm. The planned flag passed on thick sediment alone, and one path had never been compared (`/simplify`, `reviewer`).
- `speed_compare.py bits` cannot give `main`'s program the new key. A wrapper took the line out for it, so the stored config text differs in every case and nothing else does.

**2026-12-24, the reviews. The solve could fail (`/code-review`).** "A bracketed Newton iteration" does not always end: the equation has one root, but it bends both ways where the rock is far harder than the sediment, and Newton's steps can then jump between two heights inside the bracket. The cell kept a wrong height, counted as not converged, and the step was not refused. In 3 million extreme made-up cells it happened in 30; in no world of the trial. **Changed:** after 20 iterations the solve only bisects, and a step without end no longer counts as the last one. Of 940 000 made-up cells with possible values all then settle, within 0.03 % of the root found by bisection in higher precision. Of the 3 million extreme ones 8 still do not: `n` = 4 with more than 100 km of rock to lay down in one cell and step. A cell that does not settle is counted in `lmcli run`'s output, as at other `n`, and the step is not refused. THE GRAVEL COVER above holds with that addition.

**2026-12-24, the study.** All seven worlds equal the trial's in every field, and so do the tables. **One statement above is too mild:** on seed 3 the bay does not close shortly before 500 kyr but at about 410 kyr, some 95 kyr sooner than with S54's rules, and the strait near (43, 24) km at 350 instead of 460 kyr. The 22.2 % of part 2 is right.
