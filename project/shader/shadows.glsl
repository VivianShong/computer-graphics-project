// Shadow map of the cap light (as in Lab 3)
uniform mat4 lightMatrix;
uniform sampler2D shadowMap;

// Shadow maps of the ring lights of the lamps nearest the character, one layer each; a lamp light's
// layer is -1 if it has none. Depths are compared as distances, so the bias is in scene units.
const int kMaxLampShadows = 8;
uniform sampler2DArray lampShadowMaps;
uniform mat4 lampLightMatrices[kMaxLampShadows];
uniform int lampShadowLayers[kMaxLamps];
uniform float lampShadowStrength[kMaxLampShadows];   // the furthest shadowed lamp's fades out before another takes its map
uniform float lampShadowNear;
uniform float lampShadowFar;
const float lampShadowBias = 1.0;
uniform bool softShadows;

// Both projections look down, so clip.w is the vertical distance to the light.
// Use the projection scale to convert a scene-space radius to shadow UVs.
const float penumbraRadius = 5.0;
const vec2 directions[8] = vec2[8](
	vec2(1, 0), vec2(-1, 0), vec2(0, 1), vec2(0, -1),
	vec2(0.7071, 0.7071), vec2(-0.7071, 0.7071),
	vec2(0.7071, -0.7071), vec2(-0.7071, -0.7071));

bool blocked(vec2 uv, float receiverDepth, int layer)
{
	float depth = layer < 0 ? texture(shadowMap, uv).r :
		texture(lampShadowMaps, vec3(uv, float(layer))).r;
	return receiverDepth >= depth;
}

float visibility(vec2 uv, float receiverDepth, int layer, float radius)
{
	bool inside = blocked(uv, receiverDepth, layer);
	if (!softShadows)
		return inside ? 0.0 : 1.0;

	// Estimate signed distance to the nearest silhouette. Probe at short
	// intervals to catch thin legs, then bisect any closer edge we find.
	float nearest = 1.0;
	for (int i = 0; i < 8; ++i) {
		vec2 ray = directions[i] * radius;
		float lo = 0.0;
		for (int j = 1; j <= 3; ++j) {
			float hi = min(float(j) / 3.0, nearest);
			if (blocked(uv + ray * hi, receiverDepth, layer) != inside) {
				for (int k = 0; k < 4; ++k) {
					float mid = (lo + hi) * 0.5;
					if (blocked(uv + ray * mid, receiverDepth, layer) == inside)
						lo = mid;
					else
						hi = mid;
				}
				nearest = hi;
				break;
			}
			if (hi >= nearest) break;
			lo = hi;
		}
	}
	return smoothstep(-1.0, 1.0, inside ? -nearest : nearest);
}

float lightVisibility(vec3 p, mat4 projectionView, int layer)
{
	vec4 clip = projectionView * vec4(p, 1.0);
	if (clip.w <= 0.0) return 1.0;
	vec3 projected = clip.xyz / clip.w * 0.5 + 0.5;
	if (any(lessThan(projected, vec3(0.0))) || any(greaterThan(projected, vec3(1.0))))
		return 1.0;

	float depth = projected.z - 1e-3;
	if (layer >= 0) {
		// Apply the lamp bias in scene units before projecting to depth.
		float distanceToLamp = max(clip.w - lampShadowBias, lampShadowNear);
		depth = lampShadowFar * (1.0 - lampShadowNear / distanceToLamp) /
			(lampShadowFar - lampShadowNear);
	}
	float radius = 0.5 * abs(projectionView[0][0]) * penumbraRadius / clip.w;
	return visibility(projected.xy, depth, layer, radius);
}

float capShadow(vec3 p)
{
	return lightVisibility(p, lightMatrix, -1);
}

float lampShadow(vec3 p, int layer)
{
	if (layer < 0) return 1.0;
	return mix(1.0, lightVisibility(p, lampLightMatrices[layer], layer), lampShadowStrength[layer]);
}
