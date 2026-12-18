#version 330 core

in vec3 worldPosition;
in vec3 worldNormal;
in vec4 color;
in vec2 uv;           // negative = untextured (gills)

out vec4 finalColor;   // alpha 1 where drawn (the refraction pass reads it)

uniform sampler2D textureSampler;
uniform sampler2D plankSampler;   // the boardwalk's wood, for uvs shifted by plankUVShift in u
uniform float plankUVShift;
uniform bool depthPass;   // drawing into the shadow map
// Refraction pass: only the parts under the water (stems, trunks, reeds down to the seabed), for
// the water shader to show bent
uniform bool underwaterPass;
uniform float waterHeight;
// Glow cast by the caps onto low surfaces, baked per tile (repeats with it)
uniform sampler2D spillMap;
uniform float tileSize;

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

#include "shadows.glsl"
// Shadows are tested from a point moved out along the surface normal, more where the light grazes
// the surface, so a surface lit at a shallow angle (a stem next to a lamp's lights or the cap
// light) doesn't shadow itself
const float shadowNormalOffset = 1.5;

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

vec3 shadowPoint(vec3 p, vec3 N, vec3 light)
{
	float facing = clamp(dot(N, normalize(light - p)), 0.0, 1.0);
	return p + N * shadowNormalOffset * (1.0 - facing);
}

uniform sampler2D plankLighting;
uniform vec2 plankCentre;
uniform float plankTop;

vec3 directLight(vec3 p, vec3 N)
{
	// Use traced direct lighting on the nearby boardwalk. Fade into the
	// shadow maps over the outer eight texels to hide the moving boundary.
	float weight = 0.0;
	vec3 traced = vec3(0.0);
	if (softShadows && N.y > 0.999 && abs(p.y - plankTop) < 0.01) {
		vec2 offset = p.xz - plankCentre;
		float size = float(textureSize(plankLighting, 0).x);
		float margin = size * 0.5 - max(abs(offset.x), abs(offset.y));
		weight = smoothstep(0.5, 8.5, margin);
		traced = texture(plankLighting, offset / size + 0.5).rgb;
		if (weight == 1.0) return traced;
	}
	vec3 light = pointLight(p, N, lightPosition, lightIntensity, lightRange) * capShadow(shadowPoint(p, N, lightPosition));
	for (int i = 0; i < lampCount; ++i)
		light += pointLight(p, N, lampPositions[i], lampIntensity, lampRange) *
			lampShadow(shadowPoint(p, N, lampPositions[i]), lampShadowLayers[i]);
	return mix(light, traced, weight);
}

// Mycena chlorophos glows: caps (alpha = 1) give off a little light of their own
const float glowStrength = 1.65;

void main()
{
	if (underwaterPass && worldPosition.y > waterHeight)
		discard;
	if (depthPass) {
		finalColor = vec4(0.0);
		return;
	}
	bool plank = uv.x >= plankUVShift;
	vec3 surfaceColor = plank ? texture(plankSampler, uv - vec2(plankUVShift, 0.0)).rgb
		: uv.x < 0.0 ? color.rgb : texture(textureSampler, uv).rgb;
	// Colours are given in sRGB; lighting is done in linear space
	vec3 baseColor = pow(surfaceColor, vec3(2.2));
	// Textured caps: their own cap colour, with the texture's brightness as detail
	if (uv.x >= 0.0 && !plank) {
		float detail = dot(baseColor, vec3(0.25, 0.55, 0.20));
		baseColor = pow(color.rgb, vec3(2.2)) * (0.32 + 1.8 * detail);
	}

	// Lighting
	vec3 normal = normalize(worldNormal);
	vec3 moon = vec3(0.07, 0.22, 0.32) * max(0.0, dot(normal, normalize(vec3(-0.45, 0.74, 0.5))));
	vec3 spill = texture(spillMap, worldPosition.xz / tileSize).rgb * (1.0 - smoothstep(0.0, 58.0, worldPosition.y - waterHeight));
	vec3 v = baseColor * (ambientLight + moon + spill + directLight(worldPosition, normal)) + baseColor * color.a * glowStrength;

	// Tone mapping
	v = v / (1.0 + v);

	// Gamma correction
	finalColor = vec4(pow(v, vec3(1.0 / 2.2)), 1.0);
}
