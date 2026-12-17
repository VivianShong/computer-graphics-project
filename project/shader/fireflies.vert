#version 330 core

// Fireflies (one pulsing point each) and butterflies (two flapping wings each), instanced, each
// drawn at its tile copy nearest the camera
layout(location = 0) in vec3 position;   // scene space
layout(location = 1) in vec3 velocity;
uniform mat4 sceneViewProjection;
uniform vec3 eye;          // the camera, scene space
uniform float time;
uniform float tileSize;
uniform float height;      // the framebuffer's, in pixels
uniform bool butterfly;
out float brightness;
out vec2 wingUV;           // across a wing: x out from the body, y along it
out float hue;

void main()
{
	float id = float(gl_InstanceID);
	float phase = time * (1.55 + 0.6 * sin(id * 3.1)) + id * 2.39;
	vec3 p = position;
	p.xz -= tileSize * round((p.xz - eye.xz) / tileSize);
	float d = distance(p, eye);
	// Hidden very close to the camera and fading out far away
	brightness = smoothstep(32.0, 90.0, d) * (1.0 - smoothstep(355.0, 470.0, d));
	hue = fract(id * 0.618);
	wingUV = vec2(0.0);
	if (butterfly) {
		// Two wings (6 vertices each) hinged at the body, along the flight direction
		const vec2 corners[6] = vec2[](vec2(0, -1), vec2(1, -1), vec2(1, 1), vec2(0, -1), vec2(1, 1), vec2(0, 1));
		wingUV = corners[gl_VertexID % 6];
		float side = gl_VertexID < 6 ? 1.0 : -1.0;
		vec3 forward = normalize(vec3(velocity.x, 0.0, velocity.z) + vec3(0.0001, 0.0, 0.0));
		vec3 right = cross(forward, vec3(0.0, 1.0, 0.0));
		float flap = 0.41 + 0.87 * sin(time * (21.0 + 5.0 * hue) + id);
		vec3 span = side * right * cos(flap) + vec3(0.0, sin(flap), 0.0);
		p += (8.5 + 3.0 * hue) * (wingUV.x * span + wingUV.y * (forward * 0.78 + vec3(0.0, 0.26, 0.0)));
	} else {
		brightness *= 0.66 + 0.34 * sin(phase);
	}
	gl_Position = sceneViewProjection * vec4(p, 1.0);
	gl_PointSize = clamp(height * 4.8 / max(d, 1.0), 6.0, 46.0);
}
