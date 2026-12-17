#version 330 core

in vec3 worldPosition;
in vec3 worldNormal;
in vec2 uv;

out vec4 finalColor;   // alpha 1 where drawn (the refraction pass reads it)

uniform vec3 lightPosition;
uniform vec3 lightIntensity;
uniform float lightRange;
uniform sampler2D textureSampler;
uniform bool depthPass;   // drawing into a shadow map
// In the depth pass, parts within shadowClearance of the light cast no shadow (the cap light is
// inside the character's cap)
uniform vec3 shadowLightPosition;
uniform float shadowClearance;
// Refraction pass: only the parts under the water, for the water shader to show bent
uniform bool underwaterPass;
uniform float waterHeight;

// Lamp mushroom lights; each intensity already includes how much of the lamp the character can
// see (tested with traced shadow rays). They fade out by lampRange.
const int kMaxLamps = 8;
uniform int lampCount;
uniform vec3 lampPositions[kMaxLamps];
uniform vec3 lampIntensities[kMaxLamps];
uniform float lampRange;

const vec3 ambientLight = vec3(0.1, 0.1, 0.1);

void main()
{
	vec4 texel = texture(textureSampler, uv);
	if (texel.a < 0.5)
		discard;
	if (underwaterPass && worldPosition.y > waterHeight)
		discard;
	if (depthPass) {
		if (distance(worldPosition, shadowLightPosition) < shadowClearance)
			discard;
		finalColor = vec4(0.0);
		return;
	}
	// Texture is sRGB; lighting is done in linear space
	vec3 baseColor = pow(texel.rgb, vec3(2.2));

	// Lighting
	vec3 normal = normalize(worldNormal);
	vec3 lightDir = lightPosition - worldPosition;
	// The cap light fades out by lightRange, as in the path tracer
	float lightDist = max(dot(lightDir, lightDir), 1.0);
	float capFade = max(1.0 - lightDist * lightDist / pow(lightRange, 4.0), 0.0);
	lightDir = normalize(lightDir);
	vec3 diffuse = lightIntensity * clamp(dot(lightDir, normal), 0.0, 1.0) / lightDist * capFade * capFade;
	for (int i = 0; i < lampCount; ++i) {
		vec3 toLamp = lampPositions[i] - worldPosition;
		float lampDist = dot(toLamp, toLamp);
		float fade = max(1.0 - lampDist * lampDist / pow(lampRange, 4.0), 0.0);
		diffuse += lampIntensities[i] * clamp(dot(normalize(toLamp), normal), 0.0, 1.0) / lampDist * fade * fade;
	}
	vec3 v = baseColor * (ambientLight + diffuse);

	// Tone mapping
	v = v / (1.0 + v);

	// Gamma correction
	finalColor = vec4(pow(v, vec3(1.0 / 2.2)), 1.0);
}
