#version 460 core

// The ground, drawn in square patches of one size that get finer towards the eye.
// Each instance is one patch, named by its level and its place in the grid of that
// level's patches; gl_VertexID counts its vertices row by row from its south-west
// corner. A level-L patch has the vertices of the mesh with a stride of 2^L cells
// (src/core/view3d.hpp, mesh_vertex_cell): at cell centres, every 2^L-th cell and
// always the last one. Towards the end of its level's range a vertex slides to its
// parent on the next level's mesh, with everything it carries, so that patches meet
// without cracks. Which patches are drawn and why that holds is in
// src/core/terrain_lod.hpp; this shader repeats SLIDING (patch_vertex, slide and
// lod_distance, and below level 0 FORCED, touches_coarser).
//
// A patch below level 0 has 2^-L vertices a cell, and its ground comes from a tile made
// on the CPU (src/detail/tile.hpp, TILES in src/render/terrain_view.hpp). What it
// repeats there is tile_vertex. The parents of level -1 are cells, worked out as
// level 0 works out its vertices, so that the two meet in the same bits.
//
// From level 0 up a vertex is drawn at its cell's drawn level (drawn_level): sea
// level on sea, the water surface on a lake, else the ground. It also gets a water
// depth, which says where the shoreline runs (vertex_water_depth), and the slopes
// for the lighting follow mesh_normal. Those rules are in view3d too. Change both
// copies together.

layout(location = 0) in ivec4 a_patch;  // level, x, y (PatchId) and the tile's slot
layout(location = 1) in int a_coarser;  // COARSER, a bit for each square around the patch

// Elevation in metres. Texel (i, j) is cell (i, j): i east, j north.
layout(binding = 0) uniform sampler2D u_elevation;
// Water values (src/core/view3d.hpp), same layout: -1 on sea, the depth in
// metres on a lake, 0 on dry ground. Bound only when u_has_water is true; false
// means the GPU could not hold them. All ground below sea level is then drawn as
// water at sea level, and there are no lakes (shown_height).
layout(binding = 1) uniform sampler2D u_water;
uniform bool u_has_water;
// Sediment thickness in metres, same layout. Bound only when u_has_sediment is
// true; false means there is no texture, and then nothing is tinted.
layout(binding = 4) uniform sampler2D u_sediment;
uniform bool u_has_sediment;
uniform float u_sand_full;  // metres (SEDIMENT TINT in src/core/view3d.hpp)
// Each cell's share of the gravel tint, same layout. Bound only when u_has_gravel is true;
// false means there is no texture, and then there is no gravel.
layout(binding = 8) uniform sampler2D u_gravel;
uniform bool u_has_gravel;

// The tiles, one texel a vertex: ground, drawn level, water depth and sand in A, the
// slopes on its own level and the next one's in B, and the gravel in C.
layout(binding = 5) uniform sampler2D u_tiles_a;
layout(binding = 6) uniform sampler2D u_tiles_b;
layout(binding = 7) uniform sampler2D u_tiles_c;
uniform int u_tiles_across;

// Positions relative to the anchor to clip coordinates. The anchor is the
// centre of cell u_anchor_cell at height 0.
uniform mat4 u_mvp;
uniform ivec2 u_anchor_cell;
uniform float u_dx;             // cell size, metres
uniform float u_sea_level;      // metres
uniform float u_exaggeration;   // drawn height / true height
// THE CUT (src/core/view3d.hpp): ground is drawn between these corners only, metres
// from the anchor, as v_position is.
uniform vec2 u_shown_south_west;
uniform vec2 u_shown_north_east;

// The levels (src/core/terrain_lod.hpp).
uniform int u_patch_quads;    // along a patch's side
uniform int u_top_level;
uniform vec2 u_lod_eye;       // the eye's ground position, metres from the anchor
uniform float u_lod_height;   // how far the eye is above or below the drawn heights
uniform float u_lod_range0;   // the range of level 0, metres
uniform float u_slide_start;  // shares of a level's range
uniform float u_slide_end;

// Patches that share a vertex must put it on the same pixel.
invariant gl_Position;
out float gl_ClipDistance[4];
// centroid: with several samples a pixel, a triangle can cover a pixel but not its centre. Values
// at the centre would then lie outside the triangle, far outside on ground seen edge-on.
centroid out float v_elevation;  // true elevation of the ground, metres
centroid out float v_water_depth;  // water where above 0; not a true depth (PatchVertex)
centroid out vec2 v_slope;       // true (dz/dx, dz/dy)
centroid out float v_sand;       // share of the sediment tint, 0 to 1
centroid out float v_gravel;     // share of the gravel tint, 0 to 1
out vec3 v_position;    // as drawn, relative to the anchor
centroid out vec3 v_seen;  // the same

// texelFetch outside the texture is undefined, so callers clamp the cell.
float elevation(int i, int j) {
    return texelFetch(u_elevation, ivec2(i, j), 0).r;
}

float water_value(ivec2 cell) {
    return texelFetch(u_water, cell, 0).r;
}

// The height at which a cell is drawn, before exaggeration.
float drawn_level(ivec2 cell) {
    float z = elevation(cell.x, cell.y);
    if (!u_has_water) {
        return max(z, u_sea_level);
    }
    float water = water_value(cell);
    return water < 0.0 ? u_sea_level : z + water;
}

// Water level minus ground at mesh vertex `vertex` (column, row), whose cell is
// `cell`. A dry vertex takes the lowest level of the water around it, and never
// gets a depth above 0.
float water_depth(ivec2 vertex, ivec2 cell, int stride, float z) {
    if (!u_has_water) {
        return u_sea_level - z;
    }
    if (water_value(cell) != 0.0) {
        return drawn_level(cell) - z;
    }
    ivec2 size = textureSize(u_elevation, 0);
    float level = z;
    for (int dr = -1; dr <= 1; ++dr) {
        for (int dc = -1; dc <= 1; ++dc) {
            // Neighbouring MESH vertices, which near the far edge are not
            // always a stride away.
            ivec2 neighbour = min(max(vertex + ivec2(dc, dr), ivec2(0)) * stride, size - 1);
            if (water_value(neighbour) != 0.0) {
                level = min(level, drawn_level(neighbour));
            }
        }
    }
    return level - z;
}

// What a vertex carries.
struct Carried {
    float elevation;
    float level;  // drawn level, before exaggeration
    float water_depth;
    vec2 slope;
    float sand;
    float gravel;
};

// For vertex `vertex` of the mesh with this stride, at `cell`.
Carried carried_by(ivec2 vertex, ivec2 cell, int stride) {
    ivec2 size = textureSize(u_elevation, 0);
    Carried v;
    v.elevation = elevation(cell.x, cell.y);
    v.level = drawn_level(cell);
    v.water_depth = water_depth(vertex, cell, stride, v.elevation);

    // Horn's 3x3 slopes with neighbours a stride away, clamped to the grid, over
    // the real distance between them.
    ivec2 low = max(cell - stride, ivec2(0));     // west, south
    ivec2 high = min(cell + stride, size - 1);    // east, north
    float sw = elevation(low.x, low.y);
    float s  = elevation(cell.x, low.y);
    float se = elevation(high.x, low.y);
    float w  = elevation(low.x, cell.y);
    float e  = elevation(high.x, cell.y);
    float nw = elevation(low.x, high.y);
    float n  = elevation(cell.x, high.y);
    float ne = elevation(high.x, high.y);
    // An axis with one cell has no difference, so any divisor will do.
    vec2 span = vec2(max(high - low, ivec2(1)));
    v.slope = vec2((ne + 2.0 * e + se) - (nw + 2.0 * w + sw),
                   (nw + 2.0 * n + ne) - (sw + 2.0 * s + se)) / (4.0 * span * u_dx);
    v.sand = u_has_sediment
                 ? clamp(texelFetch(u_sediment, cell, 0).r / u_sand_full, 0.0, 1.0)
                 : 0.0;
    v.gravel = u_has_gravel ? texelFetch(u_gravel, cell, 0).r : 0.0;
    return v;
}

// How far a vertex of this level has slid to its parent, 0 to 1. offset is its
// place, metres from the anchor.
float slide(int level, vec2 offset) {
    if (level >= u_top_level) {
        return 0.0;
    }
    float distance_m = length(vec3(offset - u_lod_eye, u_lod_height));
    float of_range = distance_m / ldexp(u_lod_range0, level);
    return clamp((of_range - u_slide_start) / (u_slide_end - u_slide_start), 0.0, 1.0);
}

// For the vertex at `at` (column, row) of the tile in a_patch's slot: what it carries on
// its own level, or on the next. Only the slopes differ (LEVELS, src/detail/ground.hpp).
Carried from_tile(ivec2 at, bool next_level) {
    int side = u_patch_quads + 1;
    ivec2 texel = ivec2(a_patch.w % u_tiles_across, a_patch.w / u_tiles_across) * side + at;
    vec4 a = texelFetch(u_tiles_a, texel, 0);
    vec4 b = texelFetch(u_tiles_b, texel, 0);
    float gravel = texelFetch(u_tiles_c, texel, 0).r;
    return Carried(a.x, a.y, a.z, next_level ? b.zw : b.xy, a.w, gravel);
}

Carried mixed(Carried own, Carried next, float m) {
    return Carried(mix(own.elevation, next.elevation, m), mix(own.level, next.level, m),
                   mix(own.water_depth, next.water_depth, m), mix(own.slope, next.slope, m),
                   mix(own.sand, next.sand, m), mix(own.gravel, next.gravel, m));
}

// A vertex as drawn: its place in cells from the anchor, and what it carries.
struct Drawn {
    vec2 offset;
    Carried carried;
};

// Vertex `at` of a patch of level 0 or above.
Drawn from_cells(ivec2 at) {
    ivec2 size = textureSize(u_elevation, 0);
    int stride = 1 << a_patch.x;
    ivec2 last = (size - 2 + stride) / stride;  // the mesh's last vertex on each axis
    // Past the grid's end, all vertices are the last one.
    ivec2 vertex = min(a_patch.yz * u_patch_quads + at, last);
    ivec2 cell = min(vertex * stride, size - 1);
    // The cells are subtracted as integers, which is exact; only the small
    // offset from the anchor is then rounded to float.
    vec2 offset = vec2(cell - u_anchor_cell);
    float m = slide(a_patch.x, offset * u_dx);

    // Rounded up for the last vertex: the next level's last one.
    ivec2 parent = (vertex + ivec2(equal(vertex, last))) / 2;
    ivec2 parent_cell = min(parent * 2 * stride, size - 1);
    offset += m * vec2(parent_cell - cell);

    // At m = 0 and m = 1 one level is enough.
    Carried v = m < 1.0 ? carried_by(vertex, cell, stride)
                        : carried_by(parent, parent_cell, 2 * stride);
    if (m > 0.0 && m < 1.0) {
        v = mixed(v, carried_by(parent, parent_cell, 2 * stride), m);
    }
    return Drawn(offset, v);
}

// Whether the coarser bit of the square at `beside`, each -1, 0 or 1, is set.
bool coarser_at(ivec2 beside) {
    return (a_coarser >> ((beside.y + 1) * 3 + beside.x + 1) & 1) != 0;
}

// Whether vertex `at` touches a coarser patch. It is then drawn as its parent.
bool touches_coarser(ivec2 at) {
    ivec2 side = ivec2(equal(at, ivec2(u_patch_quads))) - ivec2(equal(at, ivec2(0)));
    // (0, 0) is the patch itself, whose bit is never set.
    return coarser_at(ivec2(side.x, 0)) || coarser_at(ivec2(0, side.y)) || coarser_at(side);
}

// Vertex `at` of a patch below level 0.
Drawn from_detail(ivec2 at) {
    int fine = 1 << -a_patch.x;  // vertices a cell
    ivec2 first = a_patch.yz * u_patch_quads;
    ivec2 vertex = min(first + at, (textureSize(u_elevation, 0) - 1) * fine);
    // The last vertex is even too, so it is its own parent.
    ivec2 parent = vertex / 2;
    // In vertices, subtracted as integers as above, and divided by a power of two:
    // exact until it slides.
    vec2 offset = vec2(vertex - u_anchor_cell * fine);
    float m = touches_coarser(at) ? 1.0 : slide(a_patch.x, offset / float(fine) * u_dx);
    offset = (offset + m * vec2(2 * parent - vertex)) / float(fine);

    Carried v = from_tile(vertex - first, false);
    if (m > 0.0) {
        Carried next = a_patch.x == -1 ? carried_by(parent, parent, 1)
                                       : from_tile(2 * parent - first, true);
        v = m < 1.0 ? mixed(v, next, m) : next;
    }
    return Drawn(offset, v);
}

void main() {
    int side = u_patch_quads + 1;
    ivec2 at = ivec2(gl_VertexID % side, gl_VertexID / side);
    Drawn drawn = a_patch.x < 0 ? from_detail(at) : from_cells(at);
    Carried v = drawn.carried;
    v_elevation = v.elevation;
    v_water_depth = v.water_depth;
    v_slope = v.slope;
    v_sand = v.sand;
    v_gravel = v.gravel;
    v_position = vec3(drawn.offset * u_dx, v.level * u_exaggeration);
    v_seen = v_position;
    gl_Position = u_mvp * vec4(v_position, 1.0);
    vec2 from_south_west = v_position.xy - u_shown_south_west;
    vec2 to_north_east = u_shown_north_east - v_position.xy;
    gl_ClipDistance[0] = from_south_west.x;
    gl_ClipDistance[1] = from_south_west.y;
    gl_ClipDistance[2] = to_north_east.x;
    gl_ClipDistance[3] = to_north_east.y;
}
