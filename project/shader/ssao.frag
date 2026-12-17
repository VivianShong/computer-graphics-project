#version 330 core

// Screen-space ambient occlusion (as on the scene branch): darkens pixels with nearer surfaces
// around them, judged from the depth buffer alone
in vec2 uv;
out vec3 result;

uniform sampler2D sceneColor;
uniform sampler2D sceneDepth;
uniform vec3 camera;      // near, far, tan(vertical field of view / 2)
uniform bool occlusion;   // O toggles it

const float worldRadius = 6.0;     // how far around a point to look, in scene units
const float maxDistance = 850.0;   // no occlusion further from the camera than this
const int sampleCount = 5;

// Distance from the camera along its view axis
float viewDepth(vec2 p)
{
	return camera.x * camera.y / mix(camera.y, camera.x, texture(sceneDepth, p).r);
}

// Pairs of samples on opposite sides cancel out a flat surface's slope; large depth jumps (the edges
// of objects in front) count for nothing, and the sample spread follows the distance
float ambientOcclusion(float z, vec2 pixel)
{
	float radius = clamp(worldRadius / (camera.z * z * pixel.y), 2.0, 24.0);
	vec2 direction = vec2(0.38, 0.0);
	float sum = 0.0;
	for (int i = 0; i < sampleCount; ++i) {
		vec2 offset = pixel * radius * direction;
		vec2 dz = z - vec2(viewDepth(uv + offset), viewDepth(uv - offset));
		vec2 weight = 1.0 - smoothstep(vec2(5.0), vec2(23.0), abs(dz));
		sum += max(0.0, dot(clamp(dz / 4.0, -1.0, 1.0), weight) - 0.12);
		direction = mat2(0.46, 1.17, -1.17, 0.46) * direction;   // turn and lengthen the next pair
	}
	return 1.0 - min(0.45, 0.085 * sum);
}

void main()
{
	result = texture(sceneColor, uv).rgb;
	if (!occlusion) return;
	float z = viewDepth(uv);
	if (z < maxDistance) result *= ambientOcclusion(z, 1.0 / vec2(textureSize(sceneColor, 0)));
}
