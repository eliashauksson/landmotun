# S56 plan: Valley floors

Planned by: Opus 5.6, 2026-12-24
Estimated time: building about 50 minutes, checks about 2 hours, the user's look not counted (S55: 37 minutes and about 2 hours; here two saved fields, a new config section and a probe line come on top)
Approved by user: 2026-12-24

## Goal
Every river cell from 1 km² keeps the width of its valley floor. The width grows while the river wears its valley walls back, faster in soft rock than in hard, and narrows when the river cuts down fast. Where the floor is wider than a cell, the ground beside the river comes down to it and that rock joins the river's load in the same step. Off by default until S57, and then every bit stays as it is. The step: `IMPLEMENTATION.md`, "S56: Valley floors".

## Decided at the start
- **How wide a floor gets on open ground: 321 times the river's depth, in all rock (user, 2026-12-24),** after the look page (`out/s56/look.html`), in place of the fixed 1000 m in soft and 300 m in hard rock of 2026-12-21. The paper has both forms (Turowski et al. 2024, Eq. 8; 321 in their Table 3) and says of the fixed one that it is a mean over rivers of very different size. 500 depths in soft rock was turned down: seed 2 then has 61 % in part 1. Hard and soft rock now differ in the sideways flux alone.
- **The constants of the sideways flux** are pair A's (user, 2026-12-21): 3.4e-10 per year in soft rock, 1.2e-10 in hard.
- **The wall's height** (Claude's choice): the ground 200 m beyond the floor's edge on both sides, and of its rise the share that a floor of this width cuts into a V-shaped valley; at least the river's depth. The distance is in metres, so the cell size drops out: in a straight valley the widths at cells of 200, 100 and 50 m, along a row and along a diagonal, agree to 0.1 m ("What was tried first", 4).
- **How fast the river cuts down** (Claude's choice): a running mean over 10 000 yr, saved as a second field. At steps of 1000 yr one step's own cut would do. At 5000 yr it jumps: the settled widths of a tenth of the river cells then come out 7 times too large or more, against 1.14 times with the mean. In whole worlds the floors are as wide without it, but part 2 is then missed on seeds 1 and 2 ("What was tried first", 3).
- **How the ground beside comes down** (Claude's choice, not the step's recommendation): a cell whose centre lies under the floor counts as a river cell of the big river. Why not a share of each cell: "Approach".
- **A river that cuts into hard rock** narrows its floor at once, and the ground it leaves stays as a terrace (Claude's choice; the trials of 1.7 narrowed at once too).
- **Only in a step that carries THE LOAD** (Claude's choice, as for fans and gravel). In any other step the keys do nothing, and `lmcli run` says so.
- **To accept with this plan:** a step at 4096² takes 12 to 18 % longer with floors on, over the tenth that M4e allows without asking. Part 2 stays missed on seed 3, as in S55. On seeds 1 and 2 it is met by a small margin at steps of 1000 yr, which the check uses; at 500 yr seed 1 has 6.4 % (S55: 6.1 %).

## Conventions touched
- **RIVER CELLS, THE HAND-OVER, THE LOAD** (`sim/channels.hpp`): cells under a floor count as river cells, so creep and landslides hand their rock over to them. What that text says about receivers stays true (THE CLOSURE below).
- **ONE EROSION** (`sim/erosion.hpp`): on a floor's cells the drainage area and the cell count are the river's, not the cell's own.
- **World state, snapshots:** two new `f64` fields. The version stays 2. They belong in `to_snapshot`, `world_from_snapshot`, `world_difference` and `drive_world.py`.
- **The rock ledger and its limit:** no new term, since the floor's cells go through the erosion like any river cell.
- **Config keys:** a new section `[valley_floors]` in every file of `configs/`; older snapshots' texts read as off. The keys belong to the run, the two fields to the world.
- **Rules that exist twice:** `check_step.py` gets the floors; WIDTH LAW moves, and its copies in `shaders/terrain.frag` (through uniforms) and `landform_valleys.py` stay as they are.
- **Constants copied into Python:** `tests/test_python_copies.cpp`.
- **Parallel rules** (`core/parallel.hpp`): the widths are found in parallel, each cell writing only its own; which river owns a floor cell is found by one thread.
- **Model cards:** a new one, `docs/models/valley-floors.md`, as a draft before the code.
- Not touched: frozen definitions, routing, drainage as it is saved, lakes, deltas, landslides, creep, the 2D and 3D views.

## What was tried first
A throwaway copy of the program, `out/s56/src` (program `out/s56/lmcli-g`; the rule in `src/sim/floors.hpp`, switched on by `LM_FLOOR=1 LM_FLOOR_BELT=2 LM_FLOOR_N=1 LM_FLOOR_LAKE=1`), scripts in `out/s56/scripts`. Not committed. This form (worlds `M-*`) is the plan's, expression by expression. S55's rules and values are on throughout.

**1. The check's worlds** (1024², 100 m, 1000 yr, 500 kyr), S55 -> this plan:

| | Asked | Seed 1 | Seed 2 | Seed 3 |
|---|---|---|---|---|
| Part 1, floors of 100 m or more, stored width | 30 to 60 %, each | 0 -> **51.9 %** | 0 -> **57.7 %** | 0 -> **45.0 %** |
| ... soft / hard rock | | 83 / 33 % | 72 / 21 % | 61 / 22 % |
| ... read from the ground | | 2.8 -> 18.9 % | 2.0 -> 16.1 % | 2.2 -> 17.7 % |
| Part 2, straight on low ground | at most 5 %, each | 3.9 -> **4.3 %** | 3.3 -> **3.6 %** | 22.2 -> **22.0 %** (missed) |
| ... without river cells under water | | 4.2 -> 4.4 % | 3.8 -> 3.6 % | 4.6 -> 5.0 % |
| Part 3, straight on dried lakes, mean over times | at most 5 % over all pairs | 3.9 -> 4.2 % | 6.4 -> 3.2 % | 5.4 -> 7.5 % |
| Part 4, stored width | at least 15 %, each | 0 -> **26.4 %** | 0 -> **30.0 %** | 0 -> **23.4 %** |
| Crossings per 10 km | | 4.8 -> 5.1 | 4.5 -> 4.0 | 3.0 -> 3.2 |
| Dams of 1 km or more | none | 0 | 0 | 0 |
| Mean height of the land | | 233 -> 230 m | 218 -> 216 m | 179 -> 179 m |

- **Parts 1 and 4 are met on every seed,** part 3 over all 17 pairs of seed and time (4.6 %; S55: 4.9 % over 14).
- **Part 2 is missed on seed 3, as in S55 and for the same reason:** the bay near (72, 50) km closes, and rivers cross its film of water in straight lines (Open questions).
- **Median widths,** seed 1, 10 to 30, 30 to 100, 100 to 300 and over 300 km²: 19, 46, 103 and 265 m; 100 to 300 km² in soft and hard rock 139 and 87 m. The trials on saved worlds had 145 to 165 and 78 to 88 m (research, 1.7).
- **The ground follows the stored width** from about 200 m on. For floors of 200 to 300 m the ground's own has a median of 283 m along rows and 271 m along diagonals, and the next cells stand 0 to 2.5 m over the bed. Below 150 m the ground shows none.
- **Rivers move more.** 35 to 42 % of the river cells from 100 km² lie elsewhere after 20 kyr, 6 to 10 % in S55. Some slide to one side for a long time and leave an even slope behind.
- **No direction is favoured.** One step on seed 2's world at 300 kyr and on its mirror images (east-west, north-south, along the diagonal): mirrored back, 0.02 to 0.09 % of the dry cells differ, 0.003 to 0.02 % without floors (likely ties on flat lakes, which steer how much water leaves them; not looked into).

**2. Other steps and cells,** seed 1:

| | 500 yr | 1000 yr | 5000 yr | 200 m cells | 50 m cells |
|---|---|---|---|---|---|
| Part 1 | 48.1 % | 51.9 % | 28.8 % | 57.7 % | 55.3 % |
| Median width, 100 to 300 km², soft / hard | 138 / 83 m | 139 / 87 m | 105 / 69 m | 146 / 85 m | 158 / 82 m |
| Part 4 | 25.7 % | 26.4 % | 16.9 % | 29.1 % | 22.5 % |
| Part 2 (S55 ->) | 6.1 -> 6.4 % | 3.9 -> 4.3 % | 5.6 -> 4.1 % | 21.8 -> 22.1 % | 1.1 -> 1.6 % |

- **At 50 m cells the ground shows the floors itself:** part 1 read from the ground is 49.3 % there, against 18.9 % at 100 m.
- **The cell size hardly matters,** which was the main doubt: the trials on saved worlds lost a quarter of the width between 200 and 50 m cells.
- **Steps of 5000 yr give narrower floors,** by about a quarter. Their world is another one without floors too: 40 % fewer cells in part 1, land 252 instead of 233 m high.

**3. The running mean of the cut** (why the second field): the same worlds without it (`O-*`), with the mean -> without:

| | Seed 1 | Seed 2 | Seed 1, 5000 yr |
|---|---|---|---|
| Part 1 | 51.9 -> 48.9 % | 57.7 -> 58.1 % | 28.8 -> 28.7 % |
| Part 2 | 4.3 -> **5.3 %** | 3.6 -> **5.4 %** | 4.1 -> **7.3 %** |
| Part 3, mean over times | 4.2 -> 6.7 % | 3.2 -> 2.4 % | 2.1 -> 2.1 % |
| Part 4 | 26.4 -> 26.8 % | 30.0 -> 29.5 % | 16.9 -> 16.2 % |

The floors are as wide without it, also at 5000 yr, although single settled widths there come out up to 7 times too large. But the rivers on low ground are straighter in all three pairs, and part 2 is then missed on both seeds. The gaps, 1 to 3 points, are not much larger than the spread of part 2 between runs, and why the mean should help is not known. It stays, for one saved field (0.13 GiB at 4096²).

**4. The width rule alone,** in a straight valley with walls of slope 0.3 (`straight.py`): widths at cells of 200, 100 and 50 m, along a row and along a diagonal, agree to 0.1 m at 50, 200 and 1000 km². Steps of 5000 yr give 2 % more than steps of 500 after 100 kyr and 10 to 14 % more after 20 kyr, because the wall is that of the step's start.

**5. Cost at 4096²** (two steps from a world that ran 48 kyr with floors, on mains): all stages 8.7 -> 9.8 and 10.3 s a step, **12 to 18 % longer.** The floors themselves take 0.12 s; the rest is mostly the passes, 8 -> 10 a step. Peak memory 3.53 -> 3.84 GiB, 9 % more. At 1024² the mean stays at about 6 passes a step (S55: 5.9 to 6.3, with floors 5.6 to 6.2), the most rises from 8 to 12. Worlds without floors pay nothing.

**6. Bits and ledger:** the ledger closes in every segment of every world (at most 0.06 of its limit). No step was refused, at 500 to 5000 yr.

## Approach
**A floor's cells are river cells.** The step asked for a cell to be lowered by the share of it that the floor covers. That needs a third field: applied every step, a share of 30 % takes a cell all the way down within a few steps, unless the height of the part outside the floor is kept somewhere. And creep would fill the cell again, as it stays a hillside cell. Treating a covered cell as a river cell of the big river solves both: creep, slides, gravel cover, rock layers and the ledger work as they are. The price: the ground shows a floor only from about 200 m on, at cells of 100 m. The stored width, which the check counts, knows no such limit.

**The big river's water also decides what settles there.** The river's law has the area twice: in its cutting power and, as a cell count, in what it drops (`g / N`). With the cell's own count in the second, a floor cell was cut by a large river and dropped rock as if a trickle crossed it. The passes then rose from 6 to 22 a step.

**The width is kept with the ground, not with the river.** A covered cell stores its river's width. When the river moves inside its floor, its new cells already know it. A cell under a lake keeps its width too: a quarter to a third of the river cells from 100 km² lie under less than 0.5 m of water, and without this about 200 of them lost their floor every 10 000 yr.

**A river that cuts into hard rock narrows its floor at once, and leaves the rest as a terrace:** those cells simply become hillside again.

### VALLEY FLOORS, the rule
For a step that carries THE LOAD, with `soft_rate_per_yr > 0`. `A` and `N` are the drainage area and cell count of the step's start, `r` the receiver, `dt` the step in years, `dx` the cell's width. Order of operations as written; `sqrt(x*x + y*y)`, never `hypot`, whose last bit differs in Python.

**FLOOR CELLS,** right after RIVER CELLS, from the widths `W` stored at the step's start:
1. For every river cell `c` with `A[c] >= 1e6` m² and `W[c] > dx`, in increasing order: each dry cell `f` with `A[f] < 1e6` whose centre is no further than `W[c] / 2` from the line between the centres of `c` and `r[c]` is under `c`'s floor. Its owner is the `c` with the largest `A`, the first of equals.
2. THE CLOSURE: down the stack, receivers first, a covered cell stays covered only if its receiver is a river cell, a covered cell, a lake cell or base level. So the receiver of a river cell is still never a hillside cell.
3. Covered cells are river cells for the whole step. In ONE EROSION they take `A` and `N` of their owner. The routing, FLUX and the drainage that is saved do not change.

**THE NEW WIDTHS,** after the erosion, for every river cell `c` with `A[c] >= 1e6`, from the erosion's new ground `h` and the ground after uplift `h_up`:

    Q      = A * (rain / seconds_per_year)
    W_C    = river_width_m(Q)                       WIDTH LAW
    depth  = channel_depth_m(5 Q)                   the depth when the bed is full; 5 is part 4's factor
    now    = (h_up - h) / dt
    U'     = now                                    if the cell had no width, else
             keep * U + (1 - keep) * now,           keep = exp(-dt / 10 000 yr)
    W      = max(stored W, W_C)
    d      = W / 2 + 200 m
    rise   = mean over both sides of max(ground at d from c at right angles to c -> r, between four
             cells, held at the map's edge; less h[c], 0)
    wall   = max(depth, rise * (W / 2) / d)
    hard   = the rock at the bed is hard (sim/geology.hpp) and the sediment is thinner than the wall,
             both as the erosion left them
    q_L    = rate of hard or soft rock * A
    B      = belt_depths * depth
    X_s    = (q_L / u) * log1p(u * B / q_L),         u = max(U', 1e-12)
    X      = W - W_C
    X'     = X_s                                     if X >= X_s, else
             X_s + (X - X_s) * exp(-dt * q_L / (B * wall))
    W'     = W_C + X'

A covered cell then stores its owner's `W'` and `U'`, a cell that lay under a lake at the step's start keeps what it had, and every other cell stores 0. A step without floors leaves both fields as they are.

## Steps

### 1. `docs/models/valley-floors.md` (main session, before the code)
The law with its sources (Turowski et al. 2024, Eqs. 11 and 15; 2025, Eqs. 4, 11 and 44), the constants, and what is our own: the wall's height, the 10 kyr mean, hard rock at the narrow end, the bankfull factor in the depth, floors as river cells.

### 2. `src/core/river_shape.hpp`, `.cpp` (new)
WIDTH LAW with `river_width_m` out of `core/view3d`, and the depth law (`channel_depth_m` with its three constants) out of `detail/channels`. No number changes. Every user includes the new header.

### 3. `src/sim/floors.hpp`, `floors.cpp` (new)
The rule above with its reasons. `struct FloorLaw` (rates, belt), `FloorCells cover_floors(...)`, `double settled_extra_m(...)` and `double approach_extra_m(...)` as plain functions that tests can call, `void grow_floors(...)`. One array of owners; the trial's second one goes. Trial: `out/s56/src/src/sim/floors.hpp`.

### 4. `src/sim/world.hpp`, `world.cpp`
`World::floor_width_m` and `World::river_cut_m_per_yr`, both empty in a world without floors. Snapshot fields of the same names, both or neither; widths finite and at least 0, cuts finite, else `std::invalid_argument`. `world_difference` says `"floors"`. A world without them starts every river at `W_C`.

### 5. `src/sim/evolution.hpp`, `evolution.cpp`
`PreparedStep` gets the covered cells and the owners' areas and counts, made in `prepare_step`, so that running out of memory cannot stop a step half done. The new widths are found after the erosion and put into the world with the layers. ONE STEP 0 (refusals), 1 and 3 say so. Timing stage "floors", also in `run.cpp`'s list. `RIVER CELLS` in `sim/channels.hpp` and ONE EROSION's inputs in `sim/erosion.hpp` point to the rule.

### 6. The keys
A new section `[valley_floors]`, after `[erosion]`:

| Key | Default | M4e's runs | Meaning |
|---|---|---|---|
| `soft_rate_per_yr` | 0.0 | 3.4e-10 | sideways sediment flux per m² of drainage area, `a` in `q_L = a A`; 0 is off |
| `hard_rate_per_yr` | 0.0 | 1.2e-10 | the same where the bed is hard rock |
| `belt_depths` | 321.0 | 321.0 | how wide a floor gets on open ground, in depths of the full river |

Rates 0 to 1e-6, both 0 or both above 0; the belt above 0, to 1e5. `core/config.hpp` (`struct ValleyFloorConfig`, `bool on()`), `io/config.cpp` (schema, range, `format_config`, `check_config`, `parse_stored_config`: rates 0 without the section), `io/config.hpp`'s comment, `settings_help.cpp`, `settings_controls.cpp`, `configs/default.toml` and `check-64.toml`. `apps/lmcli/run_command.cpp` prints one line with the values and the share of river cells that are a floor's, or "not in this run, which needs river cells and g above 0".

### 7. Probe
One line in the probe where the cell has a width: "valley floor: 210 m wide".

### 8. The second version: `tools/python/step_floors.py` (new), `step_case.py`, `check_step.py`
From the header, not from the C++. Both fields are compared too. Flags: `--expect-floors` (covered cells that lost rock), `--expect-floor-owners` (a cell under two floors), `--expect-floor-closure` (a cell that THE CLOSURE gave back), `--expect-floor-hard`, `--expect-floor-narrowing`.

### 9. `tests/CMakeLists.txt`, cases of `check_step.py`
On `check-64`, whose cells are 800 m wide, no real floor is wider than a cell. The cases therefore take a belt and rates far above real ones, or start from a snapshot with made-up widths; the executor picks what reaches all five flags. With cover, rock layers and landslides; at `n` = 1 and 2; and `drive_world.py` with floors.

### 10. The study
- `landform_valleys.py`, `study_valleys.py`: parts 1 and 4 count the stored width, with the ground's beside it; widths by drainage area and rock; widths on low ground. `RULES` gets the three keys. `check_valleys.py` holds the new reading on a made-up valley.
- `docs/studies/s56-floors.md` (main session): the check, other steps and cells, the land, ledger, time and memory at 4096².

### 11. Documents (main session)
`docs/conventions.md`, `README.md`, `STATUS.md`, `HISTORY.md`, S56 and S57 in `IMPLEMENTATION.md`, the notes in `docs/research/valley-floors.md`, the model card's final form.

## Numerics
- Widths and heights in metres, `U` in metres a year. IEEE double, no fused multiply-add; `exp`, `log1p`, `pow` and `sqrt` from the C library, as Python calls them.
- **Same bits as today:** every step with the rates at 0. All pinned hashes stay.
- **Conservation:** only the erosion moves rock; the widths move none.
- The widths act one step late: a step's floors come from the widths at its start.

## Tests
New file `tests/test_floors.cpp`.
- **Settled width** against Turowski et al. 2024's Eq. 15 with `q_H = 0`: values worked out by hand, no cut (gives `W_C + B`), a very fast cut (goes to `W_C`), a rising bed.
- **The approach** against its exact solution, and the same for one step of 10 000 yr and for 10, 100 and 7 uneven ones, within 1e-12 of the width.
- **A straight valley** along a row, a column and a diagonal: in walls of an exact V the rule alone gives the same widths within 1e-9 m for row and column and 0.1 m for the diagonal; the width of the covered ground within one cell of the stored one.
- **Two cell sizes:** the rule alone in that valley at 200, 100 and 50 m, the same widths within 0.1 m; whole steps on one valley at 100 and 50 m, within 15 % (the medians of the trial's two worlds differ by 6 % in hard and 14 % in soft rock, over different rivers); the notes give the measured value.
- **Soft into hard rock and back:** the floor narrows in the step that reaches hard rock, the ground behind stays, and it widens again below.
- **The rock taken equals what the river gets:** the ledger closes on ground with layers, lakes, fans, creep, slides and floors, at two cell sizes.
- **A river that moves inside its floor** keeps its width.
- Whole steps: a saved and continued run is the same world; a refused step changes nothing; the 8 symmetries within 1e-9 m on ground without lakes or equal areas; the same bits for any number of threads.
- **Off:** rates 0, or a step without THE LOAD, give today's bits, and an older snapshot loads.
- Config: ranges, missing keys, one rate without the other, older snapshots.
- **Must not change:** every other test and every pinned hash.

## Done when
1. The debug build and all of `ctest` pass, and `ctest --preset tsan`.
2. `speed_compare.py bits` against `main`'s `lmcli`: no case differs (rates 0).
3. The built program gives the trial's `M-n1024-s1` at 50 kyr bit for bit in bedrock, sediment and widths. The trial's last form uses the same functions in the same order.
4. `study_valleys.py --rules --spread --out out/s56/study`: parts 1 and 4 are met on each seed, and the tables of "What was tried first" come out again.
5. Time and peak memory of a 4096² step with and without floors, given to the user.
6. The user has looked at a hilly valley in the app.

Reviews: `reviewer`, and `/code-review high`, as numerics change.

## Risks
- **The worlds do not come out bit for bit.** The order of the operations is the first suspect; compare one step on `check-64` between the copy and the new program.
- **Python differs in the last bit** in `exp` or `log1p`. Both call the C library; `math.hypot` does not, so nothing uses it.
- **The five flags cannot all be reached on 800 m cells** with values that make sense. Then a second small config with 100 m cells is added for `check_step.py`; the executor says so in the notes.
- **A test bound does not hold.** Stop and report; no bound is loosened without a reason that the notes give.
- **A long step.** With 5000 yr the floors of a step come from widths up to 5000 yr old. The trial's figures are above; steps of 20 000 yr get a `ctest` case that only asks for a closed ledger and no refusal.

## Out of scope
Channels in the ground finer than a cell, or any look of a floor in 3D (S58). Braided beds (S47a). Hillsides that push a river sideways (`q_H`, zero here as on the whole map). The default values (S57). Unevenness of floors along a river, which the law does not give (research, 1.6 and 1.7). Seed 3's closing bay (Open questions).

## Execute notes
Written by the executor, 2026-12-24.

**Two places where the text above and the trial's code differed**
- **The discharge.** The rule says `Q = A * (rain / seconds a year)`; the trial computed `(A * rain) / seconds a year`. In 30 % of a sample of areas `W_C` then differs in its last bit, so "Done when" 3 and the text could not both hold. The text's form stays: it is the frozen drainage definition, and the code reads the drainage's own discharge. With the trial's form put in for the test, `M-n1024-s1` came out bit for bit. The frozen form, also run to 50 kyr from the same start: bedrock, sediment and cuts bit for bit; 9472 of 1 048 576 widths differ, by at most 1.1e-13 m, with a median of 0 (1.8e-15 m among those that differ).
- **The cells that THE CLOSURE gives back.** The rule gave them 0; the trial let them store their owner's width and cut. The trial's way stays (approved by the user, 2026-12-24; passed on by the coordinator): the width is kept with the ground, and the plan's tables come from it. They are still hillside cells for the step. The rule's last sentence becomes: a cell under a floor stores its owner's `W'` and `U'`, also when THE CLOSURE gave it back; a cell that lay under a lake at the step's start keeps what it had; every other cell stores 0. A test in `tests/test_floors.cpp` and `check_step.py --expect-floor-closure` hold it.

**"Done when" 3.** The five segments from `t0` to 50 kyr, and also the one from 490 to 500 kyr, where 4.9 % of the river cell-steps are a floor's (0.07 % at 50 kyr), equal the trial's in bedrock, sediment, widths and cuts.

**Measured**
- Whole steps on one straight valley, 200 kyr: a median floor of 239 m on 100 m cells and 274 m on 50 m cells, 14 % apart (asked: within 15 %).
- The five flags are all reached on `check-64`, with rates of 1e-6 and 3e-7, a belt of 5000 depths and widths from 20 steps with them; no second config was needed.

**Different from the text above**
- Two existing tests list or time the stages of a step (`test_evolution.cpp`, `test_channels.cpp`); the new stage "floors" had to go into them. `test_settings_help.cpp` tries a floor rate together with the other one, as one alone at 0 is refused. `test_config.cpp`'s sample text has the new section, so its line numbers moved.
- The probe always has its line, with "none" where a cell has no width, because its panel must not jump.
- `speed_compare.py bits` cannot give `main`'s program the new section. As in S55, a wrapper took it out for that program, so the stored config text differs in every case that saves, by that section only.

**Changed after the build, by the main session** (`/simplify` and the two reviews)
- **The owners' areas and counts** (step 5) are made in `solve_erosion`, only when a cell is covered, and not in `prepare_step`: they then need no memory outside the passes. Nothing in the world has changed by then, so running out of memory still leaves it whole. Their time counts as "erosion", not as "floors".
- **`belt_depths` goes to 5000,** not to 1e5. With the rates at their limits, steps on a 1024² map took 0.1 s for floors at 1000 depths and 1.4 s at 5000; at 10 000 depths 20 steps did not finish in 100 s.
- **A lake below a covered cell.** THE CLOSURE accepts any lake as a receiver, also one that spills to a hillside cell, so the headers' "nothing arrives at a hillside cell" no longer held. In 16 snapshots of the study's worlds 0 to 34 covered cells (at most 0.3 %, and 0.06 % at 500 kyr) lie above such a lake, and the way over hillside cells is 1 to 4 cells. The rule stays as approved; the headers now say so.
- `study_coast.py` takes the new section out for its older program.
- None of this changed a bit: the last 10 kyr of three study worlds (seeds 1 and 3, and steps of 5000 yr) come out as the same files.
