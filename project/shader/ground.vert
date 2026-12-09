#version 330 core

layout(location = 0) in vec3 vertexPosition;

out vec3 worldPosition;

uniform mat4 MVP;
uniform vec3 tileOffset;   // where this piece of ground is in the scene

void main() {
    gl_Position = MVP * vec4(vertexPosition, 1.0);
    worldPosition = vertexPosition + tileOffset;
}
