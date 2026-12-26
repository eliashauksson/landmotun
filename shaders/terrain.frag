#version 460 core

// Colours and lights the surface. Where the water depth, interpolated between
// the vertices, is above 0, the fragment is water, sea or lake: one colour, lit
// as flat ground. The shoreline therefore follows the elevation, not whole
// triangles (vertex_water_depth in src/core/view3d.hpp). (A triangle that
// crosses a shore has its wet vertices at the water's level and the others on
// the ground, so the water on it slopes up towards the land. Below level 0 a held shore
// can have its dry vertex below the water, and the water there slopes down to the land:
// THE DRAWN SHORE in src/detail/ground.hpp.)
//
// Rivers, if shown, are drawn over the land only and lit like the water, so they do not
// change the shorelines. Each cell with at least the threshold's drainage area has a
// piece of a line through the cells' centres with its corners rounded, as wide and as dark
// as its discharge says: the width law; in the scenic look up to 10 times wider, and at
// least a line of some pixels. Which cells have a piece, where it runs and how a pixel is
// painted, is RIVERS in src/core/view3d.hpp (river_link_byte, river_piece and river_paint);
// change both together. The 2D view (shaders/map.frag) colours whole cells instead.
//
// Land is coloured by true elevation, from the lowest level that the sea reaches to the map's
// highest point, with steep ground turning to bare rock and ground under sediment to
// sand, with pale gravel over both on the valley floors (SEDIMENT TINT and GRAVEL TINT in
// src/core/view3d.hpp). The light is the 2D
// hillshade's sun, as Lambert plus ambient; there are no cast shadows.
//
// If chosen, a colour scale of the drainage area, the uplift map, the sediment or the rock's
// hardness takes the place of all these colours: THE GROUND'S COLOUR in src/core/view3d.hpp
// (ground_value, hard_share and value_change) and THE RIVER'S COLOUR in
// src/core/colour_scales.hpp; change both together.
//
// Distant ground fades into the sky's horizon colour. The rule is haze_amount in
// src/core/view3d.hpp; change both together.

// Water values (src/core/view3d.hpp), below 0 on sea; read for the drainage area only, which
// is not there without them. Texel (i, j) is cell (i, j): i east, j north.
layout(binding = 1) uniform sampler2D u_water;
// Drainage area in m^2, same layout. This and
// u_flow are bound only when u_show_rivers is true.
layout(binding = 2) uniform sampler2D u_area;
// Each cell's link byte, same layout.
layout(binding = 3) uniform usampler2D u_flow;
uniform bool u_show_rivers;
uniform float u_river_threshold;      // m^2: rivers have at least this area
uniform float u_discharge_per_area;   // m^3/s per m^2 of drainage area
uniform float u_river_widening;       // the most the width law is multiplied by
uniform float u_river_line_share;     // 1 if thin rivers are drawn as a line, else 0
// Of the map's largest drainage area: half the law's width, cells, and the line's, pixels.
uniform float u_river_largest_half_width_cells;
uniform float u_river_largest_line_px;
uniform ivec2 u_anchor_cell;          // the cell that positions are relative to
uniform float u_dx;                   // cell size, metres

uniform vec3 u_sun;                   // unit vector towards the sun: east, north, up
uniform float u_sea_level;            // metres
uniform float u_ramp_low;             // metres: where the heights' colours start
uniform float u_exaggeration;         // drawn height / true height
uniform float u_inverse_land_height;  // 1 / (highest - u_ramp_low), or 0 if not above 0
uniform vec3 u_eye;                   // as drawn, relative to the anchor
uniform float u_haze_distance;        // metres, along level ground at sea level
uniform float u_haze_scale_height;    // metres over which the air thins by 1/e
uniform vec3 u_haze_colour;           // the sky's horizon colour

in float v_elevation;  // true elevation of the ground, metres
in float v_water_depth;  // water where above 0, metres
in vec2 v_slope;       // true (dz/dx, dz/dy)
in vec3 v_position;    // as drawn, relative to the anchor
in float v_sand;       // share of the sediment tint, 0 to 1
in float v_gravel;     // share of the gravel tint, 0 to 1
out vec4 out_colour;

// The look (LOOK in src/core/view3d.hpp).
uniform float u_ambient;          // light on ground facing away from the sun
uniform vec3 u_water_colour;      // sea and lakes
uniform float u_rock_starts_cos;  // bare rock fades in between these slope
uniform float u_all_rock_cos;     // angles, given as their cosines
uniform vec3 u_sand_colour;       // ground under sediment
uniform vec3 u_gravel_colour;     // gravel on valley floors

// What colours the ground (GroundColour in src/core/colour_scales.hpp): 0 natural.
const int ground_area = 1;
const int ground_uplift = 2;
const int ground_sediment = 3;
const int ground_hardness = 4;
uniform int u_ground;
// The drainage area in m^2, the uplift map, the sediment's thickness in metres or 1 on hard
// rock and else 0, as u_ground says, same layout as u_water. Bound only when u_ground is not 0.
layout(binding = 9) uniform sampler2D u_ground_layer;
uniform float u_cell_area;                  // m^2: the bottom of the area's scale
uniform float u_inverse_log_area_span;      // 1 / ln(largest area / one cell), or 0
uniform float u_sediment_low;               // m: the bottom of the sediment's scale
uniform float u_inverse_log_sediment_span;  // 1 / ln(top / bottom)
uniform float u_ground_light_share;         // of the light's shades that a scale's colour takes
uniform vec3 u_river_on_dark_colour;        // over the sediment's scale below the cut
uniform vec3 u_river_on_light_colour;       // and from it on, and over the uplift
uniform vec3 u_river_on_rock_colour;        // over the rock's hardness
uniform float u_river_colour_cut;

// The rivers' constants (RIVERS in src/core/view3d.hpp).
uniform uint u_river_source_bit;
uniform uint u_river_direction_mask;
uniform int u_river_line_parts;             // straight parts a piece is drawn as
uniform float u_river_width_coefficient;    // metres at 1 m^3/s
uniform float u_river_width_exponent;
uniform float u_river_small_discharge;      // m^3/s
uniform float u_river_inverse_log_span;     // 1 / log(large / small discharge)
uniform float u_river_true_width_pixel;     // metres
uniform float u_river_small_line_px;        // half-widths
uniform float u_river_large_line_px;
uniform float u_river_max_cells_per_pixel;
uniform float u_river_max_half_width_cells;
uniform vec3 u_river_small_colour;
uniform vec3 u_river_large_colour;

// The 2D map's colour stops, as in src/core/colour_scales.hpp and shaders/map.frag, here
// from u_ramp_low to the map's highest point. Change all three together.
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

// The scale of the area, the sediment and the hardness, as in src/core/colour_scales.hpp and
// shaders/map.frag. Change all three together.
const vec3 area_ramp[6] = vec3[6](
    vec3(0.267, 0.005, 0.329),
    vec3(0.254, 0.265, 0.530),
    vec3(0.164, 0.471, 0.558),
    vec3(0.135, 0.659, 0.518),
    vec3(0.478, 0.821, 0.318),
    vec3(0.993, 0.906, 0.144));

// The scale of the uplift map, from -1 to 1 times the rate, as in src/core/colour_scales.hpp
// and shaders/map.frag. Change all three together.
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

// A cell's value from 0 to 1 on the chosen scale; outside the map, the nearest cell's.
float scale_value(ivec2 cell) {
    ivec2 last = textureSize(u_ground_layer, 0) - 1;
    float value = texelFetch(u_ground_layer, clamp(cell, ivec2(0), last), 0).r;
    if (u_ground == ground_area) {
        value = log(value / u_cell_area) * u_inverse_log_area_span;
    } else if (u_ground == ground_uplift) {
        value = 0.5 + 0.5 * value;
    } else if (u_ground == ground_sediment) {
        value = log(max(value, u_sediment_low) / u_sediment_low) * u_inverse_log_sediment_span;
    }
    return clamp(value, 0.0, 1.0);
}

// The rivers' direction codes, as in src/core/view3d.cpp.
const ivec2 river_offsets[9] = ivec2[9](
    ivec2(0, 0), ivec2(0, 1), ivec2(1, 1), ivec2(1, 0), ivec2(1, -1),
    ivec2(0, -1), ivec2(-1, -1), ivec2(-1, 0), ivec2(-1, 1));

// The factor of the width law, with this many cells per pixel.
float river_widening(float k) {
    return clamp(sqrt(k * u_dx / u_river_true_width_pixel), 1.0, u_river_widening);
}

// How much of a pixel one piece covers, and its size. away goes from the piece's nearest
// point to the pixel's centre and along is the direction of the part that point is on, in
// cells; across and up are how the position changes from one pixel to the next. area is
// that of the piece's cell, m^2.
vec2 piece_paint(float area, vec2 away, vec2 along, vec2 across, vec2 up) {
    float d = length(away);
    vec2 u = d > 1e-6 ? away / d : normalize(vec2(-along.y, along.x));
    // Cells per pixel along u.
    float k = max(length(vec2(dot(across, u), dot(up, u))), 1e-6);
    float capped = min(k, u_river_max_cells_per_pixel);
    float discharge = area * u_discharge_per_area;
    float size = min(log(max(discharge / u_river_small_discharge, 1.0)) *
                     u_river_inverse_log_span, 1.0);
    float by_law = 0.5 * u_river_width_coefficient * pow(discharge, u_river_width_exponent) /
                   u_dx;
    float line = u_river_line_share * capped *
                 mix(u_river_small_line_px, u_river_large_line_px, size);
    float half_width =
        max(min(river_widening(k) * by_law, u_river_max_half_width_cells), line);
    return vec2(clamp(min((half_width - d) / capped + 0.5, 2.0 * half_width / capped), 0.0,
                      1.0),
                size);
}

// How much of this pixel the rivers cover, and their shade. `at` is the pixel's centre in
// cells from the anchor cell's centre.
vec2 river_paint(vec2 at, vec2 across, vec2 up) {
    // How far any piece can reach in this pixel: k above is never more than
    // the length of (across, up), and no river is larger than the map's largest.
    float stretch = sqrt(dot(across, across) + dot(up, up));
    float most = min(stretch, u_river_max_cells_per_pixel);
    float reach = max(min(river_widening(stretch) * u_river_largest_half_width_cells,
                          u_river_max_half_width_cells),
                      u_river_line_share * u_river_largest_line_px * most) + 0.5 * most;
    // A piece stays within 1.5 cells of its cell's centre along each axis. Cell centres
    // are whole numbers.
    ivec2 first = max(u_anchor_cell + ivec2(ceil(at - 1.5 - reach)), ivec2(0));
    ivec2 last = min(u_anchor_cell + ivec2(floor(at + 1.5 + reach)),
                     textureSize(u_flow, 0) - 1);
    float covered = 0.0;
    float darkest = 0.0;  // the largest coverage * size
    for (int j = first.y; j <= last.y; ++j) {
        for (int i = first.x; i <= last.x; ++i) {
            ivec2 cell = ivec2(i, j);
            uint link = texelFetch(u_flow, cell, 0).r;
            if ((link & u_river_source_bit) == 0u) {
                continue;
            }
            float area = texelFetch(u_area, cell, 0).r;
            if (!(area >= u_river_threshold)) {
                continue;
            }
            // The piece (river_piece), relative to the anchor cell.
            ivec2 offset = river_offsets[link & u_river_direction_mask];
            uint next = texelFetch(u_flow, cell + offset, 0).r;
            vec2 bend = vec2(cell + offset - u_anchor_cell);
            vec2 from = bend - 0.5 * vec2(offset);
            vec2 to = bend;
            if ((next & u_river_source_bit) != 0u) {
                to += 0.5 * vec2(river_offsets[next & u_river_direction_mask]);
            }
            if (any(lessThan(at, min(min(from, bend), to) - reach)) ||
                any(greaterThan(at, max(max(from, bend), to) + reach))) {
                continue;
            }
            vec2 nearest = vec2(0.0);  // from the piece's nearest point to the pixel
            vec2 nearest_along = vec2(0.0);
            float least = 1e30;  // the square of its length
            vec2 start = from;
            for (int part = 1; part <= u_river_line_parts; ++part) {
                float t = float(part) / float(u_river_line_parts);
                float s = 1.0 - t;
                vec2 end = s * s * from + 2.0 * t * s * bend + t * t * to;
                vec2 along = end - start;
                vec2 from_start = at - start;
                vec2 away = from_start -
                            clamp(dot(from_start, along) / dot(along, along), 0.0, 1.0) * along;
                if (dot(away, away) < least) {
                    least = dot(away, away);
                    nearest = away;
                    nearest_along = along;
                }
                start = end;
            }
            vec2 paint = piece_paint(area, nearest, nearest_along, across, up);
            covered = max(covered, paint.x);
            darkest = max(darkest, paint.x * paint.y);
        }
    }
    return vec2(covered, covered > 0.0 ? darkest / covered : 0.0);
}

// The share of the sun's light on a surface with this unit normal.
float lit(vec3 normal) {
    return u_ambient + (1.0 - u_ambient) * max(dot(normal, u_sun), 0.0);
}

// The share of the colour replaced by haze, between the eye and this fragment. The air thins
// with the height over the drawn sea.
float haze_amount() {
    float low = min(u_eye.z, v_position.z) - u_sea_level * u_exaggeration;
    float x = abs(u_eye.z - v_position.z) / u_haze_scale_height;
    // (1 - exp(-x)) / x loses its precision in float near 0.
    float mean = x > 1e-3 ? (1.0 - exp(-x)) / x : 1.0 - 0.5 * x;
    float depth = distance(u_eye, v_position) / u_haze_distance *
                  exp(-low / u_haze_scale_height) * mean;
    return 1.0 - exp(-depth);
}

void main() {
    // Taken here: derivatives are undefined inside a branch that neighbouring
    // pixels may not share. x and y are true metres, whatever the exaggeration. Fine, the
    // pixel's own: a scenic river's width follows them, and over a wide one the difference
    // within a block of pixels would show.
    vec2 at = v_position.xy / u_dx;
    vec2 across = dFdxFine(at);
    vec2 up = dFdyFine(at);

    const vec3 flat_normal = vec3(0.0, 0.0, 1.0);
    vec3 albedo = u_water_colour;
    vec3 normal = flat_normal;
    float light_share = 1.0;
    vec2 river = vec2(0.0);
    // The ground's value on the chosen scale; for hardness, hard rock's share of the pixel.
    float ground = 0.0;
    if (!(v_water_depth > 0.0)) {
        bool coloured = u_ground != 0;
        if (u_ground == ground_area) {
            ivec2 cell = clamp(u_anchor_cell + ivec2(floor(at + 0.5)), ivec2(0),
                               textureSize(u_water, 0) - 1);
            ground = scale_value(cell);
            coloured = !(texelFetch(u_water, cell, 0).r < 0.0);
        } else if (u_ground != 0) {
            vec2 corner = floor(at);
            vec2 within = at - corner;
            ivec2 south_west = u_anchor_cell + ivec2(corner);
            float sw = scale_value(south_west);
            float se = scale_value(south_west + ivec2(1, 0));
            float nw = scale_value(south_west + ivec2(0, 1));
            float ne = scale_value(south_west + ivec2(1, 1));
            ground = mix(mix(sw, se, within.x), mix(nw, ne, within.x), within.y);
            if (u_ground == ground_hardness) {
                vec2 slope =
                    vec2(mix(se - sw, ne - nw, within.y), mix(nw - sw, ne - se, within.x));
                float change = abs(dot(slope, across)) + abs(dot(slope, up));
                ground = clamp((ground - 0.5) / max(change, 1e-6) + 0.5, 0.0, 1.0);
            }
        }
        if (coloured) {
            albedo = u_ground == ground_hardness ? mix(area_ramp[0], area_ramp[5], ground)
                                                 : scale_colour(ground);
            light_share = u_ground_light_share;
        } else {
            // How steep the ground really is, whatever the exaggeration.
            float cos_slope = inversesqrt(dot(v_slope, v_slope) + 1.0);
            float bare = 1.0 - smoothstep(u_all_rock_cos, u_rock_starts_cos, cos_slope);
            float t = (v_elevation - u_ramp_low) * u_inverse_land_height;
            albedo = mix(mix(ramp_colour(t), ramp[4], bare), u_sand_colour, v_sand);
            albedo = mix(albedo, u_gravel_colour, v_gravel);
        }
        // The light follows the surface as drawn.
        normal = normalize(vec3(-u_exaggeration * v_slope, 1.0));
        if (u_show_rivers) {
            river = river_paint(at, across, up);
        }
    }
    vec3 river_colour = mix(u_river_small_colour, u_river_large_colour, river.y);
    if (u_ground == ground_hardness) {
        river_colour = u_river_on_rock_colour;
    } else if (u_ground != 0) {  // none is drawn over the drainage area
        river_colour =
            u_ground != ground_uplift && ground < u_river_colour_cut ? u_river_on_dark_colour
                                                                     : u_river_on_light_colour;
    }
    float light = lit(normal);
    // A branch, so that no compiler rounds natural ground's light in another way.
    if (light_share < 1.0) {
        light = 1.0 - light_share + light_share * light;
    }
    vec3 colour = mix(albedo * light, river_colour * lit(flat_normal), river.x);
    out_colour = vec4(mix(colour, u_haze_colour, haze_amount()), 1.0);
}
