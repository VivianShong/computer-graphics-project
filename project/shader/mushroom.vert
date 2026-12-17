#version 330 core

layout(location = 0) in vec3 vertexPosition;
layout(location = 1) in vec3 vertexNormal;
layout(location = 2) in vec4 vertexColor;
layout(location = 3) in vec2 vertexUV;
// Sway: pivot (xyz, tile space) and length (w). w > 0: a small plant the character pushes, pivot at
// its foot; w < 0: moved by the wind, pivot where it is fixed (moss: top, lamps: foot); w = 0: fixed
layout(location = 4) in vec4 vertexSway;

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

// Wind: moss hanging from the trees swings like a pendulum, the tall lamps rock slightly; neighbours
// move out of step, and gusts come and go
uniform float time;
const vec2 windDirection = vec2(0.93, 0.37);
const float mossWind = 0.12;   // how far a strand's end moves, in strand lengths
const float lampWind = 0.02;   // how far a lamp's cap moves, in lamp heights (its lights stay put)

vec2 windPush(vec3 pivot, float span, float amount)
{
	float phase = dot(pivot.xz, vec2(0.031, 0.017));
	float gust = 0.6 + 0.4 * sin(0.37 * time + 0.002 * pivot.x);
	float swing = sin(1.7 * time + phase) + 0.35 * sin(3.1 * time + 2.3 * phase);
	float across = 0.3 * sin(2.3 * time + 1.7 * phase);
	return (windDirection * swing + vec2(-windDirection.y, windDirection.x) * across) * gust * span * amount;
}

void main() {
    vec3 position = vertexPosition;
    if (vertexSway.w > 0.0) {
        vec2 push = swayPush(vertexSway.xyz + tileOffset, vertexSway.w);
        float up = clamp((vertexPosition.y - vertexSway.y) / vertexSway.w, 0.0, 1.0);
        push *= up * up;   // the top moves most, the foot not at all
        position += vec3(push.x, -0.4 * length(push), push.y);   // leaning also lowers the top
    } else if (vertexSway.w < 0.0) {
        float span = -vertexSway.w;
        float along = (vertexPosition.y - vertexSway.y) / span;   // < 0: hanging below its pivot (moss)
        float reach = clamp(abs(along), 0.0, 1.0);
        bool hanging = along < 0.0;
        // Tile space, so a plant keeps its phase when the scene wraps and another tile copy draws it
        vec2 wind = windPush(vertexSway.xyz, span, hanging ? mossWind : lampWind);
        position.xz += wind * (hanging ? reach : reach * reach);   // pendulum vs bending stem
    }
    // Lit in scene space: the tile's own space moved to where this copy is
    gl_Position = MVP * vec4(position, 1.0);
    worldPosition = position + tileOffset;
    worldNormal = vertexNormal;
    color = vertexColor;
    uv = vertexUV;
}
