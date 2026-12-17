// Screen-space ambient occlusion, bloom, fog and vignette: the frame is drawn into an offscreen colour + depth
// target, then copied to the window with creases and contact areas darkened (shader/ssao.frag),
// estimated from the depth around each pixel, and glow spread around bright pixels. The bright
// parts are extracted at a quarter size (shader/highlights.frag) and blurred by its mipmaps.
#ifndef PROJECT_SSAO_POST_H
#define PROJECT_SSAO_POST_H

#include <glad/gl.h>
#include <render/shader.h>

#include <algorithm>
#include <iostream>

struct SsaoPost {
	GLuint framebufferID = 0;
	GLuint colorTextureID = 0;
	GLuint depthTextureID = 0;
	GLuint glowFramebufferID = 0;
	GLuint glowTextureID = 0;
	GLuint vertexArrayID = 0;
	GLuint programID = 0;
	GLuint highlightsProgramID = 0;
	int width = 0, height = 0;

	bool initialize(const char *vertexPath, const char *fragmentPath, const char *highlightsPath) {
		programID = LoadShadersFromFile(vertexPath, fragmentPath);
		highlightsProgramID = LoadShadersFromFile(vertexPath, highlightsPath);
		if (programID == 0 || highlightsProgramID == 0) {
			std::cerr << "Failed to load SSAO / bloom shaders." << std::endl;
			return false;
		}
		glGenFramebuffers(1, &framebufferID);
		glGenFramebuffers(1, &glowFramebufferID);
		glGenTextures(1, &glowTextureID);
		glGenTextures(1, &colorTextureID);
		glGenTextures(1, &depthTextureID);
		glGenVertexArrays(1, &vertexArrayID);   // the full-screen triangle needs no vertex data
		return true;
	}

	// Draws go into the offscreen target from here on (resized to the window if needed). Call again
	// after a pass that bound another framebuffer.
	bool bind(int w, int h) {
		glBindFramebuffer(GL_FRAMEBUFFER, framebufferID);
		glViewport(0, 0, w, h);
		if (w == width && h == height) return true;
		width = w;
		height = h;
		glActiveTexture(GL_TEXTURE0);
		attach(colorTextureID, w, h, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_COLOR_ATTACHMENT0, GL_LINEAR);
		attach(depthTextureID, w, h, GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, GL_DEPTH_ATTACHMENT, GL_NEAREST);
		bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
		glBindFramebuffer(GL_FRAMEBUFFER, glowFramebufferID);
		attach(glowTextureID, glowWidth(), glowHeight(), GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_COLOR_ATTACHMENT0, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		glGenerateMipmap(GL_TEXTURE_2D);
		complete = complete && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
		glBindFramebuffer(GL_FRAMEBUFFER, framebufferID);
		if (!complete) {
			std::cerr << "SSAO / bloom framebuffer is incomplete." << std::endl;
			glBindFramebuffer(GL_FRAMEBUFFER, 0);
			return false;
		}
		return true;
	}

	// Copies the frame to the window with ambient occlusion, bloom, fog and vignette
	void finish(int w, int h, float zNear, float zFar, float tanHalfFov, float pitch) {
		glDisable(GL_DEPTH_TEST);
		glBindVertexArray(vertexArrayID);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, colorTextureID);
		glBindFramebuffer(GL_FRAMEBUFFER, glowFramebufferID);
		glViewport(0, 0, glowWidth(), glowHeight());
		glUseProgram(highlightsProgramID);
		glUniform1i(glGetUniformLocation(highlightsProgramID, "scene"), 0);
		glDrawArrays(GL_TRIANGLES, 0, 3);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		glViewport(0, 0, w, h);
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, depthTextureID);
		glActiveTexture(GL_TEXTURE2);
		glBindTexture(GL_TEXTURE_2D, glowTextureID);
		glGenerateMipmap(GL_TEXTURE_2D);
		glActiveTexture(GL_TEXTURE0);
		glUseProgram(programID);
		glUniform1i(glGetUniformLocation(programID, "sceneColor"), 0);
		glUniform1i(glGetUniformLocation(programID, "sceneDepth"), 1);
		glUniform1i(glGetUniformLocation(programID, "glowMap"), 2);
		glUniform3f(glGetUniformLocation(programID, "camera"), zNear, zFar, tanHalfFov);
		glUniform1f(glGetUniformLocation(programID, "pitch"), pitch);
		glDrawArrays(GL_TRIANGLES, 0, 3);
		glBindVertexArray(0);
		glEnable(GL_DEPTH_TEST);
	}

	void cleanup() {
		glDeleteFramebuffers(1, &framebufferID);
		glDeleteFramebuffers(1, &glowFramebufferID);
		glDeleteTextures(1, &glowTextureID);
		glDeleteProgram(highlightsProgramID);
		glDeleteTextures(1, &colorTextureID);
		glDeleteTextures(1, &depthTextureID);
		glDeleteVertexArrays(1, &vertexArrayID);
		glDeleteProgram(programID);
	}

private:
	int glowWidth() const { return std::max(width / 4, 1); }
	int glowHeight() const { return std::max(height / 4, 1); }

	void attach(GLuint textureID, int w, int h, GLint internalFormat, GLenum format, GLenum type, GLenum attachment, GLint filter) {
		glBindTexture(GL_TEXTURE_2D, textureID);
		glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, w, h, 0, format, type, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glFramebufferTexture2D(GL_FRAMEBUFFER, attachment, GL_TEXTURE_2D, textureID, 0);
	}
};

#endif
