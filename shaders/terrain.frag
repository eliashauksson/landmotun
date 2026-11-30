#version 460 core

// Colours and lights the surface. Where the true elevation, interpolated
// between the vertices, is below sea level, the fragment is water: one colour,
// lit as flat ground. The coastline therefore follows the elevation, not whole
// triangles. (A triangle that crosses the coast has its low vertices lifted to
// sea level, so the water on it slopes up towards the land.)
//
// Land is coloured by true elevation, from sea level to the map's highest
// point, with steep ground turning to bare rock. The light is the 2D
// hillshade's sun, as Lambert plus ambient; there are no cast shadows.
//
// Distant ground fades into the sky's horizon colour. The rule is haze_amount in
// src/core/view3d.hpp; change both together.

uniform vec3 u_sun;                   // unit vector towards the sun: east, north, up
uniform float u_sea_level;            // metres
uniform float u_exaggeration;         // drawn height / true height
uniform float u_inverse_land_height;  // 1 / (highest - sea level), or 0 if no land
uniform vec3 u_eye;                   // as drawn, relative to the anchor
uniform float u_haze_distance;        // metres, along level ground at sea level
uniform float u_haze_scale_height;    // metres over which the air thins by 1/e
uniform vec3 u_haze_colour;           // the sky's horizon colour

in float v_elevation;  // true elevation, metres
in vec2 v_slope;       // true (dz/dx, dz/dy)
in vec3 v_position;    // as drawn, relative to the anchor
out vec4 out_colour;

// The light on ground facing away from the sun, as a share of the most.
const float ambient = 0.25;

// The 2D map's colour stops (src/io/preview.cpp and shaders/map.frag), here
// from sea level to the map's highest point. Change all three together.
const vec3 ramp[6] = vec3[6](
    vec3(0.20, 0.38, 0.24),   // dark green
    vec3(0.45, 0.60, 0.31),   // green
    vec3(0.80, 0.76, 0.47),   // sand
    vec3(0.65, 0.49, 0.31),   // brown
    vec3(0.62, 0.59, 0.57),   // grey
    vec3(0.97, 0.97, 0.97));  // near white

const vec3 water = vec3(0.17, 0.36, 0.55);

// Bare rock, the ramp's grey (ramp[4]), fades in between these slope angles,
// given as their cosines.
const float cos_rock_starts = 0.8660254;  // 30 degrees
const float cos_all_rock = 0.7071068;     // 45 degrees

vec3 ramp_colour(float t) {
    float position = clamp(t, 0.0, 1.0) * 5.0;
    int below = min(int(position), 4);
    return mix(ramp[below], ramp[below + 1], position - float(below));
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
    vec3 albedo = water;
    vec3 normal = vec3(0.0, 0.0, 1.0);
    if (v_elevation >= u_sea_level) {
        // How steep the ground really is, whatever the exaggeration.
        float cos_slope = inversesqrt(dot(v_slope, v_slope) + 1.0);
        float bare = 1.0 - smoothstep(cos_all_rock, cos_rock_starts, cos_slope);
        float t = (v_elevation - u_sea_level) * u_inverse_land_height;
        albedo = mix(ramp_colour(t), ramp[4], bare);
        // The light follows the surface as drawn.
        normal = normalize(vec3(-u_exaggeration * v_slope, 1.0));
    }
    float light = ambient + (1.0 - ambient) * max(dot(normal, u_sun), 0.0);
    out_colour = vec4(mix(albedo * light, u_haze_colour, haze_amount()), 1.0);
}
