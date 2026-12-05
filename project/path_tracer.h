// Minimal CPU path tracer, all in one file (in the spirit of smallpt). It renders the whole
// picture, lit by one hardcoded point light: at every bounce a shadow ray checks whether the
// light is visible. The sky is only a background. Samples accumulate until reset() is called.
// Only main.cpp includes this file, after tiny_gltf.h (which provides stb_image).
#ifndef PROJECT_PATH_TRACER_H
#define PROJECT_PATH_TRACER_H

#include <glm/glm.hpp>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <iostream>
#include <numeric>
#include <thread>
#include <vector>

// ---------------------------------------------------------------- settings

static const int kTraceWidth = 800;        // traced image size (scaled up to the window)
static const int kTraceHeight = 600;
static const int kMaxBounces = 1;          // diffuse bounces after the first hit
static const int kBounceSamples = 3;       // bounce paths averaged per pixel each frame (less noise, slower)
static const float kBounceClamp = 0.15f;   // max brightness of one bounced-light sample (no bright dots)
static const float kRayMin = 0.01f;        // ignore hits closer than this
static const float kSurfaceOffset = 0.05f; // new rays start this far off the surface
static const float kPi = 3.14159265f;

// ---------------------------------------------------------------- scene types

struct RtTriangle {
	glm::vec3 p0, p1, p2;
	glm::vec3 n0, n1, n2;
	glm::vec2 t0, t1, t2;
	glm::vec3 color;   // linear albedo, used when there is no texture
	int texture;       // index into the path tracer's textures, -1 = none
};

struct Ray {
	glm::vec3 origin;
	glm::vec3 direction;
};

struct TriangleHit {
	float t;
	int triangle = -1;
	float u = 0.0f;    // barycentric weight of p1
	float v = 0.0f;    // barycentric weight of p2
};

// ---------------------------------------------------------------- bounding volume hierarchy

struct BvhNode {
	glm::vec3 boundsMin;
	int firstOrLeft;   // leaf: first triangle index; inner: left child (right = left + 1)
	glm::vec3 boundsMax;
	int count;         // > 0 for a leaf
};

static bool rayBox(const glm::vec3 &origin, const glm::vec3 &invDir, const glm::vec3 &bmin,
	const glm::vec3 &bmax, float tMin, float tMax) {
	glm::vec3 t0 = (bmin - origin) * invDir, t1 = (bmax - origin) * invDir;
	glm::vec3 tSmall = glm::min(t0, t1), tBig = glm::max(t0, t1);
	float enter = glm::max(glm::max(tSmall.x, tSmall.y), glm::max(tSmall.z, tMin));
	float exit = glm::min(glm::min(tBig.x, tBig.y), glm::min(tBig.z, tMax));
	return enter <= exit;
}

// Moller-Trumbore. Only the front (counter-clockwise) side is hit, like OpenGL back-face culling.
static bool rayTriangle(const Ray &ray, const RtTriangle &tri, float tMin, float tMax,
	float &t, float &u, float &v) {
	glm::vec3 e1 = tri.p1 - tri.p0, e2 = tri.p2 - tri.p0;
	glm::vec3 p = glm::cross(ray.direction, e2);
	float det = glm::dot(e1, p);
	if (det < 1e-9f) return false;
	float invDet = 1.0f / det;
	glm::vec3 s = ray.origin - tri.p0;
	u = glm::dot(s, p) * invDet;
	if (u < 0.0f || u > 1.0f) return false;
	glm::vec3 q = glm::cross(s, e1);
	v = glm::dot(ray.direction, q) * invDet;
	if (v < 0.0f || u + v > 1.0f) return false;
	t = glm::dot(e2, q) * invDet;
	return t > tMin && t < tMax;
}

class Bvh {
public:
	void build(std::vector<RtTriangle> triangles) {
		triangles_ = std::move(triangles);
		nodes_.clear();
		if (triangles_.empty()) return;
		std::vector<glm::vec3> centroids(triangles_.size());
		for (size_t i = 0; i < triangles_.size(); ++i) {
			centroids[i] = (triangles_[i].p0 + triangles_[i].p1 + triangles_[i].p2) / 3.0f;
		}
		nodes_.push_back(BvhNode());
		buildNode(0, 0, static_cast<int>(triangles_.size()), centroids);
	}

	const RtTriangle &triangle(int index) const { return triangles_[index]; }

	// Any hit with t in (tMin, maxT), for shadow rays: stops at the first blocker found
	bool occluded(const Ray &ray, float tMin, float maxT) const {
		if (nodes_.empty()) return false;
		glm::vec3 invDir = 1.0f / ray.direction;
		int stack[64];
		int top = 0;
		stack[top++] = 0;
		while (top > 0) {
			const BvhNode &node = nodes_[stack[--top]];
			if (!rayBox(ray.origin, invDir, node.boundsMin, node.boundsMax, tMin, maxT)) continue;
			if (node.count == 0) {
				if (top < 62) {
					stack[top++] = node.firstOrLeft;
					stack[top++] = node.firstOrLeft + 1;
				}
				continue;
			}
			for (int i = node.firstOrLeft; i < node.firstOrLeft + node.count; ++i) {
				float t, u, v;
				if (rayTriangle(ray, triangles_[i], tMin, maxT, t, u, v)) return true;
			}
		}
		return false;
	}

	// Closest hit with t in (tMin, hit.t); hit.t must be set to the max distance first
	bool intersect(const Ray &ray, float tMin, TriangleHit &hit) const {
		if (nodes_.empty()) return false;
		glm::vec3 invDir = 1.0f / ray.direction;
		int stack[64];
		int top = 0;
		stack[top++] = 0;
		bool found = false;
		while (top > 0) {
			const BvhNode &node = nodes_[stack[--top]];
			if (!rayBox(ray.origin, invDir, node.boundsMin, node.boundsMax, tMin, hit.t)) continue;
			if (node.count == 0) {
				if (top < 62) {
					stack[top++] = node.firstOrLeft;
					stack[top++] = node.firstOrLeft + 1;
				}
				continue;
			}
			for (int i = node.firstOrLeft; i < node.firstOrLeft + node.count; ++i) {
				float t, u, v;
				if (rayTriangle(ray, triangles_[i], tMin, hit.t, t, u, v)) {
					hit.t = t;
					hit.triangle = i;
					hit.u = u;
					hit.v = v;
					found = true;
				}
			}
		}
		return found;
	}

private:
	// Fills node nodeIndex with triangles [first, first + count), splitting at the centroid
	// midpoint of the longest axis; both children are stored next to each other.
	void buildNode(int nodeIndex, int first, int count, std::vector<glm::vec3> &centroids) {
		glm::vec3 bmin(FLT_MAX), bmax(-FLT_MAX), cmin(FLT_MAX), cmax(-FLT_MAX);
		for (int i = first; i < first + count; ++i) {
			const RtTriangle &t = triangles_[i];
			bmin = glm::min(bmin, glm::min(t.p0, glm::min(t.p1, t.p2)));
			bmax = glm::max(bmax, glm::max(t.p0, glm::max(t.p1, t.p2)));
			cmin = glm::min(cmin, centroids[i]);
			cmax = glm::max(cmax, centroids[i]);
		}
		nodes_[nodeIndex].boundsMin = bmin;
		nodes_[nodeIndex].boundsMax = bmax;
		if (count <= 4) {
			nodes_[nodeIndex].firstOrLeft = first;
			nodes_[nodeIndex].count = count;
			return;
		}
		glm::vec3 extent = cmax - cmin;
		int axis = (extent.x > extent.y && extent.x > extent.z) ? 0 : (extent.y > extent.z ? 1 : 2);
		float split = 0.5f * (cmin[axis] + cmax[axis]);
		std::vector<int> order(count);
		std::iota(order.begin(), order.end(), first);
		int leftCount = static_cast<int>(std::partition(order.begin(), order.end(),
			[&](int i) { return centroids[i][axis] < split; }) - order.begin());
		if (leftCount == 0 || leftCount == count) {
			leftCount = count / 2;   // all on one side: split at the median instead
			std::nth_element(order.begin(), order.begin() + leftCount, order.end(),
				[&](int a, int b) { return centroids[a][axis] < centroids[b][axis]; });
		}
		std::vector<RtTriangle> sortedTris(count);
		std::vector<glm::vec3> sortedCentroids(count);
		for (int i = 0; i < count; ++i) {
			sortedTris[i] = triangles_[order[i]];
			sortedCentroids[i] = centroids[order[i]];
		}
		std::copy(sortedTris.begin(), sortedTris.end(), triangles_.begin() + first);
		std::copy(sortedCentroids.begin(), sortedCentroids.end(), centroids.begin() + first);
		int left = static_cast<int>(nodes_.size());
		nodes_.push_back(BvhNode());
		nodes_.push_back(BvhNode());
		nodes_[nodeIndex].firstOrLeft = left;
		nodes_[nodeIndex].count = 0;
		buildNode(left, first, leftCount, centroids);
		buildNode(left + 1, first + leftCount, count - leftCount, centroids);
	}

	std::vector<RtTriangle> triangles_;
	std::vector<BvhNode> nodes_;
};

// ---------------------------------------------------------------- random numbers

static float random01(unsigned int &state) {
	state ^= state << 13;
	state ^= state >> 17;
	state ^= state << 5;
	return (state >> 8) * (1.0f / 16777216.0f);
}

// Limits a colour's brightness, keeping its hue
static glm::vec3 clampBrightness(const glm::vec3 &c, float maxBrightness) {
	float brightness = std::max(c.r, std::max(c.g, c.b));
	return brightness > maxBrightness ? c * (maxBrightness / brightness) : c;
}

// Diffuse bounce direction around normal n, cosine-weighted (as in smallpt)
static glm::vec3 cosineSample(const glm::vec3 &n, unsigned int &rng) {
	float r1 = 2.0f * kPi * random01(rng), r2 = random01(rng), r2s = std::sqrt(r2);
	glm::vec3 u = glm::normalize(glm::cross(std::fabs(n.x) > 0.5f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0), n));
	glm::vec3 v = glm::cross(n, u);
	return glm::normalize(u * (std::cos(r1) * r2s) + v * (std::sin(r1) * r2s) + n * std::sqrt(1.0f - r2));
}

// ---------------------------------------------------------------- images and sky

// An 8-bit sRGB image kept on the CPU
struct CpuImage {
	int width = 0, height = 0, channels = 0;
	std::vector<unsigned char> pixels;

	bool load(const char *path) {
		unsigned char *data = stbi_load(path, &width, &height, &channels, 0);
		if (!data) {
			std::cerr << "Failed to load image for the path tracer: " << path << std::endl;
			return false;
		}
		pixels.assign(data, data + width * height * channels);
		stbi_image_free(data);
		return true;
	}

	// Linear colour (rgb) and alpha at a texture coordinate (v = 0 is the top row)
	glm::vec4 sample(glm::vec2 uv) const {
		if (pixels.empty()) return glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
		int x = glm::clamp(static_cast<int>(uv.x * width), 0, width - 1);
		int y = glm::clamp(static_cast<int>(uv.y * height), 0, height - 1);
		const unsigned char *p = &pixels[(y * width + x) * channels];
		glm::vec3 rgb = channels < 3 ? glm::vec3(p[0]) : glm::vec3(p[0], p[1], p[2]);
		float alpha = (channels == 2 || channels == 4) ? p[channels - 1] / 255.0f : 1.0f;
		return glm::vec4(glm::pow(rgb / 255.0f, glm::vec3(2.2f)), alpha);
	}
};

// One face of the sky cube: a corner, its two edges, and the matching texture coordinates
struct SkyFace {
	glm::vec3 corner, edgeU, edgeV;
	glm::vec2 uvCorner, uvEdgeU, uvEdgeV;
};

struct TraceCamera {
	glm::vec3 position, forward, up;
	float fovYDegrees, aspect;
};

// ---------------------------------------------------------------- path tracer

class PathTracer {
public:
	void setStaticScene(std::vector<RtTriangle> triangles) { staticBvh_.build(std::move(triangles)); reset(); }
	void setCharacter(std::vector<RtTriangle> triangles) { characterBvh_.build(std::move(triangles)); }
	void setTextures(std::vector<CpuImage> textures) { textures_ = std::move(textures); }
	// The light only reaches `range`: surfaces further away get no shadow ray and no bounce
	void setLight(glm::vec3 position, glm::vec3 intensity, float range) {
		lightPosition_ = position;
		lightIntensity_ = intensity;
		lightRange_ = range;
	}
	void setSky(CpuImage image, std::vector<SkyFace> faces, glm::vec3 shift) {
		sky_ = std::move(image);
		skyFaces_ = std::move(faces);
		skyShift_ = shift;
	}

	// Start accumulating again (after the camera or the character changed)
	void reset() {
		std::fill(sum_.begin(), sum_.end(), glm::vec3(0.0f));
		samples_ = 0;
	}

	// Adds one sample per pixel, using all CPU cores
	void renderFrame(const TraceCamera &camera) {
		int threadCount = std::max(1, static_cast<int>(std::thread::hardware_concurrency()));
		std::vector<std::thread> workers;
		for (int i = 0; i < threadCount; ++i) {
			workers.emplace_back(&PathTracer::renderRows, this, std::cref(camera), i, threadCount);
		}
		for (std::thread &worker : workers) worker.join();
		++samples_;
		for (size_t i = 0; i < sum_.size(); ++i) image_[i] = sum_[i] / float(samples_);
	}

	// Average of the samples so far, kTraceWidth x kTraceHeight, bottom row first
	const std::vector<glm::vec3> &image() const { return image_; }

private:
	struct Surface {
		glm::vec3 position, normal, faceNormal, albedo;
		bool onCharacter;   // rays leaving the character ignore it (see traceClosest)
	};

	// The character's see-through texels (alpha < 0.5) are skipped, as the shader's discard did
	bool transparentAt(const RtTriangle &tri, const TriangleHit &hit) const {
		if (tri.texture < 0 || textures_[tri.texture].channels != 4) return false;
		glm::vec2 uv = tri.t0 * (1.0f - hit.u - hit.v) + tri.t1 * hit.u + tri.t2 * hit.v;
		return textures_[tri.texture].sample(uv).a < 0.5f;
	}

	// includeCharacter is false for rays leaving the character: its outline is an inward-facing
	// shell around the body, which would otherwise block every ray from the inside
	bool traceClosest(const Ray &ray, bool includeCharacter, Surface &surface) const {
		TriangleHit best;
		best.t = 1e30f;
		const Bvh *bestBvh = staticBvh_.intersect(ray, kRayMin, best) ? &staticBvh_ : nullptr;
		float tMin = kRayMin;
		for (int tries = 0; includeCharacter && tries < 8; ++tries) {
			TriangleHit hit;
			hit.t = best.t;
			if (!characterBvh_.intersect(ray, tMin, hit)) break;
			if (!transparentAt(characterBvh_.triangle(hit.triangle), hit)) {
				best = hit;
				bestBvh = &characterBvh_;
				break;
			}
			tMin = hit.t + 1e-3f;
		}
		if (!bestBvh) return false;
		const RtTriangle &tri = bestBvh->triangle(best.triangle);
		float w = 1.0f - best.u - best.v;
		surface.position = ray.origin + ray.direction * best.t;
		surface.faceNormal = glm::normalize(glm::cross(tri.p1 - tri.p0, tri.p2 - tri.p0));
		surface.normal = glm::normalize(tri.n0 * w + tri.n1 * best.u + tri.n2 * best.v);
		// Use the flat normal if the smooth one faces the wrong way or is NaN (the gill tips have
		// zero-area triangles); a NaN bounce direction would make the ray search the whole BVH
		if (!(glm::dot(surface.normal, surface.faceNormal) > 0.0f)) surface.normal = surface.faceNormal;
		glm::vec2 uv = tri.t0 * w + tri.t1 * best.u + tri.t2 * best.v;
		surface.albedo = tri.texture >= 0 ? glm::vec3(textures_[tri.texture].sample(uv)) : tri.color;
		surface.onCharacter = bestBvh == &characterBvh_;
		return true;
	}

	// Any hit closer than maxT (shadow rays), skipping the character's see-through texels
	bool blocked(const Ray &ray, float maxT, bool includeCharacter) const {
		if (staticBvh_.occluded(ray, kRayMin, maxT)) return true;
		TriangleHit hit;
		float tMin = kRayMin;
		for (int tries = 0; includeCharacter && tries < 8; ++tries) {
			hit.t = maxT;
			if (!characterBvh_.intersect(ray, tMin, hit)) return false;
			if (!transparentAt(characterBvh_.triangle(hit.triangle), hit)) return true;
			tMin = hit.t + 1e-3f;
		}
		return false;
	}

	bool inLightRange(const glm::vec3 &position) const {
		glm::vec3 toLight = lightPosition_ - position;
		return glm::dot(toLight, toLight) < lightRange_ * lightRange_;
	}

	// Light from the point light, if nothing is in the way (diffuse surface). It fades
	// smoothly to zero at the range, so there is no hard edge.
	glm::vec3 directLight(const Surface &s) const {
		glm::vec3 toLight = lightPosition_ - s.position;
		float distance2 = glm::dot(toLight, toLight), distance = std::sqrt(distance2);
		float fade = 1.0f - std::pow(distance / lightRange_, 4.0f);
		if (fade <= 0.0f) return glm::vec3(0.0f);
		glm::vec3 wi = toLight / distance;
		float cosine = glm::dot(s.normal, wi);
		if (cosine <= 0.0f) return glm::vec3(0.0f);
		Ray shadow = {s.position + s.faceNormal * kSurfaceOffset, wi};
		// The light is inside the character's cap, so the character never blocks it
		if (blocked(shadow, distance, false)) return glm::vec3(0.0f);
		return s.albedo / kPi * lightIntensity_ * cosine / distance2 * (fade * fade);
	}

	// Background only (not a light). The sky cube is drawn shifted down by skyShift_
	// (box.vert): find where the ray leaves it
	glm::vec3 skyRadiance(const glm::vec3 &d) const {
		float exit = 1e30f;
		for (int axis = 0; axis < 3; ++axis) {
			if (std::fabs(d[axis]) < 1e-6f) continue;
			exit = std::min(exit, ((d[axis] > 0.0f ? 1.0f : -1.0f) - skyShift_[axis]) / d[axis]);
		}
		glm::vec3 p = d * exit + skyShift_;
		for (const SkyFace &face : skyFaces_) {
			glm::vec3 rel = p - face.corner;
			if (std::fabs(glm::dot(rel, glm::normalize(glm::cross(face.edgeU, face.edgeV)))) > 1e-3f) continue;
			float a = glm::dot(rel, face.edgeU) / glm::dot(face.edgeU, face.edgeU);
			float b = glm::dot(rel, face.edgeV) / glm::dot(face.edgeV, face.edgeV);
			return glm::vec3(sky_.sample(face.uvCorner + face.uvEdgeU * a + face.uvEdgeV * b));
		}
		return glm::vec3(0.0f);
	}

	// Light reaching surface s after bouncing off other surfaces: a random diffuse path of up to
	// kMaxBounces bounces, adding the point light's direct light at each surface it reaches
	glm::vec3 bouncedLight(Surface s, unsigned int &rng) const {
		glm::vec3 radiance(0.0f), throughput = s.albedo;
		for (int bounce = 1; bounce <= kMaxBounces; ++bounce) {
			Ray ray = {s.position + s.faceNormal * kSurfaceOffset, cosineSample(s.normal, rng)};
			bool fromCharacter = s.onCharacter;
			if (!traceClosest(ray, !fromCharacter, s) || !inLightRange(s.position)) break;
			radiance += clampBrightness(throughput * directLight(s), kBounceClamp);
			throughput *= s.albedo;
		}
		return radiance;
	}

	// Direct light at the first hit, plus bounced light averaged over several random paths,
	// so surfaces lit mostly by bounced light are less noisy
	glm::vec3 tracePath(Ray ray, unsigned int &rng) const {
		Surface s;
		if (!traceClosest(ray, true, s)) return skyRadiance(ray.direction);   // background seen directly
		if (!inLightRange(s.position)) return glm::vec3(0.0f);                // out of the light's reach
		glm::vec3 bounced(0.0f);
		for (int k = 0; k < kBounceSamples; ++k) {
			bounced += bouncedLight(s, rng);
		}
		return directLight(s) + bounced / float(kBounceSamples);
	}

	void renderRows(const TraceCamera &camera, int firstRow, int rowStep) {
		glm::vec3 right = glm::normalize(glm::cross(camera.forward, camera.up));
		glm::vec3 up = glm::cross(right, camera.forward);
		float tanHalf = std::tan(glm::radians(camera.fovYDegrees) * 0.5f);
		for (int y = firstRow; y < kTraceHeight; y += rowStep) {
			for (int x = 0; x < kTraceWidth; ++x) {
				unsigned int rng = (y * kTraceWidth + x) * 9781u + samples_ * 6271u + 1u;
				for (int warm = 0; warm < 4; ++warm) random01(rng);   // mix the seed
				float px = ((x + random01(rng)) / kTraceWidth * 2.0f - 1.0f) * tanHalf * camera.aspect;
				float py = ((y + random01(rng)) / kTraceHeight * 2.0f - 1.0f) * tanHalf;
				Ray ray = {camera.position, glm::normalize(camera.forward + right * px + up * py)};
				glm::vec3 c = tracePath(ray, rng);
				if (std::isfinite(c.r) && std::isfinite(c.g) && std::isfinite(c.b)) sum_[y * kTraceWidth + x] += c;
			}
		}
	}

	Bvh staticBvh_, characterBvh_;
	std::vector<CpuImage> textures_;
	CpuImage sky_;
	std::vector<SkyFace> skyFaces_;
	glm::vec3 skyShift_ = glm::vec3(0.0f);
	glm::vec3 lightPosition_ = glm::vec3(0.0f), lightIntensity_ = glm::vec3(0.0f);
	float lightRange_ = 1e30f;
	std::vector<glm::vec3> sum_ = std::vector<glm::vec3>(kTraceWidth * kTraceHeight, glm::vec3(0.0f));
	std::vector<glm::vec3> image_ = std::vector<glm::vec3>(kTraceWidth * kTraceHeight, glm::vec3(0.0f));
	int samples_ = 0;
};

#endif
