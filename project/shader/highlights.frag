#version 330 core
in vec2 uv;
out vec3 result;
uniform sampler2D scene;
void main() {
	vec2 stepUV = 1.0 / vec2(textureSize(scene, 0));
	result = vec3(0);
	for (int x = -1; x <= 1; x += 2)
		for (int y = -1; y <= 1; y += 2) {
			vec3 c = texture(scene, uv + vec2(x,y)*stepUV).rgb;
			result += 0.25 * c*c * smoothstep(0.48, 0.88, max(c.r, max(c.g,c.b)));
		}
}
