#version 460 core

// The plane in flight. Its corners come placed, lit and hazed (src/core/plane_shape.hpp).

layout(location = 0) in vec3 a_from_eye;  // metres
layout(location = 1) in vec3 a_colour;

uniform mat4 u_view_projection;  // of positions from the eye

out vec3 v_colour;

void main() {
    v_colour = a_colour;
    gl_Position = u_view_projection * vec4(a_from_eye, 1.0);
}
