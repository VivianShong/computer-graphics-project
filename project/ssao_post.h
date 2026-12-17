// Screen-space ambient occlusion: the frame is drawn into an offscreen colour + depth target, then
// copied to the window with creases and contact areas darkened (shader/ssao.frag), estimated from
// the depth around each pixel.
#ifndef PROJECT_SSAO_POST_H
#define PROJECT_SSAO_POST_H

#include <glad/gl.h>
#include <render/shader.h>

#include <iostream>

struct SsaoPost {
	GLuint framebufferID = 0;
	GLuint colorTextureID = 0;
	GLuint depthTextureID = 0;
	GLuint vertexArrayID = 0;
	GLuint programID = 0;
	int width = 0, height = 0;

	bool initialize(const char *vertexPath, const char *fragmentPath) {
		programID = LoadShadersFromFile(vertexPath, fragmentPath);
		if (programID == 0) {
			std::cerr << "Failed to load SSAO shaders." << std::endl;
			return false;
		}
		glGenFramebuffers(1, &framebufferID);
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
		attach(colorTextureID, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_COLOR_ATTACHMENT0);
		attach(depthTextureID, GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, GL_DEPTH_ATTACHMENT);
		if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
			std::cerr << "SSAO framebuffer is incomplete." << std::endl;
			glBindFramebuffer(GL_FRAMEBUFFER, 0);
			return false;
		}
		return true;
	}

	// Copies the frame to the window, with ambient occlusion if `occlusion` is on
	void finish(int w, int h, float zNear, float zFar, float tanHalfFov, bool occlusion) {
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		glViewport(0, 0, w, h);
		glDisable(GL_DEPTH_TEST);
		glUseProgram(programID);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, colorTextureID);
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, depthTextureID);
		glActiveTexture(GL_TEXTURE0);
		glUniform1i(glGetUniformLocation(programID, "sceneColor"), 0);
		glUniform1i(glGetUniformLocation(programID, "sceneDepth"), 1);
		glUniform3f(glGetUniformLocation(programID, "camera"), zNear, zFar, tanHalfFov);
		glUniform1i(glGetUniformLocation(programID, "occlusion"), occlusion);
		glBindVertexArray(vertexArrayID);
		glDrawArrays(GL_TRIANGLES, 0, 3);
		glBindVertexArray(0);
		glEnable(GL_DEPTH_TEST);
	}

	void cleanup() {
		glDeleteFramebuffers(1, &framebufferID);
		glDeleteTextures(1, &colorTextureID);
		glDeleteTextures(1, &depthTextureID);
		glDeleteVertexArrays(1, &vertexArrayID);
		glDeleteProgram(programID);
	}

private:
	void attach(GLuint textureID, GLint internalFormat, GLenum format, GLenum type, GLenum attachment) {
		glBindTexture(GL_TEXTURE_2D, textureID);
		glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, width, height, 0, format, type, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glFramebufferTexture2D(GL_FRAMEBUFFER, attachment, GL_TEXTURE_2D, textureID, 0);
	}
};

#endif
