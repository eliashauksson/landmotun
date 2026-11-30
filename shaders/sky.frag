#version 460 core

// The sky behind the 3D terrain: the horizon colour at and below the horizon,
// turning to the zenith colour straight overhead. The haze on the terrain
// (terrain.frag) fades to the same horizon colour.

// The view ray through a pixel is forward + x * right + y * up, with x and y the
// pixel's position from -1 to 1. right and up are the camera's axes scaled to
// half the screen's width and height at distance 1 (camera_basis in
// src/core/view3d.hpp).
uniform vec3 u_forward;
uniform vec3 u_right;
uniform vec3 u_up;
uniform vec3 u_horizon_colour;
uniform vec3 u_zenith_colour;

in vec2 v_ndc;
out vec4 out_colour;

void main() {
    vec3 ray = normalize(u_forward + v_ndc.x * u_right + v_ndc.y * u_up);
    // ray.z is the sine of the ray's angle above the horizon.
    out_colour = vec4(mix(u_horizon_colour, u_zenith_colour, clamp(ray.z, 0.0, 1.0)), 1.0);
}
