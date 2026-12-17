// Offscreen colour + depth target for the character's parts under the water. The water shader
// samples it (bent by the ripples) to show them refracted.
#ifndef PROJECT_REFRACTION_TARGET_H
#define PROJECT_REFRACTION_TARGET_H

#include <glad/gl.h>

#include <iostream>

struct RefractionTarget {
	GLuint framebufferID = 0;
	GLuint textureID = 0;
	GLuint depthBufferID = 0;
	int width = 0, height = 0;

	// Binds the target, sized to the window, and clears it (alpha 0 = nothing under the water)
	bool begin(int w, int h) {
		if (framebufferID == 0) {
			glGenFramebuffers(1, &framebufferID);
			glGenTextures(1, &textureID);
			glGenRenderbuffers(1, &depthBufferID);
		}
		glBindFramebuffer(GL_FRAMEBUFFER, framebufferID);
		if (w != width || h != height) {
			width = w;
			height = h;
			glBindTexture(GL_TEXTURE_2D, textureID);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, textureID, 0);
			glBindRenderbuffer(GL_RENDERBUFFER, depthBufferID);
			glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
			glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depthBufferID);
			if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
				std::cerr << "Refraction framebuffer is incomplete." << std::endl;
				glBindFramebuffer(GL_FRAMEBUFFER, 0);
				return false;
			}
		}
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
		return true;
	}

	void end() {
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
	}

	void cleanup() {
		glDeleteFramebuffers(1, &framebufferID);
		glDeleteTextures(1, &textureID);
		glDeleteRenderbuffers(1, &depthBufferID);
	}
};

#endif
