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
	GLuint vertexArrayID = 0;
	GLuint programID = 0;
	GLint textureSamplerID = -1;

	void initialize(const char *vertPath, const char *fragPath) {
		glGenTextures(1, &textureID);
		glBindTexture(GL_TEXTURE_2D, textureID);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		// The vertex shader makes a full-screen triangle from gl_VertexID, so no buffers are needed
		glGenVertexArrays(1, &vertexArrayID);
		programID = LoadShadersFromFile(vertPath, fragPath);
		if (programID == 0) {
			std::cerr << "Failed to load display shaders." << std::endl;
			return;
		}
		textureSamplerID = glGetUniformLocation(programID, "textureSampler");
	}

	// pixels: linear HDR colours, width x height, bottom row first
	void draw(const std::vector<glm::vec3> &pixels, int width, int height) {
		if (programID == 0) {
			return;
		}
		glBindTexture(GL_TEXTURE_2D, textureID);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB32F, width, height, 0, GL_RGB, GL_FLOAT, pixels.data());
		glDisable(GL_DEPTH_TEST);
		glUseProgram(programID);
		glActiveTexture(GL_TEXTURE0);
		glUniform1i(textureSamplerID, 0);
		glBindVertexArray(vertexArrayID);
		glDrawArrays(GL_TRIANGLES, 0, 3);
		glBindVertexArray(0);
		glEnable(GL_DEPTH_TEST);
	}

	void cleanup() {
		glDeleteTextures(1, &textureID);
		glDeleteVertexArrays(1, &vertexArrayID);
		glDeleteProgram(programID);
	}
};

#endif
