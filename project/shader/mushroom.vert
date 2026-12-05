#version 330 core

layout(location = 0) in vec3 vertexPosition;
layout(location = 1) in vec3 vertexNormal;
layout(location = 2) in vec4 vertexColor;

out vec3 worldPosition;
out vec3 worldNormal;
out vec4 color;

uniform mat4 MVP;

void main() {
    // Mushroom vertices are already in world space
    gl_Position = MVP * vec4(vertexPosition, 1.0);
    worldPosition = vertexPosition;
    worldNormal = vertexNormal;
    color = vertexColor;
}
