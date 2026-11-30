#version 460 core

// The terrain mesh, made from vertex numbers alone: no vertex buffer is read.
// Each instance is one triangle strip, running west to east between mesh row
// gl_InstanceID and the next one north. Its vertices alternate between the two
// rows: even gl_VertexID in the southern, odd in the northern.
//
// A vertex sits at a cell centre, every u_stride-th cell and always the last
// one (see src/core/view3d.hpp, mesh_vertex_cell).

// Elevation in metres. Texel (i, j) is cell (i, j): i east, j north.
layout(binding = 0) uniform sampler2D u_elevation;

// Positions relative to the anchor to clip coordinates. The anchor is the
// centre of cell u_anchor_cell at height 0.
uniform mat4 u_mvp;
uniform ivec2 u_anchor_cell;
uniform float u_dx;     // cell size, metres
uniform int u_stride;   // cells between mesh vertices

out vec2 v_uv;  // where to read the colour texture

void main() {
    ivec2 size = textureSize(u_elevation, 0);
    ivec2 vertex = ivec2(gl_VertexID / 2, gl_InstanceID + (gl_VertexID & 1));
    ivec2 cell = min(vertex * u_stride, size - 1);
    float z = texelFetch(u_elevation, cell, 0).r;
    // The cells are subtracted as integers, which is exact; only the small
    // offset from the anchor is then rounded to float.
    vec2 offset = vec2(cell - u_anchor_cell) * u_dx;
    gl_Position = u_mvp * vec4(offset, z, 1.0);
    v_uv = (vec2(cell) + 0.5) / vec2(size);
}
