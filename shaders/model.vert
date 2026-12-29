#version 460 core

// A part of a 3D model (AS DRAWN, src/core/model.hpp; change both together).

layout(location = 0) in vec3 a_at;  // in the model's axes, metres
layout(location = 1) in vec3 a_normal;
layout(location = 2) in vec3 a_colour;

uniform mat4 u_view_projection;  // of positions from the eye
uniform mat3 u_axes;             // the part's, as drawn
uniform vec3 u_from_eye;         // to the part's origin, as drawn

// centroid: drawn with several samples a pixel, a triangle can cover a pixel but not its centre.
// Values at the centre would then lie outside the triangle.
centroid out vec3 v_from_eye;  // metres, as drawn
centroid out vec3 v_normal;
centroid out vec3 v_colour;

void main() {
    v_from_eye = u_from_eye + u_axes * a_at;
    v_normal = u_axes * a_normal;
    v_colour = a_colour;
    gl_Position = u_view_projection * vec4(v_from_eye, 1.0);
}
