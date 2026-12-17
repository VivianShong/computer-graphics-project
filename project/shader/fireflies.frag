#version 330 core

// Fireflies: a warm glowing dot, a bright core with a soft halo (added onto the frame).
// Butterflies: a front and a back wing cut out of the quad, tinted cyan to pink, with veins, a pale
// edge line and a body along the hinge (blended by brightness)
in float brightness;
in vec2 wingUV;
in float hue;
uniform bool butterfly;
out vec4 result;

void main()
{
	if (brightness < 0.005) discard;
	if (!butterfly) {
		vec2 p = gl_PointCoord * 2.0 - 1.0;
		float r2 = dot(p, p);
		result = vec4(vec3(1.0, 0.78, 0.29) * brightness * (2.1 * exp(-32.0 * r2) + 0.34 * exp(-4.5 * r2)), 1.0);
		return;
	}
	vec2 p = wingUV;
	float front = length(vec2((p.x - 0.48) / 0.49, (p.y - 0.82 * p.x - 0.02) / 0.48));
	float back = length(vec2((p.x - 0.33) / 0.35, (p.y + 0.23 + 0.42 * p.x) / 0.49));
	float edge = min(front, back);   // < 1 inside a wing
	bool body = p.x < 0.048 && abs(p.y) < 0.63;
	if (edge > 1.0 && !body) discard;
	vec3 tint = mix(vec3(0.34, 0.91, 1.0), vec3(1.0, 0.46, 0.96), hue);
	float veins = smoothstep(0.02, 0.23, abs(sin(9.0 * atan(p.y, p.x + 0.001))));
	vec3 wing = tint * (0.62 + 0.5 * veins) * (1.0 - 0.46 * smoothstep(0.82, 0.95, edge));
	wing += vec3(0.65) * exp(-70.0 * pow(abs(edge - 0.73), 2.0));
	result = vec4(body ? vec3(1.0, 0.88, 0.6) : wing, brightness);
}
