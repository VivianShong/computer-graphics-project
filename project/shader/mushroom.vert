#version 330 core

layout(location = 0) in vec3 vertexPosition;
layout(location = 1) in vec3 vertexNormal;
layout(location = 2) in vec4 vertexColor;
layout(location = 3) in vec2 vertexUV;

out vec3 worldPosition;
out vec3 worldNormal;
out vec4 color;
out vec2 uv;

uniform mat4 MVP;
uniform vec3 tileOffset;   // where this tile copy is in the scene

void main() {
    // Lit in scene space: the tile's own space moved to where this copy is
    gl_Position = MVP * vec4(vertexPosition, 1.0);
    worldPosition = vertexPosition + tileOffset;
    worldNormal = vertexNormal;
    color = vertexColor;
    uv = vertexUV;
}
