#version 330 core

in vec3 worldPosition;
in vec3 worldNormal;
in vec4 color;

out vec3 finalColor;

uniform vec3 lightPosition;
uniform vec3 lightIntensity;

const vec3 ambientLight = vec3(0.1, 0.1, 0.1);
// Mycena chlorophos glows: caps (alpha = 1) give off a little light of their own
const float glowStrength = 0.15;

void main()
{
	// Colours are given in sRGB; lighting is done in linear space
	vec3 baseColor = pow(color.rgb, vec3(2.2));

	// Lighting
	vec3 normal = normalize(worldNormal);
	vec3 lightDir = lightPosition - worldPosition;
	float lightDist = dot(lightDir, lightDir);
	lightDir = normalize(lightDir);
	vec3 diffuse = lightIntensity * clamp(dot(lightDir, normal), 0.0, 1.0) / lightDist;
	vec3 v = baseColor * (ambientLight + diffuse) + baseColor * color.a * glowStrength;

	// Tone mapping
	v = v / (1.0 + v);

	// Gamma correction
	finalColor = pow(v, vec3(1.0 / 2.2));
}
