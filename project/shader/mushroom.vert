#version 330 core

layout(location = 0) in vec3 vertexPosition;
layout(location = 1) in vec3 vertexNormal;
layout(location = 2) in vec4 vertexColor;
layout(location = 3) in vec2 vertexUV;
layout(location = 4) in vec4 vertexSway;   // small plants: pivot at their foot (xyz, tile space) and height (w); w = 0: fixed

out vec3 worldPosition;
out vec3 worldNormal;
out vec4 color;
out vec2 uv;

uniform mat4 MVP;
uniform vec3 tileOffset;   // where this tile copy is in the scene

// Small plants (reeds, small mushrooms) lean away from the character's recent positions and sway
// back (see reed_sway.h). A whole plant leans one way, pushed at its foot.
const int kReedTrail = 60;
uniform vec3 reedTrail[kReedTrail];   // scene x, z of a recent position, and its spring weight
const float swayReach = 24.0;         // the character pushes plants whose foot is closer than this plus half their height
const float swayLean = 0.44;          // how far a pushed plant's top moves, in plant heights
const float swayTrailReach = 600.0;   // sprinting covers 480 in the trail's two seconds, plus the reach

// How far the plant with its foot at `foot` (scene space) and this height is pushed sideways at its top
vec2 swayPush(vec3 foot, float height)
{
	vec2 push = vec2(0.0);
	if (distance(foot.xz, reedTrail[0].xy) > swayTrailReach)
		return push;   // beyond where the character has been in the last two seconds
	float reach = swayReach + 0.5 * height;
	for (int i = 0; i < kReedTrail; ++i) {
		vec2 away = foot.xz - reedTrail[i].xy;
		float distance = length(away);
		push += reedTrail[i].z * (1.0 - smoothstep(0.0, reach, distance)) * away / max(distance, 1e-3);
	}
	return push * swayLean * height;
}

void main() {
    vec3 position = vertexPosition;
    if (vertexSway.w > 0.0) {
        vec2 push = swayPush(vertexSway.xyz + tileOffset, vertexSway.w);
        float up = clamp((vertexPosition.y - vertexSway.y) / vertexSway.w, 0.0, 1.0);
        push *= up * up;   // the top moves most, the foot not at all
        position += vec3(push.x, -0.4 * length(push), push.y);   // leaning also lowers the top
    }
    // Lit in scene space: the tile's own space moved to where this copy is
    gl_Position = MVP * vec4(position, 1.0);
    worldPosition = position + tileOffset;
    worldNormal = vertexNormal;
    color = vertexColor;
    uv = vertexUV;
}
