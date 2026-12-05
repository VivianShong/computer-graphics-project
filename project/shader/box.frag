#version 330 core

in vec3 color;

in vec2 uv;
uniform sampler2D textureSampler;

out vec3 finalColor;

void main()
{
	// finalColor = color;

	finalColor = color * texture(textureSampler, uv).rgb*0.4;
}
