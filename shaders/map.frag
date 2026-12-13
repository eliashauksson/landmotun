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
// Water, if shown, is a flat colour over sea and lake cells. A drainage overlay,
// if chosen, shows rivers or the log of the drainage area on cells that are not
// sea. The uplift, sediment and hardness overlays show the uplift map, the
// sediment's thickness, or which rock is hard, on every cell. Only this shader
// draws them: the CPU preview has none.
//
// A "uniform" is a value set by the C++ code that is the same for every pixel
// (MapRenderer::draw in src/render/map_view.cpp).

// Elevation in metres. Texel (i, j) is cell (i, j): i east, j north.
layout(binding = 0) uniform sampler2D u_elevation;
// The coloured map with mipmaps, same layout. Bound only when it is used.
layout(binding = 1) uniform sampler2D u_colour;
uniform bool u_use_colour_texture;
// Water values (src/core/view3d.hpp), same layout: -1 on sea, the depth in
// metres on a lake, 0 on dry ground. Bound only when u_show_water or u_overlay
// needs it.
layout(binding = 2) uniform sampler2D u_water;
uniform bool u_show_water;
// Drainage area in m^2, same layout. Bound only when u_overlay is not 0.
layout(binding = 3) uniform sampler2D u_area;
layout(binding = 4) uniform sampler2D u_uplift;  // the uplift map, 0 to 1; bound only for overlay 3
layout(binding = 5) uniform sampler2D u_sediment;  // thickness, m; bound only for overlay 4
layout(binding = 6) uniform sampler2D u_hard_rock;  // 1 on hard rock, else 0; bound only for overlay 5
// 0 none, 1 rivers, 2 log of the area, 3 uplift map, 4 sediment, 5 hardness
uniform int u_overlay;
uniform float u_sediment_low;               // m: the bottom of the sediment's scale
uniform float u_inverse_log_sediment_span;  // 1 / ln(top / bottom)
uniform float u_river_threshold;         // m^2: rivers have at least this area
uniform float u_cell_area;               // m^2
uniform float u_inverse_log_area_span;   // 1 / ln(largest area / one cell), or 0

// The screen's lower-left corner, in cells: a whole cell and the offset within it,
// in [0, 1). Their sum as one float would be too coarse for pixels far smaller
// than a cell.
uniform ivec2 u_origin_cell;
uniform vec2 u_origin_offset;
uniform float u_cells_per_pixel;
uniform float u_dx;                 // cell size, metres
// The height colours run from u_ramp_low to the highest ground on the whole
// map: from sea level where water is shown, since the sea is then painted over,
// else from the lowest ground, as in the CPU preview.
uniform float u_ramp_low;           // metres
uniform float u_inverse_ramp_span;  // 1 / (highest - u_ramp_low), or 0 if not above 0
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

// A little darker than the shallowest lake water.
const vec3 sea_colour = vec3(0.38, 0.60, 0.80);

// Where an area lies on the log scale from one cell (0) to the largest (1).
float log_area(float area) {
    return clamp(log(area / u_cell_area) * u_inverse_log_area_span, 0.0, 1.0);
}

vec3 river_colour(float area) {
    return mix(vec3(0.30, 0.62, 0.95), vec3(0.02, 0.10, 0.55), log_area(area));
}

// The colour scale of the log area overlay: stops of matplotlib's viridis, which
// gets steadily lighter, unlike the ramp used for height.
const vec3 area_ramp[6] = vec3[6](
    vec3(0.267, 0.005, 0.329),
    vec3(0.254, 0.265, 0.530),
    vec3(0.164, 0.471, 0.558),
    vec3(0.135, 0.659, 0.518),
    vec3(0.478, 0.821, 0.318),
    vec3(0.993, 0.906, 0.144));

vec3 area_colour(float t) {
    float position = t * 5.0;
    int below = min(int(position), 4);
    return mix(area_ramp[below], area_ramp[below + 1], position - float(below));
}

// A value from 0 to 1 on the overlays' colour scale, with half of the hillshade
// so that the scale stays readable.
vec3 scale_colour(float t, ivec2 cell) {
    return area_colour(t) * (0.5 + 0.5 * hillshade(cell));
}

void main() {
    // gl_FragCoord is this pixel's centre, from the lower-left corner, y up.
    vec2 within = u_origin_offset + gl_FragCoord.xy * u_cells_per_pixel;
    ivec2 cell = u_origin_cell + ivec2(floor(within));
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
        vec2 position = vec2(u_origin_cell) + within;
        out_colour = vec4(textureLod(u_colour, position / vec2(size), level).rgb, 1.0);
        return;
    }
    // The whole cell gets one colour: nothing is interpolated between cells.
    if (u_overlay == 3) {  // everywhere, sea and water included
        out_colour = vec4(scale_colour(clamp(texelFetch(u_uplift, cell, 0).r, 0.0, 1.0), cell), 1.0);
        return;
    }
    if (u_overlay == 4) {  // everywhere too
        float thickness = max(texelFetch(u_sediment, cell, 0).r, u_sediment_low);
        float t = log(thickness / u_sediment_low) * u_inverse_log_sediment_span;
        out_colour = vec4(scale_colour(clamp(t, 0.0, 1.0), cell), 1.0);
        return;
    }
    if (u_overlay == 5) {  // everywhere too: hard rock, or not
        out_colour = vec4(scale_colour(texelFetch(u_hard_rock, cell, 0).r, cell), 1.0);
        return;
    }
    float water = u_show_water || u_overlay != 0 ? texelFetch(u_water, cell, 0).r : 0.0;
    if (u_show_water && water != 0.0) {
        // No hillshade: a water surface is flat.
        out_colour = vec4(water < 0.0 ? sea_colour : lake_colour(water), 1.0);
        return;
    }
    if (u_overlay != 0 && water >= 0.0) {  // never on sea
        float area = texelFetch(u_area, cell, 0).r;
        if (u_overlay == 1) {
            if (area >= u_river_threshold) {
                out_colour = vec4(river_colour(area), 1.0);
                return;
            }
        } else {
            out_colour = vec4(scale_colour(log_area(area), cell), 1.0);
            return;
        }
    }
    float t = (elevation(cell) - u_ramp_low) * u_inverse_ramp_span;
    out_colour = vec4(ramp_colour(t) * hillshade(cell), 1.0);
}
