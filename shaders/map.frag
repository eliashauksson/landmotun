#version 460 core

// The 2D map: for each pixel, find the map cell under it, hillshade that cell
// and colour it by height. This repeats on the GPU what the CPU preview does in
// src/sim/hillshade.cpp and src/io/preview.cpp (colour_pixels); with one pixel
// per cell the two agree to rounding. `landmotun --check-shading` compares them.
//
// Zoomed out beyond one cell per pixel, picking one cell per pixel would
// shimmer while panning. The shader then reads u_colour instead: this shader's
// own one-pixel-per-cell output, with downscaled copies (made by MapRenderer
// while a map is sent, and again when a layer is switched). --check-shading
// compares that path only between two ways of sending a map, not with the CPU.
// If the GPU cannot make those copies, this path is not used.
//
// What is drawn over what, the first that fits a cell:
// 1. water is shown and the cell is sea or lake: a flat colour;
// 2. rivers are shown, the cell is not sea and has at least the threshold's drainage area: THE
//    RIVER'S COLOUR (src/core/colour_scales.hpp), over natural ground a blue by the area. The
//    renderer shows none where the drainage area colours the ground;
// 3. the ground has a colour other than natural: its colour scale, hillshaded by a share only.
//    The drainage area leaves sea out;
// 4. natural: the height's colour, hillshaded.
// The CPU preview has only the last. The check's own copy of all four is flat_picture in
// apps/landmotun/shading_reference.cpp; change both together.
//
// A "uniform" is a value set by the C++ code that is the same for every pixel
// (MapRenderer::draw in src/render/map_view.cpp).

// Elevation in metres. Texel (i, j) is cell (i, j): i east, j north.
layout(binding = 0) uniform sampler2D u_elevation;
// The coloured map with mipmaps, same layout. Bound only when it is used.
layout(binding = 1) uniform sampler2D u_colour;
uniform bool u_use_colour_texture;
// Water values (src/core/view3d.hpp), same layout: -1 on sea, the depth in
// metres on a lake, 0 on dry ground. There when u_show_water, u_show_rivers or
// ground_area needs it.
layout(binding = 2) uniform sampler2D u_water;
uniform bool u_show_water;
// Drainage area in m^2, same layout. There when u_show_rivers is true.
layout(binding = 3) uniform sampler2D u_area;
uniform bool u_show_rivers;
// The drainage area in m^2, the uplift map, the sediment's thickness in metres or 1 on hard
// rock and else 0, as u_ground says, same layout. Bound only when u_ground is not 0.
layout(binding = 4) uniform sampler2D u_ground_layer;
// What colours the ground (GroundColour in src/core/colour_scales.hpp): 0 natural.
const int ground_area = 1;
const int ground_uplift = 2;
const int ground_sediment = 3;
const int ground_hardness = 4;
uniform int u_ground;
uniform float u_sediment_low;               // m: the bottom of the sediment's scale
uniform float u_inverse_log_sediment_span;  // 1 / ln(top / bottom)
uniform float u_ground_light_share;         // of the hillshade that a scale's colour takes
uniform vec3 u_river_on_dark_colour;        // over the sediment's scale below the cut
uniform vec3 u_river_on_light_colour;       // and from it on, and over the uplift
uniform vec3 u_river_on_rock_colour;        // over the rock's hardness
uniform float u_river_colour_cut;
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
// map: from the lowest level the sea reaches where water is shown (colours_from_m in
// src/detail/map_texels.hpp), since the sea is then painted over,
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

// Evenly spaced colour stops from low to high ground, as in src/core/colour_scales.hpp and
// shaders/terrain.frag. Change all three together.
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

// The scale of the area, the sediment and the hardness, as in src/core/colour_scales.hpp and
// shaders/terrain.frag. Change all three together.
const vec3 area_ramp[6] = vec3[6](
    vec3(0.267, 0.005, 0.329),
    vec3(0.254, 0.265, 0.530),
    vec3(0.164, 0.471, 0.558),
    vec3(0.135, 0.659, 0.518),
    vec3(0.478, 0.821, 0.318),
    vec3(0.993, 0.906, 0.144));

// The scale of the uplift map, from -1 to 1 times the rate, as in src/core/colour_scales.hpp
// and shaders/terrain.frag. Change all three together.
const vec3 uplift_ramp[5] = vec3[5](
    vec3(0.416, 0.318, 0.639),   // sinks: purple
    vec3(0.600, 0.545, 0.760),
    vec3(0.930, 0.920, 0.910),   // stays: light grey
    vec3(0.980, 0.720, 0.390),
    vec3(0.880, 0.510, 0.080));  // rises: orange

vec3 scale_colour(float t) {
    if (u_ground == ground_uplift) {
        float position = clamp(t, 0.0, 1.0) * 4.0;
        int below = min(int(position), 3);
        return mix(uplift_ramp[below], uplift_ramp[below + 1], position - float(below));
    }
    float position = clamp(t, 0.0, 1.0) * 5.0;
    int below = min(int(position), 4);
    return mix(area_ramp[below], area_ramp[below + 1], position - float(below));
}

// The cell's value from 0 to 1 on the scale of u_ground, which is not natural.
float scale_value(ivec2 cell) {
    float value = texelFetch(u_ground_layer, cell, 0).r;
    if (u_ground == ground_area) {
        value = log_area(value);
    } else if (u_ground == ground_uplift) {
        value = 0.5 + 0.5 * value;
    } else if (u_ground == ground_sediment) {
        value = log(max(value, u_sediment_low) / u_sediment_low) * u_inverse_log_sediment_span;
    }
    return clamp(value, 0.0, 1.0);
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
    bool read_water = u_show_water || u_show_rivers || u_ground == ground_area;
    float water = read_water ? texelFetch(u_water, cell, 0).r : 0.0;
    if (u_show_water && water != 0.0) {
        // No hillshade: a water surface is flat.
        out_colour = vec4(water < 0.0 ? sea_colour : lake_colour(water), 1.0);
        return;
    }
    bool coloured = u_ground != 0 && !(u_ground == ground_area && water < 0.0);
    float value = coloured ? scale_value(cell) : 0.0;
    if (u_show_rivers && water >= 0.0) {
        float area = texelFetch(u_area, cell, 0).r;
        if (area >= u_river_threshold) {
            vec3 colour = river_colour(area);
            if (u_ground == ground_hardness) {
                colour = u_river_on_rock_colour;
            } else if (coloured) {
                colour = u_ground != ground_uplift && value < u_river_colour_cut
                             ? u_river_on_dark_colour
                             : u_river_on_light_colour;
            }
            out_colour = vec4(colour, 1.0);
            return;
        }
    }
    if (coloured) {
        float light = 1.0 - u_ground_light_share + u_ground_light_share * hillshade(cell);
        out_colour = vec4(scale_colour(value) * light, 1.0);
        return;
    }
    float t = (elevation(cell) - u_ramp_low) * u_inverse_ramp_span;
    out_colour = vec4(ramp_colour(t) * hillshade(cell), 1.0);
}
