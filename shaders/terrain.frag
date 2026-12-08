#version 460 core

// Colours and lights the surface. Where the water depth, interpolated between
// the vertices, is above 0, the fragment is water, sea or lake: one colour, lit
// as flat ground. The shoreline therefore follows the elevation, not whole
// triangles (vertex_water_depth in src/core/view3d.hpp). (A triangle that
// crosses a shore has its wet vertices at the water's level and the others on
// the ground, so the water on it slopes up towards the land.)
//
// Rivers, if shown, are drawn over the land only, in the water's colour and lit
// like it, so they do not change the shorelines. They are segments from cells
// with at least the threshold's drainage area to their receivers: one cell wide,
// at least 1.5 pixels up to 1.2 cells per pixel, narrowing on screen beyond that. Which
// cells have a segment, and how much of a pixel it covers, is RIVERS in
// src/core/view3d.hpp (river_link_byte and river_coverage); change both
// together. The 2D view (shaders/map.frag) colours whole cells instead.
//
// Land is coloured by true elevation, from sea level to the map's highest
// point, with steep ground turning to bare rock and ground under sediment to
// sand (SEDIMENT TINT in src/core/view3d.hpp). The light is the 2D
// hillshade's sun, as Lambert plus ambient; there are no cast shadows.
//
// Distant ground fades into the sky's horizon colour. The rule is haze_amount in
// src/core/view3d.hpp; change both together.

// Drainage area in m^2. Texel (i, j) is cell (i, j): i east, j north. This and
// u_flow are bound only when u_show_rivers is true.
layout(binding = 2) uniform sampler2D u_area;
// Each cell's link byte, same layout.
layout(binding = 3) uniform usampler2D u_flow;
uniform bool u_show_rivers;
uniform float u_river_threshold;      // m^2: rivers have at least this area
uniform ivec2 u_anchor_cell;          // the cell that positions are relative to
uniform float u_dx;                   // cell size, metres

uniform vec3 u_sun;                   // unit vector towards the sun: east, north, up
uniform float u_sea_level;            // metres
uniform float u_exaggeration;         // drawn height / true height
uniform float u_inverse_land_height;  // 1 / (highest - sea level), or 0 if no land
uniform vec3 u_eye;                   // as drawn, relative to the anchor
uniform float u_haze_distance;        // metres, along level ground at sea level
uniform float u_haze_scale_height;    // metres over which the air thins by 1/e
uniform vec3 u_haze_colour;           // the sky's horizon colour

in float v_elevation;  // true elevation of the ground, metres
in float v_water_depth;  // water where above 0, metres
in vec2 v_slope;       // true (dz/dx, dz/dy)
in vec3 v_position;    // as drawn, relative to the anchor
in float v_sand;       // share of the sediment tint, 0 to 1
out vec4 out_colour;

// The look (LOOK in src/core/view3d.hpp).
uniform float u_ambient;          // light on ground facing away from the sun
uniform vec3 u_water_colour;      // sea, lakes and rivers
uniform float u_rock_starts_cos;  // bare rock fades in between these slope
uniform float u_all_rock_cos;     // angles, given as their cosines
uniform vec3 u_sand_colour;       // ground under sediment

// The rivers' constants (RIVERS in src/core/view3d.hpp).
uniform uint u_river_source_bit;
uniform uint u_river_direction_mask;
uniform float u_river_half_width_cells;
uniform float u_river_min_half_width_px;
uniform float u_river_max_cells_per_pixel;

// The 2D map's colour stops (src/io/preview.cpp and shaders/map.frag), here
// from sea level to the map's highest point. Change all three together.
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

// The rivers' direction codes, as in src/core/view3d.cpp.
const ivec2 river_offsets[9] = ivec2[9](
    ivec2(0, 0), ivec2(0, 1), ivec2(1, 1), ivec2(1, 0), ivec2(1, -1),
    ivec2(0, -1), ivec2(-1, -1), ivec2(-1, 0), ivec2(-1, 1));

// How much of a pixel one segment covers. from_start is the pixel's centre
// relative to the segment's start and along runs from start to end, in cells;
// across and up are how the position changes from one pixel to the next.
float segment_coverage(vec2 from_start, vec2 along, vec2 across, vec2 up) {
    float t = clamp(dot(from_start, along) / dot(along, along), 0.0, 1.0);
    vec2 away = from_start - t * along;
    float d = length(away);
    vec2 u = d > 1e-6 ? away / d : normalize(vec2(-along.y, along.x));
    // Cells per pixel along u.
    float k = max(length(vec2(dot(across, u), dot(up, u))), 1e-6);
    float capped = min(k, u_river_max_cells_per_pixel);
    float half_width = max(u_river_half_width_cells, u_river_min_half_width_px * capped);
    return clamp((half_width - d) / capped + 0.5, 0.0, 1.0);
}

// How much of this pixel the rivers cover. `at` is the pixel's centre in cells
// from the anchor cell's centre.
float river_coverage(vec2 at, vec2 across, vec2 up) {
    // How far any segment can reach in this pixel: k above is never more than
    // the length of (across, up).
    float most = min(sqrt(dot(across, across) + dot(up, up)), u_river_max_cells_per_pixel);
    float reach = max(u_river_half_width_cells, u_river_min_half_width_px * most) + 0.5 * most;
    // A segment goes at most a cell from its start along each axis. Cell centres
    // are whole numbers.
    ivec2 first = max(u_anchor_cell + ivec2(ceil(at - 1.0 - reach)), ivec2(0));
    ivec2 last = min(u_anchor_cell + ivec2(floor(at + 1.0 + reach)),
                     textureSize(u_flow, 0) - 1);
    float covered = 0.0;
    for (int j = first.y; j <= last.y; ++j) {
        for (int i = first.x; i <= last.x; ++i) {
            ivec2 cell = ivec2(i, j);
            uint link = texelFetch(u_flow, cell, 0).r;
            if ((link & u_river_source_bit) == 0u ||
                !(texelFetch(u_area, cell, 0).r >= u_river_threshold)) {
                continue;
            }
            vec2 along = vec2(river_offsets[link & u_river_direction_mask]);
            covered = max(covered, segment_coverage(at - vec2(cell - u_anchor_cell), along,
                                                    across, up));
        }
    }
    return covered;
}

// The share of the sun's light on a surface with this unit normal.
float lit(vec3 normal) {
    return u_ambient + (1.0 - u_ambient) * max(dot(normal, u_sun), 0.0);
}

// The share of the colour replaced by haze, between the eye and this fragment.
float haze_amount() {
    float low = min(u_eye.z, v_position.z);
    float x = abs(u_eye.z - v_position.z) / u_haze_scale_height;
    // (1 - exp(-x)) / x loses its precision in float near 0.
    float mean = x > 1e-3 ? (1.0 - exp(-x)) / x : 1.0 - 0.5 * x;
    float depth = distance(u_eye, v_position) / u_haze_distance *
                  exp(-low / u_haze_scale_height) * mean;
    return 1.0 - exp(-depth);
}

void main() {
    // Taken here: derivatives are undefined inside a branch that neighbouring
    // pixels may not share. x and y are true metres, whatever the exaggeration.
    vec2 at = v_position.xy / u_dx;
    vec2 across = dFdx(at);
    vec2 up = dFdy(at);

    const vec3 flat_normal = vec3(0.0, 0.0, 1.0);
    vec3 albedo = u_water_colour;
    vec3 normal = flat_normal;
    float river = 0.0;
    if (!(v_water_depth > 0.0)) {
        // How steep the ground really is, whatever the exaggeration.
        float cos_slope = inversesqrt(dot(v_slope, v_slope) + 1.0);
        float bare = 1.0 - smoothstep(u_all_rock_cos, u_rock_starts_cos, cos_slope);
        float t = (v_elevation - u_sea_level) * u_inverse_land_height;
        albedo = mix(mix(ramp_colour(t), ramp[4], bare), u_sand_colour, v_sand);
        // The light follows the surface as drawn.
        normal = normalize(vec3(-u_exaggeration * v_slope, 1.0));
        if (u_show_rivers) {
            river = river_coverage(at, across, up);
        }
    }
    vec3 colour = mix(albedo * lit(normal), u_water_colour * lit(flat_normal), river);
    out_colour = vec4(mix(colour, u_haze_colour, haze_amount()), 1.0);
}
