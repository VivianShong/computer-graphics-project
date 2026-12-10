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
// a = fraction of the pixel that is water) and what is seen through the flat water are swapped
// for ones shifted by the moving waves, and the lights' glints are added
uniform sampler2D waterSampler;
uniform sampler2D underSampler;
uniform float time;
uniform float waterHeight;
uniform float waterReflectance;
uniform vec3 cameraPosition;   // the tracer's camera, in scene space
uniform vec3 cameraForward;
uniform vec3 cameraRight;
uniform vec3 cameraUp;
uniform float tanHalfFov;
uniform float aspect;
// Lights for the glints, in scene space: the cap light, and the lamp lights of one tile (they
// repeat every tileSize; the nearest copy is used)
uniform vec3 lightPosition;
uniform vec3 lightIntensity;
uniform float lightRange;
const int kMaxLamps = 8;
uniform int lampCount;
uniform vec3 lampPositions[kMaxLamps];
uniform vec3 lampIntensity;
uniform float lampRange;
uniform float tileSize;
uniform float glintStrength;
uniform float glintShininess;

// Must match ground.frag
const float pi = 3.1415926;
const int kWaveCount = 4;
const vec2 waveDirections[kWaveCount] = vec2[](vec2(1.0, 0.0), vec2(0.6, 0.8), vec2(-0.7, 0.7), vec2(-0.2, -1.0));
const float waveLengths[kWaveCount] = float[](70.0, 43.0, 29.0, 19.0);
const float waveSpeeds[kWaveCount] = float[](9.0, 7.0, 5.5, 4.0);
const float waveSlopes[kWaveCount] = float[](0.035, 0.03, 0.025, 0.02);
const float reflectionDistortion = 0.25;
const float refractionDistortion = 0.1;

vec3 waterNormal(vec2 xz)
{
	vec2 slope = vec2(0.0);
	for (int i = 0; i < kWaveCount; ++i) {
		float k = 2.0 * pi / waveLengths[i];
		slope += waveDirections[i] * waveSlopes[i] * cos(k * (dot(waveDirections[i], xz) - waveSpeeds[i] * time));
	}
	return normalize(vec3(-slope.x, 1.0, -slope.y));
}

float schlick(float cosine)
{
	return waterReflectance + (1.0 - waterReflectance) * pow(1.0 - max(cosine, 0.0), 5.0);
}

// Glint of one light off the surface at p (normal N, seen along view), as in ground.frag
vec3 glint(vec3 p, vec3 N, vec3 view, vec3 position, vec3 intensity, float range)
{
	vec3 toLight = position - p;
	float distanceSquared = dot(toLight, toLight);
	float fade = max(1.0 - distanceSquared * distanceSquared / pow(range, 4.0), 0.0);
	vec3 halfway = normalize(normalize(toLight) - view);
	return glintStrength * intensity * pow(max(dot(N, halfway), 0.0), glintShininess) / distanceSquared * fade * fade;
}

vec3 glints(vec3 p, vec3 N, vec3 view)
{
	vec3 light = glint(p, N, view, lightPosition, lightIntensity, lightRange);
	for (int i = 0; i < lampCount; ++i) {
		vec3 position = lampPositions[i];
		position.xz += tileSize * round((p.xz - position.xz) / tileSize);
		light += glint(p, N, view, position, lampIntensity, lampRange);
	}
	return light;
}

// One of the traced water textures at uv shifted by `shift`, or at uv itself where the shifted
// pixel isn't traced water
vec3 shiftedWater(sampler2D waterTexture, vec2 shift, vec3 unshifted)
{
	vec2 shiftedUV = clamp(uv + shift, 0.0, 1.0);
	return texture(waterSampler, shiftedUV).a > 0.5 ? texture(waterTexture, shiftedUV).rgb : unshifted;
}

// The traced colour with the flat water replaced by the rippled water
vec3 rippled(vec3 color, vec4 water)
{
	vec2 screen = uv * 2.0 - 1.0;
	vec3 direction = normalize(cameraForward + cameraRight * screen.x * tanHalfFov * aspect + cameraUp * screen.y * tanHalfFov);
	if (direction.y >= 0.0)
		return color;
	vec3 point = cameraPosition + direction * ((waterHeight - cameraPosition.y) / direction.y);
	vec3 normal = waterNormal(point.xz);
	vec3 under = texture(underSampler, uv).rgb;
	vec3 flatWater = mix(under, water.rgb, schlick(-direction.y));
	vec3 rippledUnder = shiftedWater(underSampler, -normal.xz * refractionDistortion, under);
	vec3 rippledReflection = shiftedWater(waterSampler, normal.xz * reflectionDistortion, water.rgb);
	vec3 rippledWater = mix(rippledUnder, rippledReflection, schlick(-dot(direction, normal))) +
		glints(point, normal, direction);
	return color + water.a * (rippledWater - flatWater);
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
