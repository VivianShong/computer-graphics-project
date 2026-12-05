#version 330 core

in vec2 uv;

out vec4 finalColor;

// Path-traced image: rgb = linear HDR colour, a = fraction of the pixel covered by traced
// surfaces (the rest shows the sky that OpenGL drew)
uniform sampler2D textureSampler;
// View-space distance of the traced surfaces, and the projection's near/far planes
uniform sampler2D depthSampler;
uniform float zNear;
uniform float zFar;

void main()
{
	vec4 traced = texture(textureSampler, uv);
	float distance = texture(depthSampler, uv).r;
	if (traced.a <= 0.0 || distance <= 0.0)
		discard;

	// Same depth as OpenGL would give a surface at this distance, so the OpenGL character
	// drawn afterwards is hidden where a traced mushroom is in front of it
	float ndc = ((zFar + zNear) - 2.0 * zFar * zNear / distance) / (zFar - zNear);
	gl_FragDepth = ndc * 0.5 + 0.5;

	vec3 v = traced.rgb;

	// Tone mapping
	v = v / (1.0 + v);

	// Gamma correction
	finalColor = vec4(pow(v, vec3(1.0 / 2.2)), traced.a);
}
