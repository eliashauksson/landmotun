#version 460 core

// A part of a 3D model: lit and hazed as the ground is (THE LIGHT, src/core/model.hpp; change
// both together).

#include "haze.glsl"

centroid in vec3 v_from_eye;
centroid in vec3 v_normal;
centroid in vec3 v_colour;
out vec4 out_colour;

uniform vec3 u_sun;               // unit vector towards the sun: east, north, up
uniform float u_ambient;          // light on a surface facing away from the sun
uniform float u_eye_over_sea;     // metres, as drawn

void main() {
    float facing = max(dot(normalize(v_normal), u_sun), 0.0);
    vec3 lit = v_colour * (u_ambient + (1.0 - u_ambient) * facing);
    float haze = haze_amount(length(v_from_eye), u_eye_over_sea, u_eye_over_sea + v_from_eye.z);
    out_colour = vec4(mix(lit, u_haze_colour, haze), 1.0);
}
