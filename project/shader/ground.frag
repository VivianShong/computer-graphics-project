#version 330 core

in vec3 worldPosition;

out vec3 finalColor;

// Glow cast by the caps onto the water, baked per tile (repeats with it)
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

// Under the water (as in path_tracer.h): a sandy seabed seabedDepth down, seen through the
// rippled surface (refracted). The water absorbs light per unit travelled and scatters some back.
uniform float waterIor;
uniform float seabedDepth;
uniform vec3 waterAbsorption;
uniform vec3 waterScatter;
uniform vec3 seabedDark;
uniform vec3 seabedLight;
// Glints: sharp highlights of the lights on the rippled surface
uniform float glintStrength;
uniform float glintShininess;

const vec3 up = vec3(0.0, 1.0, 0.0);

// Sand ripples and patches (must match seabedAlbedo in path_tracer.h)
vec3 seabedAlbedo(vec2 xz)
{
	float ripple = sin(0.35 * xz.x + 1.5 * sin(0.11 * xz.y)) * sin(0.29 * xz.y + 1.2 * sin(0.13 * xz.x));
	float patches = sin(0.031 * xz.x) * sin(0.027 * xz.y);
	return mix(seabedDark, seabedLight, clamp(0.5 + 0.35 * ripple + 0.25 * patches, 0.0, 1.0));
}

vec3 waterTransmittance(float distance)
{
	return exp(-waterAbsorption * distance);
}

// Light from the water around p, as seen along `view`: diffuse light on the surface and on the
// seabed point below it, and the glint off the rippled surface (normal N). The shadow is tested
// once, at the surface.
// How strongly each light reaches the seabed. The cap light, straight above the character, is
// dimmed there and the lamps brightened, so the lamps' slanted shadows of the character show
const float capLightOnSeabed = 0.3;
const float lampLightOnSeabed = 2.0;

struct WaterLight {
	vec3 surface;
	vec3 seabed;
	vec3 glint;
};

void addWaterLight(inout WaterLight light, vec3 p, vec3 N, vec3 view, vec3 seabed,
	vec3 position, vec3 intensity, float range, float shadow, float seabedShadow, float seabedStrength)
{
	light.surface += pointLight(p, up, position, intensity, range) * shadow;
	vec3 seabedToLight = position - seabed;
	float cosine = seabedToLight.y / length(seabedToLight);
	light.seabed += pointLight(seabed, up, position, intensity, range) * seabedShadow * seabedStrength *
		waterTransmittance(seabedDepth / max(cosine, 0.1));
	vec3 toLight = position - p;
	float distanceSquared = dot(toLight, toLight);
	float fade = max(1.0 - distanceSquared * distanceSquared / pow(range, 4.0), 0.0);
	vec3 halfway = normalize(normalize(toLight) - view);
	light.glint += glintStrength * intensity * pow(max(dot(N, halfway), 0.0), glintShininess) /
		distanceSquared * fade * fade * shadow;
}

WaterLight waterLight(vec3 p, vec3 N, vec3 view, vec3 seabed)
{
	WaterLight light = WaterLight(vec3(0.0), vec3(0.0), vec3(0.0));
	// Shadows tested at the surface for its own light, and at the seabed for the seabed's (things
	// under the water, like the character's feet, shadow only the seabed)
	addWaterLight(light, p, N, view, seabed, lightPosition, lightIntensity, lightRange, capShadow(p), capShadow(seabed),
		capLightOnSeabed);
	for (int i = 0; i < lampCount; ++i) {
		int layer = lampShadowLayers[i];
		addWaterLight(light, p, N, view, seabed, lampPositions[i], lampIntensity, lampRange,
			lampShadow(p, layer), lampShadow(seabed, layer), lampLightOnSeabed);
	}
	return light;
}

// Calm water reflects the sky, looked up as the path tracer does: where the reflected direction
// leaves the (shifted) skybox, and which face's part of the sky image is there
uniform vec3 cameraPosition;
uniform sampler2D skySampler;
uniform vec3 skyCorners[6];
uniform vec3 skyEdgesU[6];
uniform vec3 skyEdgesV[6];
uniform vec2 skyUVCorners[6];
uniform vec2 skyUVEdgesU[6];
uniform vec2 skyUVEdgesV[6];
uniform vec3 skyShift;
uniform float skyBrightness;
uniform float waterReflectance;   // looking straight down, rising to 1 at grazing angles (Fresnel)
// Or, with tracedReflections, the path tracer's reflections, one per screen pixel
uniform bool tracedReflections;
uniform sampler2D reflectionSampler;
uniform vec2 viewportSize;
// The character's and the plants' parts under the water, drawn beforehand (alpha 1 where drawn)
uniform sampler2D refractionSampler;
uniform sampler2D refractionDepthSampler;   // its depth, to find where a refracted ray meets them
uniform float zNear, zFar;                  // the camera's, for turning that depth into distance
const int refractionSteps = 16;             // steps along a refracted ray, from the surface to the seabed
uniform mat4 sceneViewProjection;   // scene space to clip space, for finding where a point is on screen
// How far rays bend going into the water: 0 = straight on, 1 = real water. Real water squashes the
// character's submerged legs almost flat at this low camera angle, so they bend only partly.
const float refractionStrength = 0.25;

vec3 skyRadiance(vec3 d)
{
	float exit = 1e30;
	for (int axis = 0; axis < 3; ++axis) {
		if (abs(d[axis]) < 1e-6) continue;
		exit = min(exit, (sign(d[axis]) - skyShift[axis]) / d[axis]);
	}
	vec3 p = d * exit + skyShift;
	for (int f = 0; f < 6; ++f) {
		vec3 rel = p - skyCorners[f];
		if (abs(dot(rel, normalize(cross(skyEdgesU[f], skyEdgesV[f])))) > 1e-3) continue;
		float a = dot(rel, skyEdgesU[f]) / dot(skyEdgesU[f], skyEdgesU[f]);
		float b = dot(rel, skyEdgesV[f]) / dot(skyEdgesV[f], skyEdgesV[f]);
		vec3 texel = texture(skySampler, skyUVCorners[f] + skyUVEdgesU[f] * a + skyUVEdgesV[f] * b).rgb;
		// As box.frag shows it, in linear space, with the tone mapping undone
		vec3 shown = pow(texel * skyBrightness, vec3(2.2));
		return shown / max(1.0 - shown, vec3(1e-3));
	}
	return vec3(0.0);
}

// Ripples: the flat surface's normal tilted by a few moving sine waves (no extra geometry)
uniform float time;
const int kWaveCount = 4;
const vec2 waveDirections[kWaveCount] = vec2[](vec2(1.0, 0.0), vec2(0.6, 0.8), vec2(-0.7, 0.7), vec2(-0.2, -1.0));
const float waveLengths[kWaveCount] = float[](70.0, 43.0, 29.0, 19.0);
const float waveSpeeds[kWaveCount] = float[](9.0, 7.0, 5.5, 4.0);
const float waveSlopes[kWaveCount] = float[](0.035, 0.03, 0.025, 0.02);
// How far (in screen fractions per unit of tilt) the ripples shift the traced reflections
const float reflectionDistortion = 0.25;
// How much of the Fresnel reflection is kept, so what is under the surface shows through more
const float reflectionStrength = 0.4;
// How much of the water between the surface and the seabed is in front of the character's
// submerged parts (less water: brighter, less tinted feet)
const float characterWaterFraction = 0.2;

vec3 waterNormal(vec2 xz)
{
	vec2 slope = vec2(0.0);
	for (int i = 0; i < kWaveCount; ++i) {
		float k = 2.0 * pi / waveLengths[i];
		slope += waveDirections[i] * waveSlopes[i] * cos(k * (dot(waveDirections[i], xz) - waveSpeeds[i] * time));
	}
	return normalize(vec3(-slope.x, 1.0, -slope.y));
}

// Distance from the camera along its view axis, from a depth-buffer value
float viewDistance(float depth)
{
	return 2.0 * zNear * zFar / (zFar + zNear - (2.0 * depth - 1.0) * (zFar - zNear));
}

// What is under the surface here, with the submerged parts of the character and the plants in front
// of the seabed: the refracted ray is followed in steps from the surface point p down to the seabed,
// and the first step that is just behind something in the underwater image hits it (a step further
// behind it only passes behind it). Dimmed and tinted by the water in front.
vec3 withUnderwater(vec3 under, vec3 p, vec3 refracted, float pathLength, vec3 surfaceLight)
{
	float step = pathLength / float(refractionSteps);
	for (int i = 1; i <= refractionSteps; ++i) {
		vec4 clip = sceneViewProjection * vec4(p + refracted * (step * float(i)), 1.0);
		vec3 ndc = clip.xyz / clip.w;
		vec2 screen = ndc.xy * 0.5 + 0.5;
		if (any(lessThan(screen, vec2(0.0))) || any(greaterThan(screen, vec2(1.0)))) break;
		float behind = viewDistance(ndc.z * 0.5 + 0.5) - viewDistance(texture(refractionDepthSampler, screen).r);
		if (behind < 0.0) continue;
		if (behind > 1.5 * step + 1.0) continue;
		vec4 hit = texture(refractionSampler, screen);
		vec3 shown = pow(hit.rgb, vec3(2.2));
		vec3 lit = shown / max(1.0 - shown, vec3(1e-3));   // the tone mapping undone
		vec3 through = waterTransmittance(characterWaterFraction * pathLength);
		return lit * through + waterScatter * (ambientLight + surfaceLight) * (1.0 - through);
	}
	return under;
}

void main()
{
	vec3 normal = waterNormal(worldPosition.xz);
	vec3 view = normalize(worldPosition - cameraPosition);
	vec3 refracted = normalize(mix(view, refract(view, normal, 1.0 / waterIor), refractionStrength));
	float pathLength = seabedDepth / max(-refracted.y, 1e-3);
	vec3 seabed = worldPosition + refracted * pathLength;
	WaterLight light = waterLight(worldPosition, normal, view, seabed);
	vec3 through = waterTransmittance(pathLength);
	vec3 under = seabedAlbedo(seabed.xz) * (ambientLight * waterTransmittance(seabedDepth) + light.seabed) * through +
		waterScatter * (ambientLight + light.surface) * (1.0 - through);
	under = withUnderwater(under, worldPosition, refracted, pathLength, light.surface);
	under += 0.26 * texture(spillMap, worldPosition.xz / tileSize).rgb;
	float cosine = max(-dot(view, normal), 0.0);
	float fresnel = reflectionStrength * (waterReflectance + (1.0 - waterReflectance) * pow(1.0 - cosine, 5.0));
	vec2 reflectionUV = gl_FragCoord.xy / viewportSize + normal.xz * reflectionDistortion;
	vec3 reflection = tracedReflections ? texture(reflectionSampler, clamp(reflectionUV, 0.0, 1.0)).rgb
		: skyRadiance(reflect(view, normal));
	vec3 v = mix(under, reflection, fresnel) + light.glint;

	// Tone mapping
	v = v / (1.0 + v);

	// Gamma correction
	finalColor = pow(v, vec3(1.0 / 2.2));
}
