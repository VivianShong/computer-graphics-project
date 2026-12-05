#version 330 core

out vec2 uv;

void main() {
    // One triangle that covers the whole screen: vertices 0, 1, 2 -> (-1,-1), (3,-1), (-1,3)
    vec2 corner = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0);
    uv = corner * 0.5 + 0.5;
    gl_Position = vec4(corner, 0.0, 1.0);
}
