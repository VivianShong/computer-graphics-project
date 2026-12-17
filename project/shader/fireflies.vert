#version 330 core

// One point per firefly (instanced), drawn at its tile copy nearest the camera, pulsing
layout(location = 0) in vec3 position;   // scene space
uniform mat4 sceneViewProjection;
uniform vec3 eye;          // the camera, scene space
uniform float time;
uniform float tileSize;
uniform float height;      // the framebuffer's, in pixels
out float brightness;

void main()
{
	float id = float(gl_InstanceID);
	float phase = time * (1.55 + 0.6 * sin(id * 3.1)) + id * 2.39;
	vec3 p = position;
	p.xz -= tileSize * round((p.xz - eye.xz) / tileSize);
	float d = distance(p, eye);
	// Hidden very close to the camera and fading out far away
	brightness = smoothstep(32.0, 90.0, d) * (1.0 - smoothstep(355.0, 470.0, d));
	brightness *= 0.66 + 0.34 * sin(phase);
	gl_Position = sceneViewProjection * vec4(p, 1.0);
	gl_PointSize = clamp(height * 4.8 / max(d, 1.0), 6.0, 46.0);
}
