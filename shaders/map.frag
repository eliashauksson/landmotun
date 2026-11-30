#version 460 core

// The 2D map: for each pixel, find the map cell under it, hillshade that cell
// and colour it by height. This repeats on the GPU what the CPU preview does in
// src/sim/hillshade.cpp and src/io/preview.cpp (colour_pixels); with one pixel
// per cell the two agree to rounding. `landmotun --check-shading` compares them.
//
// Zoomed out beyond one cell per pixel, picking one cell per pixel would
// shimmer while panning. The shader then reads u_colour instead: this shader's
// own one-pixel-per-cell output, with downscaled copies (made once per map by
// MapRenderer::upload). --check-shading does not cover that path. If the GPU
// cannot make those copies, this path is not used.
//
// Lakes, if shown, are a flat water colour over the cells with a lake depth
// above 0. Only this shader draws them: the CPU preview has none.
//
// A "uniform" is a value set by the C++ code that is the same for every pixel
// (MapRenderer::draw in src/render/map_view.cpp).

// Elevation in metres. Texel (i, j) is cell (i, j): i east, j north.
layout(binding = 0) uniform sampler2D u_elevation;
// The coloured map with mipmaps, same layout. Bound only when it is used.
layout(binding = 1) uniform sampler2D u_colour;
uniform bool u_use_colour_texture;
// Lake depth in metres, 0 where there is no lake (sim/depressions.hpp), same
// layout. Bound only when u_show_lakes is true.
layout(binding = 2) uniform sampler2D u_lake_depth;
uniform bool u_show_lakes;

uniform vec2 u_cell_origin;         // position of the screen's lower-left corner, in cells
uniform float u_cells_per_pixel;
uniform float u_dx;                 // cell size, metres
uniform float u_z_min;              // lowest elevation on the whole map, metres
uniform float u_inverse_z_span;     // 1 / (highest - lowest), or 0 for a flat map
uniform vec3 u_sun;                 // unit vector towards the sun: east, north, up
uniform vec3 u_background;          // colour outside the map

out vec4 out_colour;

// Elevation of cell (i, j). A neighbour outside the grid takes the value of the
// nearest cell inside it. texelFetch itself does no such thing: outside the
// texture its result is undefined, so the clamp has to be here.
float elevation(ivec2 cell) {
    ivec2 last = textureSize(u_elevation, 0) - 1;
    return texelFetch(u_elevation, clamp(cell, ivec2(0), last), 0).r;
}

// Lambert shade with Horn's 3x3 slopes (see src/sim/hillshade.hpp).
float hillshade(ivec2 c) {
    float sw = elevation(c + ivec2(-1, -1));
    float s  = elevation(c + ivec2( 0, -1));
    float se = elevation(c + ivec2( 1, -1));
    float w  = elevation(c + ivec2(-1,  0));
    float e  = elevation(c + ivec2( 1,  0));
    float nw = elevation(c + ivec2(-1,  1));
    float n  = elevation(c + ivec2( 0,  1));
    float ne = elevation(c + ivec2( 1,  1));

    float p = ((ne + 2.0 * e + se) - (nw + 2.0 * w + sw)) / (8.0 * u_dx);  // dz/dx
    float q = ((nw + 2.0 * n + ne) - (sw + 2.0 * s + se)) / (8.0 * u_dx);  // dz/dy

    float lit = dot(vec3(-p, -q, 1.0), u_sun) / sqrt(p * p + q * q + 1.0);
    return clamp(lit, 0.0, 1.0);
}

// Evenly spaced colour stops from low to high ground. The same stops and the
// same interpolation as in src/io/preview.cpp. Change both together.
const vec3 ramp[6] = vec3[6](
    vec3(0.20, 0.38, 0.24),   // dark green
    vec3(0.45, 0.60, 0.31),   // green
    vec3(0.80, 0.76, 0.47),   // sand
    vec3(0.65, 0.49, 0.31),   // brown
    vec3(0.62, 0.59, 0.57),   // grey
    vec3(0.97, 0.97, 0.97));  // near white

vec3 ramp_colour(float t) {
    float position = clamp(t, 0.0, 1.0) * 5.0;
    int below = min(int(position), 4);
    return mix(ramp[below], ramp[below + 1], position - float(below));
}

// From light to dark blue as the water gets deeper, half way at 20 m.
vec3 lake_colour(float depth) {
    return mix(vec3(0.55, 0.78, 0.93), vec3(0.07, 0.22, 0.50), depth / (depth + 20.0));
}

void main() {
    // gl_FragCoord is this pixel's centre, from the lower-left corner, y up.
    vec2 position = u_cell_origin + gl_FragCoord.xy * u_cells_per_pixel;
    ivec2 cell = ivec2(floor(position));
    ivec2 size = textureSize(u_elevation, 0);
    if (any(lessThan(cell, ivec2(0))) || any(greaterThanEqual(cell, size))) {
        out_colour = vec4(u_background, 1.0);
        return;
    }
    if (u_use_colour_texture) {
        // The mip level whose texels are about one pixel wide, given
        // explicitly: GLSL's automatic choice is undefined after the early
        // return above.
        float level = log2(u_cells_per_pixel);
        out_colour = vec4(textureLod(u_colour, position / vec2(size), level).rgb, 1.0);
        return;
    }
    // The whole cell gets one colour: nothing is interpolated between cells.
    if (u_show_lakes) {
        float depth = texelFetch(u_lake_depth, cell, 0).r;
        if (depth > 0.0) {
            // No hillshade: a lake's surface is flat.
            out_colour = vec4(lake_colour(depth), 1.0);
            return;
        }
    }
    float t = (elevation(cell) - u_z_min) * u_inverse_z_span;
    out_colour = vec4(ramp_colour(t) * hillshade(cell), 1.0);
}
