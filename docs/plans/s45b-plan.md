# S45b plan: terrain that gets finer near the camera

Planned by: Fable, 2026-12-13
Approved by user: 2026-12-13

## Goal

The 3D terrain is drawn in square patches that get finer towards the camera, down to every simulated cell, with vertices that slide from one level to the next so that no cracks, skirts or jumps exist. The frame time at 4096² is measured and meets the target. Step: `IMPLEMENTATION.md`, M4d, S45b. One execute session.

This plan was written before S45 was built. Read S45's "Execute notes" (`docs/plans/s45-plan.md`) and its `HISTORY.md` entry first. Where a name from S45 differs from what this file expects (`view_projection`, `SceneTarget`, `frame_times`, the depth scene), follow the code. If S45's frame times show that today's mesh is already slower than 33 ms in a pose, stop and tell the user before building.

## Conventions touched

All in `docs/conventions.md`, Rendering.

- **Five 3D rules exist twice.** Three change: the mesh vertices (`mesh_vertex_cell`, `terrain.vert`), the lighting normal (`mesh_normal`) and the water depth (`vertex_water_depth`) are now taken at a patch's level and blended with the next level's. The sliding rule is new, in C++ and in `terrain.vert`, and is drawn by `--check-shading`'s CPU picture. River coverage and haze do not change.
- **The 3D look and river constants are written once:** the patch size and the slide's start and end are C++ constants passed to the shader as uniforms, not second `const`s.
- **The 3D sediment tint** is taken per vertex: it blends with the slide too.
- **3D precision:** cells are subtracted from the anchor cell as integers; the slide is added in float afterwards.
- **Texture names change on every upload:** asked for at each draw, as now.
- **Graphics boundary:** the new buffers are `unsigned` names in the header.
- **What `--check-shading` covers:** a rule added to a 3D shader needs a scene that reaches it, shown by breaking it.
- **Parallel code** (`core/parallel.hpp`): not used. The patch choice runs on the UI thread, each frame.
- **Not touched:** frozen definitions, config keys, snapshot version, Python second definitions, `src/session/`.

## Approach

Decided by the user on 2026-12-13:

1. **A quadtree of patches of one size, with sliding vertices.** Dropped: skirts with jumps (two normals and two water depths where levels meet, so a visible line and popping); rings centred on the camera (special cases at the map's edge, no tile name for S46).
2. **A patch is named (level, x, y), the level counted from the cell.** Level 0 has one vertex per cell, level L > 0 every 2^L-th cell. S46 goes on to negative levels. Nothing below level 0 is built.
3. **A coarse level shows every 2^L-th cell, not an average.** A known limit against M4d's levels rule.
4. **The heights stay in the one float texture.** A patch stores nothing: the vertex shader reads the elevation, water and sediment textures by cell index, as now.
5. **The size of a quad on screen** (2, 3 or 4 pixels) is the finest whose worst pose at 4096² stays within 16.7 ms; if none does, the finest within 33.3 ms, said in the summary.

The rest of this section is the design that follows from those. It goes, shortened, into the header comment of `core/terrain_lod.hpp`.

### Patches and levels

- `P = 32` quads along a patch's side (even: see "The last cell").
- Level `L >= 0` has stride `s = 2^L`. Its vertices are the mesh of `core/view3d.hpp` at that stride: vertex index `k` along an axis of `n` cells is at cell `mesh_vertex_cell(k, n, s) = min(k * s, n - 1)`.
- Patch `(L, x, y)` has the vertices with indices `x * P .. (x + 1) * P` west to east and `y * P .. (y + 1) * P` south to north, so it starts at cell coordinate `x * P * 2^L`, counted from the first cell centre. A patch whose first index is at or past the last cell along an axis has no quads and is never drawn. One that reaches past the last cell has its outer vertices at the last cell (degenerate triangles), so the mesh always ends at the last cell, as now.
- A node of level `L` is 2 x 2 patches of level `L`, and is one patch of level `L + 1`'s area. The top level is the smallest `L` whose one node covers the grid: `2 * P * 2^L >= max(nx, ny) - 1`.

### Which level where

- The **LOD distance** of a ground point `(x, y)` is `d = sqrt((x - eye.x)² + (y - eye.y)² + h²)`, where `h` is how far the eye's height is outside the map's range of drawn heights (0 inside it). It depends on `(x, y)` only, so two patches agree on it along a shared edge, and it needs no height per patch. It is never more than the true distance to the ground there.
- The **range** of level `L` is `R(L) = rho * 2^L * dx`, with `rho = max(8 * P, viewport_height_px / (2 * tan(fovy / 2) * q))` quads and `q` the quad size in pixels (`lod_quad_pixels`). At distance `R(L)` a level-`L` quad seen face on is `q` pixels; at the near end of its ring, `2 q`.
- **Choice,** from the top node down: for each of a node's four quarters at level `L`, if `L > 0` and the quarter's least LOD distance is below `R(L - 1)`, go into it as a node of level `L - 1`; else draw it as one patch of level `L`. The top level has no outer limit.
- **Culling:** a chosen patch is left out if the box of its rectangle and the map's range of drawn heights lies wholly outside one of the five clip planes (left, right, bottom, top, near) of the frame's matrix. Culling only removes patches; it does not change levels.

### Sliding

For a vertex of a level-`L` patch with index `(kx, ky)` at cell `p`:

- `m = clamp((d - a R(L)) / ((b - a) R(L)), 0, 1)` with `d` the LOD distance at `p`, `a = 0.70`, `b = 0.95`. At the top level `m = 0`.
- Its **parent** is a vertex of level `L + 1`, per axis: index `K = last index of level L + 1` if `p` is the last cell, else `K = k / 2` (integer division), at cell `q = min(K * 2 s, n - 1)`. So an even vertex is its own parent, an odd one's parent is its lower even neighbour, and the last cell never moves. A patch that reaches past the grid has several indices at the last cell; each counts as the level's last index, for its values too.
- The vertex is drawn at cell coordinate `mix(p, q, m)`, and every value it carries is `mix(value at level L for index k, value at level L + 1 for index K, m)`: the true elevation, the drawn level, the slopes of the lighting normal (`mesh_normal` at that level's stride), the water depth (`vertex_water_depth` at that level's stride and index) and the sediment tint.
- At `m = 0` only level `L` is read, at `m = 1` only level `L + 1`. `mix(u, v, 0)` and `mix(u, v, 1)` are exactly `u` and `v`, so the branch gives the same bits.

At `m = 1` a level-`L` patch is the level-`L + 1` mesh over its area: three of every four quads have collapsed and the fourth is the coarse quad, cut along the same diagonal.

### Why there are no cracks

Write `D(L) = 2 * sqrt(2) * P * 2^L * dx` for the diagonal of a level-`L` node.

- A level-`L` patch is a quarter of a node that was gone into, so every point of it has `d < R(L) + D(L)`, and `d >= R(L - 1)` if `L > 0`.
- Where a level-`L` patch meets a level-`L + 1` patch, the shared points belong to a quarter that was not gone into, so `d >= R(L) >= b R(L)`: the finer side has `m = 1` there and is the level-`L + 1` mesh.
- On the same edge the coarser side must have `m = 0`: `d < R(L) + D(L) <= a R(L + 1)`, which holds when `rho >= 2 sqrt(2) P / (2a - 1) = 7.07 P`. Hence `rho >= 8 P` and `a = 0.70`.
- A level-`L` patch never meets level `L + 2`, whose points have `d >= 2 R(L)`, because `D(L) <= R(L)`.
- Patches of one level compute a shared vertex from the same numbers.
- The shader computes `d` in float. The margins are 5 % for `m = 1` (`b`) and about 3 % for `m = 0` (0.677 against 0.70 at `rho = 8 P`), far above float rounding.
- Both sides then give a shared vertex from the same expression of the same inputs, so its position has the same bits (`invariant gl_Position`).

## Changes

### `src/core/terrain_lod.hpp`, `terrain_lod.cpp` (new, in `lm_core`, no GL)

The header comment holds the rules above (PATCHES, RANGES, CHOICE, SLIDING, NO CRACKS) and says that `shaders/terrain.vert` repeats SLIDING. Signatures may be adjusted while building; what each is for must stay.

```cpp
inline constexpr int patch_quads = 32;
static_assert(patch_quads % 2 == 0, "a patch's edges lie on the next level's vertices");
inline constexpr double lod_quad_pixels = 2.0;   // set from the frame times, see "Done when"
inline constexpr double lod_min_range_quads = 8.0 * patch_quads;
inline constexpr double slide_start = 0.70;
inline constexpr double slide_end = 0.95;

struct PatchId { int level = 0; int x = 0; int y = 0; bool operator==(const PatchId&) const = default; };

int top_level(int nx, int ny);

// What the levels depend on in one frame.
struct LodView {
    WorldPoint eye;          // the eye's ground position
    double height_m = 0.0;   // h: the eye's height outside the range of drawn heights
    double range0_m = 0.0;   // R(0) = rho * dx
    int top_level = 0;
};
LodView lod_view(const OrbitCamera& camera, const MapExtent& map, HeightRange drawn_heights,
                 ViewportPx viewport);

double lod_distance(const LodView& view, WorldPoint at);
// The finest level any ground can have in this frame: that of the point under the eye.
int finest_level(const LodView& view);
double slide(const LodView& view, int level, double distance_m);   // m

// Every patch of the frame, culled or not, in a fixed order.
std::vector<PatchId> choose_patches(const LodView& view, const MapExtent& map);

// False if the patch is certainly not in the picture. view_projection takes positions
// relative to anchor, as lm::view_projection gives it.
bool patch_in_view(PatchId patch, const MapExtent& map, HeightRange drawn_heights,
                   const mat4& view_projection, vec3 anchor);

// What the vertex shader gives vertex (column, row) of a patch, both 0 .. patch_quads.
struct PatchVertex {
    vec2 cell;               // where it is drawn, in cell coordinates
    double elevation_m = 0.0;
    double level_m = 0.0;    // drawn level, true metres
    double water_depth_m = 0.0;
    double slope_x = 0.0;    // true dz/dx
    double slope_y = 0.0;
    double sand = 0.0;       // share of the sediment tint
    double slide = 0.0;      // m, for the shading check's branches
};
PatchVertex patch_vertex(const Field2D<double>& z, const Field2D<double>& water,
                         const Field2D<double>& sediment, const LodView& view, PatchId patch,
                         int column, int row);
```

`patch_vertex` calls `mesh_vertex_cell`, `mesh_vertices`, `mesh_normal`, `drawn_level` and `vertex_water_depth` of `core/view3d.hpp` for each of the two levels; it does not write them again.

### `src/core/view3d.hpp`, `view3d.cpp`

- Remove `mesh_target_vertices` and `mesh_stride`. THE MESH's comment says that the stride is a patch's level and points to `core/terrain_lod.hpp`.
- `mesh_vertices`, `mesh_vertex_cell`, `mesh_normal`, `drawn_level`, `vertex_water_depth` stay as they are.

### `shaders/terrain.vert`

- `layout(location = 0) in ivec3 a_patch;` (level, x, y), one per instance. Column and row from `gl_VertexID` (`% (u_patch_quads + 1)`, `/ (u_patch_quads + 1)`): with an index buffer `gl_VertexID` is the index.
- `u_stride` goes. New uniforms: `u_patch_quads`, `u_top_level`, `u_lod_eye` (vec2, metres from the anchor), `u_lod_height`, `u_lod_range0`, `u_slide_start`, `u_slide_end`.
- The existing per-vertex code (cell, slopes, sand, water depth, drawn level) becomes one function of (vertex index, stride), called for the patch's level and, unless `m == 0`, for the next; skipped for the patch's level when `m == 1`.
- Position: `(vec2(p - u_anchor_cell) + m * vec2(q - p)) * u_dx`, the cells subtracted as integers.
- `invariant gl_Position;`
- The comment at the top describes patches and the slide and names `patch_vertex`.

`terrain.frag` does not change.

### `src/render/terrain_view.hpp`, `terrain_view.cpp`

- The vertex array gets an index buffer for one patch (`(P + 1)²` vertices, `6 P²` indices, `GL_UNSIGNED_SHORT`, made once, cut as today: each quad along its north-west to south-east diagonal) and an instance buffer of `ivec3`, filled each frame with the patches that pass `patch_in_view` (`glNamedBufferData`, `GL_STREAM_DRAW`; `glVertexArrayAttribIFormat`, divisor 1).
- `draw`: `lod_view` from the camera, the extent, `shown_heights` and the viewport; `choose_patches`; cull; one `glDrawElementsInstanced(GL_TRIANGLES, ...)`. Set the new uniforms; the constants that never change go into `set_look`.
- `draw` returns the number of patches drawn, for `--frame-times`.
- The class comment no longer says "no vertex buffer".

### `apps/landmotun/shading_check.cpp`, `shading_scenes.cpp`, `shading_scenes.hpp`

- `Reference` builds its vertices and triangles from `lod_view`, `choose_patches` (not culled, so that a patch culled by mistake shows as stray pixels) and `patch_vertex`, with the same diagonal. `stride_` goes. Its own copy of the sand share goes: `patch_vertex` gives it.
- `Branch`: add `coarse` (a triangle of a patch above level 0) and `sliding` (a corner with 0 < m < 1). `last_band` stays: a triangle that ends on the last column.
- The five small scenes (48 x 48 cells) are level 0 without a slide in every view, so their vertices are today's. They must pass as before; say in the summary that their numbers did not change.
- "mesh with a stride" becomes "patches and sliding". Keep its 1030 x 24 strip (heights that differ on odd cells, sea on the last columns' southern part, a last index that is odd at levels 0 and 1) and its view at the eastern end. Add views from further west looking east at a low angle, far enough that the eastern end is drawn at level 1 while sliding to level 2 (at a 400 x 300 viewport `rho` is 256 cells, so that is 360 to 490 cells away). `needs`: `land`, `water`, `last_band`, `coarse`, `sliding`.
- S45's depth scene is drawn through levels 0 to 4 now. It must still pass, and still fail when the depth is broken (run break (a) of S45's plan once more).
- If `shading_check.cpp` would pass 600 lines, move `Reference` into `shading_reference.hpp` and `.cpp`.
- Shown to fail when broken, each once, with the output kept for the summary:
  1. the shader blends the normal's slopes from the patch's level only;
  2. the shader blends the water depth from the patch's level only;
  3. the shader lets the last cell slide (`K = k / 2` always);
  4. the shader slides an odd vertex to its upper neighbour;
  5. `patch_in_view` culls with a box that is too small (stray pixels).

### `apps/landmotun/controls.cpp`

- `info_section` shows "mesh %d x %d vertices (stride %d)" in 3D, from `mesh_stride`. Replace the line by one from `lod_view` and `finest_level` of the frame's camera and viewport: "ground: every cell within %.4g km" (`range0_m`) when the finest level is 0, else "ground: every %d cells at its finest" (`2^level`). No help entry exists for the old line and none is added.

### `apps/landmotun/frame_times.cpp`

- Print, per pose, the patches drawn and their triangles beside the times.

### `tests/test_terrain_lod.cpp` (new), `tests/test_view3d.cpp`, `tests/CMakeLists.txt`

See "Tests". Remove "the mesh stride keeps the longer side at 1024 vertices or fewer".

### Documents

- `docs/conventions.md`: in "Five 3D rules exist twice", the mesh vertices become the patch rule (`patch_vertex` and `terrain.vert`; levels, choice and the no-crack condition in `core/terrain_lod.hpp`); a line on the patch name and that S46 continues it below level 0; What `--check-shading` covers.
- `README.md`: Features (every cell up close), limits (coarse levels sample cells; the measured frame times), pictures in `docs/images/` if the far ground looks different; ask the user.
- `STATUS.md`, Known limits: reword the 3D drawing limits (no more fixed stride; a coarse level shows every 2^L-th cell, not an average, against M4d's levels rule; the LOD distance treats the ground as lying within the map's height range, so a peak close under the eye can be one level coarser than its true distance would give); the frame times at 1024² and 4096² for q = 2, 3 and 4, and the q chosen.

## Numerics

- No simulation code changes: the ledger, the snapshot and both Python checks are not affected.
- Level 0 without a slide gives exactly the vertices, normals, water depths and tints of today's mesh at stride 1. A `ctest` case holds it, and the five small shading scenes show it on the GPU.
- At `m = 0` and `m = 1` the blend is exact. The tests compare shared vertices bit for bit, in double.
- The no-crack condition is `lod_min_range_quads >= 2 sqrt(2) patch_quads / (2 slide_start - 1)` and `slide_end < 1`: a `static_assert` beside the constants.
- Units: ranges and LOD distances in true metres along the ground, `h` in drawn metres (with the exaggeration), as the heights given to the camera functions are. Both copies use the same.
- Cost per vertex: up to two levels of 9 elevation, up to 10 water and 1 sediment reads, about twice today's while sliding. The index buffer runs the shader once per vertex of a patch, where today's strips run it twice.

## Tests

`tests/test_terrain_lod.cpp`. Grids for the property cases: 2 x 2, 33 x 33, 64 x 64, 65 x 70, 130 x 3, 1030 x 24, 1000 x 1000. Cameras: eyes inside and outside the map, on the ground and far above the height range, with viewport heights from 75 to 2000 pixels.

- "the top level's one node covers the grid" (64 -> 0, 66 -> 1, 4096 -> 6, 16384 -> 8, a 4096 x 3 strip).
- "the range grows with the viewport and never falls below eight patches".
- "the finest level is 0 near the ground and rises with the eye's height above the map".
- "the chosen patches cover every cell quad once": a count per quad `[i, i + 1] x [j, j + 1]`.
- "neighbouring patches differ by at most one level".
- "patches that share an edge give the same vertices there": for every pair of patches that touch, the vertices on the shared edge, after sliding, are the same set on both sides, with every field of `PatchVertex` but `slide` equal bit for bit; and no vertex of one side lies inside a segment of the other. This is the no-crack test. It must fail when `slide_start` is set to 0.5 or `lod_min_range_quads` to `2 * patch_quads` (try once, say so in the summary).
- "level 0 without a slide is the mesh at stride 1": `patch_vertex` against `mesh_vertex_cell`, `mesh_normal`, `drawn_level` and `vertex_water_depth` on a small world with sea and a lake.
- "a fully slid patch is the next level's mesh": at `m = 1` every vertex equals the level above's vertex at its parent's index.
- "the last cell never slides, and no vertex leaves its patch".
- "the slide runs from 0 at 70 % of the range to 1 at 95 %, and the top level never slides".
- "a culled patch has every vertex outside one clip plane": random cameras; require that some patches are culled and some are not.
- "the patch count at 4096 x 4096 stays bounded": the fitted camera, and the closest distance at 5 degrees from the map's centre and from near a corner along the diagonal, at 1920 x 1200 (the poses of `--frame-times`, written again here: the app's are not in a library); the counts found go in as limits with a margin of a quarter.

No existing test changes but the one removed. `tests/test_shader_copies.cpp` is not affected (no new table in a shader).

Needs a GPU, run by hand: `--check-shading` with the five breaks; `--smoke`; `--frame-times`.

## Done when

```
echo '{}' | .claude/hooks/test-on-stop.sh; tail -5 build/debug/claude-stop-hook.log
    -> 100% tests passed, 0 tests failed
cmake --build --preset release
build/debug/bin/landmotun --check-shading && build/release/bin/landmotun --check-shading
    -> every scene OK; "patches and sliding" reaches coarse and sliding; exit 0
build/debug/bin/landmotun --smoke && build/release/bin/landmotun --smoke
    -> every check passes
build/release/bin/landmotun --config out/s45/1024.toml --frame-times
build/release/bin/landmotun --config out/s45/4096.toml --frame-times
    -> for lod_quad_pixels = 2, 3 and 4 (a rebuild each): median and slowest frame per pose
```

(`out/s45/*.toml` are made by the `sed` lines of S45's plan if they are gone.)

Then set `lod_quad_pixels` by the rule of "Approach" 5, from the slowest pose's median at 4096², rebuild and run everything above once more. If no value up to 4 stays within 33.3 ms, stop: write the table under "Execute notes" and tell the user.

The user looks, in the release app at 4096²: zoomed in at a low angle, every cell is there and nothing cracks, flickers or pops as the camera pans, orbits and zooms; shores and river lines do not jump where levels meet; the fitted view looks no coarser than before, or the user accepts how it looks; a run plays as before.

Checks of `CLAUDE.md`: 2 not affected; 3: the mesh vertices, the normal, the water depth and the sediment tint are changed in both copies, say so; 4: `/code-review medium`; 5: `/simplify` if `git diff main --shortstat` is over 500 lines, which is likely; tsan not needed.

## Risks

- **Cracks that the `ctest` case does not see,** because the shader's copy differs from `patch_vertex`. `--check-shading` compares the two on the strip scene; the five breaks show that it would notice. If a crack shows in the app but both pass, find the camera, add it to the `ctest` cases or the scene, then fix.
- **The frame time.** The vertex shader does about twice the texture reads while sliding. If q = 4 misses 33.3 ms: stop, as above. Do not shrink the patch, drop the blend or add a cache without a plan.
- **Sub-pixel triangles in the strip scene** leave many pixels out (edges). If a view compares too few pixels to mean anything, move it closer or enlarge its viewport, keeping `coarse` and `sliding` reached.
- **Float rounding of `m` at exactly 0 or 1.** The margins are percent, the rounding 1e-7; if a crack appears only at a level boundary, check that the shader's `d` uses the same eye and `h` as `lod_view`.
- **`shading_check.cpp` over 600 lines:** split as said under "Changes".
- **Time.** Order of work: `terrain_lod` with its tests; the shader and renderer; the shading check and its breaks; the frame times and q; documents. If the session runs out before the frame times, commit, write where it stopped under "Execute notes" and tell the user; do not skip the breaks to get there.

## Out of scope

- Anything below level 0, tile caches, per-patch textures or buffers of heights, threads: S46.
- Averages or mipmaps of the elevation; anti-aliasing.
- A height range per patch, occlusion culling, a LOD distance that follows the ground.
- Changes to `terrain.frag`, the river coverage, the haze, the water's look or the 2D map.
- The camera's limits, ground collision, the depth range (S45 and S46).
- Uploads and what a run's pictures cost.
- Config keys or panel controls for any LOD constant.

## Execute notes

Opus, 2026-12-13. Nothing in the plan proved wrong; small differences:

- The panel's line says "every cell within" 0.70 R(0) (`slide_start`), not R(0): beyond that, cells are already sliding together.
- `patch_vertex`'s grids in the tests also include 9000 x 5, so that six levels occur; 1030 x 24 reaches five.
- The strip scene also got sediment that differs from cell to cell, so that the tint's slide is compared (its pixels: `part sand`). Its two far views are 400 x 400 pixels, from 400 and 440 m.
- `controls.cpp` had the drawn heights written twice; the panel's line would have been the third, so they are one helper now (`drawn_heights`).
- `shading_check.cpp` stayed under 600 lines (576), so `Reference` was not moved.

The no-crack test fails with `slide_start` 0.5 (17 of 64 cases) and with `lod_min_range_quads` 2 P (6 cases). The shading breaks, all on "patches and sliding": (1) slopes 7967 pixels over the limit, (2) water depth 14 (largest 76 bytes), (3) last cell slides 85 and 93 stray, (4) upper neighbour 8533, (5) cull box a quarter too narrow 71 stray. Also the tint (6077), the drawn level (7215), the elevation (5641) and the parent's values at the own stride (9619). S45's break (a), no `glClipControl`: 901 over on the depth scene.

Frame times: the first run, one quad size after another, gave the same 4 patches 4.3 to 6.6 ms, so the GPU's clock had moved between builds. Measured again with the builds interleaved, S45's mesh among them; the table is in `STATUS.md`, Known limits. By the rule of "Approach" 5, `lod_quad_pixels` = 2 (worst pose 7.2 ms at 4096²). q = 1, which the plan did not offer, would meet 16.7 ms too (worst 13.2 ms).

`/simplify` found that the five cameras all look north, the good direction: patches were drawn from the south-west on, so a camera looking back over the map drew far ground first and shaded what was then hidden. Measured with three more low cameras (a try, not kept): 12.9 ms looking south-west. `choose_patches` now visits the quarters nearest to the eye first, which gives 5.9 to 7.2 ms in every direction at q = 2, and 11.4 to 13.3 at q = 1. A test holds that the first patch is the nearest.

`/code-review` found that the panel could say "every cell within ..." with the eye far above or outside the map. `finest_level` now takes the map too, and is the finest level that some ground has without sliding.

With q = 2 the fitted view at 4096² shows every 16th cell, where the old mesh showed every 4th. Side by side the smallest coast details are softer; otherwise the two look alike.
