#version 330 core

in vec2 uv;

out vec3 finalColor;

// Path-traced image in linear HDR colour
uniform sampler2D textureSampler;

void main()
{
	vec3 v = texture(textureSampler, uv).rgb;

	// Tone mapping
	v = v / (1.0 + v);

	// Gamma correction
	finalColor = pow(v, vec3(1.0 / 2.2));
}
