# S47c plan: the ground that follows the flow

Planned by: Fable, 2026-12-20 (the effort was not read in the sessions, `model-workflow.md` sets high; no advisor). Two plan sessions: the laptop crashed in the first, after the user's choice of the surface; the second read its transcript, ran the measurement that was cut off again and wrote this file.
Approved by user: 2026-12-20

Two execute sessions at most. The first ends with the user's look (Changes 7), as soon as the tests of Changes 6 pass; checks 1 to 8 and the documents follow. If the look fails at shores (Risks 1), stop there.

## Goal

Why: between the cells the ground is made of S46's curved pieces, which keep each cell's height as their mean and know nothing of where the water runs. In a valley along the cells' diagonal they make a pit at every river cell and a saddle between two, 42 to 55 m a cell in deep valleys, and ribs on the valley walls. S47 mends this within a cell of rivers from 1 km²; every smaller valley keeps its pits, fins and ribs (the user's look of S47, 2026-12-20; `STATUS.md`, Open questions). Step: `IMPLEMENTATION.md`, M4d, S47c.

What it delivers: a base surface that follows the flow directions, in place of the curved pieces. Where water collects, the ground runs straight from cell to cell along the flow; away from it the ground is rounded. S47's channels are cut into it, with a shorter reach. The simulation is unchanged: only the 3D ground finer than a cell changes, and what `lmcli tile` and `lmcli detail` write of it.

Decided by the user, 2026-12-20:

1. **The ground between the cells may give up the cells' mean everywhere,** if the land looks natural in return (`PLAN.md`, decision log).
2. **Surface C of the prototype:** flow facets with soft rounding, chosen by eye from four surfaces at three places.

Proposed in the plan session and approved with this plan:

3. **The channel's valley rule reaches 0.3 cells** beyond the channel's edge (1 before).
4. **A level -1 tile that misses the 1 ms budget is measured and reported,** and the user decides at the review; the execute session does not optimise beyond this plan.

## Conventions touched

- **"Detail is the ground finer than a cell"** (`docs/conventions.md`, Rendering): the sentence on the mean and "This holds only while the noise stays TIED and the curved pieces keep their mean" go; the new rules of the base take their place (Changes 8).
- **M4d's rules for all steps** (`IMPLEMENTATION.md`): the mean rule is reworded by the plan session already.
- **Rules that exist twice:** none changes. Level 0 keeps the cells' mesh, so mesh vertices, the lighting normal, the river paint and the colour ramp are untouched.
- **Config keys:** none. **Snapshot version:** unchanged. **Python second definitions:** none; `lm_detail` has no Python copy.
- **Not frozen:** no hash of the detail is pinned (`detail/ground.hpp`, NOT FROZEN).
- **Threads:** tiles are made with `parallel_for`, so the tsan preset is run (`docs/conventions.md`, the simulation thread's rules).

## Approach

### What was tried

All of it is in gitignored `out/base/` (throwaway Python on rasters dumped from the built code, a small renderer, two C++ timing programs), on `out/s47/deep/w512.lmsnap` (S47's plan says how to make it again), at 100 m cells and exaggeration 2: the deep valley around cell (273, 273), a hillside around (270, 300) and a plain around (125, 40).

- **Four surfaces, the user chose by eye** (`valley-*.png`, `hill-*.png`, `plain-*.png`): A today; B a bicubic surface through the centres; C flow facets, softly rounded; D flow facets, sharp. On small diagonal rivers (0.05 to 0.25 km²) A lies a median of 15.5 m below the cell at its centre and -13 to +24 m off the straight line between two cells; B 0 and -7 to +24 m; D 0 and within 1 m. On the plain B, C and D are within 0.4 m of each other. A fifth, B with the humps taken out on diagonals, left sharp fins on steep ground.
- **C in an exact form** (what this plan builds; the user chose from a version that averaged 25 samples a point): against brute force (400 x 400 samples) the closed form is off by 0.0002 m at most. Against the version shown it is off by 0.39 m rms in the valley, 0.34 m on the hillside and 0.03 m on the plain, where today's surface is 8.5, 7.3 and 0.8 m off it (`built-valley.png`, `built-hill.png`, `built-gullies.png`).
- **Tile time** (`bench2.cpp`, release, one thread, the base alone timed beside today's tile): a tile takes about 0.52 ms at levels -4 and -7 (0.38 to 0.44 today). At level -1 about 0.83 ms on a box of mountains (0.49 today, 100 tiles) and about 1.1 ms on a box with many shores (0.69 today, 9 tiles, so a rough figure). Not counted: the second base beside deep water, and a second set-up for the channels' walls (Risks 2).
- **What it costs the mean** (valley, hillside, plain; today in brackets): at the cells' centres the ground is 5.4, 4.4 and 0.4 m rms off the cell (7.0, 5.7, 0.5); the cells' means are 8.0, 6.7 and 0.5 m rms off (3.1, 2.5, 0.3), in the valley from -26 to +32 m, and 97 % of its cells by over 1 m (11 % today).
- **The channels' reach** (`reach-valley.png`, `reach-hill.png`; the bottom-left panels are what this plan builds). Within a cell of a channel the valley rule moves the new base by 4.0 m rms and up to 28 m at a reach of 1 cell, 1.9 and 16 m at 0.5, 1.5 and 10 m at 0.3, 1.1 and 9 m with the cut alone (valley; the hillside is alike). At 1 cell it smears a blurred band along the foot of a side valley; at 0.3 the ground beside the river stays crisp.
- **A gradual start of the channels is not needed.** At a reach of 1 cell the channels' heads sit in hollows of 5 to 10 m with ground raised by 12 to 18 m beside them (median of 3 and 5 heads); at 0.3 cells it is about 2.5 m down and 5 m up. Letting the rule come in between 0.25 and 1 km² only deepens the hollow (3.7 and 6.1 m).

### The base

Names as in `detail/ground.hpp`. `smoothstep(x) = x x (3 - 2 x)` with x held to 0..1.

Per cell, more:

- `say`: how much its flow link counts when a square is cut. 0 on a wet cell and on a cell that is its own receiver; else `smoothstep((area / dx² - 1) / (flow_full_cells - 1))`: 0 for a cell that drains only itself, 1 from five cells' area.
- `stream`: how much its link is a stream. 0 on a wet cell; else `smoothstep(ln(area / stream_least_area_m2) / ln(stream_full_area_m2 / stream_least_area_m2))`: 0 up to 0.05 km², 1 from 0.5 km².

A cell's LINK is the straight line from its centre to its receiver's, if it is dry and not its own receiver. A source without receivers has no links.

**THE FLOW FACETS** of a height field Z (z or z'). In the square of the four centres around a point, with corners sw, se, nw, ne and the point at (fx, fy) in it:

```
T      = Z_sw + Z_ne - Z_se - Z_nw
slash  = the largest say of the links that run along its south-west to north-east diagonal
         (sw's if its receiver is ne, ne's if its receiver is sw), 0 without one
back   = the same for the other diagonal (se's and nw's)
alpha  = 1 - back where T >= 0, slash where T < 0
F      = Z_sw + fx (Z_se - Z_sw) + fy (Z_nw - Z_sw)
         + T (alpha min(fx, fy) + (1 - alpha) max(fx + fy - 1, 0))
```

Two flat triangles, cut along the south-west to north-east diagonal where alpha is 1 and along the other where it is 0. Without a link the cut is along the higher diagonal, so a spur stays whole. A link along the lower diagonal moves the cut onto it by its say, so its valley runs straight from centre to centre, with no hump between (level 0 has that hump on one diagonal). On a square's edge F is the straight line between the two corners whatever alpha is, so F has no step.

**THE ROUNDING.** Over the links with a stream above 0 at either end, d the distance in cells from the point to the link and t where its nearest point is along it:

```
s(t)  = stream of its cell + t (stream' - stream of its cell)
        stream' = its receiver's stream, or its own where the receiver is wet
c     = min(1, the least of d / stream_reach + 1 - s(t))
h     = max(round_most smoothstep(c), round_least)
base  = the mean of F over the square from (u - h, v - h) to (u + h, v + h)
```

On a stream from 0.5 km² h is next to nothing and the valley line is a crease; from 0.7 cells away, and wherever only smaller water runs, h is 0.6 cells and the ground is smooth. The mean is worked out exactly (Numerics), not sampled.

**DEEP WATER** keeps its form with the base in the curved pieces' place: `G = the base of z where w = 0, of z' where w = 1, else mix(base of z, base of z', w)`. T and alpha are of the field in use; the says and the rounding are the same for both.

Everything after G is as today: the octaves (still TIED), THE MOVE and THE CUT, SHORES, THE MOVED LINE, THE DRAWN SHORE, LEVELS.

### The channels on it

`channel_reach` goes from 1.0 to 0.3 cells. Nothing else of CHANNELS changes: pieces from 1 km², the wall taken from G at `channel_reach` beyond the channel's edge, the weights, THE CUT. `piece_search` in `channels.cpp` follows from the constant.

### What becomes of the mean rule

No cell keeps its height as the mean of its detail. In its place, each with a test:

1. On a plane the base is the plane.
2. The base is within the heights of the 4 x 4 cells around a point (cells floor(u) - 1 to floor(u) + 2, and the same for v). `curved_widening` goes, and a tile's bound gets tighter.
3. On the link of a stream from 0.5 km² the base is the straight line between the two cells' heights, and at such a cell's centre it is the cell's height, both within `T round_least` (millimetres).
4. The ground has no step. It has creases on purpose (along streams), and faint ones where the nearest link changes.

The octaves keep their mean of 0 over every cell and are 0 at the coarser level's vertices, as now.

### Alternatives dropped

- **B, C as first tried and D** (above). D's price: gullies ruler-straight in eight directions and flat faces on steep walls.
- **A gradual start for channels** between 0.25 and 1 km² (above): not needed at a reach of 0.3.
- **Walls from the facets without the rounding,** which would spare the channels their own set-up: not tried, so not planned.
- **Keeping DEEP WATER out:** the base passes near the cells, so mounds could not form as they did, but shores were not tried (Risks 1) and S46g's rule is left alone.

## Changes

1. **`src/detail/ground.hpp`, the header text:** PER CELL gets `say` and `stream`. THE CURVED PIECES is replaced by THE FLOW FACETS and THE ROUNDING (Approach and Numerics). DEEP WATER, THE FREE GROUND, CHANNELS' opening lines and THE MOVE's last sentences say "the base" where they say B, and drop what was true of the mean only (the pit at every river cell is the old surface's). THE MEAN is replaced by the four rules above and the figures as built. REPRODUCIBLE names `std::log` beside `std::pow`. The constants: `flow_full_cells = 5.0`, `stream_least_area_m2 = 5e4`, `stream_full_area_m2 = 5e5`, `stream_reach = 0.7`, `round_most = 0.6`, `round_least = 1e-4`, each "No source" (5e4 is also the default of `[erosion] channel_area_m2`, which the detail does not read); `curved_widening` goes.
2. **`src/detail/flow_base.hpp`, `flow_base.cpp` (new, in `lm_detail`'s `CMakeLists.txt`), so that `ground.cpp` stays under 600 lines.** The names are a proposal:
   - `class FlowLinks`: made for a box of cells from the source and the window's water values. It holds `slash` and `back` per square and the links with a stream, listed per cell by the links that can reach a point nearest to it (count, then fill, in the order of the links' cells, as `Channels` lists its parts).
   - `double FlowLinks::share(int i, int j, double twist) const`: alpha of the square whose south-west corner is the centre of cell (i, j).
   - `double FlowLinks::rounding(double u, double v) const`: h.
   - Without receivers in the source it holds nothing: `share` goes by the twist alone, `rounding` is `round_most`.
3. **`src/detail/ground.hpp`, `ground.cpp`, `SourceWindow` and `DetailGround`:**
   - `SourceWindow` holds a `FlowLinks`. `curved_sum` is replaced by `double base(const Field2D<double>& heights, double u, double v) const` and `double flow_facets(const Field2D<double>& heights, double u, double v) const` (F, for the tests). `smooth_ground` keeps its shape. `curved_weights` goes.
   - The window's callers (`DetailGround`, `channel_parts`) ask for three cells more on each side where they ask for two: the links that set a point's rounding belong to cells up to two away, and their receivers to cells up to three away. The tests "a point has the same bits whatever box it is asked in" hold the margin.
   - `DetailGround`: `curved_piece` becomes `base(u, v)` (of z), and `flow_facets(u, v)` and `rounding(u, v)` are added beside it.
   - A cell outside the grid is the nearest one inside for the heights, as now, and has no link.
4. **`src/detail/channels.hpp`:** `channel_reach = 0.3`. `channels.cpp` needs no change beyond the window's margin.
5. **`src/detail/tile.cpp`:** `curved_bound` becomes the bound of the base: the cells' range plus the octaves and `rounding_m`, without widening. `level_bound_without_channels` and `map_level_bound` use it; the cells they read (two more on each side) cover the 4 x 4.
6. **Tests** (below).
7. **The user's look,** as soon as Changes 1 to 6 build and their tests pass. Release, 3D, detail on, exaggeration 2, `out/s47/deep/w512.lmsnap` loaded:
   - the deep valley at cell (273, 273) and its side valleys: no pits, fins or ribs, and small valleys that run straight down;
   - the hillside around (270, 300) and the gullies around (265, 292); the plain around (125, 40);
   - beside each, `out/base/reach-valley.png` and `reach-hill.png`, bottom-left panels;
   - on a new default map after a run of 200 kyr or more: a lake shore, a sea shore, a river mouth and a lake's outlet. Shores as before S47c, no mounds, no dry bars in the water;
   - zooming out and in across the hand-over to the cells' mesh (about 36 km from the eye).
8. **`apps/lmcli/detail_command.cpp`, `main.cpp`:** the line "dry cells: the channels move the means of ..." is replaced by two: over the dry cells of the box that are not held, how far the mean of the ground is off the cell's height (rms, least, most, and how many by over 1 m), and how far the ground at the centre is off it. The usage text follows.
9. **Documents:**
   - `docs/conventions.md`, "Detail is the ground finer than a cell": the mean sentences replaced by the four rules; the reach "within a cell" becomes 0.3 cells.
   - `IMPLEMENTATION.md`, S47c: "Measured as built" and the user's look. `STATUS.md`: Done, Known limits (the means' figures; the base's constants have no source; tried at 100 m cells only; valleys run in eight directions), Not yet checked, the first entry of Open questions closed, Next action. `HISTORY.md`.
   - `README.md`: the limits that say "smooth pieces that keep the height of each dry cell away from rivers as their mean" and "within one cell" of a river; `lmcli detail`'s row.
   - `docs/images/`: retake every picture whose 3D ground is drawn finer than a cell (`docs/images/README.md` says how), before the review.

## Numerics

- **Units:** u, v, d, h and the reaches are in cells; heights in metres; areas in m². `say` is in cells' areas, so it means the same at every cell size; `stream` is in m², so the size of the smallest crease is a physical one.
- **The mean of F, exactly.** With `(i, j) = (floor(u), floor(v))`, `fx = u - i`, `fy = v - j`, over the squares `(i + a, j + b)`, a and b from -1 to 1 (h is below 1), each with its own corners, T and alpha:

  ```
  x0 = clamp(fx - h - a, 0, 1)    x1 = clamp(fx + h - a, 0, 1)    (y0, y1 the same with fy, b)
  M(x, y) = lo² (hi / 2 - lo / 6),  lo = min(x, y), hi = max(x, y)
            (the integral of min(s, t) over 0..x, 0..y)
  sum += (x1 - x0) (y1 - y0) (Z_sw + (x0 + x1) / 2 (Z_se - Z_sw) + (y0 + y1) / 2 (Z_nw - Z_sw))
       + T alpha (M(x1, y1) - M(x0, y1) - M(x1, y0) + M(x0, y0))
       + T (1 - alpha) ((x1 - x0) (y1² - y0²) / 2
                        - (M(1 - x0, y1) - M(1 - x1, y1) - M(1 - x0, y0) + M(1 - x1, y0)))
  base = sum / (4 h²)
  ```

  The last line uses `max(s + t - 1, 0) = t - min(1 - s, t)`. A square that the box does not reach adds nothing. `out/base/bench2.cpp` has it in C++ (`FlowGround::at`), if the folder is still there; it holds the squares at the box's edge, where the library must hold the cells (the nearest cell inside the grid).
- **Rounding.** At `h = round_least` the sum is of terms near 1e-8 cells² from values near 1: checked against F itself, off by 5e-7 m at most. `round_least` is not made smaller.
- **Same bits whatever the box:** the least over the links does not depend on their order, and a point's sum runs over its squares in a fixed order. The links are listed per cell in the order of their cells.
- **Maths library:** `stream` uses `std::log`, so it may differ in the last bits between libraries, as the channels' `std::pow` does.
- **Continuity:** F has no step (above); c is the least of continuous functions, since s(t) is the cell's stream at a centre from every link through it; so h and the base have no step.
- **What must stay bit for bit:** nothing of the ground. The simulation, the cells' mesh (level 0), the octaves and the river line are untouched. A source without receivers has no channels and no links.
- **Budgets:** a tile at most 1 ms on one thread (`lmcli detail`'s last line); frame times at most 16.7 ms in every pose of `--frame-times` at 1024² and 4096²; the tiles' memory is unchanged.

## Tests

New, in `tests/test_detail.cpp` unless said (maps with links by hand as in `tests/detail_rivers.hpp`):

1. **"the base is a plane's own heights away from the edge":** with and without links, within 1e-9 m.
2. **"the base stays within the heights of the 4 x 4 cells around":** on a simulated map with rivers and on random heights; no widening.
3. **"a square without a link is cut along its higher diagonal":** `flow_facets` at the square's middle is the higher of the two diagonals' means; with a link of say 1 along the lower one it is that diagonal's mean.
4. **"a stream runs straight from cell to cell":** a diagonal valley whose cells drain 0.5 km² or more: on the links the base is the straight line between the cells' heights, and at their centres the cells' heights, within 0.01 m. With the curved pieces this fails by tens of metres (break the rule once to see it fail).
5. **"away from streams the rounding is whole, on them it is next to none":** `rounding` is `round_most` further than `stream_reach` from every stream link and where no cell drains 0.05 km², `round_least` on a link of full stream, and in between it rises with the distance.
6. **"the base has no step":** across cell borders, square borders, links and where the nearest link changes, two points 1e-7 cells apart differ by less than 1e-4 m.
7. **"a source without receivers has no links":** its base is the facets cut along the higher diagonals, rounded by `round_most`.

Replaced or removed, and why:

- `test_detail.cpp`: "a curved piece has its cell's height as mean, and no step or crease at a border", "curved pieces reproduce a plane away from the edge", "a curved piece stays near the heights around it" become tests 6, 1 and 2. "the surface keeps the mean of every cell of a dry map", "the surface keeps the means of a simulated map" and "a shore keeps the mean of every cell that is not held" are removed: the rule is gone.
- `test_detail.cpp`, the DEEP WATER tests ("deep water beside land is drawn shallower than its cells", "... makes no step and no crease", "only deep water beside land changes the ground", "low land beside deep water is not drawn as mounds"): keep what each proves, with `base` in `curved_piece`'s place; "no crease" becomes "no step".
- `test_detail_channels.cpp`: "a cell out of the channels' reach keeps its mean" becomes "out of the channels' reach the ground is the free ground", bit for bit. "beside its river a valley rises from the bed to the free ground" and "a deep valley along the diagonal has neither hollows nor fins" keep their claims at the new reach; say which numbers changed.
- `test_detail_tile.cpp`: "the mean of a tile's vertices nears the cell's height" is removed. The bound tests hold with the tighter bound.
- `tests/cell_means.hpp` stays if the octaves' test still uses it.

Must not change: every test outside `[detail]`; of `[detail]`, the octaves' tests, the shore tests of `test_detail_shores.cpp`, the bit tests ("a point has the same bits whatever box it is asked in", "channels are the same on every level and from every box", "tiles are the same every time and on any number of threads") and the edge tests of the tiles.

## Done when

1. `echo '{}' | .claude/hooks/test-on-stop.sh` passes (652 tests in debug on this branch at the plan, one of them skipped; less those removed, plus the new ones); the release preset and `cmake --preset tsan && cmake --build --preset tsan && ctest --preset tsan` pass.
2. `build/release/bin/lmcli detail configs/default.toml --from out/s47/deep/w512.lmsnap --level -4 --cells 209 209 337 337 --out out/s47c/deep` prints: on the lines the ground rises downstream in 0 steps (0 of 38 032 today); 0.1 cells beside them at most 0.1 % of the points over 0.5 m below the bed (0 of 76 893 today); the two new lines of the means and centres; a tile at most 1 ms on one thread (0.39 today, about 0.52 expected).
3. The same command at `--level -1` and at `--level -7`, and at `--level -1` with `--cells 100 14 148 62` (shores): the time per tile, reported beside today's. Expected at level -1: about 0.8 to 0.9 ms on the first box, 1.1 to 1.2 ms on the second. Over 1 ms is reported, not mended (decision 4).
4. `--smoke` in debug and release, `--check-shading`, and `--frame-times` at 1024² and 4096² with every pose at most 16.7 ms, all through `python3 tools/python/run_beside.py`; the frame times beside those of S47 (`docs/plans/s47-plan.md`, Execute notes).
5. The user has looked (Changes 7) and accepts it.

## Risks

1. **Shores were not tried.** The prototype kept today's water and left out DEEP WATER, SHORES and the moved line. The shore tests and the look at a lake shore, a sea shore, a mouth and an outlet are the check. If mounds come back, shores break or a shore test cannot hold its claim, stop and write it under Execute notes; do not change the shore rules.
2. **Level -1 tiles and the first frame after a jump.** `channel_parts` makes a window of its own for the walls, so near rivers the links are set up twice a tile, and `channel_range`, which chooses the patches, sets them up too (S47: 12 to 20 ms in the first frame after a jump beside rivers). Neither was timed. Measure both (Done when 3 and 4, and the time to choose the patches in the first frame after a jump, as S47's record in `HISTORY.md` gives it). If a budget is missed, report it with the figures; a cheaper bound for `channel_range` (the cells' range, without walls) is an idea for Open questions, not for this step.
3. **Only 100 m cells were tried.** `say` scales with the cells and `stream` does not. Look once at a default map of another size (128 cells, 400 m) for anything broken, and write what is seen under Known limits.
4. **What stays of the grid:** small valleys run straight in eight directions, and a faint crease can lie where the nearest stream link changes. The user saw both in C and accepted them; S47b's gullies are the step that hides them.
5. **Tests that pinned numbers of the old surface** (heights in the channels' and shores' tests): keep each test's claim and change the number, and list them in the summary. A claim that cannot hold on the new base goes to Execute notes.

## Out of scope

- The simulation, the cells' mesh of level 0 (its hump on one diagonal stays), the river line and the paint.
- The noise (still TIED to the cells), gullies (S47b) and braided beds (S47a).
- The shore rules and DEEP WATER's rule; making the shore octaves cheaper (`STATUS.md`, Open questions).
- A gradual start of the channels, channels below 1 km², any change to THE MOVE's formula or THE CUT.
- Moving `DetailSource`, `SourceCell` and `SourceWindow` to a header of their own (a buffer step's, `STATUS.md`).
- Any speed work beyond what Changes name.

## Execute notes

Session 1 (2026-12-20): Changes 1 to 6 built, up to the user's look. Debug tests pass: 653, with the huge-pages test skipped as usual.

- **As planned:** against brute force the closed form is off by 0.0002 m at most; on streams from 0.5 km² (350 591 points of `w512.lmsnap`) the base is off the straight line by 0.011 m at most. "a stream runs straight from cell to cell" was seen to fail both without `round_least` and with the cut that ignores links.
- **Tile time, one thread, ms** (before S47c in brackets, in turn on the same machine): level -4 0.57 (0.39), level -7 0.59 (0.47), level -1 about 1.18 in the mountains (0.51) and 1.34 on the shores box (0.65). Level -1 is over the budget of 1 ms and above the 0.8 to 0.9 and 1.1 to 1.2 expected. Most of the difference is what Risk 2 left untimed: the second window of links and the base at the channels' walls. Not mended (decision 4).
- **The rivers, level -4, deep valley:** 0 of 38 032 steps rise; 0.1 cells beside 0 of 76 893 points are over 0.5 m below the bed; 0.3 cells beside 56 of 73 855 (33 before), the lowest 1.43 m below (1.04).
- **`test_detail_shores.cpp` is unchanged and passes, but two of its maps were changed** (`low_bench_map`, `shallow_margin_map` in `detail_maps.hpp`). They exist to have shores that are held, and the new base no longer dips below a lake behind a ledge one cell wide. The ledge is now two cells wide, and on `low_bench_map` 1 to 5 cm above the lake (0.1 to 0.4 m before). With the old maps the test's average failed (0.37 against 0.15 at level -1), since mostly `two_levels_map` was left in it, whose own figure was 0.48 before S47c and is 0.49 now.
- **Other premises and numbers that changed:** "low land beside deep water is not drawn as mounds" shows that the base of z alone falls over 10 m below the land (it used to rise over 10 m, which the base cannot); "a higher lake nearby raises no ground beside a lower water" looks from 4 cells in, not 5; "beside its river a valley rises" asks for 9 m, not 15, at the reach of 0.3, and no longer for a bottom below the bed; the gorge's free ground passes through its river cells instead of 20 m below them; two channel tests compare with the same links without channels, not with a source without receivers, whose base differs now. A few counts of points follow the shorter reach.
- **Added to the tests of the plan:** "the base is the mean of the facets over its rounding".
- **Seen in pictures, before the user's look** (old above new in `out/s47c/shots/`): no pits, ribs or fins at the plan's places; lake shores as before. At mouths on flat deltas the large rectangular islands are mostly gone, but the shore there is ragged, with small islands, some square-cornered, and at cell (390, 221) of `out/s47c/shore250k.lmsnap` straight slits and a dry bar across the mouth.
- **The user's look, first round (2026-12-20):** "near the river the ground details that are everywhere else are not there". THE MOVE faded the octaves together with the base, so of the noise 3 % was left at 0.05 to 0.1 cells from the channel's edge and 40 % at 0.15 to 0.2. **Agreed with the user, beyond the plan** (which left THE MOVE's formula alone): the octaves go on top of the moved ground and are whole from `channel_noise_reach` = 0.15 cells on (no source), and near the channel they dig no hollow below the bed. Now 51 % is left at 0.05 to 0.1 cells and 99 % at 0.15 to 0.2. Without the limit 162 of 76 893 points 0.1 cells beside the rivers lay over 0.5 m below the bed; with it none does (lowest 0.32 m below), and at 0.3 cells the figures are as before. Rises downstream: still none. Tile time unchanged (0.56, 0.59 and 1.17 ms at levels -4, -7 and -1). The channels' range in a tile's bound has the octaves' margin now. Test: "the noise goes on beside a river and digs no hollow there", seen to fail without each half of the rule.
- **The user's look, second round (2026-12-20):** the ragged shores at mouths on flat deltas are accepted as a known limit, with an open question in `STATUS.md`.

After the looks:

- **`lmcli detail`** prints two lines on the dry cells that are not held (means and centres off their heights) in place of the line on the means the channels move.
- **`--check-shading` failed at first:** no wrong pixel, but its scene "fine" no longer had 10 pixels of fine water beyond a shore. Its lake is shallower now (`shading_scenes.cpp`), and the check passes.
- **Risk 2, the jump:** choosing the patches in the first frame after a jump takes less time than before, not more (226 m away 12.2 ms, 18.9 before; 900 m 10.0, 13.6; 4 km 19.0, 22.0; 15 km 7.7, 11.8), since fewer patches are wanted (1795, 2042 before).
- **Frame times** (release, on mains, old and new in turn): within 0.7 ms of each other. At 4096², scenic, four poses are over 16.7 ms in both (17.4 to 20.7); S47 had two on a faster day.
- **A run watched close up** shows fewer pictures: at 512² 1.05 and 1.17 a second on the final code (1.33 and 1.56 with S47's, in turn), a picture's tiles 403 to 449 ms (285 to 335); 1024² 0.98 (1.24); 4096² 0.18 (0.20).
- **Shores on default maps:** held shore cells 7.7 % on a new map and 6.8 % after 100 kyr (28.9 and 12.7 % at S46f), no mound, no straight shore line.
- **Beside rivers on default maps:** at 0.1 cells fewer points over 0.5 m below the bed than before (0.4 % against 1.2 % on a new map), at 0.3 cells more on a new map (9 % against 2 %), since the free ground begins there now; after 100 kyr under 0.1 %.
- **Risk 3, 400 m cells** (128 cells, 300 kyr, looked at in four views): nothing looks broken. Means are 16 m rms off, 0.4 % of the points at 0.1 cells lie over 0.5 m below the bed, by 4.1 m at most.
- **`/simplify`** (the ground the same bit for bit, checked by a hash of tiles and bounds on three worlds): the lists of what reaches a cell and the nearest point on a line are shared by `Channels` and `FlowLinks` (`detail/near_lists.hpp`); windows and channels are made for the cells the points are nearest to, not for the larger box of their squares. Tiles on one thread now: level -1 1.00 ms in the mountains and 1.16 on the shores box, level -4 0.51, level -7 0.55.
- **Found by `/code-review medium`, one finding, fixed, a change to the plan's rule:** `stream` is in m² and `say` in cells, so on cells wider than about 316 m a small stream was creased without its square being cut along it, over humps of 7 to 14 m in the median (400 m cells). A link is now a stream at most as far as its say. On cells up to 100 m this is the same bit for bit; on 400 m cells hillsides are rounder. Test in "away from streams the rounding is whole, on them it is next to none".
- **README pictures:** taken again from this build and from `main`. Seen from 47 km only the cells' mesh is drawn, and the two differ by a pixel here and there because the camera aims at the finest ground at the map's centre. The committed pictures stay.
