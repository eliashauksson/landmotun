#version 460 core

// The terrain mesh, made from vertex numbers alone: no vertex buffer is read.
// Each instance is one triangle strip, running west to east between mesh row
// gl_InstanceID and the next one north. Its vertices alternate between the two
// rows: even gl_VertexID in the southern, odd in the northern.
//
// A vertex sits at a cell centre, every u_stride-th cell and always the last
// one (see src/core/view3d.hpp, mesh_vertex_cell). It is drawn at its cell's
// drawn level (drawn_level): sea level on sea, the water surface on a lake, else
// the ground. Each vertex also gets a water depth, which says where the
// shoreline runs (vertex_water_depth), and the slopes for the lighting follow
// mesh_normal. The four rules are in view3d too; change both together.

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
uniform int u_stride;           // cells between mesh vertices
uniform float u_sea_level;      // metres
uniform float u_exaggeration;   // drawn height / true height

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
float water_depth(ivec2 vertex, ivec2 cell, float z) {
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
            // always u_stride cells away.
            ivec2 neighbour = min(max(vertex + ivec2(dc, dr), ivec2(0)) * u_stride, size - 1);
            if (water_value(neighbour) != 0.0) {
                level = min(level, drawn_level(neighbour));
            }
        }
    }
    return level - z;
}

void main() {
    ivec2 size = textureSize(u_elevation, 0);
    ivec2 vertex = ivec2(gl_VertexID / 2, gl_InstanceID + (gl_VertexID & 1));
    ivec2 cell = min(vertex * u_stride, size - 1);
    float z = elevation(cell.x, cell.y);

    // Horn's 3x3 slopes with neighbours u_stride cells away, clamped to the
    // grid, over the real distance between them.
    ivec2 low = max(cell - u_stride, ivec2(0));     // west, south
    ivec2 high = min(cell + u_stride, size - 1);    // east, north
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
    v_slope = vec2((ne + 2.0 * e + se) - (nw + 2.0 * w + sw),
                   (nw + 2.0 * n + ne) - (sw + 2.0 * s + se)) / (4.0 * span * u_dx);
    v_elevation = z;
    v_sand = u_has_sediment
                 ? clamp(texelFetch(u_sediment, cell, 0).r / u_sand_full, 0.0, 1.0)
                 : 0.0;
    v_water_depth = water_depth(vertex, cell, z);

    // The cells are subtracted as integers, which is exact; only the small
    // offset from the anchor is then rounded to float.
    vec2 offset = vec2(cell - u_anchor_cell) * u_dx;
    v_position = vec3(offset, drawn_level(cell) * u_exaggeration);
    gl_Position = u_mvp * vec4(v_position, 1.0);
}
