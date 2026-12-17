// Fireflies flocking over the water (as on the scene branch): one population in scene space that
// repeats with the tiles. Each fly keeps apart from close neighbours, steers towards and matches
// the velocity of those further out, and wanders; soft bounds keep it between heights 56 and 132.
#ifndef PROJECT_SWARM_H
#define PROJECT_SWARM_H

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

struct Swarm {
	struct Fly {
		glm::vec3 position, velocity;
	};
	static const int kFlies = 192;
	static constexpr float kStep = 1.0f / 60.0f;   // simulation time step, seconds
	std::vector<Fly> flies;
	std::vector<glm::vec3> nextVelocity;
	float period;   // the tile size: the flock wraps around it
	float elapsed = 0.0f, pending = 0.0f;

	explicit Swarm(float tileSize) : period(tileSize) {
		std::mt19937 rng(815);
		std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
		glm::vec3 centre(0.0f);
		for (int i = 0; i < kFlies; ++i) {
			// Groups of 12 start around a random centre; two groups start near the boardwalk's start
			if (i % 12 == 0) centre = glm::vec3(unit(rng) * 400.0f, 86.0f + unit(rng) * 32.0f, unit(rng) * 400.0f);
			if (i == 0 || i == 12) centre = glm::vec3(i == 0 ? -86.0f : 94.0f, 78.0f, -70.0f);
			glm::vec3 p = centre + glm::vec3(unit(rng) * 39.0f, unit(rng) * 12.0f, unit(rng) * 39.0f);
			flies.push_back({p, glm::vec3(18.0f * unit(rng), 4.0f * unit(rng), 16.0f)});
		}
		nextVelocity.resize(flies.size());
	}

	// The shortest offset d between two points, across the tile wrap
	glm::vec3 wrap(glm::vec3 d) const {
		d.x -= period * std::round(d.x / period);
		d.z -= period * std::round(d.z / period);
		return d;
	}

	void update(float seconds) {
		pending += std::min(seconds, 0.1f);
		while (pending >= kStep) {
			pending -= kStep;
			elapsed += kStep;
			for (int i = 0; i < kFlies; ++i) nextVelocity[i] = steer(i);
			for (int i = 0; i < kFlies; ++i) {
				flies[i].velocity = nextVelocity[i];
				flies[i].position = wrap(flies[i].position + nextVelocity[i] * kStep);
			}
		}
	}

private:
	glm::vec3 steer(int i) const {
		const Fly &f = flies[i];
		float phase = elapsed * 0.91f + i * 2.39f;
		glm::vec3 force(10.0f * std::cos(phase), 8.0f * std::sin(phase * 1.6f), 10.0f * std::sin(phase));   // wander
		glm::vec3 separation(0.0f), cohesion(0.0f), alignment(0.0f);
		int count = 0;
		for (int j = 0; j < kFlies; ++j) {
			if (i == j) continue;
			glm::vec3 d = wrap(flies[j].position - f.position);
			float d2 = glm::dot(d, d);
			if (d2 > 72.0f * 72.0f) continue;
			cohesion += d;
			alignment += flies[j].velocity - f.velocity;
			if (d2 < 18.0f * 18.0f) separation -= d * (1.0f - d2 / 324.0f);
			++count;
		}
		if (count > 0) force += separation * 2.6f + (cohesion * 0.68f + alignment * 1.9f) / float(count);
		force.y += 2.8f * (glm::clamp(f.position.y, 56.0f, 132.0f) - f.position.y) - f.velocity.y;
		glm::vec3 v = f.velocity + force * kStep;
		float speed = glm::length(v);
		if (speed > 0.001f) v *= glm::mix(speed, 17.0f, kStep * 1.9f) / speed;   // towards cruising speed
		return v * std::min(1.0f, 34.0f / std::max(0.001f, glm::length(v)));    // at most 34 a second
	}
};

#endif
