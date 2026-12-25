# S58 plan: Floors and gravel in the 3D view

Planned by: Opus 5.6, 2026-12-25
Estimated time: building about 50 minutes, checks about 1 hour 15 minutes, the user's look not counted (S56: 45 minutes and about an hour; here two shaders, a new comparison scene and pictures take the place of the solver)
Approved by user: 2026-12-25
Checked before approval: 11 points, 11 changed the plan (most of them the tests; one a rounding fault in the rule)

## Goal
The valley floors that the simulation stores since S56 can be seen in the 3D view. Along every river from 1 km² the finer ground gets a flat floor as wide as the stored width, with the channel in it and the valley's sides rising from its edge. Pale gravel lies on it in patches where there is sediment, also from afar. The step: `IMPLEMENTATION.md`, "S58: Floors and gravel in the 3D view".

## Decided at the start (user, 2026-12-25, after the look page `out/s58/look.html`)
- **The river wanders in its floor.** The river's line stays where it is; the floor is moved sideways around it, by noise of the place. It keeps its width. The pictures had it swing from side to side about three times as fast as this plan does: at that speed floors of 150 m came out up to a third too wide ("What was tried", 2). The look is of the same kind (`out/s58/swing.jpg`, left the look page's, right this plan's), and the user sees it again before the reviews.
- **The gravel lies in patches,** densest at the river and frayed towards the floor's edge. Not the whole floor in one tint.
- **No 2D overlay** of the floor's width. The probe already prints it.

To accept with this plan (Claude's choices): where a floor meets a steep valley side, it cuts a bluff into it, up to 66 m high ("What was tried", 4). Floors wider than 10 cells are drawn 10 cells wide between the cells; the cells beside such a river are flat anyway.

## Conventions touched
- **Detail is the ground finer than a cell** (`detail/ground.hpp`): CHANNELS changes, `DetailSource` gains the floor widths. The rule stays a function of the world, its seed and the place. A world without floors keeps every bit of its ground. Not frozen, no hash pinned.
- **The 3D ground is drawn in patches:** a vertex carries one value more, the gravel, mixed in `slid_vertex` and in `mixed` of `terrain.vert`.
- **Five 3D rules exist twice** (mesh vertices) and **the 3D sediment tint:** the gravel's blend is in `terrain.frag` and in `shading_reference.cpp` (`shade`).
- **The 3D look constants are written once** (`core/view3d.hpp`, LOOK): the gravel's colour goes to the shader as a uniform.
- **A rule added to a 3D shader needs a scene in `--check-shading`.**
- **Help texts:** the entry "overlay" says what the 3D view tints.
- Snapshot version: 2, unchanged. No config key, no frozen definition, no pinned result, no simulation code, no Python second definition is touched.

## Approach
CHANNELS moves the ground beside a river to the simulated bed and lets it rise to the free ground within 0.3 cells of the channel's edge. A floor is the same move with the edge further out: up to the floor's edge the ground is at the bed's height, and from there it rises. So the floor needs no second surface, and what holds for channels (no river rises downstream, no step, no seam) goes on holding by the same construction.

Each part of a river line gets a half-width to its left and one to its right. Their sum is the floor's width; their difference is how far the floor lies to one side.

The gravel is one more value of a point of the ground, like the sand. Both the tiles and the cells take it from `detail/channels.cpp`, so S47a's beds can later use the same width and the same share.

### The rule (replaces the part of CHANNELS from "a cell c has a CHANNEL PIECE" to THE MOVE where it differs)
All lengths in cells. `a`, `h`, `t_i`, `d_i`, `e_i`, `H`, `R`, `G`, `S`, `N` as CHANNELS has them today.

**Per cell:** `F = min(floor_width_m / (2 dx), floor_most_half_width)`, `g = min(sediment / gravel_full_m, 1)`. Both are 0 in a world without floors.

**Along a piece** of cell `c`, with receiver `r` and its receiver `rr`, the half-width `F(t)` and the gravel `g(t)` run like `h(t)`: `(1-t)^2 from + 2t(1-t) bend + t^2 to`, with
- `from` = mean of `c` and `r`; `bend` = `r`;
- `to` = `r`'s where the piece ends at `r`'s centre or `rr` is wet; else the mean of `r` and `rr`.

**At each end of a part:**

    half  = max(F(t), a)
    n     = 1.4 n1 + 0.42 n2                         noise of the place, below
    shift = clamp(floor_wander n, -1, 1) (half - a) clamp(2 - half, 0, 1)
    left  = half + shift,   right = half - shift     both at least a, so the channel is always inside

In between, `left`, `right` and `g` go evenly. The last factor of `shift` ends the wandering where the cells show the floor themselves, from about 2 cells of half-width on. As `half + shift <= max(half, min(2 half, 2.25))`, `piece_search` is `int(0.5 + 1.5 + floor_most_half_width + channel_reach + floor_wall_most)` = 8.

`n1`, `n2`: the noise of `sim/noise.hpp` with its gradients as they are, at `p = (u + 0.31) m`, `q = (v + 0.17) m`, with `m` = 0.08 and 0.16 lattice cells a cell (`floor_wander_per_cell` and twice that). Seeds: `splitmix64_mix(splitmix64_mix(seed ^ 0x77616e6465725f5f) + k SplitMix64::increment)` for k = 1, 2 ("wander__").

**The walls:** `wall(s) = channel_reach + min(s - a, floor_wall_most)`, the distance over which the ground rises beyond an edge at half-width `s`. It is today's 0.3 where the floor is no wider than the channel. `rise` at an end of a part is taken at the two points `left + wall(left)` and `right + wall(right)` from the line, in place of `a + channel_reach` on both sides.

**For a point and a part:** `s_i` is the floor's half-width towards the point. With `sine` the sine of the angle from the part's direction to the direction from the nearest point on it to the point (0 if the two are the same), and `left`, `right` those at `t_i`:

    own = left where sine > 0, else right
    s_i = min(lerp(right, left, (1 + sine) / 2), own / clamp(abs(sine), 1e-9, 1))

Beside a part `sine` is -1 or 1 and `s_i` is that side's half-width. Around a part's end it turns from one side to the other, so there is no step, and it never reaches past the straight continuation of the side's edge. The clamp's 1 matters: a rounded sine just over 1 would make `s_i` smaller than `a_i`, and a world without floors would lose bits. With the `lerp` alone, the ends of the parts up and down the river bulge out on the narrow side by an eighth of the floor's width. Then

    o_i = max(d_i - s_i, 0)                          the distance beyond the floor's edge
    only parts with o_i < wall(s_i) count
    w_i = ((s_i - a_i + wall(s_i)) / max(e_i, channel_least_distance) - 1)^2
    x   = the least o_i / wall(s_i)
    o   = the least o_i,   e = the least e_i
    H, R, f, even, N, kept as today
    moved = even + kept max(smoothstep(min(o / channel_noise_reach, 1)),
                            floor_noise smoothstep(min(e / channel_noise_reach, 1)))

The noise on the floor is thus 0.3 of the noise beside it. Going back over water, THE CUT and SHORES do not change.

**THE GRAVEL** at a point of a tile, 0 where no part counts:

    share  = sum of w_i g_i(t_i) / sum of w_i
    edge   = 1 - smoothstep(min(o / gravel_edge, 1))
    across = min(the least e_i / max(s_i - a_i, 1e-9), 1)    0 at the channel, 1 at the floor's edge and beyond
    n      = clamp(sum of the first four octaves at the point / (0.015 dx), -1, 1)
    fray   = 1 - smoothstep(clamp((across - gravel_patches n - (1 - gravel_fade)) / gravel_fade, 0, 1))
    gravel = gravel_most share edge fray

The octaves are the ground's own (level -2 to -5, as far as the tile's level has them), so patches follow the ground's bumps, and a flat plain of sediment has soft edges and no patches. That is what the user saw.

**Of a cell** (level 0 and up, and what level -1 slides to): `gravel = gravel_most (1 - gravel_fade / 2) g min(floor_width_m / dx, 1)`, 0 in a wet cell. `1 - gravel_fade / 2` = 0.7 is the mean of `fray` over a floor without noise, so the tint does not jump where tiles begin.

**Colour:** `mix(colour after the sand tint, gravel_colour, gravel)`, before the rivers and the haze, on dry ground only.

| Constant | Value | Where | Source |
|---|---|---|---|
| `floor_most_half_width` | 5 cells | `detail/channels.hpp` | choice: the search for pieces must end somewhere; the default world's widest floor has 2.15 |
| `floor_wall_most` | 0.7 cells | same | choice: 0.3 alone gave cliffs |
| `floor_wander` | 2.6 | same | choice, by the look page |
| `floor_wander_per_cell` | 0.08 | same | choice: the fastest tried that keeps the width ("What was tried", 2) is 12 cells from swing to swing |
| `floor_noise` | 0.3 | same | choice |
| `gravel_full_m` | 0.3 m | same | the default world's median sediment on river cells from 1 km² |
| `gravel_edge` | 0.06 cells | same | choice |
| `gravel_most`, `gravel_fade`, `gravel_patches` | 0.85, 0.6, 0.4 | same | choice, by the look page |
| `gravel_colour` | {0.80, 0.78, 0.74} | `core/view3d.hpp`, a new block GRAVEL TINT after SEDIMENT TINT | choice |

### What was tried
A throwaway version of the program, `out/s58/floors.patch` (on `1a3e9c7`; with environment variables as knobs; scripts in `out/s58/scripts`). Without any variable set it follows the rule above. The patch may be read for the expressions, not copied: knobs, names and comments are a trial's. World: the default map at 500 kyr (`out/s57/look/new.lmsnap`).

1. **How wide the floors are.** Of the 5190 river cells from 10 km², 38 % have a floor under 20 m, 34 % 20 to 50 m, 17 % 50 to 100 m, 11 % 100 m or more. Nine in ten are narrower than a cell.
2. **The drawn width is the stored one, if the floor swings slowly.** Straight valleys, along a row and a diagonal, the floor's edges found from the middle of every part; drawn less stored width in m, mean / most:

   | Floor | the look page's rule, 0.22 | today's `s_i`, 0.22 | 0.12 | **0.08 (this plan)** | in the middle |
   |---|---|---|---|---|---|
   | 30 m | 0.1 / 0.3 | 0.1 / 0.3 | 0.1 / 0.3 | **0.1 / 0.2** | 0 |
   | 80 m | 4.3 / 12 | 2.4 / 12 | 0.7 / 6 | **0.4 / 2.5** | 0 |
   | 150 m | 17 / 50 | 15 / 50 | 5.6 / 20 | **2.7 / 14** | 0 |

   The rest comes from the swing itself: where one side widens downstream, the wide stretch's round reach covers a little of the narrow one. On the real map (595 parts, from where the ground stands 15 cm over the bed on one side to the same on the other, which must come out a little wide) the median is 2.2, 3.6 and 7.7 m over for floors of 10 to 30, 30 to 100 and 100 to 200 m, and in the widest tenth over 13, 25 and 14 m, mostly where another river's floor or level ground lies beside it.
3. **No river rises, nothing steps.** Over the whole map at level -1 no step along a river line rises by over 1 mm, as today. With floors of 0.3 to 2.7 cells put on all the test maps of `tests/detail_rivers.hpp`, the existing tests `[detail]` pass but for two that must change (Tests), and so does the test for steps with places at the floors' own edges added.
4. **Where floors cut into a slope they leave a bluff.** 0.08 % of the ground lies over 20 m lower than without floors, 8 points of 962 361 over 50 m, the most 66 m, at bends under steep sides. They look like undercut slopes (`out/s58/pics/deep.jpg`, taken with the faster swing).
5. **Side streams that come down onto a wide floor** by 6 to 11 m in one cell run out over it on a low fan (`out/s58/pics/trib.jpg`). So the ground 0.3 cells beside a river lies over 0.5 m below its bed at 1107 of 1 003 335 points (158 without floors), 5.5 m at most.
6. **Shores do not move:** `lmcli detail`'s shore figures over the whole map are the same to the last digit.
7. **A world without floors keeps its ground:** 49 tiles of the default world at level -4 with the floors left out, 49 of `out/s57/look/old.lmsnap` and 49 of `out/s26/def.lmsnap` at level -2 are `main`'s in every bit.
8. **Frame times** (accurate and scenic look, 8 cameras, 1920 x 1200, Iris Xe): the slowest median stays at 13.1 ms, the target is 16.7; the cameras near the ground take up to 1.4 ms longer. A frame that makes 32 tiles takes 11.1 instead of 10.1 ms for them. The first frame after a jump takes 8 to 38 ms longer (23 to 60 ms on the plain), of which the wider search is at most 5.
9. **`--check-shading` passes** as it is today, without a scene for the gravel.

### Alternatives dropped
- **The river in the middle of its floor:** straight reaches look like a road (the user's choice).
- **Moving the river's line instead of the floor:** the painted river, the channel and the shader's copy of the line would all have to move, and the bed would no longer lie on the links.
- **A faster swing,** as on the look page: "What was tried", 2.
- **Walls of 0.3 cells as beside a channel:** cliffs along every wide floor. With up to 1 cell they are about twice as steep as the slope they are cut into.
- **Gravel over the whole floor:** looks paved (the user's choice).
- **Gravel in the sand's place in the tile texture** (packed in one float): saves 4.5 MB of 147 and makes both shaders and tests harder to read.

## Steps

### 1. `src/detail/source.hpp`, `src/detail/ground.cpp` (`detail_source`)
`const Field2D<double>* floor_width_m = nullptr;` ("World's; none in a world without"). The overload with `GroundWater` sets it when `world.floor_width_m` is not empty.

### 2. `src/detail/channels.hpp`, `channels.cpp`
- The constants of the table. `piece_search` as above.
- `ChannelPart` gains `start_left, end_left, start_right, end_right, start_gravel, end_gravel`, a member `double reach() const` (the greatest of the four plus its wall), and a free function `double floor_wall(double half_floor, double half_channel)`.
- `channel_piece` and `channel_parts` work out the values above. The box a piece can reach uses the greatest half-width it may have on one side, `max(m, min(2 m, 2.25))` with `m` the greatest of `a` and its three `F`, plus `channel_reach + floor_wall_most`, which also keeps the wall points inside the window that `G` is asked in.
- The wander noise as a function in the anonymous namespace, with `noise_gradients`, `noise_lattice_hash` and `noise_blend` of `sim/noise.hpp`.
- `ChannelPull::beyond` stays the least `e_i` (a test reads it). New: `x`, `beyond_floor` (`o`), `across` and the gravel's `share`, filled by `Channels::at`.
- `double cell_gravel(const DetailSource& source, std::size_t k);` the cell's rule, 0 in a wet cell (`is_wet`), and `Field2D<double> cell_gravels(const DetailSource& source);` the same for all cells, found in parallel; empty in a world without floors.
- `channel_range` stays as it is: beds and rises still bound what the move makes.

### 3. `src/detail/ground.hpp`, `ground.cpp`
- The text of CHANNELS and THE MOVE as above, a new paragraph THE GRAVEL, with the reasons that this plan gives.
- `GroundPoint::gravel`, `Cell::gravel`. `at` returns the tile's rule, `cells_mesh` the mesh of the cells'.
- The pull is worked out once per point and used for the ground and for the gravel (the trial did it twice). `channel_ground(u, v)` keeps its signature for the tests; add `double gravel(double u, double v) const` beside it.

### 4. `src/detail/tile.hpp`, `tile.cpp`, `src/core/terrain_lod.hpp`, `terrain_lod.cpp`
- `TileValues::gravel` and `PatchVertex::gravel`, after `sand` in each; `make_tile`, `tile_vertex`, `slid_vertex` and `level_vertex` carry it.
- `patch_vertex` takes `const Field2D<double>& gravel` after `sediment`: the share of every cell, or an empty field for none. All callers change (`tests/`, `shading_reference.cpp`).

### 5. `src/core/view3d.hpp`
GRAVEL TINT: `gravel_colour`, with a comment that points to THE GRAVEL for the share.

### 6. `src/render/map_view.hpp`, `.cpp`, `src/render/terrain_view.hpp`, `.cpp`
- `MapRenderer::upload` takes the cells' gravel (`const Field2D<double>&`, may be empty) as its last parameter, without a default. It becomes a texture `R8`, `gravel_texture()`; an empty field makes one of zeros, so that 0 always means that the GPU had no room. `TerrainRenderer::room_for_tiles` asks for it as for the water and the sediment, since the tiles must meet the cells' tint. Like the other textures it is made before any old one goes, so a failed upload leaves the shown map as it was (the trial made it after).
- A third tile texture, `GL_R8`, same layout. The header's comment says what it holds, and the size changes from 142.7 to 147.2 MB (4096 tiles of 33 x 33 texels, one byte each more).
- Units 7 and 8, `u_has_gravel`, `u_gravel_colour`.

R8 is fine enough: a step of 1/255 in the share changes a channel by under half a step of the picture's own.

### 7. `shaders/terrain.vert`, `terrain.frag`
`Carried::gravel` from the two textures, in `mixed`, out as `v_gravel`; the blend after the sand.

### 8. `apps/landmotun`
- `controls.cpp`, `upload_map`: `cell_gravels(detail_of(map))`. The line "in 3D, sediment shows as a sand tint" becomes "in 3D, sediment shows as a sand tint and gravel as pale patches".
- `src/io/settings_help.cpp`, entry "overlay": after "fully from 1 m." one sentence that the 3D view shows gravel on the valley floors as pale patches. Plain text first, Codex's wording at the end.
- `shading_reference.cpp`: the blend. `shading_scenes.hpp`: `Branch::gravel` ("ground with gravel on it", share over 0.001), `Scene::gravel` (the cells' shares, may be empty) and `Scene::water` (`std::optional<lm::GroundWater>`; if there, `detail_source` is called with it in place of the fill). In a scene with it the rain is `scene_discharge_per_m2 * seconds_per_year` (31.6 m/yr), so that the channel is as wide as the painted river. `shading_check.cpp` follows.

### 9. Documents and pictures (main session; reader texts by Codex, in one run once the code is final)
- `docs/conventions.md`: the entries on detail (reach, floors, noise, gravel), on patches, on the sediment tint and on what the 3D view draws.
- `README.md`: "Between cells" and "River widths and channels" (floors, "about a third of a cell", what is invented: where the floor lies beside the river, its walls and the gravel's pattern), 143 to 147 MB, the paragraph near line 256 on narrow floors, the roadmap (seven of eight).
- `docs/images/`: a new picture `valley-floor.jpg`, a valley close up with its floor (camera of `out/s58/scripts/cams3.txt`, "soft", 1200 x 750), placed at "River widths and channels"; `hero-3d.jpg` and `app-3d.jpg` retaken by `docs/images/README.md`, which gets the new one's camera.
- `STATUS.md`: current step, the two limits on ground beside rivers and on the tile textures, the bluffs, floors over 10 cells. `HISTORY.md`, `IMPLEMENTATION.md` as always.

## Numerics
- **Nothing the simulation reads changes.** Detail is made on demand and never saved.
- **Bit for bit the same:** the ground of a world without floors. Where `s_i = a_i`, `wall` is 0.3, `o_i` is `e_i` and `w_i`, `x`, `kept` are today's expressions with the same operands in the same order; the implementation must keep that order (`std::lerp` of two equal numbers gives that number). The 16-bit pictures of `lmcli detail` hide a lost bit, so this is checked on tiles in double precision ("Done when", 4).
- **No river rises downstream:** at a river's line `e_i` is 0, its weight is about 1e17 times any other's, so `H` is its own bed; THE CUT then sets the ground, as today.
- **No step:** at the end of a wall `d_i - a_i = s_i - a_i + wall`, so `w_i` is 0 there. For one part everything is a continuous function of the place, `s_i` through the angle too, and a part's weight is 0 where it stops counting. The sums and the least values over the parts keep that.
- **No seam:** everything is a function of the place, so tiles agree bit for bit where they meet; the search must find every part that can reach a cell (8 cells).
- **Cost:** within the frame target; see "What was tried", 8.

## Tests
New file `tests/test_detail_floors.cpp` (tags `[detail][floors]`), with a helper in `detail_rivers.hpp`, `with_floors(map)`: floors of `dx (0.3 + 0.4 ((i + 2j) mod 7))`, so 0.3 to 2.7 cells changing from cell to cell, and sediment of `0.1 ((i + j) mod 5)` m. `dx` is 100 m where not said. A V-shaped valley's sides rise 30 m a cell (`valley_map`).

| Test | Input | Expected, and where it comes from | Broken on purpose by |
|---|---|---|---|
| A floor is as wide as the stored width | `valley_map` along a row and along the diagonal, floors of 30, 80 and 150 m on every cell. From the middle of every part at least 5 cells from the map's edges, at right angles to it, how far out `Channels::at` still has `o = 0`, on both sides, in steps of 0.001 cells | The sum of the two distances less W: at least -0.2 m at every part (the step), at most 10 % of W at any part and 3 % in the mean over a map. The stored width; what is allowed over it is a choice between the plan's rule (80 m: 2.5 and 0.4 m) and the broken ones (9.1 and 2.8 m with the `lerp` alone, 12 and 2.6 m with the fast swing) | the half-width without the division by 2; the `lerp` alone as `s_i`; `floor_wander_per_cell` 0.22 |
| The ground on a floor is level with the bed, and rises beyond it | the same maps, level -1 (no octaves) | at half of `left` and of `right` from the middle of a part, the ground is within 0.5 m of the part's bed there (the bed falls 2 m a cell and a part is a quarter of one); half a wall beyond the edge it is over 1 m higher (by THE MOVE at least 0.375 R, and R is at least 5 m in this valley) | the floor left out (today's rule); `x` from `e_i` |
| Left and right add up to the width | all `channel_maps()` with floors | at each end of a part `left + right = 2 max(F(t), a)` to 1e-12, F(t) worked out in the test from the cells' widths; each at least `a`; on the row map with W = 80 m at least one part has `abs(left - right) > 0.3 W / dx`; the lines and beds are those of the map without floors, bit for bit | shift added on both sides; `floor_wander` 0 |
| A field of zeros is a world without floors | all `channel_maps()`: no floor field, and a field of zeros | every bit equal at 4000 random places a map, level -4. (That both equal `main` is "Done when", 4) | `half` taken as at least 0.05 where there is a floor field |
| The widest floors | row map, floors of 1200 m on every cell; `Channels` of the one cell that the point is nearest to; for i = 8 to 15 on both sides | 4.99 cells from the line `near` and `o = 0`; at 5.01 `o > 0`; at 5.98 `near`; at 6.01 not: the cap of 5 cells, and a wall of 0.3 + 0.7 | `piece_search` 4; `floor_most_half_width` 6 |
| No river rises, the ground on a line is its bed, no step, same on every level and from every box | the existing tests of these names, run on `channel_maps()` and on the same maps `with_floors`; the step test also at `left`, `right`, plus 0, 0.06, 0.15 and the wall, on both sides | as they are now | `w_i` with `wall` in place of `s_i - a_i + wall`; `s_i` = `own` without the turn |
| Tiles agree along edges, between levels, and with level 0; bounds hold | the existing tests of `test_detail_tile.cpp`, whose maps (`channel_maps()` at line 99) get the floors too; `same_values`, `same_vertex` and `same_point` compare the gravel | as they are now | the gravel left out of `slid_vertex` |
| The gravel's share | row map, W = 80 m, sediment 0.15 m, level -1 | at the channel's edge 0.85 x 0.5 = 0.425 to 1e-9; in the middle of a part, 0.06 cells past the floor's edge, 0; over the floor, without the channel, a mean of 0.7 x 0.425 = 0.2975 within 0.02 (the integral of `1 - smoothstep` over 0.4 to 1 is 0.3); a cell's share 0.425 x 0.7 x 0.8 = 0.238 to 1e-12; with sediment 0.3 m and 3 m the same share, twice the first; no sediment or no floor field: 0 everywhere; on `outlet_map()` with floors and sediment on every cell, 0 in the lake's cells and over 0 in the river's | `gravel_full_m` 1; `min(W / dx, 1)` left out; `fray` left out; the wet cells' 0 left out |
| The gravel frays | row map, W = 80 m, sediment 0.3 m, level -5, at 8 places along every part on the sides where the floor is at least 0.2 cells wide | nine tenths of the way from the channel to the edge: some places under 0.02 and some over 0.2 (without noise the rule gives 0.85 (1 - smoothstep(5/6)) = 0.063 everywhere); 0.03 cells past the edge some over 0; 0.0601 cells past it all under 0.001 | `gravel_patches` 0; `gravel_edge` 0.12 |
| `--check-shading`, scenes "sediment tint" and "patches and sliding" | the scenes that are there, with cells' gravel: from 0 in the south to 1 in the north in the first, `((i + 3 j) mod 7) / 6` in the second (1030 cells long, so it has levels above 0 and sliding) | largest difference 1, as every scene; both need `Branch::gravel` too | the gravel blended before the sand in the shader (first scene); `mixed` without the gravel (second) |
| `--check-shading`, scene "valley floor" | a valley of 40 x 40 cells of 100 m with a river from 4 km², floors of 120 m, 0.3 m of sediment on the floor's cells, a world, `Scene::water`; two views, one from 60 m and one from 2000 m | the same; needs `gravel`, `fine`, `to_cells`, `river` | the third tile texture read one texel off |

Tests that must change, and why:
- `out of the channels' reach the ground is the free ground`: 0.3 cells is no longer the reach; it uses `ChannelPart::reach()`.
- `above level -1 comes level 0's vertex` (`test_detail_tile.cpp:258`): the list of values gets the gravel.

All other tests stay as they are. No pinned result changes.

## Done when
1. `cmake --preset debug && cmake --build --preset debug && ctest --preset debug --output-on-failure`, then the same for `release` and `tsan`: all pass.
2. `python3 tools/python/run_beside.py build/release/bin/landmotun --check-shading`: OK, no scene over 1.
3. `... landmotun --smoke`, debug and release: all checks pass.
4. Worlds without floors keep `main`'s ground in every bit: `out/s58/scripts/same_bits.sh out/s58/lmcli-main build/release/bin/lmcli <snapshot> <level> <x> <y> <count>` (it compares tiles written by `lmcli tile`, in double precision; run from the top folder) says "0 differ" for `out/s57/look/old.lmsnap -4 48 42 7` and `out/s26/def.lmsnap -2 8 8 7`.
5. `build/debug/bin/lmcli detail configs/default.toml --from out/s57/look/new.lmsnap --level -4 --cells 100 60 131 91 --out <dir>`: no assertion, 0 rises on the lines.
6. Frame times on that world: every median under 16.7 ms. `--frame-times` draws the config's new world, which has no floors yet, so this is measured with a throwaway change that loads a snapshot (`LM_WORLD` in the trial's patch), not committed.
7. The user has looked at a valley in soft rock (cell 105, 91), one in hard rock (100, 306), a plain (123, 47) and a dried lake (338, 287) in the app, on `out/s57/look/new.lmsnap`.

## Risks
- **The bits of a world without floors change by the order of operations.** Check 4 early, after step 3.
- **Floors look wrong in worlds the trial did not see** (steep ones, 25 m cells, other seeds). The look includes seed 2 or 3 if its world is still there; a wrong look is the user's to judge, not a reason to change constants alone.
- **The first frame after a jump** is up to 37 ms longer. It is one frame; pictures of a run bring their tiles. If it is seen, it goes into Open questions.
- **Graphics memory** grows by one byte a cell (17 MB at 4096²) and 4.5 MB for tiles.

## Out of scope
- S47a's beds, bars and braided channels; water surfaces; plants; a new river line.
- Any change to the stored widths, the simulation, the 2D map, `lmcli`'s output or the channel's own shape and depth.
- An overlay of the floor's width; a switch for floors or gravel.
- Making the first frame after a jump faster.

## Execute notes
Built 2026-12-25 by the `executor` in 54 minutes. Where the result differs from the plan or adds to it:
- **Gravel beside a river without a floor.** `g` comes from the sediment alone, so a river cell with a floor width of 0 can have gravel up to `gravel_edge` beside its channel. The rule stays as approved. The test "a field of zeros" compares the ground, the drawn level, the water and the sand, not the gravel. In the default world 659 of 16 928 dry river cells from 1 km2 have width 0, all with sediment, on the low plains near the coast. At the one looked at (cell 408, 224) the picture changes by at most 33 of 255, in 1.2 % of its pixels.
- **The scene "valley floor" has a third view,** from 10 km: the two planned ones can't reach `to_cells`, as level -1 starts to slide 90 cells from the eye and the map has 40.
- **Its near view looks down at 45 degrees.** At 25 degrees 5 of 241 844 pixels were up to 3 off, at the river's edge far up the picture. The same happens without floors or gravel (20 degrees, one pixel, 3), so it is the river paint's float precision, not this step. The limit of 1 is unchanged.
- `left` and `right` are held to at least `a` with a `max`: rounding had put one a last bit below it.
- "Only parts with `o_i < wall(s_i)` count" is written as `d_i^2 < (s_i + wall)^2`, as the reach was tested before, so that no bit changes without floors.
- `gravel_full_noise` names the 0.015 of the gravel's noise. `detail_source` throws if the floors are on another grid.
- The width test's margins for two of its broken rules are thin: 8.8 m over against 8.0 allowed.
- Frame times on the final code: slowest median 13.5 ms (13.1 in the trial). A first run, beside other projects' tests on the same machine, gave 19.5 and does not count.

The look (user, 2026-12-25, on `out/s58/look-built.html`): passed, no changes asked for.

Tidied after it (`/simplify`, four reviews; 773 changed lines of program code). No result changed: 123 tiles with floors agree in every bit with those from before, 98 without floors with `main`'s (`out/s58/scripts/same_bits.sh`), and seven pictures are the same byte for byte. What changed in the code:
- The wander noise calls `gradient_noise2`, which it had written out again. Step 2 names the three functions below it; the rule is the same.
- One struct for what lies at a part's end (`PartEnd`) and one for what goes evenly along a part (`Evenly`), in place of parallel variables; the bed's line comes from the same function as the floor's and the gravel's.
- `floor_wander_ends` (2 cells) and `gravel_octaves` (4) are named constants; the greatest reach of a wandering floor (2.25) follows from the first.
- `nearest_on` also returns the way to the point. The tile textures' formats are one table. `cell_gravel` looks at the floor's width first.
- The scenes share `put_world` and `add_river`, and every scene has a gravel field, zeros where there is none.
- The step test formats its places only where it fails: 6 s in place of 20 in release. Every check is still made, and its two broken rules were caught again. So was the zero-width rule, whose test moved to the shared helpers.

Left as it is, with the reason:
- A tighter reach for narrow floors, and a cheaper test before a piece is worked out (both would shorten the first frame after a jump): out of scope above. For `STATUS.md`, Open questions.
- `Scene::water` beside the scene's own fill, areas and receivers; an empty gravel field for "none"; the field of doubles that `upload` takes; the public `DetailGround::gravel`; the name `gravel` for `g`: all as the plan has them.

Interface texts (Codex, two runs): the panel's line, one sentence more in "overlay", and two that the plan did not name but the step made incomplete: "detail" (what is made up beside rivers) and "soft_rate_per_yr" (narrow floors now show in 3D).

Documents and pictures (2026-12-25). `hero-3d.jpg` and `app-3d.jpg` retaken, `valley-floor.jpg` new; the six 2D pictures came out byte for byte the same and stay. Measured for the documents, on `out/s57/look/new.lmsnap` against `main`'s program:
- `lmcli detail`, whole map, level -3: no river rises more than before (14 of 547 520 steps, 0.55 m at most, with and without floors). One shore cell fewer is held at the water level (66 of 788, before 67), so "Shores do not move" is true but for that one.
- Time of a tile, cells 80,60 to 143,123, one thread, medians of seven runs in turn: level -1 1.36 ms (1.06), level -4 0.78 (0.58). The first is over the budget of 1 ms; the user accepted it with the step (2026-12-25).
- Drawn ground less the cells' heights, by shape (level -3, cells' means): the deepest 2 % of the valleys +18 m on average, the sharpest 2 % of the ridges -5 m, the rest -0.8 m.

README texts: Codex, two runs. The first put the new section under "Older snapshots", deleted a line there and was too terse; nothing of it was used. In the second Claude corrected three statements (how the floor shifts, where floors come out wider, one dropped sentence put back) and a blank line. `docs/images/README.md` is not for Codex; Claude wrote it.

The three reviews (2026-12-25): `/code-review medium` found nothing important, Codex eight points, the `reviewer` six. Fixed:
- **Without rain a floor ended in a cliff** past the river's end, up to 28 m on the row map (Codex). There the channel has width 0, and a floor shifted all the way to one side has a side of width 0, whose half-width jumps where the sine passes 0. Now a river without water keeps the middle of its floor. No picture with rain changes (49 tiles with floors have the same bits as before).
- `cell_gravels` keeps the ground's origin (Codex). Nothing read it.
- **The drawing check could pass without close-up gravel** (Codex): its branches add up over the views. "valley floor" now needs `fine_gravel`, gravel where no corner of a triangle slides. The first version also counted triangles that slide to the cells, and missed the broken rule.
- **Rules without a test:** `floor_noise` and that no hollow lies in a floor (both), where the rise is taken (`reviewer`), g along a piece (Codex), `at` with its gravel, floors on another grid (`reviewer`), gravel at the edges between tiles (Codex). Four new tests, five longer ones. Eleven rules broken on purpose, each caught.
- The overlay's help and the panel's line say that the gravel lies in patches, as planned (Codex; Claude changed the words).

Not changed:
- **The tint can jump by a cell where the tiles begin** (`reviewer`). It comes from the approved rule: a cell under a floor stores its river's width on both sides alike, and the tiles shift the floor. Measured on the default map, the cell's share against the mean of 64 points of its ground at level -3: over 0.2 apart in 1575 of 252 532 dry cells, over 0.3 in 787. The four statements that denied it are corrected (`detail/ground.hpp`, Conventions, README, the overlay's help), and `STATUS.md` lists it. The user accepted it with the step (2026-12-25).
- Gravel beside a river cell whose floor has width 0 (`reviewer`): above, as approved.
- The fraying test (Codex) looks at the parts 5 cells and more from the map's edges and asks for more than ten places of each kind, where the plan says "every part" and "some". That is stricter in the second, and the seed is fixed, so it can't fail by chance.
- The width test's thin margins (`reviewer`): above.

The `reviewer` saw the fixes once more, three points:
- The cliff is gone only without any water. With a little, the same place has a steep edge a few channel widths wide. True in the test valley; on the default map at most 0.3 m at the 659 river heads, 0.9 m with a ten-thousandth of the rain (`out/s58/probe/ends.cpp`). The rule stays as approved; the comments and `STATUS.md` say it.
- "About as much tint on both sides" and "tints whole cells evenly" were wrong: the tiles have a fifth more tint, and a cell's tint fades to its neighbours' centres. Both put right.
