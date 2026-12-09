#version 330 core

in vec3 worldPosition;
in vec3 worldNormal;
in vec4 color;
in vec2 uv;           // negative = untextured (gills)

out vec3 finalColor;

uniform sampler2D textureSampler;
uniform bool depthPass;   // drawing into the shadow map

// Lights as in the path tracer: the cap light and the lamp lights near this tile, fading out by
// their ranges
uniform vec3 lightPosition;
uniform vec3 lightIntensity;
uniform float lightRange;
const int kMaxLamps = 16;
uniform int lampCount;
uniform vec3 lampPositions[kMaxLamps];
uniform vec3 lampIntensity;
uniform float lampRange;

// Shadow map of the cap light (as in Lab 3)
uniform mat4 lightMatrix;
uniform sampler2D shadowMap;

const vec3 ambientLight = vec3(0.1, 0.1, 0.1);
const float pi = 3.1415926;

// Lambertian light from a point light (brdf = colour / pi; the caller multiplies by the colour)
vec3 pointLight(vec3 p, vec3 N, vec3 position, vec3 intensity, float range)
{
	vec3 toLight = position - p;
	float distanceSquared = dot(toLight, toLight);
	float fade = max(1.0 - distanceSquared * distanceSquared / pow(range, 4.0), 0.0);
	return intensity / pi * max(dot(N, normalize(toLight)), 0.0) / distanceSquared * fade * fade;
}

// 0 where something between p and the cap light hides it (as the path tracer's shadow ray)
float capShadow(vec3 p)
{
	vec4 lightClip = lightMatrix * vec4(p, 1.0);
	vec3 projected = lightClip.xyz / lightClip.w * 0.5 + 0.5;
	if (lightClip.w > 0.0 && all(greaterThanEqual(projected, vec3(0.0))) &&
		all(lessThanEqual(projected, vec3(1.0)))) {
		float existingDepth = texture(shadowMap, projected.xy).r;
		return (projected.z >= existingDepth + 1e-3) ? 0.0 : 1.0;
	}
	return 1.0;
}

vec3 directLight(vec3 p, vec3 N)
{
	vec3 light = pointLight(p, N, lightPosition, lightIntensity, lightRange) * capShadow(p);
	for (int i = 0; i < lampCount; ++i)
		light += pointLight(p, N, lampPositions[i], lampIntensity, lampRange);
	return light;
}

// Mycena chlorophos glows: caps (alpha = 1) give off a little light of their own
const float glowStrength = 0.15;

void main()
{
	if (depthPass) {
		finalColor = vec3(0.0);
		return;
	}
	vec3 surfaceColor = uv.x < 0.0 ? color.rgb : texture(textureSampler, uv).rgb;
	// Colours are given in sRGB; lighting is done in linear space
	vec3 baseColor = pow(surfaceColor, vec3(2.2));

	// Lighting
	vec3 normal = normalize(worldNormal);
	vec3 v = baseColor * (ambientLight + directLight(worldPosition, normal)) + baseColor * color.a * glowStrength;

	// Tone mapping
	v = v / (1.0 + v);

	// Gamma correction
	finalColor = pow(v, vec3(1.0 / 2.2));
}
