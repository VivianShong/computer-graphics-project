#version 330 core

in vec3 worldPosition;

out vec3 finalColor;

uniform vec3 lightPosition;
uniform vec3 lightIntensity;

const vec3 baseColor = vec3(0, 0.2, 0.9);
const vec3 ambientLight = vec3(0.1, 0.1, 0.1);
const vec3 normal = vec3(0.0, 1.0, 0.0);

void main()
{
	// Lighting
	vec3 lightDir = lightPosition - worldPosition;
	float lightDist = dot(lightDir, lightDir);
	lightDir = normalize(lightDir);
	vec3 diffuse = lightIntensity * clamp(dot(lightDir, normal), 0.0, 1.0) / lightDist;
	vec3 v = baseColor * (ambientLight + diffuse);

	// Tone mapping
	v = v / (1.0 + v);

	// Gamma correction
	finalColor = pow(v, vec3(1.0 / 2.2));
}
