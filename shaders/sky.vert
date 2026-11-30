#version 460 core

// One triangle that covers the whole screen, made from vertex numbers alone.

out vec2 v_ndc;  // -1 to 1 across the screen, y up

void main() {
    v_ndc = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);
    gl_Position = vec4(v_ndc, 0.0, 1.0);
}
