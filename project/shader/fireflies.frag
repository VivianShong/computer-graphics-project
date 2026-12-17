#version 330 core

// A warm glowing dot: a bright core with a soft halo (added onto the frame)
in float brightness;
out vec4 result;

void main()
{
	if (brightness < 0.005) discard;
	vec2 p = gl_PointCoord * 2.0 - 1.0;
	float r2 = dot(p, p);
	result = vec4(vec3(1.0, 0.78, 0.29) * brightness * (2.1 * exp(-32.0 * r2) + 0.34 * exp(-4.5 * r2)), 1.0);
}
