# S47 plan: river channels

Planned by: Fable, 2026-12-19 (the effort was not read in the session, `model-workflow.md` sets high; no advisor)
Approved by user: 2026-12-19
Part 2 corrected by: Fable, 2026-12-20 (the effort was not read in the session; no advisor), approved by the user that day: "Part 2, second round" below

Three execute sessions: two agreed with the user at first, and a third for Part 2's second round, which holds wherever it and the text above it differ. **Part 1** (the river line and the paint on it) ends with the user's look and a commit on the step branch. **Part 2** (the ground) ends with the user's look, then checks 1 to 8 once. If Part 2 runs out, THE CUT is dropped before THE MOVE (Approach).

## Goal

Why: in 3D a river is painted from cell centre to cell centre, in 45° zigzags, on ground that goes up and down under it. Measured in this session on today's default (1024², 100 m, 501 kyr), along the rivers from 1 km²: the ground between the cells lies a median of 3.2 m below the simulated bed (14 m at the 5th percentile, 49 m at worst; above it by 4 m at the 95th and 26 m at most), and it rises downstream on 40 % of the line's parts. The cause is the mean rule: a river cell in a valley holds part of both valley sides, so for its mean to be its height the bottom must go below it. Step: `IMPLEMENTATION.md`, M4d, S47.

What it delivers: rivers in 3D run on a line through the cells' centres with its corners rounded, the valley's bottom lies on the simulated bed along that line and falls all the way, and a channel as wide and as deep as the river's discharge says is cut into it. The simulation is unchanged.

Decided by the user, 2026-12-19:

1. **A river cell's height is the bed.** The valley bottom is moved to it and keeps its shape. Cells near a channel no longer keep their mean: a known limit, as held shores are, and M4d's check is reworded.
2. **Braided gravel beds are a step of their own, S47a,** right after S47, planned after the single channels have been seen. M4d has 19 steps.
3. **The water is the painted line,** moved onto the smoothed line in both copies of the paint, at every distance and in both looks. Nothing hands over. A channel's water is not a level surface with a depth.
4. **The smallest river with a channel drains 1 km²,** a constant of the ground between the cells, not the view's threshold. A painted river below it is on the smoothed line too, on ground left as it is.
5. **The channel is the water's at mean flow:** S46e's width, Moody & Troutman's depth `d = 0.27 Q^0.39` as its mean, a parabola (1.5 d in the middle), banks at 0.5. The same in both looks.
6. **One step, two execute sessions.**

Found in the plan session (throwaway scripts and pictures in `out/s47/`, not committed; the ground without its noise; world `out/s47/w1024.lmsnap`, made by `lmcli run out/speed2/worlds/n1024-500kyr/config.toml --from out/speed2/worlds/n1024-500kyr.lmsnap --years 1000 --save out/s47/w1024.lmsnap --routing`):

- **The rule below was tried as planned** (`out/s47/final.py`): on seven land-only windows, at 9 points along each of 3115 parts, the finished ground on the lines rises downstream in 0 of 24 920 steps. A point on a line has a median of 6 parts within reach, 18 at most.
- **Its price** (window of 400 x 400 cells, reach 0.6, `measure2.py`, widths as a first version had them): with channels from 1 km², 7 % of land cells have a piece, 12.4 % have their mean moved by over 5 cm and 5.7 % by over 1 m; cells with a piece end 3.0 m higher on average; a cell's mean moves by -2.6 to +15 m. From 0.1 km² it is 24 %.
- **Dropped: clamping the ground between a floor and a cap at the bed,** as SHORES does. In deep valleys the river then runs on a raised strip (`rise.png`, `cross.png`); with a level floor the bed takes the highest part within reach.
- **Dropped: keeping the mean** by a walk down each river tree (a stepped profile, and the drawn river stays metres off the simulated one), or by taking off the rest of each cell what the channel adds (a sum over each channel cell, over the tile budget by estimate). Neither was prototyped.
- **A cell's bed level is not below its receiver's** but for the fill's rounding: 16 of 1 048 576 cells, by 1e-5 m at most, on lake flats.
- **The depth law could not be confirmed:** the USGS page of Moody & Troutman 2002 refuses fetches and two searches gave no quotation. The exponent agrees with Leopold & Maddock's 0.4 (read in full at S46e); the coefficient 0.27 is as `docs/research/s46e-river-width.md` quotes it.

## Conventions touched

`docs/conventions.md`:

- **Rendering, "Five 3D rules exist twice":** the river paint (`river_paint`, `terrain.frag`) changes in both copies: pieces on THE RIVER LINE in place of segments from centre to centre. `river_line_parts` reaches the shader as a uniform ("The 3D look and river constants are written once").
- **Rendering, "The two views draw rivers differently":** reworded for the 3D line.
- **Rendering, "What `--check-shading` covers":** the river scenes must hold a bend and a junction, and fail when the shader alone leaves the corner unrounded.
- **Rendering, "Detail is the ground finer than a cell":** the mean holds on every dry cell that is not HELD and has no channel part within reach; `DetailSource` gains the receivers, the drainage areas and the discharge per area.
- **Stepping, parallel code:** tiles are made on threads, so the tsan preset is run.
- **M4d's rules for all steps** (`IMPLEMENTATION.md`) and the milestone's check (`PLAN.md` §4): the mean rule's wording.
- **Not touched:** frozen definitions (the routing and drainage are read, not changed), config keys, the snapshot, the Python second definitions, `src/sim`, the 2D map.

## Approach

### Part 1: the river line and the paint (`src/core/view3d.*`, `shaders/terrain.frag`)

Header text for RIVERS in `core/view3d.hpp` (reword freely, keep the content):

```
THE RIVER LINE. A river is drawn on a line through the cells' centres with its corners
rounded. Each cell c with a segment (river_source_bit) has one PIECE, with r its receiver:
  from   the middle between the centres of c and r
  bend   the centre of r
  to     the middle between the centres of r and its receiver, if r has a segment too;
         else the centre of r (water, an outlet cell)
  point(t) = (1 - t)^2 from + 2 t (1 - t) bend + t^2 to,  t in 0 .. 1
drawn as river_line_parts straight PARTS between point(k / parts), k = 0 .. parts.
The piece of c ends where the piece of r starts, in the same direction, and the pieces of
two cells with one receiver end at one point in one direction: rivers join without a
corner. Three centres in line give the straight line. A piece stays in the triangle of
its three points, so within 1.5 cells of c's centre along each axis. A river starts half
a cell below the centre of its first cell.
```

PAINT keeps every rule it has; "segment" becomes "part", and a piece's parts all have its own cell's discharge, so width and colour still step from piece to piece. The pixel's coverage is the largest over all parts. A piece whose three points' bounding box is further from the pixel than the reach is skipped before any part is worked out (the same picture: every part is then out of reach). The search goes 1.5 cells plus the reach, where it went 1.

New in `core/view3d.hpp`, used by the paint, the shader's reference and `lm_detail`:

```cpp
inline constexpr int river_line_parts = 4;
struct RiverPiece { vec2 from; vec2 bend; vec2 to; };   // cells
// The piece of cell c, whose link byte has the source bit; receiver_link is its receiver's.
RiverPiece river_piece(CellIndex c, std::uint8_t link, std::uint8_t receiver_link);
vec2 river_piece_point(const RiverPiece& piece, double t);
```

The 2D map still colours cells. Level 0 and coarser still draw the cells' mesh: there the painted line lies on it, off the centres by up to a quarter of a cell at a bend, and the hump on north-east to south-west diagonals stays (Known limits).

### Part 2: the ground (`src/detail/ground.*`, `tile.cpp`)

Header text for `detail/ground.hpp`, a new section between THE FREE GROUND and SHORES:

```
CHANNELS. Along the rivers the free ground is moved so that the valley's bottom lies on
the simulated bed, and the channel is cut into it. A source without receivers has none,
and its ground is as without this section, bit for bit.

PER CELL, more:
  link   river_link_byte (core/view3d.hpp) of its receiver and the drawn water values
  bed    the level its river runs at: its drawn level if wet, else z + its lake depth
         (a lake too shallow to be drawn)
  Q      its drainage area times the source's discharge per area
A cell c has a CHANNEL PIECE if its link has the source bit, its area is at least
channel_least_area_m2 and its receiver r is dry. Its line is THE RIVER LINE's piece of c,
in river_line_parts parts. Along it, with rr the receiver of r:
  h(t)   = (1 - t)^2 h_from + 2 t (1 - t) h_bend + t^2 h_to
           h_from = (bed c + bed r) / 2,   h_bend = bed r
           h_to   = bed r where the piece ends at r's centre; bed rr where rr is wet (the
                    bed reaches the water half a cell before its centre); else
                    (bed r + bed rr) / 2
  a      = min(river_true_half_width_cells(Q of c), river_max_half_width_cells), cells
  D      = min(channel_depth_coefficient_m * (Q of c)^channel_depth_exponent,
               channel_most_depth_m)
h never rises along a piece where bed c >= bed r >= bed rr, and pieces meet at one height.
A part's h is straight along it, between its ends, and so is its rise:
  W      = the lower of G at the two points channel_reach beyond the channel's edge, at
           right angles to the part on either side, at each end of the part
  rise   = max(W - h, 0)

For a point, each part i has its nearest point, t_i along it, the distance d_i to it in
cells, and e_i = max(d_i - a_i, 0), the distance beyond the channel's edge.

THE MOVE (second round), over the parts with e_i < channel_reach:
  w_i    = (channel_reach / max(e_i, channel_least_distance) - 1)^2
  H      = sum of w_i h_i(t_i) / sum of w_i            the bed beside the point
  R      = sum of w_i rise_i(t_i) / sum of w_i
  x      = least e_i / channel_reach,    f = (x^2 (3 - 2 x))^2
  moved  = H + R x (1 - f) + (S - H) f
and moved = S where no part is that near. At the channel's edge the ground is the bed. From
there it rises evenly towards the valley's lower side, and it is the free ground from
channel_reach on, with no step or crease there. S counts for little near the line (f is
0.01 at x = 0.2 and 0.25 at 0.5): in a valley along the diagonal B has a pit at every river
cell and a saddle between. On a plain R is 0 and the ground is level with the bed, with no
banks.

THE CUT, over the parts with e_i < channel_bank_reach:
  bed_i  = h_i(t_i) - channel_middle_depth D_i (1 - (d_i / a_i)^2) where d_i < a_i,
           else h_i(t_i)
  bank_i = channel_bank_slope dx e_i / (1 - e_i / channel_bank_reach)
  C      = min(max(moved, the highest bed_i - bank_i), the lowest bed_i + bank_i)
and C = moved where no part is that near. Inside a channel the ground is its bed, a
parabola of mean depth D; a lower channel beside it cuts into it, never the other way.
SHORES then holds C where it held S.
```

The first round's THE MOVE (`moved = S + offset`, with `o = h - G` at the parts' ends) is in `git show 6440709:docs/plans/s47-plan.md` and in the code as committed; why it failed is under "Part 2, second round".

SHORES, THE SURFACE, LEVELS and THE MEAN are reworded for C in place of S: a cell is HELD if its ground differs from C; a vertex still has the same ground on every level below 0, since the move and the cut are of the place and of S alone (W is taken from G, which is of no level); the mean holds on a dry cell that is not HELD and has no part within `channel_reach` of it.

Constants in `ground.hpp`, each with its source or "no source":

```cpp
inline constexpr double channel_least_area_m2 = 1e6;        // the user's choice
inline constexpr double channel_reach = 1.0;                // cells beyond the edge; no source (0.6 at first)
inline constexpr double channel_bank_reach = 0.1;           // cells; no source
inline constexpr double channel_bank_slope = 0.5;           // no source
inline constexpr double channel_least_distance = 1e-9;      // cells: keeps w finite
inline constexpr double channel_depth_coefficient_m = 0.27; // Moody & Troutman 2002, as quoted
inline constexpr double channel_depth_exponent = 0.39;      // the same; L&M 1953 give 0.4
inline constexpr double channel_middle_depth = 1.5;         // of the mean: a parabola
inline constexpr double channel_most_depth_m = 10.0;        // the law at about 10 000 m^3/s
```

Why these shapes: the weights make a point on a line take that line's own bed, and blend lines that come close (junctions, the inside of a bend) without a step; straight parts, not the curve, because the nearest point of a straight part moves without a jump; the banks' reach is short because near the line the move has already built the ground from the bed.

### Alternatives dropped

Under "Found in the plan session": the clamp alone, the mean kept by a walk, the mean made up. Also: **water as a level surface in the tiles** (decision 3); **a bankfull channel** (decision 5); **the exact curve in the paint** (a cubic to solve per pixel and piece, and two copies that round differently); **the offset worked out at each point's nearest point** instead of at the parts' ends (one more curved piece per point and part).

## Changes

### Part 1 (first execute session)

1. **`src/core/view3d.hpp`, `view3d.cpp`:** THE RIVER LINE's text, `river_line_parts`, `RiverPiece`, `river_piece`, `river_piece_point`. `river_paint`: the search of `1.5 + river_max_reach_cells`; for a cell with the source bit and enough area, its receiver's link byte, the piece, the bounding-box skip, then `segment_paint` for each part, the largest coverage kept. `segment_paint` is unchanged.
2. **`shaders/terrain.frag`:** the same in `river_paint`: `first` and `last` with 1.5 in place of 1.0; one more `texelFetch` of `u_flow` at the receiver; the piece; the skip; a loop over `u_river_line_parts`. The header comment says pieces. **`src/render/terrain_view.cpp`:** the new uniform.
3. **`apps/landmotun/shading_scenes.cpp`, `shading_check.hpp`:** make sure "river paint" and "scenic from afar" hold a bend of 45°, one of 90° and a junction (add cells if not). Show by breaking that a scene fails when the shader alone sets `to = bend`, and when it alone drops the bounding-box skip's reach by half; put both back.
4. **`tests/test_view3d.cpp`** (Tests).
5. **Look:** ask the user to open the app (release, 3D, both looks, a new default map and a run): rivers run in curves through bends, join without a corner and are unbroken; from afar they look as before. Then commit on the step branch.

### Part 2 (second execute session)

6. **`src/detail/ground.hpp`, `ground.cpp`:**
   - `DetailSource` gains `const Field2D<std::uint32_t>* receiver = nullptr;`, `const Field2D<double>* area_m2 = nullptr;` and `double discharge_per_m2 = 0.0;` (none: no channels). `detail_source(world, ground, fill)` stays as it is. New: `DetailSource detail_source(const World&, const Field2D<double>& ground, const GroundWater& water);`, which sets them from `water.routing.receiver`, `water.drainage.area_m2` and `water.rain_m_per_yr / seconds_per_year`, the drainage definition's own expression.
   - The header text and constants above.
   - `DetailGround`: the parts near the box, made once in the constructor from the cells within 4 cells of `cells_` (a piece reaches 1.5 cells, a part's effect `river_max_half_width_cells + channel_reach` more), with each part's ends, `h`, `o`, `a` and `D`; and for each cell of `cells_` the list of the parts that can reach it. `G` at the parts' ends is `smooth_ground`, so the height window grows to hold them. A box with no part costs one test per point.
   - New accessors: `double channel_ground(double u, double v) const;  // C` and `double moved_ground(double u, double v) const;`. `at()` holds `channel_ground` in place of `free_ground`. The parts' sums go into a function of their own so that `at()` stays under 60 lines.
   - `struct ChannelRange { double least_offset_m; double most_offset_m; HeightRange beds; };` and `ChannelRange channel_range(const DetailSource&, CellIndex first, CellIndex last);`: the least and most `o` (0 without parts) and the range of `h - channel_middle_depth D` to `h` of the parts that can reach those cells.
7. **`src/detail/tile.cpp`:** `tile_level_bound` widens the free ground's bound by `channel_range`'s offsets and includes its beds, before `surface_bound`. `map_level_bound` widens the curved bound by its own height at each end and by `channel_middle_depth * channel_most_depth_m` below.
8. **`src/session/map_data.cpp`:** `detail_of` uses the new `detail_source` with `*map.water`. **`apps/lmcli/detail_command.cpp`:** `DetailWorld` holds `ground_water` (the config's boundary, the world's rain) in place of the fill alone.
9. **`apps/lmcli/detail_command.cpp`, `main.cpp`:** `lmcli detail` prints, for the box, three more lines: the pieces and parts; on their lines, at 9 points a part, how many steps the ground rises downstream by over 1e-3 m and the largest rise; and the cells whose mean the channels move by over 0.05 m (count of the box's dry cells, rms, least and most), from `channel_ground` against `free_ground` at the level's points. HELD is then found against `channel_ground`. Help text updated. It is a function of its own beside `shore_lines`.
10. **Tests** (below): `tests/test_detail_channels.cpp`, maps in `tests/detail_maps.hpp`, `tests/CMakeLists.txt`.
11. **Look:** ask the user (release, 3D, detail on): follow a river from its head to the sea on a default map after a run of 200 kyr or more; look at a diagonal reach, a junction, a lake's outlet and a mouth, and at one river while the run plays.
12. **Documents:**
    - `docs/conventions.md`: the entries above.
    - `IMPLEMENTATION.md`, S47: what was built, if it differs from "Decided".
    - `README.md`: Features (rivers on a smoothed line in a channel), limits (below), Roadmap. `src/io/settings_help.cpp`: the ("view", "detail") and river entries say that the line's curves and the channel are made up from the simulated cells.
    - `STATUS.md` at approval: Done, Next action (S47a's plan session); Known limits: cells near a channel do not keep their mean, with `lmcli detail`'s figures; no constant of CHANNELS but the area and the laws has a source, and the depth's coefficient was read only in quotation; level 0 keeps the cells' mesh and its hump; a river starts half a cell below its first cell's centre; width and depth step from piece to piece; rivers side by side on plains each get a channel. The Open question "For S47, found by the user in 3D" goes, its level-0 part to Known limits. Not yet checked: the by-eye items.
    - `HISTORY.md` with the model lines.
    - Pictures: retake every picture of `docs/images/` that shows rivers in 3D (`docs/images/README.md`), before the review.

Not changed: `src/sim`, `src/io`, `shaders/terrain.vert`, `shaders/map.frag`, `src/core/terrain_lod.*`, `tile_cache.*`, `sim_thread.*`, configs, the snapshot, the Python scripts.

## Numerics

- No simulation code changes: ledger, snapshots and both Python checks are not affected.
- **Bit for bit as before:** every `DetailSource` without receivers (all existing detail tests and shading scenes); with them, every point with no part within `channel_reach`; levels 0 and up but for the paint.
- **Units:** piece points, `a`, `d`, `e` and the two reaches are in cells; `h`, `o`, `D`, beds and banks in metres; `channel_bank_slope` is metres per metre, hence `dx e_i`.
- **The paint:** a straight run gives the same line as before between the middles of its steps; what changes is the first half cell of a river and every bend.
- **Rounding:** `w` is at most `(0.6 / 1e-9)^2`, finite; the sums are of at most some tens of terms. `H` and `R` are averages of the `h_i` and the rises, and `moved` lies between `S` and `H + R x`, so within the free ground's range and the parts' range from `h - 1.5 D` to `h + rise`, which `channel_range` relies on (second round). `D` uses `std::pow`, and `a` the width law's: the last bits may differ between maths libraries, as the roughness does through `std::hypot`. REPRODUCIBLE's text says so.
- **The bed never rises** by more than the fill leaves: on a line `C` is at most `bed_i`, and at least it unless a lower part's bank cuts in.
- **Budgets:** a tile at most 1 ms on one thread (0.15 to 0.53 ms now), measured with `lmcli detail` on a box full of rivers and on one without; frame times at 1024² and 4096² at most 16.7 ms in every pose of `--frame-times`, with rivers shown; tile memory unchanged (say so); pictures a second of a run close up, against S46d's table.

## Tests

Part 1, `tests/test_view3d.cpp`:

- **Changed, each named in Execute notes:** "a river segment runs from centre to centre with round ends" becomes the piece's rule (from the middle of its step, round ends at both); "a diagonal river is unbroken where its cells meet at corners", "below a confluence a river is wider than each that joined it" and "the river search misses no segment" (now 1.5 cells plus the reach, with a bend among its rivers) keep what they prove.
- **A corner is rounded** (new): for the 16 pairs of directions that differ by 45°, 90° and 135°, the pixel at `point(0.5)` is covered, the pixel at the bend's centre is not (true widths, close up), and the piece's ends are the middles of the two steps.
- **Rivers join at one point in one direction** (new): two cells with one receiver: the last parts of both pieces end at the same point and are parallel within 1e-12; the paint has no gap there.
- **Three centres in line give the straight line; a river into water or to an outlet cell ends at that cell's centre; a piece stays within 1.5 cells** (new, one case each).
- **Skipping a piece changes nothing** (new): on 2000 random pixels of a map with bends, the paint equals one worked out over every part of every cell without the skip.
- Unchanged: the width, size, shade, look and cap cases.

Part 2, `tests/test_detail_channels.cpp`. Maps in `tests/detail_maps.hpp`, each a `DetailMap` with its `GroundWater` and an area field of its own (the drainage's times a factor, so that small maps hold rivers of 1 km² and more): `valley_map(shape)` on 100 m cells with a V valley that is straight along a row, straight along the diagonal, bent by 45°, 90° and 135°, or two valleys that join; `outlet_map` (a lake and the river that leaves it); `mouth_map` (a valley into the sea); `wide_river_map` (4 m cells, a river whose law gives 10 cells); and `check_map` after a run, with its routing. `channel_maps()` lists them.

- **No routing, no channel:** `at()` on `rough_map` and `wet_map` has the same bits with receivers whose areas are all below 1 km² as without receivers.
- **The bed never rises downstream:** on every map of `channel_maps()`, at 33 points of every part, `at().ground_m` at the next point is at most the one before, plus nothing on the hand-made maps and 1e-3 m on `check_map`. Required: at least 40 parts a map, and diagonal steps, a bend and a junction among them. Written first and seen to fail on the diagonal valley with THE MOVE left out.
- **On a line the ground is the bed:** at those points the ground is `h - 1.5 D` within 1e-9 m, or lower where another part is lower there (required: at least 90 % are equal).
- **The valley keeps its shape:** across the straight valley, `moved - S` has one sign, falls with the distance from the line and is 0 from `channel_reach` beyond the edge; there the ground has `free_ground`'s bits (required count).
- **No step:** on every map, for 20 000 pairs of points 1e-7 cells apart, among them pairs across a part's end, a piece's end, a junction, the inside of a bend and both reaches, the ground differs by under 1e-3 m.
- **Levels, boxes and threads:** the cases "a vertex has the same ground on every level below 0", the box case and the thread case run on `channel_maps()` too.
- **Tiles:** borders agree, and `tile_level_bound` and `map_level_bound` hold `make_tile`'s levels, on `channel_maps()`.
- **Shores still hold:** "water is held back at its edge" and "a shore is at most half a cell from a wet and from a dry cell" run on `outlet_map` and `mouth_map` with their channels.
- **The mean:** a dry cell with no part within `channel_reach` keeps `z` as its mean, as before; on the straight valley the river cells' means rise (the valley bottom was below the bed).
- **A river wider than a cell:** on `wide_river_map` the channel's half-width is `river_max_half_width_cells`, a point just inside it is on the bed and one just outside is on the bank.
- **Kept unchanged:** every case of `test_detail.cpp`, `test_detail_shores.cpp`, `test_detail_tile.cpp` and `test_detail_cache.cpp`.

## Done when

1. `echo '{}' | .claude/hooks/test-on-stop.sh` passes; show the end of `build/debug/claude-stop-hook.log`.
2. `build/release/bin/lmcli detail out/speed2/worlds/n1024-500kyr/config.toml --from out/s47/w1024.lmsnap --level -5 --cells 440 500 479 539` (make the world again with the command under Goal if `out/s47/` is gone): the ground rises downstream at 0 steps; the cells moved by over 0.05 m are near 12 % of the box; a tile takes at most 1 ms. The same on `--cells 300 300 699 699 --level -3` for the share.
3. `python3 tools/python/run_beside.py build/release/bin/landmotun --check-shading` passes, with the two breaks of Changes 3 shown to fail.
4. `--smoke` in debug and release; `--frame-times` at 1024² and 4096² with every pose at most 16.7 ms; all through `run_beside.py`.
5. `cmake --preset tsan && cmake --build --preset tsan && setarch -R ctest --preset tsan`.
6. The user has seen the smoothed rivers (Part 1) and followed a river from its head to the sea (Part 2).

## Risks

- **The paint's frame time.** Each river cell costs one more fetch and four parts, and the closest pose was within the target by 0.4 ms at S46e. If a pose is over: first the early return S46e's `/simplify` left (before the square root, `log` and `pow` of a part out of reach), then 3 parts, in both copies. If still over, stop and write Execute notes.
- **The shading check's tolerance at bends.** C++ and the shader work the parts out in double and float; if a scene fails by edge pixels only, compare the counts with a straight river's before changing a tolerance, and say so.
- **Mouths, outlets and shallow lakes.** The bed's rule there was reasoned, not prototyped (the prototype's windows had no water). If the bed rises near water in the tests, leave the channel out within one piece of a wet cell and record it as a known limit; do not change SHORES.
- **A tile near many rivers over 1 ms.** The lists per cell keep the parts a point reads to about 6 (18 at most in the prototype). If level -1 tiles are over, shorten the lists to the parts within reach of each cell's own square before anything else.
- **Existing shore figures move** in `lmcli detail` (HELD against `channel_ground`): report them beside S46f's.
- **A plan error:** stop, write Execute notes, commit the work so far.

## Out of scope

- Braided beds, gravel, bars (S47a); gravel and sand colours (S48); gullies (S47b).
- Water as a surface with a depth; a second width law; the scenic look's widening close up.
- The cells' mesh and its triangles' diagonal (level 0's hump); the 2D map's rivers.
- Making up for the mean; any feedback into the simulation; config keys.
- Rivers on plains that run side by side, and channels that jump below a filled lake: both come from the routing.

## Part 2, second round (planned 2026-12-20)

Part 2 was built as planned and stopped at the user's look (Execute notes, Part 2). This section has the cause, the corrected rule's trial and what the third execute session changes. Throwaway files of the plan session are in gitignored `out/s47/deep/`: `dump.cpp` (rasters of G, S, moved, C and the ground of a box, and its parts; a last argument multiplies the areas), `look.py`, `cross.py`, `fine.py` (the cause), `fix.py`, `wide.py`, `vee.py` (the rules tried), `beside.py` (the measure of change 5 below), `render.py` and `all.py` (the pictures).

### The cause (measured)

World: `out/s47/deep/w512.lmsnap`, made with the Execute notes' command; its elevation range is the screenshot's (-782.3 to 845.8 m). The place is cell (273, 273): a river of 2 km² (channel 1.2 to 3.6 m wide, 0.1 to 0.24 m deep) that runs 9 cells along the diagonal, dropping 8 to 13 m a cell, between walls 60 m higher one cell away.

1. **In a diagonal valley the free ground is not a valley.** All four neighbours of a river cell are wall cells, so the curved pieces make a pit at every river cell and a saddle at every corner between two. On the river's line the free ground is 32 m below the bed at each centre and 10 m above it at each corner: it swings 42 m per cell (55 m in the next valley). This was there before the channels (`STATUS.md`, Open questions, "For S47").
2. **Fins and the raised strip: the first THE MOVE took its offset only at the parts' ends.** Between the ends of a part (a quarter of a step) the free ground is curved by up to 6.5 m, so the moved ground is that far off the bed there. THE CUT hides it within 10 m of the channel; beyond, there is a hump or a hollow per part, four a cell, with a crease where the nearest part changes. 10 m beside the line the ground is 3.5 m below to 7.9 m above the bed (128 x 128 cells: 15.8 % of such points over 0.5 m below, 13.1 m at worst).
3. **Scallops and ribs: the offset of the line was spread sideways onto ground that swings differently.** 35 m beside the line the ground is 14 m above the bed opposite a centre and 24 m opposite a corner; the pits' rest is the scallops.
4. **The ribs further out are older.** From 0.6 cells out the ground is the same with and without channels (47 m against 73 m above the bed at 0.7 cells).

A picture from low down made from the dumped ground shows the same fins and scallops as the user's screenshot (`out/s47/deep/render-c.png`, "as built").

### Decided by the user, 2026-12-20: the rule from 1 km², the base surface later

The user asked whether the grid pattern itself should go, so that the river fault goes with it. Tried on the same world (`out/s47/deep/all.png`, from above, 40 cells; the corrected rule with a lower least area):

- **From 0.05 km²** (the simulation's river cells, `channel_area_m2`): the pits and saddles go from most small valleys, but the valleys' heads get round hollows, the walls' ribs stay, and 43.8 % of the cells have their mean moved by over 0.05 m (15.4 % from 1 km² in that box of 56 x 56 cells).
- **For every cell:** hillsides get a herringbone of flow lines and 99.7 % of the cells lose their mean.
- **Why the free ground cannot simply be mended:** the pits come from the mean rule (a river cell's height is its bed and its four neighbours are walls), the saddles from the square grid (two river cells on a diagonal touch at a corner, which any surface made along rows and columns averages with the two wall cells; without the mean rule humps of about 30 m stay, as level 0 has them). Only a surface that knows where the valley runs removes both. And with such a surface the ground must still be brought to the bed along the line (a median of 3.2 m below it in all valleys, Goal).

So Part 2 goes on with the corrected rule from 1 km² (decision 4 stands). **A base surface that follows the flow directions**, in place of the curved pieces of S46, is to be drafted as a step after S47 in a plan session of its own, with a prototype first; nothing of it is tried.

### The corrected rule, tried

The rule is THE MOVE (second round) in Approach, with `channel_reach = 1.0`. THE CUT, the pieces, `h`, `a`, `D`, SHORES and the rule at water (Execute notes, Part 2) are unchanged.

Tried in Python on rasters of S and G dumped from the built code, 1.6 m apart in the valley and 6.25 m on 128 x 128 cells (209..337), with THE CUT as built. "Change" is how much ground minus bed differs between neighbouring points, an eighth of a part apart.

| 128 x 128 cells | as built | corrected |
|---|---|---|
| 0.1 cells beside a line: over 0.5 m below the bed | 15.8 %, lowest -13.1 m | 0 %, lowest -0.2 m |
| 0.3 cells beside: over 0.5 m below | 4.5 %, lowest -27.4 m | 0.05 % (34 of 75 458), lowest -1.1 m |
| change along a part at 0.1 / 0.3 cells, most | 3.8 / 4.3 m | 0.8 / 1.4 m |
| slope within 0.25 cells: median, 99.9 % | 0.18, 1.17 | 0.22, 1.31 |
| slope 0.5 to 1 cells: median, 99.9 % | 0.44, 2.06 | 0.41, 1.92 |
| cells whose mean moves by over 0.05 m / 1 m | 17.0 / 10.4 % | 20.6 / 12.7 % |
| a cell's mean moves by | -4.4 to +11.1 m | -11.5 to +25.0 m |

In the valley itself: 10 m beside the line the ground is 5.3 to 9.5 m above the bed (as built -3.5 to +7.9), 30 m beside 17.3 to 27.7 m; change along a part at most 0.28 m (3.0). Pictures: `out/s47/deep/render-c.png` (from low down: as built, a level floor, corrected at reach 1.0 and 0.8) and `out/s47/deep/wide-vee.png` (from above, 40 cells).

Dropped:

- **A level floor** (`moved = H + (S - H) f`, no rise): as clean beside the line, but every river from 1 km² gets a flat strip about 80 m wide, which from above looks like a road net (`wide-vee.png`), and walls get steeper (99.9 % slope 2.89). It also departs from decision 1, "keeps its shape".
- **More offset samples per part, the rest as built:** mends the fins, leaves the scallops (cause 3).
- **Reach 0.8:** near the same, slightly worse (0.3 % below at 0.3 cells, change 1.9 m); the fallback if tiles are too slow.
- **f = smoothstep, not squared:** hollows of up to 2.3 m in the pits.

### Changes (third execute session)

All of Part 1 stays. Of Part 2 everything stays but what is listed here; where Changes 6 to 12 above speak of offsets, this holds.

1. **`src/detail/ground.hpp`:** the header text of Approach; CHANNELS' opening sentence, LEVELS and THE MEAN keep their content with the new reach.
2. **`src/detail/channels.hpp`, `channels.cpp`:**
   - `channel_reach = 1.0`.
   - `ChannelPart`: `start_rise_m`, `end_rise_m` in place of the two offsets. `channel_parts` works them out from `SourceWindow::smooth_ground` at the two side points of each end; its window grows by the reach and the widest channel.
   - `Channels::Part`: the rise and its change in place of the offset's. `ChannelPull` holds `bed_m` (H), `rise_m` (R), `x`, `near` (any part within reach), `floor_m`, `cap_m`.
   - `ChannelRange` loses its offsets: `channel_range` returns one `HeightRange`, from the lowest `h - 1.5 D` to the highest `h + rise`.
3. **`src/detail/ground.cpp`:** `moved_ground` applies the formula, and returns `free_ground` itself where `near` is false (the same bits). `channel_ground` clamps it as now.
4. **`src/detail/tile.cpp`:** `tile_level_bound` includes `channel_range`'s two ends in the free ground's bound. `map_level_bound` only lowers the curved bound by `channel_middle_depth * channel_most_depth_m`: beds and W are within it.
5. **`apps/lmcli/detail_command.cpp`:** one more line from `channel_figures`: at 9 points of every part, 0.1 and 0.3 cells beyond the channel's edge on each side, skipping points nearer to another part: the points over 0.5 m below the part's bed there (count, lowest), and the largest change of ground minus bed between neighbours along a part. Help text for all channel lines (still owed).
6. **Tests, `tests/test_detail_channels.cpp` and `tests/detail_rivers.hpp`:**
   - "a valley keeps its shape beside its river" becomes "beside its river a valley rises from the bed to the free ground": across the straight valley the ground minus `h` is not negative, does not fall with distance, and has `free_ground`'s bits from `channel_reach` on.
   - **New map `gorge_map`:** a river along the diagonal that drops 8 m a step, cells one step to the side 60 m higher, two steps 85 m. Required: its free ground is over 20 m below the bed at a river cell's centre (the map does what it is for).
   - **New, "a deep valley along the diagonal has neither hollows nor fins":** on `gorge_map`, at the points of change 5: none over 0.5 m below the bed, and the change between neighbours under 1 m. Written first and seen to fail on the code as committed (`fe18a59`).
   - **New, "a river on a plain gets no banks":** on a level map with a river, the ground within reach is at most the higher of `free_ground` and the bed.
   - "The ground has no step", "out of reach keeps its mean" and the tile-bound cases run with the new reach and range; the rest unchanged.
7. **The user's look,** as soon as these pass: release, `out/s47/deep/w512.lmsnap`, 3D, detail on, exaggeration 2, the valley at x = 27.35 km, y = 27.34 km from azimuth 320, low; then a river from head to sea as change 11 has it. Then checks 1 to 8 for both parts, with all that the Execute notes list as not done.
8. **Documents,** on top of change 12: `STATUS.md`, Open questions: the base surface that follows the flow directions, with the three findings of "Decided by the user" above; it replaces the entry "For S47, found by the user in 3D". Known limits: the entries under Risks below, "Left as they are".

### Done when (added)

- `build/release/bin/lmcli detail configs/default.toml --from out/s47/deep/w512.lmsnap --level -4 --cells 209 209 337 337`: 0.1 cells beside the lines at most 0.1 % of the points lie over 0.5 m below the bed, 0.3 cells beside at most 1 %; the ground rises downstream at 0 steps on land; the moved cells are near 21 %; a tile takes at most 1 ms. Report the change along a part beside the prototype's 0.8 and 1.4 m.
- "Done when" 2's box on `out/s47/w1024.lmsnap` again: 0 rises; the share of moved cells reported beside the first round's 12.7 %.

### Risks

- **Not tried in the real code.** The prototype is Python on dumped S and G, W read between raster points; tiles, levels, shores and water were not in it. If the real figures are far off the table, stop and write Execute notes.
- **Tile time.** A point has 6.7 parts within reach on average, 23 at most (5.5 and 20 at reach 0.8), and each part end costs two more curved sums when a box is made. If a tile is over 1 ms, set the reach to 0.8 first.
- **Close rivers.** Midway between two lines nearer than two reaches the ground has a crease, as it had.
- **Left as they are, for Known limits:** the ribs of the walls from half a cell out (cause 4); above a channel's head (under 1 km²) a diagonal valley keeps its pits and saddles, so the V ends there in a round hollow (decision 4); more cells lose their mean, by more (table); the sill at water.

## Execute notes

### Part 1 (2026-12-19 and 20, Opus): two poses over the frame time, accepted

Built: changes 1 to 4. The picture is as planned; **the frame time is not, and both remedies under Risks fail.** The user chose to keep it as built (2026-12-20): the two poses become a known limit at approval, and "Done when" 4 excepts them, at the times below. Part 2 is measured against these times.

- **Frame times, 4096², detail on**, release, 1920 x 1200, on mains, performance profile, median ms, one run each in turn on 2026-12-20 (`main`'s shader in the same program; the runs of the evening before agree within 0.3 ms). "Early return": a piece out of reach is not painted. "Skip": the same, and a cell is dropped on its link byte before its area and its receiver's link are read. "3 parts" is a fixed loop of 3; a fixed loop of 4 gives 19.8 and 17.9 in the two poses.

  | Pose, scenic | `main` | as built | early return | skip | 3 parts |
  |---|---|---|---|---|---|
  | whole map | 9.4 | 14.2 | 14.2 | 13.8 | 13.1 |
  | halfway | 14.8 | **20.8** | **20.8** | **23.2** | **19.7** |
  | 2 cells, low | 14.2 | 16.2 | 16.1 | **16.9** | 15.8 |
  | 2 cells, low, diagonal | 14.5 | 15.8 | 15.9 | 16.3 | 15.6 |
  | closest, low | 13.7 | 15.4 | 15.4 | 16.2 | 15.0 |
  | closest, low, diagonal | 16.2 | **18.1** | **18.2** | **19.0** | **17.9** |

  The accurate look is within 15.5 ms in every pose, and at 1024² every pose of both looks is (halfway, scenic, 15.1). None of the variants is kept.
- **Where the time goes, by reasoning, not measured apart:** the search, since fewer parts and no painting save little. At the widest reach (2.4 cells) a pixel looked at about (2 x 3.4)² = 46 cells and now looks at (2 x 3.9)² = 61.
- **A way out, not tried:** the piece of c lies within half a cell of its RECEIVER's centre, so a search over receivers goes 0.5 cells plus the reach, about 34 cells, fewer than `main`. Each cell then needs to know which of its 8 neighbours flow into it with a segment: a second byte per cell in the flow texture, and the donors' areas read only where a bit is set.
- **The paint takes one nearest point a piece, not the largest over all parts.** With the largest over all parts the test "river widths are measured along their own direction on screen" failed, and rightly: in a slanted view a part's round end is measured along an oblique direction, so it reaches further across the river than the river's side does, and with four parts a piece such ends lie all along a line. On a straight river running away from the eye (100 m cells, 1 and 30 m³/s, 1, 5 and 20 m a pixel) the scenic look was up to 28 % wider than `main` from 10° up and up to 13 % from 20°, and the same from 45°. That contradicts "a straight run gives the same line as before" (Numerics). Now a piece's nearest point over its parts is found first and painted once, and the widths are `main`'s within 1 %. Both copies and PAINT's text say so; `segment_paint` became `piece_paint`. It is also faster (halfway, scenic: 20.8 against 22.6 ms).
- **Tests changed, as planned:** "a river segment runs from centre to centre with round ends" is now "a river starts half a cell below its first cell and has round ends"; "a diagonal river is unbroken where its cells meet at corners" also looks where two pieces meet; "the river search misses no segment" is now "the river search misses no piece". **Not planned:** "the scenic look widens rivers from afar and not close up" and "a river's shade is its size, and over another the larger one's" measure half a cell further down, since rivers start there now. "Below a confluence a river is wider than each that joined it" is unchanged.
- **`--check-shading`** passes. Broken in the shader alone and put back: `to = bend` and the skip's reach halved each fail all four river scenes; the corner left unrounded fails "river paint" and "scenic from afar".
- **Tests:** all 637 pass in debug (631 before, 6 new).
- **The user's look (change 5), 2026-12-20:** good, at 1024² in the scenic look after a run. The straight rivers side by side on a dried-up lake look wrong; they come from the routing and are out of scope (`STATUS.md`, Open questions). Part 2 gives each of them from 1 km² its own channel, so look at such a plain again then.
- **For Part 2:** checks 1 to 8 for both parts are still to do, the documents of change 12 among them (`docs/conventions.md` and `README.md` still describe the lines from centre to centre).

### Part 2 (2026-12-20, Opus): stopped at the user's look, the ground beside the river is wrong

- **Layout:** the code is in `src/detail/channels.hpp` and `.cpp`, since `ground.cpp` had 483 lines; the text is in `ground.hpp` as planned. The window of heights with G on it is now `SourceWindow` (`ground.hpp`). The channels have a window of their own around their pieces, made only where there are any, in place of a wider one for every tile.
- **Figures on land as planned** (`w1024.lmsnap`): no rise in 4976 and 353 008 steps; 12.7 % of the cells of 300..699 have their mean moved by over 0.05 m (19 % of the small box 440..479, 500..539), from -2.0 to +15.5 m; a tile takes 0.31 to 0.44 ms.
- **At water the plan's remedy (Risks) is worse and is not used.** The bed itself never rises, but SHORES holds the ground up to the water level at the shoreline, so a channel cut below that level ends at a sill as high as the water, within the last cell before it: 43 of 2.1 million steps on the whole 1024² map, 1.1 m at most; 341 of 1.4 million on 1024 x 1024 cells of the 4096² one, 4.0 m at most. With the channel left out within one piece of a wet cell, the river's line runs on the free ground there. River-line pieces next to water whose ground rises by over 0.5 m: 94 in place of 9, and 5754 in place of 608. So the channels run to the water, and the sill becomes a known limit.
- **Tests, where they differ:** the maps are in `tests/detail_rivers.hpp`, with receivers set by hand, since steepest descent never turns by 135 degrees. "The bed never rises" looks at C, and at the ground too away from water. Left without THE MOVE it cannot fail, as the plan has it, since THE CUT alone puts the ground on the line at the bed; "a valley keeps its shape beside its river" fails then. Without THE CUT, the fade or any channel, others fail. `lmcli tile`'s test compares with a map that has rivers, as `lmcli` now has.
- **The user's look (change 11), 2026-12-20: not right in a deep valley.** Screenshot: `out/s47/deep/valley.png` (gitignored; a copy of the user's). 512 x 512 cells of 100 m, 297 000 yr, elevation -782.3 to 845.8 m, 3D, detail on, exaggeration 2, scenic look, rivers from 1 km2, camera azimuth 320, elevation 12 degrees, distance 0.2259 km. The place, from the user's probe in 2D: x = 27.354 km, y = 27.336 km, which is cell (273, 273), or (u, v) = (273.04, 272.86) in the detail's coordinates. It is a long, straight valley that runs about north-west, so probably along the cells' diagonal, with steep walls. Seen in it:
  - **A raised strip:** in places the river seems to run on a ridge, with hollows beside it. Approach dropped the clamp between floor and cap for this fault.
  - **Grey fins:** sharp spikes of rock right beside the river.
  - **Ribs:** the valley's walls are ribbed, by the look of it once per cell.
- **The cause is not known, nor how much was there before the channels.** Nothing was measured after the look. To try first: the same place with and without the channels (`detail_source` with the fill alone has none), and `free_ground`, `moved_ground` and `channel_ground` across the valley at several places along one diagonal step. Guesses, not checked: the free ground of a diagonal valley rises and falls once per cell, and the offset follows that along the line but is spread sideways to ground that does not (hollows and ribs); and THE CUT brings the ground to the bed only within `channel_bank_reach`, so what stands above it just beyond stays as a wall (fins).
- **To rebuild the world:** `build/release/bin/lmcli run configs/default.toml --years 297000 --save out/s47/deep/w512.lmsnap --routing`. The user confirmed the default settings (seed 1). The command was not run to its end here: compare its elevation range with the one above. `out/s47/w1024.lmsnap` is another world.
- **What the checks missed:** the figures and tests above look along the river's line, where the ground is as planned. Across a valley only one was checked, straight along a row with even sides (`valley_map`). The corrected plan needs a measure of the ground beside the river, in deep and in diagonal valleys of a simulated map: for instance how far it falls below the river within a cell of the line, and how much it varies along the river at a fixed distance from it.
- **State of the work:** committed unfinished on the step branch. All 647 tests pass in debug (one skipped, as before) and `--smoke` in release; at 1024² the poses read are within 16.7 ms. **Not done:** frame times at 4096², pictures a second of a run close up against S46d's table, `--check-shading` after part 2, the tsan preset, `lmcli`'s help text for the new lines, the documents and pictures of change 12, `/simplify`, `/code-review`.

### Part 2, second round (2026-12-20, Opus 5.5): built, the look is good; a fix at water after it

Built as planned (Changes 1 to 6), figures from `lmcli detail`, release:

| `deep/w512.lmsnap`, level -4, cells 209 209 337 337 | prototype | built |
|---|---|---|
| steps that rise downstream | - | 0 of 38 032 |
| 0.1 cells beside: over 0.5 m below the bed | 0 %, lowest -0.2 m | 0 of 76 893, lowest -0.24 m |
| 0.3 cells beside: over 0.5 m below | 0.05 %, lowest -1.1 m | 0.04 % (33 of 73 855), lowest -1.04 m |
| change along a part at 0.1 / 0.3 cells, most | 0.8 / 1.4 m | 0.87 / 1.22 m |
| cells whose mean moves by over 0.05 m | 20.6 % | 21.2 %, 4.7 m rms, -13.3 to +29.4 m |
| a tile, one thread | - | 0.39 ms |

- `w1024.lmsnap`: cells 440 500 479 539, 0 of 4976 steps rise, 27.9 % of the cells moved (19 % in the first round); cells 300 300 699 699, 0 of 353 008, 19.2 % (12.7 %); the whole map 43 of 2 142 784, 1.1 m at most, all at water, 18.3 %.
- **Tests:** the new gorge case failed on the code as committed (1.36 m of change between neighbours; with that condition off, a hollow of -1.99 m). "A river on a plain gets no banks" passed on it too, and was not shown to fail.
- **The user's look (change 7), 2026-12-20:** "Looks ok. The issue is solved but we definitely need another step to work on the surface near rivers." (`STATUS.md`, Open questions).
- **`/simplify`,** departing from Changes 2 and 3: `moved_ground` had no caller and is gone, its formula is in `channel_ground`; `beyond_edge` and `nearest_cell` are shared by library, `lmcli` and tests. The cache looks at a patch's channels only where it is out of view without them (first frame after a jump 43 ms, now 12 to 20; 4 to 5 without rivers). Tiles and bounds of two worlds hash the same before and after.
- **`/code-review`: the rule was wrong at water.** The rise R belongs to the valley's sides, but THE MOVE gave it to every point around a channel's end, the water ahead of it too, and a river beside a lake lifted the lake's bed towards its own. With against without channels, wet shore cells with a channel in reach (level -4, 16 x 16 points a cell):

  | World | such cells | area dried | over a quarter dried | highest above the water |
  |---|---|---|---|---|
  | `deep/w512`, before / after | 237 | 3.7 / 0.2 % | 14 / 0 | 2.4 / 0.2 m |
  | `w1024`, before / after | 590 | 4.0 / 0.2 % | 37 / 0 | 3.4 / 0.7 m |
  | 4096², 200 kyr, before / after | 41 615 | 5.1 / 0.3 % | 3144 / 0 | 21.0 / 14.3 m |

  Where `s'` of THE MOVED LINE is above 0, what the move raised now fades back to the free ground, wholly from `s' = channel_water_fade = 0.5` on; the cut comes after it, so the lines' figures are the same. The plan said that the rule at water is unchanged; this is the one departure. With 0.25 hardly any is left dry (70 cells over 1 m, 480 with 0.5), but the bank at the shore is twice as steep. `steep_coast_map` and "channels leave the water beside them where it is" are new; the case failed before the fix. The lowest points beside the lines in the figures of whole maps are now ground under water.
- **Frame times** (on mains, 4096², scenic, median ms): whole 14.3, halfway 20.8, 2 cells low 16.1, diagonal 15.8, closest low 15.3, diagonal 18.2: part 1's within 0.1. At 1024² at most 15.1. Graphics memory is unchanged: a tile has the same size.
- **A run close up:** a playing run shows fewer new pictures since S47: 1.55 and 1.58 a second against 1.93 and 1.96 on `main` (512², closest low camera, two runs each in turn, on mains, 2026-12-20). A picture's tiles take 284 ms to make, 217 before; the frames between take 16.5 ms, 13 before. Steps a second (7.1 against 7.2) and the view from afar are as before. S46d measured 3.0 pictures a second on mains, so the laptop was slower on this day, `main` too.
- **The user's look after the fix at water, 2026-12-20:** two river mouths of `deep/w512.lmsnap`, cells (435, 184) and (273, 22): "looks good".
