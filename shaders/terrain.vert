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
// lod_distance).
//
// On either level a vertex is drawn at its cell's drawn level (drawn_level): sea
// level on sea, the water surface on a lake, else the ground. It also gets a water
// depth, which says where the shoreline runs (vertex_water_depth), and the slopes
// for the lighting follow mesh_normal. Those rules are in view3d too. Change both
// copies together.

layout(location = 0) in ivec3 a_patch;  // level, x, y (PatchId)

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

// Positions relative to the anchor to clip coordinates. The anchor is the
// centre of cell u_anchor_cell at height 0.
uniform mat4 u_mvp;
uniform ivec2 u_anchor_cell;
uniform float u_dx;             // cell size, metres
uniform float u_sea_level;      // metres
uniform float u_exaggeration;   // drawn height / true height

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
out float v_elevation;  // true elevation of the ground, metres
out float v_water_depth;  // water where above 0, metres (vertex_water_depth)
out vec2 v_slope;       // true (dz/dx, dz/dy)
out float v_sand;       // share of the sediment tint, 0 to 1
out vec3 v_position;    // as drawn, relative to the anchor, for the haze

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
    return v;
}

// How far a vertex of this level has slid to its parent, 0 to 1. offset is its
// place, metres from the anchor.
float slide(int level, vec2 offset) {
    if (level >= u_top_level) {
        return 0.0;
    }
    float distance_m = length(vec3(offset - u_lod_eye, u_lod_height));
    float of_range = distance_m / (u_lod_range0 * float(1 << level));
    return clamp((of_range - u_slide_start) / (u_slide_end - u_slide_start), 0.0, 1.0);
}

void main() {
    ivec2 size = textureSize(u_elevation, 0);
    int stride = 1 << a_patch.x;
    ivec2 last = (size - 2 + stride) / stride;  // the mesh's last vertex on each axis
    int side = u_patch_quads + 1;
    // Past the grid's end, all vertices are the last one.
    ivec2 vertex =
        min(a_patch.yz * u_patch_quads + ivec2(gl_VertexID % side, gl_VertexID / side), last);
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
        Carried next = carried_by(parent, parent_cell, 2 * stride);
        v.elevation = mix(v.elevation, next.elevation, m);
        v.level = mix(v.level, next.level, m);
        v.water_depth = mix(v.water_depth, next.water_depth, m);
        v.slope = mix(v.slope, next.slope, m);
        v.sand = mix(v.sand, next.sand, m);
    }
    v_elevation = v.elevation;
    v_water_depth = v.water_depth;
    v_slope = v.slope;
    v_sand = v.sand;
    v_position = vec3(offset * u_dx, v.level * u_exaggeration);
    gl_Position = u_mvp * vec4(v_position, 1.0);
}
