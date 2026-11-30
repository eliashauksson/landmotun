#version 460 core

// The surface takes the 2D map's colours (already hillshaded). There is no 3D
// lighting yet.

// The coloured map with mipmaps; texel (i, j) is cell (i, j). Not bound when
// u_has_colour is false.
layout(binding = 1) uniform sampler2D u_colour;
uniform bool u_has_colour;

in vec2 v_uv;
out vec4 out_colour;

void main() {
    // texture() picks the mip level from how fast v_uv changes across the
    // screen. That needs it to be called for neighbouring pixels alike, which
    // holds here: u_has_colour is the same for all of them.
    out_colour = u_has_colour ? vec4(texture(u_colour, v_uv).rgb, 1.0)
                              : vec4(0.55, 0.55, 0.55, 1.0);
}
