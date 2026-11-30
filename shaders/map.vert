#version 460 core

// A vertex shader normally places the corners of triangles read from a vertex
// buffer. Here there is no buffer: the three corners come from the vertex
// number alone, gl_VertexID = 0, 1, 2.
//
// In clip coordinates the screen is the square from (-1, -1) to (1, 1). The
// corners (-1, -1), (3, -1) and (-1, 3) make one triangle that covers it all;
// the parts outside are cut off. So the fragment shader runs once for every
// pixel on screen.

void main() {
    vec2 corner = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);  // (0,0) (2,0) (0,2)
    gl_Position = vec4(2.0 * corner - 1.0, 0.0, 1.0);
}
