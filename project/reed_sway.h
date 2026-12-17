// Reeds pushed aside by the character, springing back with a sway when it leaves. Keeps the
// character's recent positions, each weighted by a damped spring's response to a push that long
// ago; mushroom.vert sums the pushes from those positions with these weights. Standing still in
// the reeds the weights add up to 1 (a steady lean); after leaving they swing and die away.
#ifndef PROJECT_REED_SWAY_H
#define PROJECT_REED_SWAY_H

#include <glm/glm.hpp>

#include <cmath>
#include <deque>
#include <vector>

struct ReedSway {
	static const int kSamples = 60;                 // must match kReedTrail in mushroom.vert
	static constexpr float kInterval = 1.0f / 30.0f;  // seconds between samples (2 s of history)
	static constexpr float kFrequency = 2.0f * 3.14159265f * 1.2f;   // sway, radians per second
	static constexpr float kDamping = 0.3f;         // fraction of critical damping

	// Positions along the character's path without the jumps of wrapping to the first tile,
	// newest first, with the time each was taken
	struct Sample {
		glm::vec2 position;
		float time;
	};
	std::deque<Sample> trail;
	glm::vec2 unwrapped = glm::vec2(0.0f);
	glm::vec2 lastScene = glm::vec2(0.0f);
	float nextSampleTime = 0.0f;
	float period;

	ReedSway(glm::vec2 start, float tilePeriod, float now)
		: unwrapped(start), lastScene(start), nextSampleTime(now), period(tilePeriod) {
		for (int i = 0; i < kSamples; ++i) trail.push_back({start, now - i * kInterval});
	}

	// The character is at `scene` (scene space x, z, wrapped to the first tile) at time `now`
	void update(glm::vec2 scene, float now) {
		glm::vec2 step = scene - lastScene;
		step -= period * glm::round(step / period);   // undo a wrap
		unwrapped += step;
		lastScene = scene;
		while (now >= nextSampleTime) {
			trail.push_front({unwrapped, nextSampleTime});
			trail.pop_back();
			nextSampleTime += kInterval;
		}
	}

	// For mushroom.vert: per sample, its x, z in scene space (relative to where the character is
	// drawn now) and its weight
	std::vector<glm::vec3> uniforms(float now) const {
		std::vector<glm::vec3> result;
		for (const Sample &s : trail) {
			glm::vec2 p = lastScene + (s.position - unwrapped);
			result.push_back(glm::vec3(p.x, p.y, response(now - s.time) * kInterval));
		}
		return result;
	}

	// How far a damped spring has moved `age` seconds after a unit push (its integral is 1)
	static float response(float age) {
		float damped = kFrequency * std::sqrt(1.0f - kDamping * kDamping);
		return kFrequency * kFrequency / damped * std::exp(-kDamping * kFrequency * age) * std::sin(damped * age);
	}
};

#endif
