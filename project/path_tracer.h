// Minimal CPU path tracer, all in one file (in the spirit of smallpt). It renders the ground (calm
// water, a mirror) and the mushrooms, lit by point lights (inside the character's cap and under
// the lamp mushrooms)
// OpenGL draws the sky and the character, blended with this image using its coverage and depth. 
// Samples accumulate until reset() is called.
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

static const int kReflectionWidth = 320, kReflectionHeight = 240;   // traced water reflections (scaled up)
static const int kTraceWidth = 800;        // traced image size (scaled up to the window)
static const int kTraceHeight = 600;
static const int kMaxBounces = 1;          // diffuse bounces after the first hit
static const int kBounceSamples = 3;       // bounce paths averaged per pixel each frame (less noise, slower)
static const float kBounceClamp = 0.15f;   // max brightness of one bounced-light sample (no bright dots)
static const float kAmbientLight = 0.1f;   // same global ambient as the OpenGL shaders
static const float kGlowStrength = 1.65f;  // glowing caps, as glowStrength in mushroom.frag
static const int kSpillSize = 128;         // texels across the tile's baked spill map
static const float kWaterReflectance = 0.02f;  // water's reflection looking straight down (real water: 0.02),
                                               // rising to 1 at grazing angles (Fresnel)
// Under the water: a sandy seabed kSeabedDepth down, seen through the surface (refracted). The
// water absorbs light per unit travelled (red most) and scatters some back in its own colour.
static const float kWaterIor = 1.33f;
static const float kSeabedDepth = 10.0f;   // shallow: the character stands on it with its knees above the water
static const glm::vec3 kWaterAbsorption(0.06f, 0.025f, 0.015f);
static const glm::vec3 kWaterScatter(0.02f, 0.12f, 0.18f);   // linear
static const glm::vec3 kSeabedDark(0.22f, 0.17f, 0.1f);      // linear sand colours
static const glm::vec3 kSeabedLight(0.55f, 0.45f, 0.28f);
// Glints: sharp highlights of the lights on the rippled surface (added by the shaders)
static const float kGlintStrength = 0.5f;
static const float kGlintShininess = 300.0f;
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
	bool water = false;   // calm water: a mirror over its own colour
	float glow = 0.0f;    // how much the surface glows (mushroom caps), as in mushroom.frag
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
		source_.resize(triangles_.size());
		std::iota(source_.begin(), source_.end(), 0);
		nodes_.clear();
		if (triangles_.empty()) return;
		std::vector<glm::vec3> centroids(triangles_.size());
		for (size_t i = 0; i < triangles_.size(); ++i) {
			centroids[i] = (triangles_[i].p0 + triangles_[i].p1 + triangles_[i].p2) / 3.0f;
		}
		nodes_.push_back(BvhNode());
		buildNode(0, 0, static_cast<int>(triangles_.size()), centroids);
	}

	// Moves the triangles (the same ones, in the order given to build) and updates the boxes but
	// keeps the tree: much faster than build() for a mesh that only changes shape (the animated
	// character). Children are stored after their parent, so going backwards visits them first.
	void refit(const std::vector<RtTriangle> &triangles) {
		for (size_t i = 0; i < triangles_.size(); ++i) {
			triangles_[i] = triangles[source_[i]];
		}
		for (int n = static_cast<int>(nodes_.size()) - 1; n >= 0; --n) {
			BvhNode &node = nodes_[n];
			if (node.count > 0) {
				node.boundsMin = glm::vec3(FLT_MAX);
				node.boundsMax = glm::vec3(-FLT_MAX);
				for (int i = node.firstOrLeft; i < node.firstOrLeft + node.count; ++i) {
					const RtTriangle &t = triangles_[i];
					node.boundsMin = glm::min(node.boundsMin, glm::min(t.p0, glm::min(t.p1, t.p2)));
					node.boundsMax = glm::max(node.boundsMax, glm::max(t.p0, glm::max(t.p1, t.p2)));
				}
			} else {
				node.boundsMin = glm::min(nodes_[node.firstOrLeft].boundsMin, nodes_[node.firstOrLeft + 1].boundsMin);
				node.boundsMax = glm::max(nodes_[node.firstOrLeft].boundsMax, nodes_[node.firstOrLeft + 1].boundsMax);
			}
		}
	}

	size_t size() const { return triangles_.size(); }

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
		std::vector<int> sortedSource(count);
		for (int i = 0; i < count; ++i) {
			sortedTris[i] = triangles_[order[i]];
			sortedCentroids[i] = centroids[order[i]];
			sortedSource[i] = source_[order[i]];
		}
		std::copy(sortedTris.begin(), sortedTris.end(), triangles_.begin() + first);
		std::copy(sortedCentroids.begin(), sortedCentroids.end(), centroids.begin() + first);
		std::copy(sortedSource.begin(), sortedSource.end(), source_.begin() + first);
		int left = static_cast<int>(nodes_.size());
		nodes_.push_back(BvhNode());
		nodes_.push_back(BvhNode());
		nodes_[nodeIndex].firstOrLeft = left;
		nodes_[nodeIndex].count = 0;
		buildNode(left, first, leftCount, centroids);
		buildNode(left + 1, first + leftCount, count - leftCount, centroids);
	}

	std::vector<RtTriangle> triangles_;
	std::vector<int> source_;   // source_[i] = index, in the list given to build(), of triangles_[i]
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

// ---------------------------------------------------------------- images

// sRGB byte value -> linear, worked out once: pow() is slow and sample() runs for every textured hit
static const std::vector<float> kSrgbToLinear = [] {
	std::vector<float> table(256);
	for (int i = 0; i < 256; ++i) table[i] = std::pow(i / 255.0f, 2.2f);
	return table;
}();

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
		glm::vec3 rgb = channels < 3 ? glm::vec3(kSrgbToLinear[p[0]]) :
			glm::vec3(kSrgbToLinear[p[0]], kSrgbToLinear[p[1]], kSrgbToLinear[p[2]]);
		float alpha = (channels == 2 || channels == 4) ? p[channels - 1] / 255.0f : 1.0f;
		return glm::vec4(rgb, alpha);
	}
};

// Sand ripples and patches on the seabed (must match seabedAlbedo in ground.frag)
static glm::vec3 seabedAlbedo(glm::vec2 xz) {
	float ripple = std::sin(0.35f * xz.x + 1.5f * std::sin(0.11f * xz.y)) * std::sin(0.29f * xz.y + 1.2f * std::sin(0.13f * xz.x));
	float patches = std::sin(0.031f * xz.x) * std::sin(0.027f * xz.y);
	return glm::mix(kSeabedDark, kSeabedLight, glm::clamp(0.5f + 0.35f * ripple + 0.25f * patches, 0.0f, 1.0f));
}

// Fraction of light left after travelling `distance` through the water
static glm::vec3 waterTransmittance(float distance) {
	return glm::exp(-kWaterAbsorption * distance);
}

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

struct PointLight {
	glm::vec3 position, intensity;
	float range;   // the light fades out by this distance
};

class PathTracer {
public:
	void setStaticScene(std::vector<RtTriangle> triangles) { bvh_.build(std::move(triangles)); reset(); }
	// Triangles repeated on a grid, period.x apart along x and period.y apart along z, with
	// `copies` extra copies on each side. Only one copy is stored: rays are shifted instead.
	void setTiledScene(std::vector<RtTriangle> triangles, glm::vec2 period, glm::ivec2 copies) {
		tileBvh_.build(std::move(triangles));
		tilePeriod_ = period;
		tileOffsets_.clear();
		for (int i = -copies.x; i <= copies.x; ++i) {
			for (int k = -copies.y; k <= copies.y; ++k) {
				tileOffsets_.push_back(glm::vec3(i * period.x, 0.0f, k * period.y));
			}
		}
		reset();
	}
	// `point` moved by whole tile periods to be as close as possible to `near`
	// The baked spill map (kSpillSize², repeating with the tile) and the water's height
	void setSpill(const std::vector<glm::vec3> &map, float waterY) {
		spill_ = map;
		waterY_ = waterY;
	}
	glm::vec3 nearestCopy(const glm::vec3 &point, const glm::vec3 &near) const {
		if (tilePeriod_.x <= 0.0f || tilePeriod_.y <= 0.0f) return point;
		glm::vec3 d = point - near;
		d.x -= tilePeriod_.x * std::round(d.x / tilePeriod_.x);
		d.z -= tilePeriod_.y * std::round(d.z / tilePeriod_.y);
		return near + d;
	}
	void setTextures(std::vector<CpuImage> textures) { textures_ = std::move(textures); }
	// The light only reaches `range`: surfaces further away get no shadow ray and no bounce
	void setLight(glm::vec3 position, glm::vec3 intensity, float range) {
		lights_[0] = {position, intensity, range};
	}
	// Fixed lights (under the lamp mushrooms' caps), all with the same intensity and range
	// The character, for shadows only (camera rays don't see it; OpenGL draws it). Shadow rays to
	// the cap light ignore it for their last capLightClearance, as that light is inside its cap.
	// The sky, only seen in reflections (OpenGL draws the sky seen directly): the skybox image and
	// faces, the shift box.vert lowers it by, and box.frag's brightness
	void setSky(CpuImage image, std::vector<SkyFace> faces, glm::vec3 shift, float brightness) {
		sky_ = std::move(image);
		skyFaces_ = std::move(faces);
		skyShift_ = shift;
		skyBrightness_ = brightness;
	}
	// Turns directions in the traced scene into the world the OpenGL sky is drawn in (the scene
	// turns with the character, the sky doesn't)
	void setSkyRotation(const glm::mat3 &sceneToWorld) { skyRotation_ = sceneToWorld; }

	// Only the first call builds the tree; later poses just refit it.
	void setCharacter(std::vector<RtTriangle> triangles, float capLightClearance) {
		if (characterBvh_.size() == triangles.size()) {
			characterBvh_.refit(triangles);
		} else {
			characterBvh_.build(std::move(triangles));
		}
		capLightClearance_ = capLightClearance;
	}
	void setLampLights(const std::vector<glm::vec3> &positions, glm::vec3 intensity, float range) {
		lights_.resize(1);
		for (const glm::vec3 &position : positions) {
			lights_.push_back({position, intensity, range});
		}
	}

	// Start accumulating again (after the camera or the character changed)
	void reset() {
		std::fill(sum_.begin(), sum_.end(), glm::vec4(0.0f));
		std::fill(depthSum_.begin(), depthSum_.end(), 0.0f);
		std::fill(waterSum_.begin(), waterSum_.end(), glm::vec4(0.0f));
		std::fill(underSum_.begin(), underSum_.end(), glm::vec3(0.0f));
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
		for (size_t i = 0; i < sum_.size(); ++i) {
			float traced = sum_[i].a;   // samples that hit the ground or a mushroom
			image_[i] = traced > 0.0f ? glm::vec4(glm::vec3(sum_[i]) / traced, traced / samples_) : glm::vec4(0.0f);
			depth_[i] = traced > 0.0f ? depthSum_[i] / traced : 0.0f;
			float water = waterSum_[i].a;
			water_[i] = water > 0.0f ? glm::vec4(glm::vec3(waterSum_[i]) / water, water / traced) : glm::vec4(0.0f);
			under_[i] = water > 0.0f ? underSum_[i] / water : glm::vec3(0.0f);
		}
	}

	// Average of the samples so far, kTraceWidth x kTraceHeight, bottom row first
	// rgb = light, a = fraction of the pixel covered by traced surfaces (the rest shows the sky)
	const std::vector<glm::vec4> &image() const { return image_; }
	// Distance of the traced surfaces along the view direction, for depth testing in OpenGL
	const std::vector<float> &depth() const { return depth_; }
	// Per pixel: rgb = average flat-water reflection, a = fraction of the traced samples that hit
	// the water (display.frag ripples the reflection with it)
	const std::vector<glm::vec4> &water() const { return water_; }
	// Per pixel: average of what is seen through the flat water (the seabed and the water's colour)
	const std::vector<glm::vec3> &underwater() const { return under_; }

	// Shadow ray through the traced scene: true if nothing is between the two points
	bool visible(const glm::vec3 &from, const glm::vec3 &to) const {
		glm::vec3 toPoint = to - from;
		float distance = glm::length(toPoint);
		Ray ray = {from, toPoint / distance};
		return !occluded(ray, distance);
	}

	// Linear direct irradiance divided by pi. The raster shader supplies the plank albedo.
	// Each point on the emitter gets its own finite shadow ray through both BVHs.
	glm::vec3 plankLighting(const glm::vec3 &position) const {
		Surface s;
		s.position = position;
		s.normal = s.faceNormal = glm::vec3(0, 1, 0);
		s.albedo = glm::vec3(1);
		glm::vec3 sum(0);
		for (const PointLight &light : lights_) {
			const float radius = &light == &lights_[0] ? 12.0f : 9.0f;
			glm::vec3 delta = lightPosition(light, position) - position;
			if (glm::dot(delta, delta) >= (light.range + radius) * (light.range + radius)) continue;
			for (const glm::vec3 &offset : diskSamples())
				sum += lightFrom(light, s, radius * offset);
		}
		return sum / float(diskSamples().size());
	}

	// For OpenGL's water: per pixel, what a mirror at height waterHeight reflects (the sky, the
	// traced mushrooms and the character; black where the camera ray misses the water). Not
	// accumulated: each call replaces the last, using all CPU cores. With skipTracedPixels, pixels
	// fully covered by the path-traced image are left black.
	void renderWaterReflections(const TraceCamera &camera, float waterHeight, bool skipTracedPixels) {
		int threadCount = std::max(1, static_cast<int>(std::thread::hardware_concurrency()));
		std::vector<std::thread> workers;
		for (int i = 0; i < threadCount; ++i) {
			workers.emplace_back(&PathTracer::renderReflectionRows, this, std::cref(camera), waterHeight, skipTracedPixels, i, threadCount);
		}
		for (std::thread &worker : workers) worker.join();
	}
	// kReflectionWidth x kReflectionHeight linear HDR colour, bottom row first
	const std::vector<glm::vec3> &waterReflections() const { return reflections_; }

private:
	// Equal-area rings with golden-angle spacing keep the samples stable between frames.
	static const std::vector<glm::vec3> &diskSamples() {
		static const std::vector<glm::vec3> samples = [] {
			std::vector<glm::vec3> points;
			const int count = 16;
			for (int i = 0; i < count; ++i) {
				float r = std::sqrt((i + 0.5f) / count);
				float a = i * 2.39996323f;
				points.emplace_back(r * std::cos(a), 0.0f, r * std::sin(a));
			}
			return points;
		}();
		return samples;
	}

	struct WaterSample {
		bool hit = false;
		glm::vec3 reflection = glm::vec3(0.0f);   // what the flat mirror shows
		glm::vec3 under = glm::vec3(0.0f);        // what is seen through the flat surface
	};

	struct Surface {
		glm::vec3 position, normal, faceNormal, albedo;
		float glow = 0.0f;
		bool water = false;
		bool character = false;
	};

	// includeCharacter: only reflections see the character (OpenGL draws it everywhere else)
	bool traceClosest(const Ray &ray, Surface &surface, bool includeCharacter = false) const {
		TriangleHit best;
		best.t = 1e30f;
		const Bvh *hitBvh = nullptr;
		if (bvh_.intersect(ray, kRayMin, best)) hitBvh = &bvh_;
		for (const glm::vec3 &offset : tileOffsets_) {
			Ray local = {ray.origin - offset, ray.direction};
			if (tileBvh_.intersect(local, kRayMin, best)) hitBvh = &tileBvh_;
		}
		if (includeCharacter && characterHit(ray, best.t, best)) hitBvh = &characterBvh_;
		if (hitBvh == nullptr) return false;
		const RtTriangle &tri = hitBvh->triangle(best.triangle);
		float w = 1.0f - best.u - best.v;
		surface.position = ray.origin + ray.direction * best.t;
		surface.faceNormal = glm::normalize(glm::cross(tri.p1 - tri.p0, tri.p2 - tri.p0));
		surface.normal = glm::normalize(tri.n0 * w + tri.n1 * best.u + tri.n2 * best.v);
		// Use the flat normal if the smooth one faces the wrong way or is NaN (the gill tips have
		// zero-area triangles); a NaN bounce direction would make the ray search the whole BVH
		if (!(glm::dot(surface.normal, surface.faceNormal) > 0.0f)) surface.normal = surface.faceNormal;
		glm::vec2 uv = tri.t0 * w + tri.t1 * best.u + tri.t2 * best.v;
		surface.albedo = tri.texture >= 0 ? glm::vec3(textures_[tri.texture].sample(uv)) : tri.color;
		// Glowing caps: their own cap colour, with the texture's brightness as detail (as mushroom.frag)
		if (tri.texture == 0 && tri.glow > 0.0f)
			surface.albedo = tri.color * (0.32f + 1.8f * glm::dot(surface.albedo, glm::vec3(0.25f, 0.55f, 0.20f)));
		surface.water = tri.water;
		surface.glow = tri.glow;
		surface.character = hitBvh == &characterBvh_;
		if (surface.character) surface.normal = surface.faceNormal;   // its traced copy has no normals
		return true;
	}

	// Any hit before maxT, in the fixed scene or any tile copy
	bool occluded(const Ray &ray, float maxT) const {
		if (bvh_.occluded(ray, kRayMin, maxT)) return true;
		for (const glm::vec3 &offset : tileOffsets_) {
			Ray local = {ray.origin - offset, ray.direction};
			if (tileBvh_.occluded(local, kRayMin, maxT)) return true;
		}
		return false;
	}

	// Closest opaque hit on the character before maxT. See-through texels (alpha < 0.5, discarded
	// by bot.frag too) let the ray pass, so it keeps looking behind them.
	bool characterHit(const Ray &ray, float maxT, TriangleHit &result) const {
		float tMin = kRayMin;
		for (int tries = 0; tries < 8 && tMin < maxT; ++tries) {
			TriangleHit hit;
			hit.t = maxT;
			if (!characterBvh_.intersect(ray, tMin, hit)) return false;
			const RtTriangle &tri = characterBvh_.triangle(hit.triangle);
			glm::vec2 uv = tri.t0 * (1.0f - hit.u - hit.v) + tri.t1 * hit.u + tri.t2 * hit.v;
			if (tri.texture < 0 || textures_[tri.texture].sample(uv).a >= 0.5f) {
				result = hit;
				return true;
			}
			tMin = hit.t + 1e-3f;
		}
		return false;
	}

	bool characterBlocks(const Ray &ray, float maxT) const {
		TriangleHit hit;
		return characterHit(ray, maxT, hit);
	}

	// The sky in direction d (scene space), as light that the display shows exactly as OpenGL
	// shows the sky: box.frag outputs brightness x texel with no tone mapping, so undo display.frag's
	glm::vec3 skyRadiance(const glm::vec3 &d) const {
		glm::vec3 dir = skyRotation_ * d;
		float exit = 1e30f;
		for (int axis = 0; axis < 3; ++axis) {
			if (std::fabs(dir[axis]) < 1e-6f) continue;
			exit = std::min(exit, ((dir[axis] > 0.0f ? 1.0f : -1.0f) - skyShift_[axis]) / dir[axis]);
		}
		glm::vec3 p = dir * exit + skyShift_;
		for (const SkyFace &face : skyFaces_) {
			glm::vec3 rel = p - face.corner;
			if (std::fabs(glm::dot(rel, glm::normalize(glm::cross(face.edgeU, face.edgeV)))) > 1e-3f) continue;
			float a = glm::dot(rel, face.edgeU) / glm::dot(face.edgeU, face.edgeU);
			float b = glm::dot(rel, face.edgeV) / glm::dot(face.edgeV, face.edgeV);
			glm::vec3 shown = glm::vec3(sky_.sample(face.uvCorner + face.uvEdgeU * a + face.uvEdgeV * b)) *
				std::pow(skyBrightness_, 2.2f);                      // linear value of brightness x texel
			return shown / glm::max(glm::vec3(1.0f) - shown, glm::vec3(1e-3f));   // undo v / (1 + v)
		}
		return glm::vec3(0.0f);
	}

	// Flat water: a mirror, mixed by Fresnel (Schlick) with what is seen through it. reflection
	// and under are set to the two parts, before mixing (display.frag ripples them).
	glm::vec3 waterColor(const Ray &ray, const Surface &s, glm::vec3 &reflection, glm::vec3 &under) const {
		under = underwaterColor(ray.direction, s);
		float cosine = std::max(-glm::dot(ray.direction, s.normal), 0.0f);
		float fresnel = kWaterReflectance + (1.0f - kWaterReflectance) * std::pow(1.0f - cosine, 5.0f);
		Ray reflected = {s.position + s.faceNormal * kSurfaceOffset, glm::reflect(ray.direction, s.normal)};
		reflection = reflectedColor(reflected);
		return glm::mix(under, reflection, fresnel);
	}

	// Seen through the flat surface at s: the seabed (refracted), dimmed by the water, plus the
	// light the water scatters back. Each light's shadow is tested once, at the surface.
	glm::vec3 underwaterColor(const glm::vec3 &direction, const Surface &s) const {
		glm::vec3 refracted = glm::refract(direction, glm::vec3(0.0f, 1.0f, 0.0f), 1.0f / kWaterIor);
		float pathLength = kSeabedDepth / std::max(-refracted.y, 1e-3f);
		glm::vec3 seabed = s.position + refracted * pathLength;
		glm::vec3 surfaceLight(kAmbientLight);
		glm::vec3 seabedLight = kAmbientLight * waterTransmittance(kSeabedDepth);
		for (const PointLight &light : lights_) addWaterLight(light, s.position, seabed, surfaceLight, seabedLight);
		glm::vec3 through = waterTransmittance(pathLength);
		return 0.26f * spillAt(s.position) + seabedAlbedo(glm::vec2(seabed.x, seabed.z)) * seabedLight * through +
			kWaterScatter * surfaceLight * (glm::vec3(1.0f) - through);
	}

	// Glow cast by the mushroom caps onto low surfaces, from the spill map, fading out 58 above the water
	glm::vec3 spillAt(const glm::vec3 &p) const {
		if (spill_.empty() || tilePeriod_.x <= 0.0f || p.y > waterY_ + 58.0f) return glm::vec3(0.0f);
		glm::vec2 uv = glm::fract(glm::vec2(p.x, p.z) / tilePeriod_) * float(kSpillSize) - 0.5f;
		glm::vec2 f = glm::fract(uv);
		int x = int(std::floor(uv.x)) + kSpillSize, y = int(std::floor(uv.y)) + kSpillSize;
		auto row = [&](int j) {
			int i = (j % kSpillSize) * kSpillSize;
			return glm::mix(spill_[i + x % kSpillSize], spill_[i + (x + 1) % kSpillSize], f.x);
		};
		return glm::mix(row(y), row(y + 1), f.y) * (1.0f - glm::smoothstep(0.0f, 58.0f, p.y - waterY_));
	}

	// Moonlight from a fixed direction, as in mushroom.frag / bot.frag
	static glm::vec3 moonlight(const Surface &s) {
		float cosine = std::max(0.0f, glm::dot(s.normal, glm::normalize(glm::vec3(-0.45f, 0.74f, 0.5f))));
		return cosine * (s.character ? glm::vec3(0.18f, 0.36f, 0.52f) : glm::vec3(0.07f, 0.22f, 0.32f));
	}

	// One light's diffuse light on the water surface at p and on the seabed below it, if nothing
	// is between p and the light. On the way down to the seabed the water absorbs some of it.
	void addWaterLight(const PointLight &light, const glm::vec3 &p, const glm::vec3 &seabed,
		glm::vec3 &surfaceLight, glm::vec3 &seabedLight) const {
		glm::vec3 position = nearestCopy(light.position, p);
		glm::vec3 toLight = position - p;
		float distance2 = glm::dot(toLight, toLight), distance = std::sqrt(distance2);
		if (distance >= light.range || toLight.y <= 0.0f) return;
		glm::vec3 wi = toLight / distance;
		Ray shadow = {p + glm::vec3(0.0f, kSurfaceOffset, 0.0f), wi};
		if (occluded(shadow, distance)) return;
		float characterMaxT = &light == &lights_[0] ? distance - capLightClearance_ : distance;
		if (characterBlocks(shadow, characterMaxT)) return;
		surfaceLight += diffuseLight(light, toLight);
		glm::vec3 seabedToLight = position - seabed;
		float cosine = seabedToLight.y / glm::length(seabedToLight);
		seabedLight += diffuseLight(light, seabedToLight) * waterTransmittance(kSeabedDepth / std::max(cosine, 0.1f));
	}

	// Lambertian light from a point light on an upward-facing point toLight away (brdf = 1 / pi),
	// fading out by its range as in ground.frag
	static glm::vec3 diffuseLight(const PointLight &light, const glm::vec3 &toLight) {
		float distance2 = glm::dot(toLight, toLight);
		float fade = std::max(1.0f - distance2 * distance2 / std::pow(light.range, 4.0f), 0.0f);
		float cosine = std::max(toLight.y / std::sqrt(distance2), 0.0f);
		return light.intensity / kPi * cosine / distance2 * (fade * fade);
	}

	// Where `light` is as seen from p: the lamps repeat with the tiles, the character's cap light (lights_[0]) does not
	glm::vec3 lightPosition(const PointLight &light, const glm::vec3 &p) const {
		return &light == &lights_[0] ? light.position : nearestCopy(light.position, p);
	}

	// What a reflection shows: the sky, the character, or a surface with direct light only
	glm::vec3 reflectedColor(const Ray &ray) const {
		Surface hit;
		if (!traceClosest(ray, hit, true)) return skyRadiance(ray.direction);
		if (hit.character) return characterColor(hit);
		return hit.albedo * (moonlight(hit) + spillAt(hit.position) + kAmbientLight + hit.glow * kGlowStrength) +
			directLightAll(hit, true);
	}

	// The character shaded as bot.frag does: ambient plus each light, unshadowed and not divided by pi
	glm::vec3 characterColor(const Surface &s) const {
		glm::vec3 light = moonlight(s) + kAmbientLight;
		glm::vec3 texel = glm::pow(s.albedo, glm::vec3(1.0f / 2.2f));
		light += glm::smoothstep(0.08f, 0.38f, texel.g - texel.r) * glm::vec3(0.5f, 1.7f, 2.1f);   // cyan cap pigment
		for (const PointLight &l : lights_) {
			glm::vec3 toLight = lightPosition(l, s.position) - s.position;
			float distance2 = std::max(glm::dot(toLight, toLight), 1.0f);
			float fade = 1.0f - distance2 * distance2 / (l.range * l.range * l.range * l.range);
			if (fade <= 0.0f) continue;
			light += l.intensity * std::max(glm::dot(s.normal, glm::normalize(toLight)), 0.0f) / distance2 * (fade * fade);
		}
		return s.albedo * light;
	}

	bool inLightRange(const glm::vec3 &position) const {
		for (const PointLight &light : lights_) {
			glm::vec3 toLight = nearestCopy(light.position, position) - position;
			if (glm::dot(toLight, toLight) < light.range * light.range) return true;
		}
		return false;
	}

	// Roughly how bright a light is at `position` (ignoring shadows), used to pick which light to sample
	float lightWeight(const PointLight &light, const glm::vec3 &position) const {
		glm::vec3 toLight = nearestCopy(light.position, position) - position;
		float distance2 = std::max(glm::dot(toLight, toLight), 1.0f);
		float fade = 1.0f - distance2 * distance2 / (light.range * light.range * light.range * light.range);
		if (fade <= 0.0f) return 0.0f;
		return (light.intensity.r + light.intensity.g + light.intensity.b) * fade * fade / distance2;
	}

	// One shadow ray per call: picks one light, brighter ones more often, and divides by the
	// chance of picking it so the average comes out the same as adding up every light
	glm::vec3 directLight(const Surface &s, unsigned int &rng) const {
		float total = 0.0f;
		for (const PointLight &light : lights_) total += lightWeight(light, s.position);
		if (total <= 0.0f) return glm::vec3(0.0f);
		float pick = random01(rng) * total;
		const PointLight *chosen = nullptr;
		float chosenWeight = 0.0f;
		for (const PointLight &light : lights_) {
			float weight = lightWeight(light, s.position);
			if (weight <= 0.0f) continue;
			chosen = &light;
			chosenWeight = weight;
			pick -= weight;
			if (pick <= 0.0f) break;
		}
		return lightFrom(*chosen, s) * (total / chosenWeight);
	}

	// Every light in range, one shadow ray each: no noise from picking a light (used at the first hit)
	// soft: shadows with soft edges, from shadow rays to points 5 either side of each light
	glm::vec3 directLightAll(const Surface &s, bool soft = false) const {
		glm::vec3 sum(0.0f);
		for (const PointLight &light : lights_) {
			if (!soft) {
				sum += lightFrom(light, s);
				continue;
			}
			glm::vec3 delta = lightPosition(light, s.position) - s.position;
			if (glm::dot(delta, delta) > (light.range + 6.0f) * (light.range + 6.0f)) continue;
			// A lamp already has two lights across its cap, so two offsets each give it four samples
			glm::vec3 z(0.0f, 0.0f, 5.0f);
			glm::vec3 pair = lightFrom(light, s, z) + lightFrom(light, s, -z);
			if (&light == &lights_[0]) {
				glm::vec3 x(5.0f, 0.0f, 0.0f);
				sum += 0.25f * (pair + lightFrom(light, s, x) + lightFrom(light, s, -x));
			} else {
				sum += 0.5f * pair;
			}
		}
		return sum;
	}

	// Light from one point light, if nothing is in the way (diffuse surface). It fades
	// smoothly to zero at the range, so there is no hard edge.
	glm::vec3 lightFrom(const PointLight &light, const Surface &s, const glm::vec3 &offset = glm::vec3(0.0f)) const {
		glm::vec3 toLight = lightPosition(light, s.position) + offset - s.position;
		float distance2 = glm::dot(toLight, toLight), distance = std::sqrt(distance2);
		float fade = 1.0f - std::pow(distance / light.range, 4.0f);
		if (fade <= 0.0f) return glm::vec3(0.0f);
		glm::vec3 wi = toLight / distance;
		float cosine = glm::dot(s.normal, wi);
		if (cosine <= 0.0f) return glm::vec3(0.0f);
		Ray shadow = {s.position + s.faceNormal * kSurfaceOffset, wi};
		if (occluded(shadow, distance)) return glm::vec3(0.0f);
		float characterMaxT = &light == &lights_[0] ? distance - capLightClearance_ : distance;
		if (characterBlocks(shadow, characterMaxT)) return glm::vec3(0.0f);
		return s.albedo / kPi * light.intensity * cosine / distance2 * (fade * fade);
	}

	// Light reaching surface s after bouncing off other surfaces: a random diffuse path of up to
	// kMaxBounces bounces, adding the point light's direct light at each surface it reaches
	glm::vec3 bouncedLight(Surface s, unsigned int &rng) const {
		glm::vec3 radiance(0.0f), throughput = s.albedo;
		for (int bounce = 1; bounce <= kMaxBounces; ++bounce) {
			Ray ray = {s.position + s.faceNormal * kSurfaceOffset, cosineSample(s.normal, rng)};
			if (!traceClosest(ray, s) || !inLightRange(s.position)) break;
			radiance += clampBrightness(throughput * directLight(s, rng), kBounceClamp);
			throughput *= s.albedo;
		}
		return radiance;
	}

	// Direct light at the first hit, plus bounced light averaged over several random paths,
	// so surfaces lit mostly by bounced light are less noisy
	// distance is set to how far away the surface is, or -1 where the sky is seen (OpenGL draws it)
	// water: what the water shows where the ray hits it (hit = false elsewhere)
	glm::vec3 tracePath(Ray ray, unsigned int &rng, float &distance, WaterSample &water) const {
		Surface s;
		distance = -1.0f;
		water = WaterSample();
		if (!traceClosest(ray, s)) return glm::vec3(0.0f);
		distance = glm::length(s.position - ray.origin);
		if (s.water) {                                                        // no bounces: the reflection is enough
			water.hit = true;
			return waterColor(ray, s, water.reflection, water.under);
		}
		glm::vec3 ambient = s.albedo * (moonlight(s) + spillAt(s.position) + kAmbientLight + s.glow * kGlowStrength);   // with its own glow
		if (!inLightRange(s.position)) return ambient;                        // out of the light's reach
		glm::vec3 bounced(0.0f);
		for (int k = 0; k < kBounceSamples; ++k) {
			bounced += bouncedLight(s, rng);
		}
		return ambient + directLightAll(s) + bounced / float(kBounceSamples);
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
				float distance;
				WaterSample water;
				glm::vec3 c = tracePath(ray, rng, distance, water);
				if (distance < 0.0f || !(std::isfinite(c.r) && std::isfinite(c.g) && std::isfinite(c.b))) continue;
				sum_[y * kTraceWidth + x] += glm::vec4(c, 1.0f);
				if (water.hit) {
					waterSum_[y * kTraceWidth + x] += glm::vec4(water.reflection, 1.0f);
					underSum_[y * kTraceWidth + x] += water.under;
				}
				depthSum_[y * kTraceWidth + x] += distance * glm::dot(ray.direction, camera.forward);
			}
		}
	}

	void renderReflectionRows(const TraceCamera &camera, float waterHeight, bool skipTracedPixels, int firstRow, int rowStep) {
		const glm::vec3 up(0.0f, 1.0f, 0.0f);
		glm::vec3 right = glm::normalize(glm::cross(camera.forward, camera.up));
		glm::vec3 cameraUp = glm::cross(right, camera.forward);
		float tanHalf = std::tan(glm::radians(camera.fovYDegrees) * 0.5f);
		for (int y = firstRow; y < kReflectionHeight; y += rowStep) {
			for (int x = 0; x < kReflectionWidth; ++x) {
				float px = ((x + 0.5f) / kReflectionWidth * 2.0f - 1.0f) * tanHalf * camera.aspect;
				float py = ((y + 0.5f) / kReflectionHeight * 2.0f - 1.0f) * tanHalf;
				glm::vec3 direction = glm::normalize(camera.forward + right * px + cameraUp * py);
				float t = (waterHeight - camera.position.y) / direction.y;
				glm::vec3 c(0.0f);
				int tracedPixel = (y * kTraceHeight / kReflectionHeight) * kTraceWidth + x * kTraceWidth / kReflectionWidth;
				bool traced = skipTracedPixels && image_[tracedPixel].a >= 1.0f;
				if (!traced && direction.y < 0.0f && t > 0.0f) {
					glm::vec3 point = camera.position + direction * t;
					c = reflectedColor({point + up * kSurfaceOffset, glm::reflect(direction, up)});
					if (!(std::isfinite(c.r) && std::isfinite(c.g) && std::isfinite(c.b))) c = glm::vec3(0.0f);
				}
				reflections_[y * kReflectionWidth + x] = c;
			}
		}
	}

	Bvh bvh_;
	// Tiled part of the scene: one copy, traced at each offset. Lights repeat with the tiles too
	// (their ranges must be under half a period, so only the nearest copy of each can reach).
	Bvh tileBvh_;
	Bvh characterBvh_;
	CpuImage sky_;
	std::vector<SkyFace> skyFaces_;
	glm::vec3 skyShift_ = glm::vec3(0.0f);
	float skyBrightness_ = 1.0f;
	glm::mat3 skyRotation_ = glm::mat3(1.0f);
	float capLightClearance_ = 0.0f;
	glm::vec2 tilePeriod_ = glm::vec2(0.0f);
	std::vector<glm::vec3> spill_;
	float waterY_ = 0.0f;
	std::vector<glm::vec3> tileOffsets_;
	std::vector<CpuImage> textures_;
	// lights_[0] is the cap light; the rest are the lamp lights
	std::vector<PointLight> lights_ = std::vector<PointLight>(1, {glm::vec3(0.0f), glm::vec3(0.0f), 1e30f});
	// Per pixel: summed light (rgb) and number of traced samples (a); summed view depth
	std::vector<glm::vec4> sum_ = std::vector<glm::vec4>(kTraceWidth * kTraceHeight, glm::vec4(0.0f));
	std::vector<float> depthSum_ = std::vector<float>(kTraceWidth * kTraceHeight, 0.0f);
	std::vector<glm::vec4> image_ = std::vector<glm::vec4>(kTraceWidth * kTraceHeight, glm::vec4(0.0f));
	std::vector<float> depth_ = std::vector<float>(kTraceWidth * kTraceHeight, 0.0f);
	// Per pixel: summed water reflection (rgb) and number of samples that hit the water (a)
	std::vector<glm::vec4> waterSum_ = std::vector<glm::vec4>(kTraceWidth * kTraceHeight, glm::vec4(0.0f));
	std::vector<glm::vec4> water_ = std::vector<glm::vec4>(kTraceWidth * kTraceHeight, glm::vec4(0.0f));
	std::vector<glm::vec3> underSum_ = std::vector<glm::vec3>(kTraceWidth * kTraceHeight, glm::vec3(0.0f));
	std::vector<glm::vec3> under_ = std::vector<glm::vec3>(kTraceWidth * kTraceHeight, glm::vec3(0.0f));
	int samples_ = 0;
	std::vector<glm::vec3> reflections_ = std::vector<glm::vec3>(kReflectionWidth * kReflectionHeight, glm::vec3(0.0f));
};

#endif
