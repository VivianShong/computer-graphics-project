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

// Ripples on the traced water, as in ground.frag: the traced flat-water reflection (rgb, with
// a = fraction of the pixel that is water) is swapped for one shifted by the moving waves
uniform sampler2D waterSampler;
uniform float time;
uniform float waterHeight;
uniform float waterReflectance;
uniform vec3 cameraPosition;   // the tracer's camera, in scene space
uniform vec3 cameraForward;
uniform vec3 cameraRight;
uniform vec3 cameraUp;
uniform float tanHalfFov;
uniform float aspect;

// Must match ground.frag
const float pi = 3.1415926;
const int kWaveCount = 4;
const vec2 waveDirections[kWaveCount] = vec2[](vec2(1.0, 0.0), vec2(0.6, 0.8), vec2(-0.7, 0.7), vec2(-0.2, -1.0));
const float waveLengths[kWaveCount] = float[](70.0, 43.0, 29.0, 19.0);
const float waveSpeeds[kWaveCount] = float[](9.0, 7.0, 5.5, 4.0);
const float waveSlopes[kWaveCount] = float[](0.035, 0.03, 0.025, 0.02);
const float reflectionDistortion = 0.25;

vec3 waterNormal(vec2 xz)
{
	vec2 slope = vec2(0.0);
	for (int i = 0; i < kWaveCount; ++i) {
		float k = 2.0 * pi / waveLengths[i];
		slope += waveDirections[i] * waveSlopes[i] * cos(k * (dot(waveDirections[i], xz) - waveSpeeds[i] * time));
	}
	return normalize(vec3(-slope.x, 1.0, -slope.y));
}

// The traced colour with the flat reflection replaced by the rippled one (Fresnel kept flat)
vec3 rippled(vec3 color, vec4 water)
{
	vec2 screen = uv * 2.0 - 1.0;
	vec3 direction = normalize(cameraForward + cameraRight * screen.x * tanHalfFov * aspect + cameraUp * screen.y * tanHalfFov);
	if (direction.y >= 0.0)
		return color;
	vec3 point = cameraPosition + direction * ((waterHeight - cameraPosition.y) / direction.y);
	vec3 normal = waterNormal(point.xz);
	vec4 shifted = texture(waterSampler, clamp(uv + normal.xz * reflectionDistortion, 0.0, 1.0));
	vec3 reflection = shifted.a > 0.5 ? shifted.rgb : water.rgb;   // off the traced water: keep the flat one
	float fresnel = waterReflectance + (1.0 - waterReflectance) * pow(1.0 + direction.y, 5.0);
	return color + water.a * fresnel * (reflection - water.rgb);
}

void main()
{
	vec4 traced = texture(textureSampler, uv);
	float distance = texture(depthSampler, uv).r;
	if (traced.a <= 0.0 || distance <= 0.0)
		discard;
	vec4 water = texture(waterSampler, uv);
	if (water.a > 0.0)
		traced.rgb = max(rippled(traced.rgb, water), vec3(0.0));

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
