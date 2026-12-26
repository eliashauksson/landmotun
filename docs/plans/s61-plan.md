# S61 plan: ground that sinks

Planned by: Claude Opus 5.6, 2026-12-26
Estimated time: building about 1 hour; checks about 1 hour 30 minutes, the user's look not counted (S56: 45 minutes and about an hour; here the app, two shaders and a second Python script come on top)
Approved by user: 2026-12-26
Checked before approval: 11 points, 10 changed the plan (the Python copy of a lake rule was missing, five tests could not work or missed their rule, one time was given without its map width; the eleventh, a wrong figure under "Done when", was being corrected during the check)

## Goal

A new world can have ground that sinks: its uplift map gets values below 0, made from the smoothed starting ground, and a run lowers that ground step by step, the map's edge included. It is off by default (S64 turns it on), and with it off every bit stays as it is. The app shows sinking ground in a two-sided colour scale. The step: `IMPLEMENTATION.md`, "S61: Ground that sinks"; what the milestone decided stands above it, under "Decided for the draft".

**It is built on a `main` that has the UI refactor merged** (the user, 2026-12-26). Files under `src/session`, `src/core/colour_scales.hpp` and `src/core/number_text.hpp` exist only there. Line numbers below are those of `main` at ed7b4bb for the simulation, `lmcli`, the tools and the tests, and those of `step/ui8-help` at 0ac9fa9 for the app (at 5023414 that branch has taken in this `main`); look for the quoted text if a line has moved.

## Conventions touched

- **Base level** ("Lakes are `lake_depth > 0`"): "only a dry outlet cell never moves" becomes "a dry outlet cell never rises, but sinks where the map is below 0". RISE, `src/sim/uplift.hpp`.
- **The uplift map is world state:** its values go from -1 to 1, and a second rule makes it (THE BROAD PATTERN). Still made once, by `world_on_ground`.
- **Snapshot version: stays 2.** No new field or scalar. A world that sinks has values below 0 in the field `uplift_factor`; older programs refuse it with "has a value outside 0 to 1" (tried). The user decided to leave that as it is.
- **Config keys:** four new ones in `[uplift]`: `sinking_share`, `smoothing_m`, `full_rise_height_m`, `full_sinking_depth_m`. All keys are required, so they go into both files of `configs/`.
- **Second definitions:** `check_step.py` with `step_case.py` (RISE; ROOM of lakes) and `step_fills.py` (FILLING's nudge), and a new `check_uplift_map.py` (THE BROAD PATTERN).
- **Rules that exist three times:** the colour tables (`src/core/colour_scales.hpp`, `shaders/map.frag`, `shaders/terrain.frag`) get a third table, `uplift_ramp`.
- **The rock ledger** gets a line of its own for sinking.
- **THE CUT** (3D view): "the edge cells, which never rise" stays true. Only its text is extended.
- **Not touched:** the frozen definitions (SEA, fill, routing, the terrain noise, rock layers), the forcing and its two commands, the pinned hashes.

## Approach

**The speed of sinking follows the uplift rate** (the user, 2026-12-26). The map holds values below 0, down to `-sinking_share`, and a step moves a cell by `rate * dt * factor`, as today. With 1 mm a year and a share of 0.5 the deepest ground sinks by 0.5 mm a year. So there is no new world state, command or control during a run. Uplift 0 stops the sinking too.

**THE BROAD PATTERN**, the second way to make the map, used when `sinking_share > 0`. Today's fade is used when it is 0. Each rule ignores the other's keys.

```
used    = min(smoothing_m, double(max(nx, ny)) * dx)
r       = floor(3.0 * used / dx), and 0 if used is 0
w[d]    = exp(-0.5 * (q * q)),  q = double(d) * dx / used,  d = 0..r   (w[0] = 1)
total   = w[0] + 2.0 * (w[1] + w[2] + ... + w[r]), added in that order; each w[d] is then divided by it
line(p) = w[0] * z[p], then for d = 1..r in this order: + w[d] * (z[p - d] + z[p + d])
          beyond an edge the ground is mirrored about the edge itself (cell -1 is cell 0,
          cell n is cell n - 1), as often as needed
s       = 0.5 * (A + B),  A = the lines along the rows, then the columns of that;
                          B = the lines along the columns, then the rows of that
factor  = min(s / full_rise_height_m, 1.0)                                if s >= 0
        = sinking_share * max(s / full_sinking_depth_m, -1.0)             if s < 0
```

`z` is the starting ground, m, and 0 m is sea level. The sum of the two neighbours before the weight makes a mirrored map give the mirrored bits, and the mean of the two orders makes a transposed one give the transposed bits. The pattern does not ask what is sea: a hollow inland whose surroundings lie below 0 sinks as well. `used` bounds the time. A smoothing as long as the map's longer side already leaves less than 1 % of the longest wave that a mirrored map holds (`exp(-pi^2 / 2)`).

**RISE.** With a map, a dry outlet cell moves by `rise_m * factor` if its factor is below 0, and by 0 if not. Every other cell moves by `rise_m * factor`, as today. Without a map nothing changes.

**ROOM of lakes.** Today the water level of a lake whose exit is base level stays put: `top = filled`. Such an exit can now sink, so `top = filled + rise(exit)` for every lake. Where the exit does not sink, `rise(exit)` is 0 and the bits are the same. The same goes for the nudge in FILLING: its condition that the exit is not base level goes. An outlet cell can hold sediment (a sea cell at the edge that a delta raised), and then the two orders of adding differ by a rounding.

**The ledger.** What rises and what sinks are added up apart: `uplift_m3` (an input, as today) and `sinking_m3`, above 0 (an output).

**Colours** (the user, 2026-12-26, on `out/s61/look.html`). The ground colour "Uplift" gets a two-sided scale for all worlds: purple sinks, light grey stays, orange rises. It runs from -1 to +1 times the rate, so equal strength is equal speed. A world without sinking uses only the half from grey to orange. Rivers over it are dark blue everywhere: the contrast with the five stops is 2.8, 5.8, 15.1, 10.3 and 6.3 to 1, while near white has 1.1 to 1 in the middle.

### What was tried

Scripts, logs, the patch (`sinking.patch`) and pictures are in `out/s61/` (not committed). The trial's program is `main` with the three changes above (RISE; ROOM with the nudge; the range check of a loaded map); the map was made in Python.

1. **The milestone's world comes out again** (`scripts/worlds.py`): seed 1, 200 m cells, a fixed sea. Sea in % of the map: 39.3, 36.4, 34.9, 33.3 and **30.4** at 100, 200, 300, 400 and 500 kyr. The draft's trial, which mirrored the ground about the middle of the edge cells and not about the edge, gave 39.2, 36.4, 34.8 and 30.6 (at 100, 200, 300 and 500). 43.5 % of the map sinks. With the weights from `math.exp` (point 6), which change the map by at most 3e-16, it is 30.5 % (`scripts/reference.py`): single rivers then take another way, and the ground differs by 2.3 m in the mean. So the figure is good to some tenths of a percent, and the comparison bit for bit under "Done when" needs the plan's rule to the last bit.
2. **With the map of today** the trial's program gives S57's world at 50 kyr bit for bit in all 12 fields.
3. **The speed.** Sea at 500 kyr:

   | Uplift | Sinking follows | Sinking stays at 0.5 mm/yr |
   |---|---|---|
   | 0.5 mm/yr | 30.6 % | 35.0 % |
   | 1 mm/yr | 30.4 % | the same run |
   | 2 mm/yr | 31.8 % | 23.3 % |
   | 1 mm/yr, 0 from 250 kyr on | 26.6 % | 33.2 % |

   Every ledger of these runs closes, at 0.10 of its limit or less.
4. **`check_step.py` on ground that sinks** (`scripts/steps.py`, with the three changes in Python): 12 of 12 cases match bit for bit, at steps of 500, 1000 and 5000 yr, n = 1 and 2, three seeds, 200 m cells, with 11 to 152 dry edge cells that sink. The same hand wrote both sides, so this shows that they agree, not that the rule is right.
5. **The ground for `ctest`** (`scripts/sinking_edge.py`, `edge_case.py`): a pool that spills onto a dry outlet cell that sinks. The step matches, and the check fails with today's rule for lakes put back and with today's RISE put back. On `check-64` itself no seed from 1 to 12 has such a lake at its start (`ctest_case.py`); all twelve have 3 to 37 dry outlet cells that sink. This ground does not reach the nudge in FILLING: that takes a pool that fills in one step and sediment on the outlet cell. `scripts/nudge.py` makes 12 such worlds: with the nudge changed in C++ alone 2 of 12 differ, with both changed 12 of 12 match.
6. **The smoothing in C++ and in Python** gives the same bits on two grounds at three smoothings (`scripts/smooth.cpp`, `bits.py`), if Python's weights come from `math.exp`. numpy's `exp` differs in the last bit for some.
7. **Its cost,** once for each new map (`smooth.cpp`, 8 threads, columns in blocks of 64): 0.02, 0.10, 0.85 and 7.9 s at 512², 1024², 2048² and 4096² with 6 km on a 102.4 km map. The reach in cells sets the time: on the default's 51.2 km 4096² takes 18.7 s. Without the blocks it took 15.6 s on the wider map. A step does not get slower.

### Alternatives dropped

- **A rate of its own for the sinking:** a third value in `Forcing`, with a scalar, a command and a control. The user chose the share (table above).
- **A new snapshot version,** for a clearer message in older programs; and **a field of its own** that older programs ignore, which would let them go on without sinking and without a word. The user chose to leave it.
- **Today's colour scale stretched below 0:** the line between sinking and rising has no colour of its own.
- **Rows first, then columns, only once:** half the time, but a transposed map does not give the transposed bits (1300 to 1530 of 1681 cells differ, `scripts/values.py`).
- **Running sums (box filters)** in place of the weights: faster, but the result depends on the direction in which they run.

## Steps

The `executor` does steps 1 to 6, the main session step 7. In the code, "sinking" is the word for a move below 0.

### 1. The pattern: `src/core/config.hpp`, `src/sim/uplift.hpp`, `src/sim/uplift.cpp`

- `UpliftConfig` gets `double sinking_share = 0.0; double smoothing_m = 0.0; double full_rise_height_m = 0.0; double full_sinking_depth_m = 0.0;`. Its comment today says that sinking ground is not allowed because it would reach the sea and change which cells are base level: base level is found again in every step, so that reason is gone. A negative *rate* stays forbidden. Say which keys count when. Line 36 of the same file says of an outlet edge "Its dry cells keep their height": they never rise, and sink where the map is below 0.
- `uplift.hpp`: the header gets THE BROAD PATTERN as written above, UPLIFT MAP says "in [-1, 1]" and which of the two rules applies, RISE the new rule.
- New in `uplift.hpp`: `Field2D<double> smoothed_ground(const Field2D<double>& ground, double smoothing_m);` (`s` above). Public for its tests.
- `make_uplift_factor` keeps its signature. With `sinking_share > 0` it makes the pattern and does not look at the boundary. It throws `std::invalid_argument` for a share outside 0 to 1, a smoothing that is negative or not finite, a height or depth that is not above 0 or not finite, and ground that is not finite. With share 0 the three others are not looked at, so a `UpliftConfig{}` stays valid.
- Speed: `parallel_for` over rows, and over blocks of 64 columns, each copied with its mirrored cells into a strip of its own first (`out/s61/scripts/smooth.cpp`, `rows` and `columns`, is the draft, for square maps only; the real one takes `nx` and `ny`). Within a cell the order of the additions is that of `line` above.
- `CellRise::operator()`:

  ```cpp
  if (factor_.empty()) { return base_[k] != 0 ? 0.0 : rise_m_; }
  const bool dry_outlet = base_[k] != 0 && sea_[k] == 0;
  return dry_outlet && !(factor_[k] < 0.0) ? 0.0 : rise_m_ * factor_[k];
  ```

  `largest()` keeps its value and now reads "the most any cell moves, up or down".

### 2. The step: `lakes`, `world`, `evolution`, `erosion`, `run`

- `lakes.cpp:64` and `:189`: `top = filled[c] + rise(groups.exit[g])` for every group, and no `exit_is_base` in the nudge's condition. Nothing in the program reads `LakeGroups::exit_is_base` after that: remove the field, and let `tests/test_lakes.cpp:160` and `:233` read `fill.base_level` at the exit. `lakes.hpp`: GROUPS, ROOM and FILLING say the new rule.
- `world.cpp:270`: `factor >= -1.0 && factor <= 1.0`, message "has a value outside -1 to 1". `world.hpp:63` and `:138` likewise.
- `evolution.hpp` and `.cpp`: `StepReport` gets `double sinking_m3 = 0.0;  // the step's ledger output by sinking, m^3`. `apply_uplift` adds the rises above 0 to one compensated sum and `-r` of those below 0 to another. Texts: step 2 ("nothing on an outlet cell that is not sea"), "Only uplift raises bedrock", "outlet cells not at all", ROCK LEDGER's inputs and outputs, ITS LIMIT ("bounds every cell's rise").
- `run.cpp` `add_step` and `RunResult`: `sinking_m3`, added to `rock.outputs`. Look through the other users of `StepReport` and `RunResult`, such as the list of members in `tests/test_parallel.cpp:164`.
- `erosion.hpp`: PASSES says that `rise_m` is the most any cell moves, up or down. The code does not change. A river at a dry outlet sees that cell's height of the step's start, so it follows the sinking one step late, as it follows a lake's level.
- `step_checks.cpp` `largest_height_after_uplift` stays: `|h| + rise_m` bounds sinking ground too. Its comment in `step_checks.hpp` says so.

### 3. Config and `lmcli`

- `src/io/config.cpp`: `uplift_keys` (7), `parse_config` (`between(..., 0.0, 1.0)`, `non_negative`, `positive`, `positive`), `format_config`; the four keys stand after `fade_offshore_m`.
- `src/io/stored_config.cpp`: a text without `sinking_share` is read with share 0, and the three others then come from `fallback`, as `belt_depths` does. `with_keys` with all four lines (any valid values), then the three are replaced. The comment in `config.hpp` that lists such keys gets a sentence.
- `configs/default.toml` and `configs/check-64.toml`: `sinking_share = 0.0`, `smoothing_m = 6000.0`, `full_rise_height_m = 100.0`, `full_sinking_depth_m = 200.0`, with a comment that says which rule makes the map and what the values mean. The comments on outlet edges (`default.toml:17`) and on `rate_m_per_yr` ("dry outlet cells do not rise") get the sinking too. No value of today's keys changes.
- `apps/lmcli/run_command.cpp`: `print_rock_ledger` gets `  out: sinking             ` after `out: handed to rivers`, always printed. The line "uplift map:" says "made from the config's fade" or "made from the config's broad pattern", and from a snapshot "the config's fade and pattern are not used".

### 4. Second versions and tools (`tools/python`)

- `step_case.py`: the range -1 to 1 in `read_case`; `cell_rises` with the new RISE; `find_lakes` with `top[c] = water.filled[c] + rises[x]`.
- `step_fills.py:161`: the nudge without `not water.base[x]`, as in C++.
- `check_step.py`: two counts and their flags: "dry outlet cells that sink" (`--expect-sinking-outlet`) and "lakes whose base-level exit sinks" (`--expect-sinking-exit`). Its text on the uplift map names the new script. "Sea cells raised by the map" (line 267) counts cells whose rise is above 0, no longer those whose rise is not 0.
- `check_uplift_map.py SNAPSHOT` (new): the second version of THE BROAD PATTERN. It reads the layers and the config text of a world at time 0, works the map out again (`out/s61/scripts/pattern.py` is the draft, with the weights in `math.exp`; `used` is new) and compares it bit for bit. It fails when the config's share is 0, when the time is not 0, or when no value lies below 0.
- `sinking_edge.py OUT.f64` (new): `out/s61/scripts/sinking_edge.py` in the form of `two_pools.py`.
- `study_runs.py`: `("sinking_out", r"out:\s+sinking")` in `LEDGER` and in `ADDED_LATER`. `balance` becomes `(exported + sinking_out) / (uplift_in + diffusion_in)`, so that 1 still means that the rock volume has stopped changing; `exported` stays.
- `study_coast.py`: the four keys in `ADDED_SINCE`. `check_studies.py` keeps its key set `KEYS_BEFORE_AF3`, which then holds again.

### 5. The app

- `src/core/colour_scales.hpp`:

  ```cpp
  // Sinks, stays, rises: from -1 to 1 times the uplift rate.
  inline constexpr std::array<Rgb, 5> uplift_ramp{{
      {0.416, 0.318, 0.639}, {0.600, 0.545, 0.760}, {0.930, 0.920, 0.910},
      {0.980, 0.720, 0.390}, {0.880, 0.510, 0.080}}};
  ```

  `scale_colour(GroundColour ground, double t)` reads `uplift_ramp` for uplift and `area_ramp` for the others. A cell's value on the scale is `0.5 + 0.5 * factor`. `river_over(uplift, t)` is `river_on_light_colour` for every t. The comments that say "every ground colour but the natural one" are corrected.
- `shaders/map.frag` and `shaders/terrain.frag`: the table, the same choice in `scale_colour`, `0.5 + 0.5 * value` for uplift in `scale_value`, and the river's colour. `map.frag` gets `const int ground_uplift = 2;`.
- `apps/landmotun/shading_reference.cpp`: the copy of all this (`scale_value`, both pictures, the mark `river_on_light`, no jump of the river's colour over uplift). `shading_scenes.cpp`: the uplift of "river paint, uplift" goes from -0.95 to 0.95 and that scene needs `on_uplift`, `river_on_light` and `water`; the uplift of "layers" goes from -1 to 1.
- `src/session/legend.cpp/.hpp`: labels "-1", "0", "1 mm/yr" at 1 mm a year ("0", "0", "0 mm/yr" at 0, never "-0"), and which table the bar uses (a flag as `height`, or the table itself). `apps/landmotun/colours.cpp`: `gradient` takes a `std::span<const Rgb>`; the sample and the bar of uplift use `uplift_ramp`.
- `src/session/cell_card.cpp`: the row reads "rises" with 0 or more and "sinks" with the size of the rate below 0 (`with_two_digits` is for values of 0 or more). With the uplift at 0, sinking ground has a rise of -0.0: the card then reads "rises 0 mm/yr" and `exact_values` 0, not "-0". Below 0 `exact_values` keeps the sign.
- `src/session/new_map_settings.cpp`: four rows in the group "Where the land rises" of "more settings", after the fades: the share in %, the smoothing in km, the height and the depth in m. `src/io/settings_help.cpp`: four entries in the same order, and changed texts for "uplift" in `view`, `rate_m_per_yr` ("Outlet cells stay fixed") and the two fades ("used when nothing sinks"). Simple wording, at most 150 characters in `text`; Codex writes the final one.
- `apps/landmotun/forcing_panel.cpp`: the text of "Uplift" says that the sinking follows it. `src/render/map_view.hpp:38`: "from 0 to 1" becomes "from -1 to 1".
- `smoke_colour_checks.cpp` stays as it is: the smoke run's world does not sink.

### 6. Tests

As listed under Tests.

### 7. Documents and pictures (main session)

- `docs/conventions.md`: the entries on base level, lakes filling, the uplift map, the colour tables and THE CUT; the new check script beside `check_step.py`.
- `docs/models/uplift.md` (new): what moves the ground. It takes over "The uplift map" from `stream-power.md`, which then links to it, and adds the pattern, why 6 km, 100 m, 200 m and 0.5 (`docs/research/sinking-ground.md`, section 5), what it cannot do (no pattern that changes during a run, no bending of the crust, no compaction) and its tests. In `stream-power.md` also the step's point 2, the ledger row, the parameter table, the tests' table and the two entries of the limits on outlet cells and on "nothing sinks".
- `README.md` with `write-docs`: the caption of the uplift picture, "more settings", the table of config keys, and in the limits "Edges.", "Uplift." and the entry on worlds without a saved uplift map.
- `docs/images/overlay-uplift.jpg` (new colours) and `new-map.jpg` ("more settings (17)") are retaken, and `docs/images/README.md` names S61. `app-3d`, `worlds` and the other overlays are taken too and must come out byte for byte the same.
- `STATUS.md`, `HISTORY.md`, `IMPLEMENTATION.md` (S61 done; S64 gets: "the smoothing takes 19 s once for a new map of 4096² on 51.2 km, 8 s on 102.4 km, and longer on a smaller map").

## Numerics

- **Units:** the four keys are a share without unit, m, m and m. `factor` has no unit and lies in [-1, 1]; a step moves a cell by `rate (m/yr) * dt (yr) * factor`.
- **Conserved:** the ledger closes with sinking as an output of its own. What a cell sinks by is booked as intended, from RISE and not from the heights after the step, so a cell that does not move by its rise shows up as a residual.
- **Stability:** moving the ground is explicit and exact, with no limit on the step. `|factor| <= 1`, so `rise_m` still bounds what any cell moves by, which PASSES, ITS LIMIT and the overflow checks use.
- **Ground that sinks below its receiver's old level** within a step neither erodes nor rises through erosion: ONE PASS has `h = h_dep` where `h_dep <= b`. That rule exists for lake shores and is only used more often now.
- **Bit for bit the same with `sinking_share = 0`:** every world, snapshot field and pinned hash. `rise(exit)` is exactly 0 at an outlet cell that does not sink, and adding 0 to `filled` changes no bit.
- **Second versions must reach:** a dry outlet cell that sinks, a lake that spills onto one, and the pattern at a smoothing shorter and longer than the map, on a map with `nx != ny`.
- **Cell size and time step:** the pattern is in metres. A wave of 3.2 km keeps the same share at 100 and 400 m cells to within 0.6 % of its height (test 2).

## Tests

Each test is seen to fail once with the broken rule named in the last column.

| # | Test, where | Input | Expected, and where from | Broken on purpose |
|---|---|---|---|---|
| 1 | A slope, `test_uplift.cpp` | `z = 0.2 (x - 3200 m)`, 64 cells of 100 m and 16 of 400 m, smoothing 500 m, heights 100 and 200 m, share 0.5; the columns whose reach (15 and 3 cells) stays on the map | Smoothing leaves a plane as it is, so by hand: at 100 m cells column 15 -0.5, 22 -0.475, 27 -0.225, 33 0.3, 36 0.9, 40 1; at 400 m column 3 -0.5, 6 -0.3, 8 0.4, 9 1. To 1e-12 | the height and the depth swapped; the share left out; weights not divided by their total |
| 2 | A wave keeps its share, `test_uplift.cpp` | `smoothed_ground` of `100 cos(2 pi x / 3200 m)`, 64 x 24 cells of 100 m and 16 x 6 of 400 m, smoothing 500 m, all cells | `exp(-2 pi^2 500^2 / 3200^2) = 0.6176` of the height (the transform of a Gaussian), to 1 m of 100 (cutting at 3 smoothings costs 0.3 and 0.6 m). The crests lie on the edges, so this tests the mirror too | smoothing 10 % longer (5.4 m off); the edge cell repeated instead of the mirror; `nx` and `ny` swapped in the mirror |
| 3 | Turned and mirrored maps, `test_uplift.cpp` | random heights of -300 to 300 m, 41 x 29, smoothing 700 m at 100 and 400 m cells and 2000 m at 100 m (reaches over the edge twice) | the turned map's factors bit for bit, for all eight turns. Symmetry | rows then columns only; the two neighbours added one after the other |
| 4 | A very long smoothing, `test_uplift.cpp` | 1e9 m on a 30 x 20 map of 100 m cells | the bits of 3000 m, the longer side. The rule | `used` taken from the shorter side |
| 5 | Refusals, `test_uplift.cpp` | share -0.1, 1.1, NaN; smoothing -1; height 0; depth 0; one height of the ground infinite or NaN; and the bad smoothing, height and depth with share 0 | throws; with share 0 those three do not | one check left out |
| 6 | RISE, the test "CellRise: outlet cells stay ..." extended | rise 8 m, factor -0.5 and 1 on a dry outlet, -0.5 on sea and on land | -4, 0, -4, -4 by hand | today's RISE |
| 7 | A lake whose exit sinks, `test_lakes.cpp` (`Basin` gets a constructor that takes a `World`, for its map and sediment) | ground 100, 90, 90, 150, 200 m, west outlet, rise 5 m, factor -0.4 at the exit and -0.2 on the bed | level 98, beds 89, room 9 in each, capacity 18, by hand (today's rule gives 22); with a rise of 50 m: level 80, beds 80, no room | today's `top` |
| 8 | No lake is left a rounding deep, `test_lakes.cpp` | 2000 random cases: a pool of 2 mm at 6 to 7 m, 0.5 to 3 m of sediment on the outlet, rise -0.3 to -0.4 m. The groups are made, then the bedrock moves by RISE, as in a step, then the lake gets all that it has room for | the lake's ground is not below the exit's, bit for bit, in every case; and in at least 50 cases `(b + rise) + s` lies above `(b + s) + rise` (9 % expected), so that the rule is needed. Its own purpose | the nudge's old condition |
| 9 | Ground without rivers, `test_uplift.cpp` | flat worlds at +100 m and -300 m, factor -0.5 on one half and 1 on the other, 1 mm/yr, no erosion or creep, 50 kyr in steps of 500 and of 5000 yr, cells of 100 and 400 m | speed times time: -25 m, dry outlet cells included; +50 m on the rising half, 0 on its dry outlet cells. To 1e-9 m. `sinking_m3` is 25 m times the sinking area, `uplift_m3` 50 m times the rising area without its dry outlets, to 1e-12 | an outlet that does not sink; sinking booked as less uplift |
| 10 | The ledger closes, `test_uplift.cpp` | `terrain_config()` with share 0.5, smoothing 1000 m, heights 100 and 200 m (1110 of its 3072 cells sink, worked out in Python; with 6000 m none does), all processes, g 0 and 0.5, steps of 500 and 5000 yr | `rock_balances()`, and `sinking_m3 > 0`. Conservation | `sinking_m3` not added to the outputs |
| 11 | Saved and continued, `test_uplift.cpp` | the same world, 10 steps in one and in two runs with a file between | the same world bit for bit; -1 loads; -1.1, 1.5 and NaN are refused | the old range |
| 12 | Config, `test_config.cpp`, `test_settings_help.cpp` | the four keys; a text without them | read, written, each range refused with its message; an older text gives share 0 and the fallback's three others | the fallback's share taken as well |
| 13 | `ctest`: the map | `check_uplift_map.py` on `check-64` with share 0.5: as it is (966 of 4096 cells sink), with `ny = 40` (855 of 2560), and with seed 6 and `smoothing_m = 100000` (all sink, factors about -0.12) | the second version bit for bit | rows then columns only, in C++; `nx` and `ny` swapped |
| 14 | `ctest`: a step | `check_step.py` on `check-64` with share 0.5, from its start and after 20 kyr (`--expect-sinking-outlet`), and on `sinking_edge.py`'s ground at g = 1 (`--expect-sinking-exit`) | the second version bit for bit | today's `top` and today's RISE, in C++ (both seen to fail in the trial, in Python). The nudge is not reached here: no tool writes a world with sediment on its outlet. Test 8 covers it in C++, and "Done when" 4 its Python copy |
| 15 | `check_studies.py` | a made-up ledger text with and without the line "out: sinking" | read, and 0; a balance worked out by hand | the name missing in `ADDED_LATER` |
| 16 | Colours, `test_colour_scales.cpp`, `test_shader_copies.cpp`, `test_legend.cpp`, `test_cell_card.cpp`, `test_new_map_settings.cpp` | the table's ends and middle; rivers over uplift at t = 0.1, 0.5 and 0.9; the tables in both shaders; rate 2 mm/yr; a cell with factor -0.5 at 1 mm/yr and at 0; the lists | the approved values: purple, grey, orange; dark blue; equal; "-2", "0", "2 mm/yr"; "sinks" 0.5 mm/yr, and at 0 "rises" 0 and labels without "-0"; 14 numbers and 28 settings | the old scale; one stop changed in one shader; the old sizes |
| 17 | `landmotun --check-shading` | the two scenes above | the CPU's copy, within its limits | `0.5 + 0.5 * value` left out in each shader |

**Existing tests that must not change:** the pinned hashes in `test_evolution.cpp`, every existing `check_step.py` and `check_routing.py` case, and the tests of the fade. **Tests that change on purpose:** `test_uplift.cpp`'s "A value outside 0 to 1" (now -1 to 1: -0.1 is valid); `test_lakes.cpp:160` and `:233` (the field is gone, the same facts are read from the fill); the uplift parts of `test_legend.cpp` and `test_colour_scales.cpp` and the counts in `test_new_map_settings.cpp` (the approved colours and four new settings).

## Done when

1. `echo '{}' | .claude/hooks/test-on-stop.sh` passes, and so do the presets `release` and `tsan`, one after the other.
2. **The trial's world comes out again.** `out/s61/world.toml` is `configs/default.toml` with `width_m = 102400.0`, `nx = 512`, `ny = 512` and `sinking_share = 0.5`:

   ```
   build/release/bin/lmcli route out/s61/world.toml --save out/s61/t0.lmsnap --routing
   build/release/bin/lmcli run out/s61/world.toml --from out/s61/t0.lmsnap --years 500000 --save out/s61/t500.lmsnap --routing
   tools/.venv/bin/python -I tools/python/study_sea.py --snapshots out/s61/t500.lmsnap
   ```

   Expected: the ledger says OK; "sea, %" is 30.5; and every field equals that of `out/s61/reference/k500.lmsnap` bit for bit (made by the trial's program with the map worked out in Python by the rule above, `scripts/reference.py`).
3. With `sinking_share = 0.0` the same config gives S57's world at 50 kyr (`out/s57/study/runs/n512-s1/`) bit for bit in all fields.
4. `out/s61/scripts/steps.py`, pointed at the built program and at `tools/python/check_step.py`: 12 of 12 match, at steps of 500, 1000 and 5000 yr. `out/s61/scripts/nudge.py`, pointed at the same: 12 of 12 match and every lake ends full.
5. `python3 tools/python/run_beside.py build/release/bin/landmotun --check-shading` and `--smoke` pass.
6. A new map at 4096² with `sinking_share = 0.5` takes at most 10 s longer than with 0 on 102.4 km and at most 23 s longer on the default's 51.2 km (trial: 7.9 and 18.7 s), and a default step at 4096² is not slower than before (10.3 s at S57; measured before and after on the same day).
7. **The user has seen a sinking world in the app:** `out/s61/t500.lmsnap` with the colour "Uplift", with sea and lakes shown and hidden, a card pinned on sinking ground, and the four rows under "more settings".

The review is `/code-review high`, then Codex at `high` (numerics), then the `reviewer`.

## Risks

- **The UI refactor changes once more before it is merged.** Then step 5's files may look different. The build starts by comparing the names in step 5 with the code; what is missing is reported, not improvised.
- **The rows and columns swapped on a map that is not square.** Tests 2, 3 and 13 have such maps. Test 4 compares the function with itself and would not notice.
- **`std::exp` and `math.exp`** agree because both call the C library's. A compiler that replaces the loop over the weights by a vector version would break test 13. Then the weights are made in a loop that is not vectorised, not in Python with a tolerance.
- **The smoothing on small maps with fine cells:** 6 km on a 10 km map at 4096² reaches 7400 cells to each side and takes about two minutes (scaled from the trial, not measured). It is off by default; S64 has to look at it before it turns the sinking on.
- **Shallow lakes on 1 to 3 % of the map** at 400 to 500 kyr are expected with a fixed sea. S62 takes them away again.

## Out of scope

- The sea level (S62, S63), values for the default (S64), and a pattern that changes during a run.
- Sinking hills beside the coast, and hills on the map's edge that no river wears down (a known limit).
- A control for the sinking in "Uplift and rain", and a preview of the pattern on the New map page.
- Other ways to make the smoothing faster than the blocks of columns.
- The measures in `accuracy_cells.py`, which look at cells of full uplift only.

## Execute notes

**Before the build** (2026-12-26, main session)
1. The UI refactor is merged (`main` at e81ba4b), and this branch is rebased on it. Every file that step 5 names exists and is the same as at 0ac9fa9. In the simulation only the names of the flow directions changed (`src/sim/flow.cpp`), in `src/io` a new `config_problem` and one message of `stored_config.cpp`.
2. Windows open unseen now: wherever this plan says `run_beside.py`, `--smoke` and `--check-shading` are started with `python3 tools/python/run_hidden.py <program> ...` (`CLAUDE.md`, "Windows").
3. `out/s61/lmcli-before` is the release `lmcli` from before the step, for "Done when" 6. The main session does the timings, "Done when" 2 to 4 and step 7.

**The `executor`'s deviations** (2026-12-26, 11:40 to 12:20)
1. The smoothing works in place on two fields, not on buffers of its own. The order of the additions is that of `line`.
2. `Legend` has a flag, `two_sided`, beside `height`; the plan left this open.
3. Test 8 takes its random numbers from `lm::Xoshiro256ss`. With numbers of only 32 bits no sum was ever rounded, and the test's own "at least 50 cases" failed.
4. Two existing tests changed that the plan does not name, both for the four new keys: `test_settings_help.cpp` (16 map numbers are now 20) and `test_config.cpp` (`base_text` has the keys, so line numbers after them move by 4; the "awkward" config sets them, since a height or depth of 0 is refused).
5. The hook failed twice on "the help's entries stand in the order it shows them": an object file was older than its source, as the hook had compiled while the `executor` was still editing. With the files touched and built again it passes.

**Main session, after the build**
1. `src/core/parallel.hpp` says that "threads do not change results" (`tests/test_parallel.cpp`) holds every user of the threads in `lm_sim` to the same bits. The plan had no such test for the smoothing; now it is in that test (3 km on 300 x 217 cells, 1, 2, 3 and 8 threads).
2. **The user's look** (2026-12-26, `out/s61/t500.lmsnap` in the app): the coast looks a bit weird, with ponds and tiny islands at the ragged edge of the sand plains. Measured (`out/s61/coast/coast.py`), ponds of at most 1 km2 per 100 km of coast on seed 1 at 200 m cells: 1.7 without sinking, 38.9 with it. In the draft's trial worlds with a changing sea 1.2 (falling) and 0.8 (low), but 12.6 and 16.6 at high sea, and 35.6 and 24.2 on seeds 2 and 3 at 100 m. So the risk "S62 takes them away again" above holds at falling and low sea only. **The user's decision:** finish S61 as built; a step of its own for the coast comes before S64, which turns the sinking on.
3. **`/simplify`** (2026-12-26, four readers; no result changes). The two passes of the smoothing share one loop (`add_lines`). Which table a ground colour takes is said once, `scale_of` in `core/colour_scales.hpp`, so the legend's flag `two_sided` (deviation 2) is gone again, and with it the older `height`, which nothing read any more; `test_colour_scales.cpp` checks the table in their place. `UpliftConfig::sinks()` for the two places that ask. The names in `stored_config.cpp` say again what was just added. RISE is told once, in `uplift.hpp`. In the tests, one helper each for turned fields, the shaders' tables and a run of `check-64`. Blocks of 16 columns in place of 64: 12.1 s in place of 15.5 at 4096² on 51.2 km and 6.1 in place of 6.9 on 102.4 km, the same bits (`out/s61/strip/run.log`). **Left:** the river's colour as a uniform for both shaders (it would reach into S58's code, and `--check-shading` would no longer check that rule by itself); "-0" handled in `number_text` for all callers; helpers for the older config texts in `test_config.cpp`.
4. **"Done when" 6** (2026-12-26, release, 8 threads, after `/simplify`; `out/s61/timing/`). A new map at 4096² with `sinking_share = 0.5` takes 10.2 s longer than with 0 on 51.2 km (15.1 against 4.9 s; at most 23 asked) and 4.3 s on 102.4 km (9.1 against 4.8 s; at most 10 asked). A default step at 4096²: 10.34 and 9.85 s before the step, 9.75 and 9.48 s after it. The start of `world.toml` and 20 kyr of it are the same before and after `/simplify` in every field.
5. **Codex's review** (2026-12-26, ten findings). Fixed: the legend's right-hand label could read "-0 mm/yr" at a rate of -0.0; the ledger test and the split-run test had no valley floors; `check_studies.py`'s made-up ledger could not tell what left the map from what the rivers brought; two checks in `test_uplift.cpp` let NaN pass. Held up and left as it is: where an exit sinks to within a few cm of 0 m from much higher, rounding can be more than the 8 spacings of FILLING, and the lake stays about 1e-15 m deep. The rule stays as planned, since it is a frozen one with a second version, and `out/s61/t500.lmsnap` has no such cell among its 6216 lake cells; `lakes.hpp` says so now. Not followed up: overflows with heights or cells of 1e307 m and more; a division by zero in `balance()` for a world where nothing comes in; a ground of -0.0 m in `check_uplift_map.py`; lakes without room, which `--expect-sinking-exit` leaves out on purpose, as they show nothing.
6. **The `reviewer`** (2026-12-26, four findings, no wrong result). Fixed: `ctest` had no sinking ground with rock layers, so a step whose layers don't follow the sinking would have passed (new case "sinking ground with rock layers", seen to fail); the help of "west edge" still said that edge cells keep their starting height; test 12 was noted as seen to fail, but its name was typed wrong and no test ran, so it was broken again and does fail; `STATUS.md` spoke of six steps of M4f. The records of step 7 come after the user's approval. These fixes were not reviewed again: they change two texts, tests and one sign in the legend.
