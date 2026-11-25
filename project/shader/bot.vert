#version 330 core

// Input
layout(location = 0) in vec3 vertexPosition;
layout(location = 1) in vec3 vertexNormal;
layout(location = 2) in vec2 vertexUV;

// Output data, to be interpolated for each fragment
out vec3 worldPosition;
out vec3 worldNormal;

uniform mat4 MVP;
uniform mat4 modelMatrix;

void main() {
    // Transform vertex
    gl_Position = MVP * vec4(vertexPosition, 1.0);

    // World-space geometry
    worldPosition = vec3(modelMatrix * vec4(vertexPosition, 1.0));
    worldNormal = normalize(mat3(modelMatrix) * vertexNormal);
}
