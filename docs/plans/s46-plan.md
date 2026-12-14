# S46 plan: the finer ground

Planned by: Fable, effort high, 2026-12-14
Approved by user: 2026-12-14

## Goal

A library without GL, `lm_detail`, that gives the ground finer than a cell as a pure function of the seed, the world and the place: the surface at a point, and tiles of 33 x 33 vertices for patches below level 0. The world keeps its seed. `lmcli` writes a tile and pictures of refined ground. Nothing is drawn in the app yet: that is S46a. Step: `IMPLEMENTATION.md`, M4d, S46. One execute session. The choices behind it were made by the user on 2026-12-14 and are listed under the step in `IMPLEMENTATION.md`.

## Conventions touched

- **Snapshot compatibility:** `World` gains `seed`; two new scalars, version 2 kept; `world_from_snapshot`, `to_snapshot`, `lm::world_difference`; what a file without them means. `drive_world.py` compares all scalars, so it covers the seed.
- **The noise definition is frozen:** not changed. Detail uses `noise_lattice_hash` and `noise_gradients` with a blend of its own.
- **The world RNG seeding is frozen:** not changed. Detail hashes the seed with its own tag.
- **Parallel code** (`core/parallel.hpp`): `make_tiles` uses `parallel_for`; run the tsan preset.
- **Five 3D rules exist twice:** not changed. Detail calls `drawn_level`, `vertex_water_depth`, `mesh_normal` and `drawn_water` of `core/view3d.hpp`; it does not write them again.
- **The 3D ground is drawn in patches:** `PatchId` and the level names go below 0 (two small functions in `core/terrain_lod.hpp`); the choice and the slide are S46a's.
- **Graphics boundary:** `lm_detail` links `lm_core` and `lm_sim`, no GL; `lmcli` and the tests link it.
- **Not touched:** config keys, the fill, routing, drainage, erosion, the ledger, both Python checks, `src/session/`, the shaders, the app.

## Approach

The definition below goes, as written, into the header comment of `src/detail/ground.hpp` (sections THE CELLS' MESH, THE CURVED PIECES, DRYNESS, ROUGHNESS, NOISE, THE SURFACE, LEVELS, THE MEAN, NOT FROZEN).

**Coordinates.** Cell coordinates (u, v): the centre of cell (i, j) is (i, j), as RIVERS in `core/view3d.hpp`. A cell outside the grid is the nearest one inside it. Level K < 0 has 2^-K vertices per cell; vertex k of an axis is at cell coordinate k 2^K, from 0 to the last cell's centre. Patch (K, x, y) has the vertex indices x P to (x + 1) P, held at the last; P = `patch_quads`.

**Per cell.** z is the ground; w the drawn water value (`drawn_water` of the fill, so a shallow lake is dry); a cell is wet where w != 0. `inland` is 1 if no cell of its 3 x 3 is wet, else 0. `sand = clamp(sediment / sand_full_m, 0, 1)`. `slope` is the length of `mesh_normal`'s true slopes at stride 1. `hard` is `is_hard_rock(rock_k_factor_at(...))`, false on uniform rock.

**THE CELLS' MESH.** What level 0 draws at (u, v): in the square of the four centres around the point, cut along its north-west to south-east diagonal, the straight interpolation over the point's triangle of the corners' values. Used for the ground z, the drawn level, `vertex_water_depth` at stride 1, the sand share and `mesh_normal`'s slopes.

**THE CURVED PIECES.** B(u, v) for the cell i = floor(u + 0.5), j = floor(v + 0.5), with xi = u - i + 0.5, eta = v - j + 0.5:

- l0(t) = (1 - t)(1 - 3t), l1(t) = t(3t - 2), lm(t) = 6t(1 - t): value 1 at one end, at the other, or mean 1, and 0 for the other two.
- Border mean between cells i and i + 1 of row j: `Fx(i, j) = (7 (z(i,j) + z(i+1,j)) - (z(i-1,j) + z(i+2,j))) / 12`; `Fy` the same along y. Corner between four cells: the same rule along y applied to Fx of rows j - 1 to j + 2.
- `row_b = D_0b l0(xi) + D_1b l1(xi) + D_mb lm(xi)` for b = 0, 1, m; `B = row_0 l0(eta) + row_1 l1(eta) + row_m lm(eta)`, with D_mm = z(i, j), D_0m, D_1m the west and east border means, D_m0, D_m1 south and north, and the four corners.
- The mean of B over the cell is D_mm = z exactly. Neighbours share border means and corners, so B is continuous. B lies within the range of the cell's 5 x 5 cells widened by 0.625 of that range (the weights' absolute sum is 2.25).

**DRYNESS.** d(u, v) is the bilinear interpolation of `inland` between the four centres around the point: 0 in every square with a wet corner.

**ROUGHNESS.** Per cell `r = inland * mix(hard ? rough_hard : rough_soft, rough_sediment, sand) * (rough_flat_share + (1 - rough_flat_share) * min(slope / rough_steep_slope, 1))`; at a point, bilinear between the four centres.

**NOISE.** Octave L (L <= -2) has M = 2^(-L-1) lattice cells along a cell (2, 4, 8, ...), wavelength dx / M. Lattice coordinates p = (u + 0.5) M, q = (v + 0.5) M, so cell borders are lattice lines and the centres lattice points.

- `detail_seed = splitmix64_mix(seed ^ 0x64657461696c5f5f)` ("detail__"); octave seed = `splitmix64_mix(detail_seed + n * SplitMix64::increment)`, n = -L - 1.
- Gradient at lattice point (ix, iy): `noise_gradients[noise_lattice_hash(ix, iy, octave seed) >> 60]`. **TIED:** if ix % M == 0 its x part is 0; if iy % M == 0 its y part is 0. Then times `(dx / M) * r` at the lattice point.
- Value: corner values, fade and blend order as in `sim/noise.hpp`, in metres.
- Why the mean is 0: over one lattice cell, a corner's part integrates to (+-Gx +- Gy) / 14 of the lattice cell's area, + where the lattice cell lies on the positive side. The four lattice cells around a point cancel; a point on a cell's border has two on this side, which leaves its part across the border, and that is 0; a corner has one, and both parts are 0.
- An octave is exactly 0 at its lattice points, which are the vertices of level L + 1. |octave| <= (sqrt(2) / 2) (dx / M) rough_hard (`detail_octave_bound`).

**THE SURFACE** of level K < 0: `lift = d (B - G0) + sum of octaves L = -2 .. K` (coarse to fine; none at K = -1), with G0 the cells' mesh of the ground. Then ground = G0 + lift; drawn level = cells' mesh of the drawn level + lift; water depth and sand = cells' mesh. In a square with a wet corner the lift is exactly 0.

**Slopes** of a level's vertex: Horn's 3 x 3 on that level's vertices (neighbours held at the first and last, over the real distance, as `mesh_normal`), then `mix(cells' mesh of the slopes, Horn, d)`.

**LEVELS.** Level K is level K + 1 plus one octave, so a vertex has the same ground on every level below 0 that has it, bit for bit, and a finer level adds at most `detail_octave_bound`. Level 0 shows the cells: each is the mean of the surface over it.

**THE MEAN.** For a cell with no wet cell within two cells, the mean of the surface over the cell is z, at every level, to rounding. A tile's vertices only sample it: their trapezoid mean converges as 4^K (curved pieces alone on the rough map: 17 m, 1.1 m, 0.07 m, 0.004 m at 2, 8, 32, 128 vertices per cell).

**Finest level:** the K with dx 2^K <= `detail_finest_spacing_m` (1.0) < dx 2^(K+1), found by halving, no deeper than -14; 0 when dx <= 1 m.

**A tile** holds, per vertex, `own` (ground, level, water depth, sand, slopes at level K) and `next` (the same six at level K + 1, at the vertices level K + 1 has; else zeros). For K = -1, `next` is level 0's vertex: z, `drawn_level`, `vertex_water_depth`, sand, `mesh_normal`'s slopes. A tile first copies the cells it needs into a small window and calls `core/view3d.hpp`'s functions on it.

Dropped: a second definition in the vertex shader (float, no 64-bit hash, and channels need the CPU anyway); per-map fields of roughness and dryness (memory, stale after every picture).

## Changes

### `src/sim/world.hpp`, `world.cpp`
- `std::uint64_t seed = 0;` in `World`. `world_on_ground` sets `config.terrain.seed`.
- `inline constexpr const char* seed_low_name = "seed_low32"; seed_high_name = "seed_high32";` Always written. Read: both (each a whole number in 0 .. 2^32 - 1, the high one below 2^31, else `std::invalid_argument`), or neither (seed 0, `LoadedWorld::seed_from_fallback = true`); one without the other is an error.
- `world_difference` returns "seed", after "forcing" and before "rng".

### Callers of `world_from_snapshot`
- `session/map_data.cpp` (`load_map`): the message gains "no seed saved: detail uses seed 0".
- `apps/lmcli/run_command.cpp`: prints the same note; `lmcli info` shows the scalars as it does.

### `src/core/terrain_lod.hpp`, `.cpp`
- `int level_vertices(int n, int level);` and `double level_vertex_cell(int k, int n, int level);` for any level; at level >= 0 they are `mesh_vertices` and `mesh_vertex_cell` with stride 2^level. PATCHES' comment says levels go below 0. Nothing else changes here.

### `src/detail/` (new: `CMakeLists.txt`, `ground.hpp`, `ground.cpp`, `tile.hpp`, `tile.cpp`), library `lm_detail`
Signatures may be adjusted while building; what each is for must stay.

```cpp
// ground.hpp
inline constexpr double detail_finest_spacing_m = 1.0;
inline constexpr int detail_deepest_level = -14;
inline constexpr double rough_hard = 0.15, rough_soft = 0.08, rough_sediment = 0.02;
inline constexpr double rough_flat_share = 0.3, rough_steep_slope = 0.5;

struct DetailSource {            // views of one map; nothing is copied
    const Field2D<double>* ground;       // bedrock + sediment
    const Field2D<double>* lake_depth;   // of the fill
    const Field2D<std::uint8_t>* sea;
    const Field2D<double>* sediment;
    const Field2D<double>* bedrock;
    const Geology* geology;
    std::uint64_t seed = 0;
};
DetailSource detail_source(const World& world, const Field2D<double>& ground, const DepressionFill& fill);
int detail_finest_level(double dx_m);

struct GroundPoint { double ground_m, level_m, water_depth_m, sand; };
GroundPoint cells_point(const DetailSource&, double u, double v);              // THE CELLS' MESH
GroundPoint detail_point(const DetailSource&, int level, double u, double v);  // THE SURFACE, level < 0
double curved_piece(const DetailSource&, double u, double v);                  // B
double detail_octave(const DetailSource&, int octave_level, double u, double v);
double detail_octave_bound(double dx_m, int octave_level);

// tile.hpp
struct TileValues { double ground_m, level_m, water_depth_m, sand, slope_x, slope_y; };
struct TileVertex { TileValues own; TileValues next; };
struct Tile {
    PatchId patch;
    std::vector<TileVertex> vertices;  // (patch_quads + 1)^2, row by row from the south-west
    HeightRange levels;                // of own.level_m and next.level_m, true metres: a sliding
                                       // vertex is drawn between the two (S46a culls by it)
};
Tile make_tile(const DetailSource&, PatchId patch);                         // level < 0, at least one quad
std::vector<Tile> make_tiles(const DetailSource&, std::span<const PatchId>);  // parallel_for, one tile a chunk
HeightRange tile_level_bound(const DetailSource&, PatchId patch);  // holds make_tile's levels, from the cells alone
```

For speed, `make_tile` works out each octave's scaled gradients once on the lattice points its window needs; it must give the bits of `detail_point`.

### `apps/lmcli/` (new `detail_command.cpp`, `.hpp`; `main.cpp` usage; links `lm_detail`)
- `lmcli tile <config> [--from <file.lmsnap>] --level L --x X --y Y --out <file>`: the tile's `own.ground_m`, 33 x 33 float64, south row first (the heights format of `io/heights.hpp`); prints the patch's cells and its range of levels.
- `lmcli detail <config> [--from <file.lmsnap>] --level L --cells I0 J0 I1 J1 --out <dir>`: the ground of level L between those cell centres as `ground.pgm` with its sidecar, `hillshade.png` and `colour.png` (the writers of `io/preview.hpp`, with the level's spacing as dx); at most 4096 vertices a side. Also prints the time per tile of the patches that cover it, on one thread and on all.
- Both load the world as `run` does (`start_world`) and compute its water with `ground_water` and the config's `[boundary]`.

### Tests: `tests/test_detail.cpp`, `tests/test_detail_tile.cpp` (new), `test_snapshot.cpp` or `test_evolution.cpp` for the seed, `test_terrain_lod.cpp`, `tests/CMakeLists.txt` (link `lm_detail`)
See "Tests".

### Documents
- `docs/conventions.md`: the seed (Snapshot compatibility); a "Detail" entry pointing to `detail/ground.hpp` (pure function, not frozen, tied noise must stay tied or the mean fails, new world state that detail reads belongs in `DetailSource`); `lm_detail` in the graphics boundary.
- `docs/engine-api.md`: `World::seed`; `lm_detail` is outside the stable surface.
- `README.md`: the two `lmcli` commands; Roadmap.
- `STATUS.md` Known limits: cells within two cells of water do not keep the mean (until S46b); the curved pieces dig pits and deepen valley floors below the solver's bed (S47); the 50 m and 25 m octaves are tied to the cell grid; a tile's vertex mean is exact only in the limit (the table); no value of the roughness has a source.

## Numerics

- Nothing in `lm_sim`'s stepping changes: the ledger and both Python checks are not affected. Snapshots gain two scalars, so pinned snapshot bytes or sizes in tests change; say which.
- Units: metres; slopes are true dz/dx; the octave's size is metres per lattice unit.
- Only +, -, * and / and `std::floor` on the value path, as the noise; no libm. `-ffp-contract=off` holds.
- Vertex positions k 2^K are exact in double, so a lattice point's fraction is exactly 0 and the octave there is exactly +-0: adding it last leaves the sum's bits.
- A point belongs to one cell by `floor(u + 0.5)`, whichever tile asks.
- Must stay bit for bit: everything existing. New: `make_tile` equals `detail_point`; any number of threads.

## Tests

Maps: `check-64` generated and after a 10 kyr run (lakes, sea, sediment, layers; its cells are 800 m, so its finest level is -10); a 24 x 24 grid of 100 m cells with random heights within +-50 m, all dry ("rough", finest level -7); a 24 x 24 grid of 12.5 m cells (finest level -4); small hand-made grids with a lake and a coast; sizes 2 x 2, 65 x 70, 130 x 3.

Cost: the finest octave of a level has 4^(-level - 1) lattice cells per cell, and the debug build runs with sanitizers. So every case that integrates over cells names its cells and levels: all levels to the finest only on the 12.5 m grid and on nine cells of the rough grid; on `check-64` levels -1 to -4 on every fifth cell. No single case should take over about 10 s in debug; say what each took.

- Seed: round trip through a snapshot file; a file without the scalars gives 0 and the flag; one scalar alone, a fraction or 2^32 is refused; `world_difference` says "seed"; `generate_world` sets it.
- `level_vertices` and `level_vertex_cell` at levels 2, 0, -1, -7; the last vertex is the last cell's centre.
- The cells' mesh equals `patch_vertex` of level 0 at the centres and is straight on each triangle.
- Curved pieces: Simpson's rule on the 3 x 3 points of a cell (centre, borders, corners) gives z to 1e-9 m; a plane is reproduced away from the edge; both cells give the same value on a shared border (to rounding); the 0.625 bound holds on the rough grid, a checkerboard and a spike.
- Noise: each octave's mean over each of those cells is 0 to 1e-12 of its size, by 4-point Gauss-Legendre per lattice cell (exact for its polynomials); breaking TIED makes it fail (try once); an octave is exactly 0 at the coarser level's vertices; it stays within `detail_octave_bound`; it is not 0 everywhere.
- THE MEAN: for those cells with no wet cell within two, the Gauss mean of `detail_point` is z to 1e-9 m at the levels named above.
- Tiles' mean: the trapezoid mean of the vertices of level -7 over each of the rough grid's nine cells (16 tiles a cell) is within 0.05 m of z; the worst per level from -1 to -7 is printed for the summary.
- LEVELS: `detail_point(K) - detail_point(K + 1)` is octave K; for K <= -2 a tile's `next` ground, level, depth and sand equal its `own` at the shared vertices, bit for bit.
- Shores: in a square with a wet corner, ground, level, depth, sand and slopes are the cells' mesh exactly; inside a lake the level is the lake's; roughness is 0 there, and hard > soft > sediment, steep > flat elsewhere.
- Same bits: `make_tile` twice; `make_tiles` on 1, 2 and 8 threads; every vertex of a tile equals `detail_point`.
- Edges: two tiles of one level give all twelve values alike on their shared edge; a tile's `next` equals the coarser tile's `own` there, all six; level -1's `next` is level 0's vertex.
- `tile_level_bound` holds every tile's levels, `next` included (at level -1 those are the cells' drawn levels).
- Odd grids: tiles past the grid's end hold the last vertex; a patch without quads is refused.
- `detail_finest_level`: 100 m -> -7, 50 -> -6, 12.2 -> -4, 1 -> 0, 0.5 -> 0, 1e6 -> -14.
- `lmcli tile` writes the bits of `make_tile` (run through `LM_LMCLI`, as `test_sim_thread` does).

Existing tests must not change, but for snapshot bytes or scalar counts that the two new scalars move.

## Done when

```
echo '{}' | .claude/hooks/test-on-stop.sh; tail -5 build/debug/claude-stop-hook.log
    -> 100% tests passed, 0 tests failed
cmake --preset tsan && cmake --build --preset tsan && ctest --preset tsan
    -> passes (under setarch -R if it stops with "unexpected memory mapping")
cmake --build --preset release
build/release/bin/lmcli run configs/default.toml --years 100000 --save out/s46/world.lmsnap
build/release/bin/lmcli detail configs/default.toml --from out/s46/world.lmsnap --level -3 --cells 200 200 264 264 --out out/s46/l3
build/release/bin/lmcli detail configs/default.toml --from out/s46/world.lmsnap --level -7 --cells 230 230 232 232 --out out/s46/l7
    -> pictures written; time per tile printed: at most 1 ms on one thread at every level
```

The user looks at the hillshades (a hillside, a valley, a shore, sediment beside rock, each at -3 and -7): no cell grid, no seams between tiles, shores as the cells have them. If the 50 m octave shows a 100 m pattern, say so: the roughnesses are the user's to change.

Checks of `CLAUDE.md`: 2 not affected; 3 not affected (no copy changes); 4 `/code-review medium`; 5 `/simplify` if over 500 lines, which is likely; 7 and 8 as under "Documents".

## Risks

- **A tile over 1 ms.** Measure early with `lmcli detail`. First the gradient windows, then the cells' window. If still over, stop and write the times under "Execute notes"; do not drop octaves or the tie.
- **Bits differ between `make_tile` and `detail_point`** because the fast path orders arithmetic differently. Keep one function for the octave's value given its four scaled gradients, used by both.
- **The window's edge:** `vertex_water_depth` and `mesh_normal` clamp at the grid's edge, and a window's edge is not one. Give the window enough cells that only true grid edges are clamped; the test on 2 x 2 and 130 x 3 shows it.
- **Pinned snapshot values** in tests move with the two scalars: change them, and list them in the summary.
- **Time.** Order: seed; ground with its tests; tiles with theirs; `lmcli`; documents. If the session runs out, commit, write where it stopped under "Execute notes" and tell the user.

## Out of scope

- Anything drawn: shaders, renderer, the app, the patch choice and slide below level 0, the tile cache, the camera (S46a).
- Shores, channels, materials' colours, rocks, plants (S46b to S49b). No pit filling.
- Config keys, golden hashes of tiles, a model card (S50).
- Any change to the frozen noise, the fill or the stepping.

## Execute notes

Execute session 2026-12-14 (Opus). Built: the seed, `lm_detail`, its tests, `lmcli tile` and `lmcli detail`. Not done: the documents, `/code-review`, `/simplify`. Stopped at the look at the hillshades, for the finding below.

**The cell grid shows in steep ground.** "Done when" asks for no cell grid. At level -7 in the valley of `out/s46/world.lmsnap` (cells 278 338 to 282 342) straight lines follow the cell borders. At -3, and on gentle ground at -7, none were seen in the eight pictures. The cause is THE CURVED PIECES as defined above, not the code: neighbours share border means and corners, so B has no steps, but nothing makes its slope the same on both sides. Between dry cells of that world (more than 3 m above the sea, along x) the slope jumps at a border by 0.006 at the median, 0.044 at the 90th percentile, 0.13 at the 99th and 0.58 at most.

A fix to decide on, computed in one dimension and not built: per axis a quartic in place of the quadratic, which also takes the slope at each border, `(15 (z1 - z0) - (z2 - z-1)) / 12` per cell. It reads the same 5 x 5 cells and keeps the cell's mean exactly. The widening of the bound goes from 0.625 to about 0.96, and pits get no deeper in that world (99th percentile 18 m and most 86 m below the cell's height, as now, along x). The tests of the curved piece, its bound and the number of Gauss points would change with it.

Differences from the plan:

- `curved_piece` and the octave are members of a class `DetailGround` (one level over one box), which both `detail_point` and `make_tile` use, so their bits agree by construction.
- `core/view3d.hpp` gained `mesh_slopes`, which `level_vertex` now uses too, with the same arithmetic. The plan had nothing else change there.
- "No libm" does not hold for the roughness: its slope comes from `mesh_normal`, which uses `std::hypot`. The header says so.
- The surface is defined to the far borders of the last cells, but not on them; what is drawn ends at the last centres.

Measured:

- Time per tile on one thread, release, 100 m cells: 0.39 ms at levels -1 and -2, 0.48 at -3 and -4, 0.56 at -5, 0.64 at -6, 0.63 at -7.
- Worst distance of a cell's vertex mean from its height on the rough grid's nine cells, levels -1 to -7: 9.7, 2.6, 0.65, 0.16, 0.041, 0.010, 0.0026 m.
- With TIED broken on purpose the four tests of the mean fail.
- Pictures: `out/s46/look/hillshades.png` (four places at -3 and -7) and `closeup.png`.
