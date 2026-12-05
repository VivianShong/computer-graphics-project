#version 330 core

// Input
layout(location = 0) in vec3 vertexPosition;
layout(location = 1) in vec3 vertexColor;
layout(location = 2) in vec2 vertexUV;

// Output data, to be interpolated for each fragment
out vec3 color;
out vec2 uv;

// Matrix for vertex transformation
uniform mat4 MVP;

// Lowers the sky so its painted skyline meets the ground's horizon
const vec3 skylineShift = vec3(0.0, 0.5, 0.0);

void main() {
    // Transform vertex
    gl_Position =  MVP * vec4(vertexPosition - skylineShift, 1);
    
    // Pass vertex color to the fragment shader
    color = vertexColor;

    uv = vertexUV;
}
