// Shows the path-traced image: uploads it as a texture and draws it over the whole window.
#ifndef PROJECT_TRACE_DISPLAY_H
#define PROJECT_TRACE_DISPLAY_H

#include <glad/gl.h>
#include <glm/glm.hpp>
#include <render/shader.h>

#include <iostream>
#include <vector>

struct TraceDisplay {
	GLuint textureID = 0;
	GLuint depthTextureID = 0;
	GLuint waterTextureID = 0;   // texture unit 5
	GLuint underTextureID = 0;   // texture unit 6
	GLuint vertexArrayID = 0;
	GLuint programID = 0;
	GLint textureSamplerID = -1;
	GLint depthSamplerID = -1;
	GLint zNearID = -1;
	GLint zFarID = -1;

	static void setupTexture(GLuint texture, GLint filter) {
		glBindTexture(GL_TEXTURE_2D, texture);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	}

	void initialize(const char *vertPath, const char *fragPath) {
		glGenTextures(1, &textureID);
		setupTexture(textureID, GL_LINEAR);
		// Depth isn't blended between neighbouring pixels, or edges would get in-between depths
		glGenTextures(1, &depthTextureID);
		setupTexture(depthTextureID, GL_NEAREST);
		glGenTextures(1, &waterTextureID);
		setupTexture(waterTextureID, GL_LINEAR);
		glGenTextures(1, &underTextureID);
		setupTexture(underTextureID, GL_LINEAR);
		// The vertex shader makes a full-screen triangle from gl_VertexID, so no buffers are needed
		glGenVertexArrays(1, &vertexArrayID);
		programID = LoadShadersFromFile(vertPath, fragPath);
		if (programID == 0) {
			std::cerr << "Failed to load display shaders." << std::endl;
			return;
		}
		textureSamplerID = glGetUniformLocation(programID, "textureSampler");
		depthSamplerID = glGetUniformLocation(programID, "depthSampler");
		glUseProgram(programID);
		glUniform1i(glGetUniformLocation(programID, "waterSampler"), 5);
		glUniform1i(glGetUniformLocation(programID, "underSampler"), 6);
		zNearID = glGetUniformLocation(programID, "zNear");
		zFarID = glGetUniformLocation(programID, "zFar");
	}

	// pixels: linear HDR colour + coverage; depth: view distance of the traced surfaces.
	// Both width x height, bottom row first. zNear/zFar must match the OpenGL projection.
	void draw(const std::vector<glm::vec4> &pixels, const std::vector<float> &depth,
		int width, int height, float zNear, float zFar) {
		if (programID == 0) {
			return;
		}
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, depthTextureID);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, width, height, 0, GL_RED, GL_FLOAT, depth.data());
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, textureID);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, width, height, 0, GL_RGBA, GL_FLOAT, pixels.data());
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		glUseProgram(programID);
		glUniform1i(textureSamplerID, 0);
		glUniform1i(depthSamplerID, 1);
		glUniform1f(zNearID, zNear);
		glUniform1f(zFarID, zFar);
		glBindVertexArray(vertexArrayID);
		glDrawArrays(GL_TRIANGLES, 0, 3);
		glBindVertexArray(0);
		glDisable(GL_BLEND);
	}

	// The path tracer's water reflections and coverage (PathTracer::water()) and what is seen
	// through the water (PathTracer::underwater()), for the ripples
	void uploadWater(const std::vector<glm::vec4> &water, const std::vector<glm::vec3> &under, int width, int height) {
		glActiveTexture(GL_TEXTURE5);
		glBindTexture(GL_TEXTURE_2D, waterTextureID);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, width, height, 0, GL_RGBA, GL_FLOAT, water.data());
		glActiveTexture(GL_TEXTURE6);
		glBindTexture(GL_TEXTURE_2D, underTextureID);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB32F, width, height, 0, GL_RGB, GL_FLOAT, under.data());
		glActiveTexture(GL_TEXTURE0);
	}

	void cleanup() {
		glDeleteTextures(1, &textureID);
		glDeleteTextures(1, &waterTextureID);
		glDeleteTextures(1, &underTextureID);
		glDeleteTextures(1, &depthTextureID);
		glDeleteVertexArrays(1, &vertexArrayID);
		glDeleteProgram(programID);
	}
};

#endif
