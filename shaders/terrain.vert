#version 460 core

// The terrain mesh, made from vertex numbers alone: no vertex buffer is read.
// Each instance is one triangle strip, running west to east between mesh row
// gl_InstanceID and the next one north. Its vertices alternate between the two
// rows: even gl_VertexID in the southern, odd in the northern.
//
// A vertex sits at a cell centre, every u_stride-th cell and always the last
// one (see src/core/view3d.hpp, mesh_vertex_cell). Ground below sea level is
// lifted to sea level (shown_height), and the slopes for the lighting follow
// mesh_normal. The three rules are in view3d too; change both together.

// Elevation in metres. Texel (i, j) is cell (i, j): i east, j north.
layout(binding = 0) uniform sampler2D u_elevation;

// Positions relative to the anchor to clip coordinates. The anchor is the
// centre of cell u_anchor_cell at height 0.
uniform mat4 u_mvp;
uniform ivec2 u_anchor_cell;
uniform float u_dx;             // cell size, metres
uniform int u_stride;           // cells between mesh vertices
uniform float u_sea_level;      // metres
uniform float u_exaggeration;   // drawn height / true height

out float v_elevation;  // true elevation, metres, also below sea level
out vec2 v_slope;       // true (dz/dx, dz/dy)
out vec3 v_position;    // as drawn, relative to the anchor, for the haze

// texelFetch outside the texture is undefined, so callers clamp the cell.
float elevation(int i, int j) {
    return texelFetch(u_elevation, ivec2(i, j), 0).r;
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

    // The cells are subtracted as integers, which is exact; only the small
    // offset from the anchor is then rounded to float.
    vec2 offset = vec2(cell - u_anchor_cell) * u_dx;
    v_position = vec3(offset, max(z, u_sea_level) * u_exaggeration);
    gl_Position = u_mvp * vec4(v_position, 1.0);
}
