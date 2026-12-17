#version 330 core

in vec3 worldPosition;
in vec3 worldNormal;
in vec4 color;
in vec2 uv;           // negative = untextured (gills)

out vec4 finalColor;   // alpha 1 where drawn (the refraction pass reads it)

uniform sampler2D textureSampler;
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

// Shadow map of the cap light (as in Lab 3)
uniform mat4 lightMatrix;
uniform sampler2D shadowMap;

// Shadow maps of the ring lights of the lamps nearest the character, one layer each; a lamp light's
// layer is -1 if it has none. Depths are compared as distances, so the bias is in scene units.
const int kMaxLampShadows = 8;
uniform sampler2DArray lampShadowMaps;
uniform mat4 lampLightMatrices[kMaxLampShadows];
uniform int lampShadowLayers[kMaxLamps];
uniform float lampShadowStrength[kMaxLampShadows];   // the furthest shadowed lamp's fades out before another takes its map
uniform float lampShadowNear;
uniform float lampShadowFar;
const float lampShadowBias = 1.0;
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

// Soft shadow edges (PCF): each shadow test averages a grid of samples pcfSpacing texels apart,
// pcfRadius samples out from the centre in each direction
const int pcfRadius = 2;
const float pcfSpacing = 2.0;
const float pcfSamples = float((2 * pcfRadius + 1) * (2 * pcfRadius + 1));

// Lit fraction, 0 where something between p and the cap light hides it
float capShadow(vec3 p)
{
	vec4 lightClip = lightMatrix * vec4(p, 1.0);
	vec3 projected = lightClip.xyz / lightClip.w * 0.5 + 0.5;
	if (lightClip.w > 0.0 && all(greaterThanEqual(projected, vec3(0.0))) &&
		all(lessThanEqual(projected, vec3(1.0)))) {
		vec2 texel = 1.0 / vec2(textureSize(shadowMap, 0));
		float lit = 0.0;
		for (int x = -pcfRadius; x <= pcfRadius; ++x) {
			for (int y = -pcfRadius; y <= pcfRadius; ++y) {
				float existingDepth = texture(shadowMap, projected.xy + vec2(x, y) * pcfSpacing * texel).r;
				lit += (projected.z >= existingDepth + 1e-3) ? 0.0 : 1.0;
			}
		}
		return lit / pcfSamples;
	}
	return 1.0;
}

// Distance below a lamp light, from a depth in its shadow map
float lampDistance(float depth)
{
	float ndc = depth * 2.0 - 1.0;
	return 2.0 * lampShadowNear * lampShadowFar /
		(lampShadowFar + lampShadowNear - ndc * (lampShadowFar - lampShadowNear));
}

// Lit fraction, 0 where something between p and a lamp light hides it
float lampShadow(vec3 p, int layer)
{
	if (layer < 0)
		return 1.0;
	vec4 lightClip = lampLightMatrices[layer] * vec4(p, 1.0);
	vec3 projected = lightClip.xyz / lightClip.w * 0.5 + 0.5;
	if (lightClip.w > 0.0 && all(greaterThanEqual(projected, vec3(0.0))) &&
		all(lessThanEqual(projected, vec3(1.0)))) {
		vec2 texel = 1.0 / vec2(textureSize(lampShadowMaps, 0).xy);
		float lightDistance = lampDistance(projected.z);
		float lit = 0.0;
		for (int x = -pcfRadius; x <= pcfRadius; ++x) {
			for (int y = -pcfRadius; y <= pcfRadius; ++y) {
				float existingDepth = texture(lampShadowMaps, vec3(projected.xy + vec2(x, y) * pcfSpacing * texel, float(layer))).r;
				lit += (lightDistance >= lampDistance(existingDepth) + lampShadowBias) ? 0.0 : 1.0;
			}
		}
		return mix(1.0, lit / pcfSamples, lampShadowStrength[layer]);
	}
	return 1.0;
}

vec3 shadowPoint(vec3 p, vec3 N, vec3 light)
{
	float facing = clamp(dot(N, normalize(light - p)), 0.0, 1.0);
	return p + N * shadowNormalOffset * (1.0 - facing);
}

vec3 directLight(vec3 p, vec3 N)
{
	vec3 light = pointLight(p, N, lightPosition, lightIntensity, lightRange) * capShadow(shadowPoint(p, N, lightPosition));
	for (int i = 0; i < lampCount; ++i)
		light += pointLight(p, N, lampPositions[i], lampIntensity, lampRange) *
			lampShadow(shadowPoint(p, N, lampPositions[i]), lampShadowLayers[i]);
	return light;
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
	vec3 surfaceColor = uv.x < 0.0 ? color.rgb : texture(textureSampler, uv).rgb;
	// Colours are given in sRGB; lighting is done in linear space
	vec3 baseColor = pow(surfaceColor, vec3(2.2));
	// Textured caps: their own cap colour, with the texture's brightness as detail
	if (uv.x >= 0.0) {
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
