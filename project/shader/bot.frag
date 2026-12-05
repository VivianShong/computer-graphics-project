#version 330 core

in vec3 worldPosition;
in vec3 worldNormal; 
in vec2 uv;

out vec3 finalColor;

uniform vec3 lightPosition;
uniform vec3 lightIntensity;
uniform sampler2D textureSampler;

const vec3 ambientLight = vec3(0.1, 0.1, 0.1);

void main()
{
	vec4 texel = texture(textureSampler, uv);
	if (texel.a < 0.5)
		discard;
	// Texture is sRGB; lighting is done in linear space
	vec3 baseColor = pow(texel.rgb, vec3(2.2));

	// Lighting
	vec3 normal = normalize(worldNormal);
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
