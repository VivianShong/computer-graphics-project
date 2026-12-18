// Minimal OpenGL 3.3 core template, based on lab0.
#include <glad/gl.h>

#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

// GLTF model loader
#define TINYGLTF_IMPLEMENTATION
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <tiny_gltf.h>

#include <render/shader.h>

#include "path_tracer.h"
#include "trace_display.h"
#include "refraction_target.h"
#include "reed_sway.h"
#include "ssao_post.h"
#include "swarm.h"

#include <algorithm>
#include <cassert>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <iostream>
#include <cstddef>
#include <fstream>
#include <functional>
#include <map>
#include <random>
#include <string>
#include <vector>

#define BUFFER_OFFSET(i) ((char *)NULL + (i))

static const int kWindowWidth = 1024;
static const int kWindowHeight = 768;
static const char *kWindowTitle = "Magic Forest";
static const char *kFpsLogPath = "fps_log.csv";

// Asset paths, relative to the build directory
static const char *botModelPath = "../project/model/bot/bot.gltf";
static const char *botVertPath = "../project/shader/bot.vert";
static const char *botFragPath = "../project/shader/bot.frag";
static const char *groundVertPath = "../project/shader/ground.vert";
static const char *groundFragPath = "../project/shader/ground.frag";
static const char *ssaoFragPath = "../project/shader/ssao.frag";
static const char *highlightsFragPath = "../project/shader/highlights.frag";
static const char *firefliesVertPath = "../project/shader/fireflies.vert";
static const char *firefliesFragPath = "../project/shader/fireflies.frag";
static const char *mushroomVertPath = "../project/shader/mushroom.vert";
static const char *mushroomFragPath = "../project/shader/mushroom.frag";
static const char *mushroomTexturePath = "../mycena_chlorophos/textures/mushrooms_baseColor.png";
static const char *plankTexturePath = "../raw_wooden_floor_01_4k.blend/textures/raw_wooden_floor_01_diff_4k.jpg";
static const char *skyTexturePath = "../sky_89_2k.png";
static const char *displayVertPath = "../project/shader/display.vert";
static const char *displayFragPath = "../project/shader/display.frag";

static GLuint LoadTextureTileBox(const char *texture_file_path) {
    int w, h, channels;
    uint8_t* img = stbi_load(texture_file_path, &w, &h, &channels, 3);
    GLuint texture;
    glGenTextures(1, &texture);  
    glBindTexture(GL_TEXTURE_2D, texture);  

    // To tile textures on a box, we set wrapping to repeat
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);	
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    if (img) {
		GLint unpackAlignment;
		glGetIntegerv(GL_UNPACK_ALIGNMENT, &unpackAlignment);
		// Tightly packed RGB rows may be unaligned; prevent OpenGL from overreading them.
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, img);
		glPixelStorei(GL_UNPACK_ALIGNMENT, unpackAlignment);
        glGenerateMipmap(GL_TEXTURE_2D);
    } else {
        std::cout << "Failed to load texture " << texture_file_path << std::endl;
    }
    stbi_image_free(img);

    return texture;
}

struct Skybox {
	GLuint vertexArrayID = 0;
	GLuint vertexBufferID = 0;
	GLuint colorBufferID = 0;
	GLuint uvBufferID = 0;
	GLuint indexBufferID = 0;
	GLuint textureID = 0;
	GLuint programID = 0;
	GLint mvpMatrixID = -1;
	GLint textureSamplerID = -1;

	GLfloat vertex_buffer_data[72] = {	// Vertex definition for a canonical box
		// Front face
		-1.0f, -1.0f, 1.0f, 
		1.0f, -1.0f, 1.0f, 
		1.0f, 1.0f, 1.0f, 
		-1.0f, 1.0f, 1.0f, 
		
		// Back face 
		1.0f, -1.0f, -1.0f, 
		-1.0f, -1.0f, -1.0f, 
		-1.0f, 1.0f, -1.0f, 
		1.0f, 1.0f, -1.0f,
		
		// Left face
		-1.0f, -1.0f, -1.0f, 
		-1.0f, -1.0f, 1.0f, 
		-1.0f, 1.0f, 1.0f, 
		-1.0f, 1.0f, -1.0f, 

		// Right face 
		1.0f, -1.0f, 1.0f, 
		1.0f, -1.0f, -1.0f, 
		1.0f, 1.0f, -1.0f, 
		1.0f, 1.0f, 1.0f,

		// Top face
		-1.0f, 1.0f, 1.0f, 
		1.0f, 1.0f, 1.0f, 
		1.0f, 1.0f, -1.0f, 
		-1.0f, 1.0f, -1.0f, 

		// Bottom face
		-1.0f, -1.0f, -1.0f, 
		1.0f, -1.0f, -1.0f, 
		1.0f, -1.0f, 1.0f, 
		-1.0f, -1.0f, 1.0f, 
	};
	GLfloat color_buffer_data[72] = {};
	GLfloat uv_buffer_data[48] = {};
	GLuint index_buffer_data[36] = {		// 12 triangle faces of a box
		0, 1, 2, 	
		0, 2, 3, 
		
		4, 5, 6, 
		4, 6, 7, 

		8, 9, 10, 
		8, 10, 11, 

		12, 13, 14, 
		12, 14, 15, 

		16, 17, 18, 
		16, 18, 19, 

		20, 21, 22, 
		20, 22, 23, 
	};
	void initialize() {
		textureID = LoadTextureTileBox(skyTexturePath);
		glBindTexture(GL_TEXTURE_2D, textureID);

		GLint textureWidth = 0;
		GLint textureHeight = 0;
		glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &textureWidth);
		glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &textureHeight);
		if (textureWidth == 0 || textureHeight == 0) {
			return;
		}

		const GLfloat faceUV[] = { 
			1.0f, 1.0f, 
			0.0f, 1.0f, 
			0.0f, 0.0f, 
			1.0f, 0.0f 
		};
		
		const GLfloat faceTiles[] = {
			1.0f, 1.0f,  // Front (+Z)
			3.0f, 1.0f,  // Back (-Z)

			2.0f, 1.0f,  // Left (-X)
			0.0f, 1.0f,  // Right (+X)
			
			1.0f, 0.0f,  // Top (+Y)
			1.0f, 2.0f   // Bottom (-Y)
		};
		const GLfloat insetU = 0.5f / textureWidth;
		const GLfloat insetV = 0.5f / textureHeight;
		for (int face = 0; face < 6; ++face) {
			int x_box = faceTiles[2 * face];
			int y_box = faceTiles[2 * face + 1];
			int uvBase = face * 8;
			for (int vertex = 0; vertex < 4; ++vertex) {
				int x_vertex = faceUV[2 * vertex];
				int y_vertex = faceUV[2 * vertex + 1];
				uv_buffer_data[uvBase + 2 * vertex] = (x_box + x_vertex)/4.0 + (x_vertex==1? -insetU : insetU);
				uv_buffer_data[uvBase + 2 * vertex + 1] = (y_box + y_vertex)/3.0 + (y_vertex==1? -insetV : insetV);
			}
		}
		for (int i = 0; i < 72; ++i)
			color_buffer_data[i] = 1.0f;

		glGenVertexArrays(1, &vertexArrayID);
		glBindVertexArray(vertexArrayID);
		glGenBuffers(1, &vertexBufferID);
		glBindBuffer(GL_ARRAY_BUFFER, vertexBufferID);
		glBufferData(GL_ARRAY_BUFFER, sizeof(vertex_buffer_data), vertex_buffer_data, GL_STATIC_DRAW);
		glGenBuffers(1, &colorBufferID);
		glBindBuffer(GL_ARRAY_BUFFER, colorBufferID);
		glBufferData(GL_ARRAY_BUFFER, sizeof(color_buffer_data), color_buffer_data, GL_STATIC_DRAW);
		glEnableVertexAttribArray(1);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
		glGenBuffers(1, &uvBufferID);
		glBindBuffer(GL_ARRAY_BUFFER, uvBufferID);
		glBufferData(GL_ARRAY_BUFFER, sizeof(uv_buffer_data), uv_buffer_data, GL_STATIC_DRAW);
		glEnableVertexAttribArray(2);
		glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
		glGenBuffers(1, &indexBufferID);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indexBufferID);
		glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(index_buffer_data), index_buffer_data, GL_STATIC_DRAW);
		glBindBuffer(GL_ARRAY_BUFFER, vertexBufferID);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
		glBindVertexArray(0);

		programID = LoadShadersFromFile("../project/shader/box.vert", "../project/shader/box.frag");
		if (programID == 0) {
			std::cerr << "Failed to load skybox shaders." << std::endl;
			return;
		}

		mvpMatrixID = glGetUniformLocation(programID, "MVP");
		textureSamplerID = glGetUniformLocation(programID, "textureSampler");
	}

	void render(const glm::mat4 &projection, const glm::mat4 &view) {
		if (programID == 0 || textureID == 0) {
			return;
		}

		glDepthFunc(GL_LEQUAL);
		glDepthMask(GL_FALSE);
		glDisable(GL_CULL_FACE);

		glUseProgram(programID);
		glm::mat4 viewRotation = glm::mat4(glm::mat3(view));
		glm::mat4 mvp = projection * viewRotation;
		for (int column = 0; column < 4; ++column)
			mvp[column][2] = mvp[column][3];
		glUniformMatrix4fv(mvpMatrixID, 1, GL_FALSE, &mvp[0][0]);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, textureID);
		glUniform1i(textureSamplerID, 0);
		glBindVertexArray(vertexArrayID);
		glDrawElements(GL_TRIANGLES, 36, GL_UNSIGNED_INT, nullptr);
		glBindVertexArray(0);

		glEnable(GL_CULL_FACE);
		glDepthMask(GL_TRUE);
		glDepthFunc(GL_LESS);
	}

	void cleanup() {
		glDeleteBuffers(1, &vertexBufferID);
		glDeleteBuffers(1, &colorBufferID);
		glDeleteBuffers(1, &uvBufferID);
		glDeleteBuffers(1, &indexBufferID);
		glDeleteVertexArrays(1, &vertexArrayID);
		glDeleteTextures(1, &textureID);
		glDeleteProgram(programID);
	}
};

// Flat blue surface the character runs on
struct Ground {
	GLuint vertexArrayID = 0;
	GLuint vertexBufferID = 0;
	GLuint programID = 0;
	GLint mvpMatrixID = -1;

	void initialize(float height, float halfSize) {
		// Two triangles, counter-clockwise when seen from above
		const GLfloat vertices[] = {
			-halfSize, height, -halfSize,
			-halfSize, height,  halfSize,
			 halfSize, height,  halfSize,
			-halfSize, height, -halfSize,
			 halfSize, height,  halfSize,
			 halfSize, height, -halfSize,
		};
		glGenVertexArrays(1, &vertexArrayID);
		glBindVertexArray(vertexArrayID);
		glGenBuffers(1, &vertexBufferID);
		glBindBuffer(GL_ARRAY_BUFFER, vertexBufferID);
		glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
		glBindVertexArray(0);

		programID = LoadShadersFromFile(groundVertPath, groundFragPath);
		if (programID == 0) {
			std::cerr << "Failed to load ground shaders." << std::endl;
			return;
		}
		mvpMatrixID = glGetUniformLocation(programID, "MVP");
	}

	// The lights are set beforehand (setFrameLights, setTileLamps)
	void render(const glm::mat4 &viewProjection) {
		if (programID == 0) {
			return;
		}
		glUseProgram(programID);
		glUniformMatrix4fv(mvpMatrixID, 1, GL_FALSE, &viewProjection[0][0]);
		glBindVertexArray(vertexArrayID);
		glDrawArrays(GL_TRIANGLES, 0, 6);
		glBindVertexArray(0);
	}

	void cleanup() {
		glDeleteBuffers(1, &vertexBufferID);
		glDeleteVertexArrays(1, &vertexArrayID);
		glDeleteProgram(programID);
	}
};

// Depth seen from a light, for shadow mapping (as in Lab 3); read from texture unit 1
struct ShadowMap {
	GLuint framebufferID = 0;
	GLuint depthTextureID = 0;
	int size = 0;

	void initialize(int mapSize) {
		size = mapSize;
		glGenTextures(1, &depthTextureID);
		glBindTexture(GL_TEXTURE_2D, depthTextureID);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, size, size, 0, GL_DEPTH_COMPONENT, GL_FLOAT, NULL);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

		glGenFramebuffers(1, &framebufferID);
		glBindFramebuffer(GL_FRAMEBUFFER, framebufferID);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depthTextureID, 0);
		glDrawBuffer(GL_NONE);
		glReadBuffer(GL_NONE);
		if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
			std::cerr << "Shadow map framebuffer is incomplete." << std::endl;
		}
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
	}

	// Draw the shadow casters after this, then call endDepthPass
	void beginDepthPass() {
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, 0);   // not read while it is drawn into
		glActiveTexture(GL_TEXTURE0);
		glBindFramebuffer(GL_FRAMEBUFFER, framebufferID);
		glViewport(0, 0, size, size);
		glClear(GL_DEPTH_BUFFER_BIT);
	}

	// Back to the window, with the map on texture unit 1
	void endDepthPass(int width, int height) {
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		glViewport(0, 0, width, height);
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, depthTextureID);
		glActiveTexture(GL_TEXTURE0);
	}

	void cleanup() {
		glDeleteFramebuffers(1, &framebufferID);
		glDeleteTextures(1, &depthTextureID);
	}
};

// Shadow maps for several lights in one depth texture array, a layer per light, so the shaders
// can pick one by number; read from texture unit 3
struct ShadowMapArray {
	GLuint framebufferID = 0;
	GLuint depthTextureID = 0;
	GLuint emptyTextureID = 0;   // on unit 3 while the maps are drawn into
	int size = 0;

	static GLuint createDepthArray(int mapSize, int layers) {
		GLuint textureID = 0;
		glGenTextures(1, &textureID);
		glBindTexture(GL_TEXTURE_2D_ARRAY, textureID);
		glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT32F, mapSize, mapSize, layers, 0,
			GL_DEPTH_COMPONENT, GL_FLOAT, NULL);
		glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		return textureID;
	}

	void initialize(int mapSize, int layers) {
		size = mapSize;
		depthTextureID = createDepthArray(size, layers);
		emptyTextureID = createDepthArray(1, 1);

		glGenFramebuffers(1, &framebufferID);
		glBindFramebuffer(GL_FRAMEBUFFER, framebufferID);
		glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, depthTextureID, 0, 0);
		glDrawBuffer(GL_NONE);
		glReadBuffer(GL_NONE);
		if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
			std::cerr << "Lamp shadow map framebuffer is incomplete." << std::endl;
		}
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		bindMaps(depthTextureID);
	}

	// Draw one light's shadow casters after this; call endDepthPasses after the last light
	void beginDepthPass(int layer) {
		bindMaps(emptyTextureID);
		glBindFramebuffer(GL_FRAMEBUFFER, framebufferID);
		glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, depthTextureID, 0, layer);
		glViewport(0, 0, size, size);
		glClear(GL_DEPTH_BUFFER_BIT);
	}

	void endDepthPasses(int width, int height) {
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		glViewport(0, 0, width, height);
		bindMaps(depthTextureID);
	}

	static void bindMaps(GLuint textureID) {
		glActiveTexture(GL_TEXTURE3);
		glBindTexture(GL_TEXTURE_2D_ARRAY, textureID);
		glActiveTexture(GL_TEXTURE0);
	}

	void cleanup() {
		glDeleteFramebuffers(1, &framebufferID);
		glDeleteTextures(1, &depthTextureID);
		glDeleteTextures(1, &emptyTextureID);
	}
};


// Skinned bot is centred at about (0, 32, 0)
static const glm::vec3 botCentre(0.0f, 32.0f, 0.0f);
// Fixed camera position: raised and pulled back so a horizontal view shows the
// character in the lower half of the screen
static const glm::vec3 kEyeCenter(0.0f, 60.0f, 250.0f);
static const glm::vec3 kUp(0.0f, 1.0f, 0.0f);
static const float kFoV = 45.0f;
static const float kZNear = 10.0f;
static const float kZFar = 30000.0f;

// Lighting: a point light inside the character's cap (it follows the Head joint)
static const glm::vec3 kLightIntensity(1.7e4f, 3.0e4f, 3.4e4f);
static const glm::vec3 kCapLightOffset(0.0f, 10.0f, 0.0f);   // from the Head joint up into the cap
static const float kLightRange = 100.0f;   // path tracer: the light fades out by this distance
static const glm::vec3 kSkylineShift(0.0f, 0.5f, 0.0f);   // must match skylineShift in box.vert
static const float kSkyBrightness = 0.4f;                  // must match box.frag
static const float kCapLightClearance = 30.0f;   // path tracer: the head and cap around the light cast no shadow from it
// OpenGL: the cap light's shadow map looks straight down from it
static const int kCapShadowMapSize = 4096;
static const float kCapShadowFoV = 150.0f;
static const float kCapShadowNear = 5.0f;

// Run speed: 1.0 = original mocap speed. Hold W to run; double-tap W and hold to sprint.
static const float normalRunSpeed = 2.5f;
static const float sprintRunSpeed = 4.0f;
static const double doubleTapWindow = 0.3;   // seconds between the two W presses
static float runSpeed = normalRunSpeed;
static bool softShadows = true;
static double lastWPressTime = -1.0;

// Jog start time with an upright body
static const float kStartPoseTime = 1.36f;
static const float kPoseBlendSeconds = 0.4f;

// Height of the character's soles
static const float kGroundHeight = 27.0f;

// Path tracer: ground colour
static const glm::vec3 kGroundColor(0.0f, 0.2f, 0.9f);

// View angle: the camera stays at kEyeCenter and arrow keys turn where it looks.
// Yaw 0, pitch 0 = looking horizontally along -z, towards the character.
static const float cameraStepDegrees = 1.0f;
static const float maxCameraPitch = 80.0f;   // stop before looking straight down/up
static float cameraYaw = 0.0f;               // Left/Right
static float cameraPitch = 15.0f;             // Up/Down

static const bool usePathTracing = false;
static bool useTracedReflections = true;

// Mushroom field: square tiles repeated in every direction, so it never ends and looks the same
// whichever way the character faces. Boardwalks run along x and along z every kBlockSize,
// splitting each tile into 2 x 2 blocks of mushrooms.
static const unsigned int kMushroomSeed = 7;
static const float kTileSize = 950.0f;                 // one tile: x in [-475, 475), z in [-950, 0)
static const float kBlockSize = 0.5f * kTileSize;      // distance between parallel paths
static const float kPathHalfWidth = 45.0f;             // clear strip along each path
static const float kCrossPathZ = -0.25f * kTileSize;   // a path along x (paths along z are at x = 0, +-475)
static const int kTileCopies = 4;                      // tile copies on each side of the first one, in x and z
static const float kTileDrawDistance = 3250.0f;        // tiles further from the camera are not drawn (the fog hides them)
static const int kTracedTileCopies = 1;                // the same for the path tracer (3 x 3 tiles, for speed)
static const int kClustersPerTile = 26;
// Moving: W/S move the mushrooms past the character, A/D turn
static const float kRunDistancePerSpeed = 60.0f;    // units per second for each unit of runSpeed
static const float kTurnStepDegrees = 90.0f;        // each A/D press turns this far
static const float kTurnDegreesPerSecond = 360.0f;  // how fast the turn plays out
static float targetHeadingDegrees = 0.0f;           // where A/D presses have asked to face
// Collision: the character stops this far short of a mushroom or tree, tested at these fractions
// of its height (low enough for small mushrooms, above the reeds)
static const float kCollisionMargin = 2.0f;
static const float kCollisionHeights[] = {0.4f, 0.7f, 0.95f};
// Standing: on the boardwalk the soles rest on the planks, elsewhere on the seabed; the character
// steps between the two at this speed (units per second)
static const float kStepSpeed = 60.0f;
// Boardwalk: flat wooden planks across the path, with small gaps. The spacing is adjusted
// slightly so a whole number of planks fits each tile, keeping it even where the tiles join.
static const float kPlankLength = 30.0f;        // along the path
static const float kPlankGap = 3.0f;
static const float kPlankHalfWidth = 38.0f;     // across the path (kPathHalfWidth is 45)
static const float kPlankThickness = 5.0f;
static const glm::vec3 kPlankColor(0.45f, 0.30f, 0.18f);   // sRGB wood
static const float kPlankShadeVariation = 0.15f;           // each plank a little lighter or darker
// Plank texture: kPlankBoards boards stacked down the image, each plank shows part of a random one.
// Plank uvs are shifted by kPlankUVShift in u, telling mushroom.frag (and the path tracer) to use it.
static const int kPlankBoards = 12;
static const float kPlankBoardFill = 0.9f;    // of a board's height across the plank, keeping off its seams
static const float kPlankUVShift = 2.0f;
static const int kPlankTextureIndex = 2;      // in the path tracer's textures
static const GLenum kPlankTextureUnit = GL_TEXTURE11;
// Trees standing in the water, one per cell of a jittered grid over the tile, off the paths
static const unsigned int kTreeSeed = 815;
static const int kTreeGrid = 7;                            // kTreeGrid x kTreeGrid cells per tile
static const float kTreePathClearance = 88.0f;             // no trunk this close to a path's centre line
static const glm::vec3 kBarkColor(0.25f, 0.22f, 0.34f);    // sRGB
static const glm::vec2 kLimbUV(-2.0f);                     // untextured, marked for grain in mushroom.frag
static const float kReedHeight = 32.0f;                    // the tallest blades
// Reeds and all mushrooms but the lamps sway when the character walks through them and don't block
// it. Those shorter than this (from their foot to the top of the cap) and the reeds are also left
// out of the traced reflections; the taller ones are reflected unswayed
static const float kSwayMaxHeight = 30.0f;
// Moss strands end at least this far above any mushroom cap below them
static const float kMossCapClearance = 3.0f;
static const float kMossWind = 0.12f;   // must match mossWind in mushroom.vert
static const int kReedFans = 110;                          // tried per tile; those near paths are skipped
static const float kReedPathClearance = 50.0f;
static const glm::vec3 kReedColor(0.14f, 0.62f, 0.53f);    // sRGB
// Tall lamp mushrooms with glowing cyan caps: two per tile, in diagonally opposite blocks
static const float kLampOffset = 90.0f;        // distance of the stem from both paths at a junction
static const float kLampLeanDegrees = 10.0f;   // random lean between -10 and +10 degrees
// Path tracer: lights under the centre of each lamp's cap, in a small ring around the stem
// (a light on the stem's axis would be inside the stem and blocked by it)
static const glm::vec3 kLampLightIntensity = glm::vec3(0.3f, 1.0f, 0.95f) * 4e4f;   // per lamp, shared by its ring
static const float kLampLightRange = 300.0f;
static const int kLampLightCount = 2;          // lights in each ring
static const float kLampLightRing = 0.3f;      // ring radius, in cap radii
static const float kLampLightDrop = 0.4f;      // below the stem top, in cap heights (the rim is at 0.3)
// OpenGL: lamp light on the character, one light per lamp, shadowed with traced rays
static const float kCharacterLampRange = 300.0f;
static const int kMaxCharacterLamps = 8;       // must match kMaxLamps in bot.frag
// OpenGL lamp lights on the mushrooms and ground: the same rings as the path tracer's
static const int kMaxTileLamps = 16;           // must match kMaxLamps in mushroom.frag and ground.frag
static const size_t kMaxDisplayLamps = 8;      // must match kMaxLamps in display.frag (one tile's lamp lights)
static const float kTileOverhang = 60.0f;      // mushrooms can stick out this far past their tile
// OpenGL: shadow maps for the ring lights of the lamps nearest the character, looking down from them
static const int kShadowedLamps = 4;
static const float kLampShadowFade = 150.0f;   // the last shadowed lamp's shadows fade out as the next lamp gets this close to it
static const int kLampShadowLayers = kShadowedLamps * kLampLightCount;   // must match kMaxLampShadows in mushroom.frag and ground.frag
static const int kLampShadowMapSize = 4096;
static const float kLampShadowFoV = 150.0f;
static const float kLampShadowNear = 5.0f;
// Gills: raised white ridges under each cap, running out from the stem
static const int kGillCount = 20;              // gills at the rim; every other one is shorter
static const float kGillWidth = 1.0f;          // fraction of the spacing a gill covers
static const float kGillDepth = 0.05f;         // ridge height, as a fraction of the cap height
static const float kGillDetailRange = 650.0f;  // tiles further from the camera are drawn without gill ridges
static const float kShortGillStart = 0.45f;    // how far out (0 = stem, 1 = rim) the short gills begin
static const glm::vec3 kGillColor(1.0f, 1.0f, 1.0f);
// Underside of the cap: the cap colour pulled towards purple and darkened a little
static const glm::vec3 kUndersideTint(0.55f, 0.25f, 0.85f);
static const float kUndersideTintAmount = 0.5f;
static const float kUndersideShade = 0.8f;
// Painted mushroom texture (2048 x 2048): cap discs as (centre x, centre y, radius), in pixels
static const float kAtlasSize = 2048.0f;
static const glm::vec3 kCapDiscs[] = {
	{1081, 318, 307}, {1791, 170, 164}, {1744, 466, 119}, {1510, 840, 200}, {270, 1102, 265},
	{201, 1579, 196}, {583, 1590, 154}, {1002, 1431, 223}, {1447, 1431, 217}, {1389, 1802, 148},
};
static const int kCapDiscCount = sizeof(kCapDiscs) / sizeof(kCapDiscs[0]);
static const float kDiscFill = 0.95f;          // use slightly less than the whole disc

// Procedurally modelled mushrooms: each one is a stem and a cap built as
// surfaces of revolution, with random size, shape, tilt and colour
struct Mushrooms {
	struct Vertex {
		glm::vec3 position;
		glm::vec3 normal;
		glm::vec4 color;
		glm::vec2 uv;      // texture coordinate; negative = untextured (gills use their colour)
		// Sway (mushroom.vert): pivot (xyz) and length (w). w > 0: a small plant the character pushes,
		// pivot at its foot; w < 0: moved by the wind, pivot where it is fixed (moss: top, lamps: foot);
		// w = 0: fixed
		glm::vec4 sway;
	};
	struct Shape {
		float stemHeight, stemRadius, capRadius, capHeight, bend, glow;
		glm::vec3 capColor, stemColor;
	};
	// Texture coordinate for a lathe point: (fraction of the way around, profile point)
	using UvFunction = std::function<glm::vec2(float, glm::vec2)>;

	GLuint vertexArrayID = 0;
	GLuint vertexBufferID = 0;
	GLuint indexBufferID = 0;
	GLuint programID = 0;
	GLint mvpMatrixID = -1;
	GLsizei indexCount = 0;
	GLsizei coarseCount = 0;   // indices without the gill ridges (they come last)
	GLuint textureID = 0;
	GLuint plankTextureID = 0;
	GLint textureSamplerID = -1;
	// Kept on the CPU for the path tracer
	std::vector<Vertex> meshVertices;
	std::vector<GLuint> meshIndices;
	std::vector<glm::vec3> lampLights;

	static const int kSides = 24;

	// Sweeps a 2D profile (radius, height) around the y axis; points are pushed
	// sideways by bend * (y / bendHeight)^2 so the stem curves
	static void addLathe(const std::vector<glm::vec2> &profile, const glm::vec4 &color,
		const glm::mat4 &transform, float bend, float bendHeight, const UvFunction &uvOf,
		std::vector<Vertex> &vertices, std::vector<GLuint> &indices) {
		GLuint first = static_cast<GLuint>(vertices.size());
		glm::mat3 normalTransform = glm::mat3(transform);
		int rings = static_cast<int>(profile.size());
		for (int i = 0; i < rings; ++i) {
			glm::vec2 tangent = profile[glm::min(i + 1, rings - 1)] - profile[glm::max(i - 1, 0)];
			glm::vec2 profileNormal = glm::normalize(glm::vec2(tangent.y, -tangent.x));
			for (int j = 0; j <= kSides; ++j) {
				float angle = 2.0f * glm::pi<float>() * j / kSides;
				glm::vec3 radial(cos(angle), 0.0f, sin(angle));
				float t = glm::min(profile[i].y / bendHeight, 1.0f);
				glm::vec3 position = radial * profile[i].x + glm::vec3(bend * t * t, profile[i].y, 0.0f);
				glm::vec3 normal = radial * profileNormal.x + glm::vec3(0.0f, profileNormal.y, 0.0f);
				vertices.push_back({glm::vec3(transform * glm::vec4(position, 1.0f)),
					glm::normalize(normalTransform * normal), color, uvOf(float(j) / kSides, profile[i])});
			}
		}
		addGridIndices(first, rings, kSides + 1, indices);
	}

	// Two triangles per cell of a rows x cols grid of vertices starting at `first`
	static void addGridIndices(GLuint first, int rows, int cols, std::vector<GLuint> &indices) {
		for (int i = 0; i + 1 < rows; ++i) {
			for (int j = 0; j + 1 < cols; ++j) {
				GLuint a = first + i * cols + j, b = a + cols;
				indices.insert(indices.end(), {a, b, b + 1, a, b + 1, a + 1});
			}
		}
	}

	// Adds a rows x cols grid of points, with normals taken from the grid itself
	static void addGrid(const std::vector<glm::vec3> &points, const std::vector<glm::vec4> &colors, int rows, int cols,
		const glm::mat4 &transform, std::vector<Vertex> &vertices, std::vector<GLuint> &indices) {
		GLuint first = static_cast<GLuint>(vertices.size());
		glm::mat3 normalTransform = glm::mat3(transform);
		for (int i = 0; i < rows; ++i) {
			for (int j = 0; j < cols; ++j) {
				glm::vec3 alongRows = points[glm::min(i + 1, rows - 1) * cols + j] - points[glm::max(i - 1, 0) * cols + j];
				glm::vec3 alongCols = points[i * cols + glm::min(j + 1, cols - 1)] - points[i * cols + glm::max(j - 1, 0)];
				glm::vec3 normal = glm::normalize(glm::cross(alongRows, alongCols));
				vertices.push_back({glm::vec3(transform * glm::vec4(points[i * cols + j], 1.0f)),
					glm::normalize(normalTransform * normal), colors[i * cols + j], glm::vec2(-1.0f)});
			}
		}
		addGridIndices(first, rows, cols, indices);
	}

	static glm::vec3 undersideColor(const Shape &s) {
		return glm::mix(s.capColor, kUndersideTint, kUndersideTintAmount) * kUndersideShade;
	}

	// Point on the cap's underside at a radius and angle, raised by `height` along the surface normal
	static glm::vec3 undersidePoint(const std::vector<glm::vec2> &profile, float radius, float angle, float height) {
		size_t segment = 0;
		while (segment + 2 < profile.size() && radius > profile[segment + 1].x) {
			++segment;
		}
		glm::vec2 a = profile[segment], b = profile[segment + 1];
		glm::vec2 point = glm::mix(a, b, (radius - a.x) / (b.x - a.x));
		point += glm::normalize(glm::vec2(b.y - a.y, a.x - b.x)) * height;
		return glm::vec3(cos(angle) * point.x, point.y, sin(angle) * point.x);
	}

	// Gills: straight ridges from the stem out to the rim. Across a gill there are three
	// points (edge, raised middle, edge), so it is thick in the middle and thin at the sides;
	// the middle is white and the edges are the cap colour, so neighbouring gills stay apart.
	// Every other gill is short, and each one narrows to a point at its inner end.
	static void addGills(const Shape &s, const std::vector<glm::vec2> &underside, const glm::mat4 &transform,
		std::vector<Vertex> &vertices, std::vector<GLuint> &indices) {
		const int rows = 6;
		float inner = underside.front().x, outer = underside.back().x;
		float halfWidth = glm::pi<float>() / kGillCount * kGillWidth;
		float depth = kGillDepth * s.capHeight;
		float lift = 0.01f * s.capHeight;   // keeps the gill edges just off the cap so they don't flicker
		for (int k = 0; k < kGillCount; ++k) {
			float start = k % 2 == 0 ? 0.0f : kShortGillStart;
			float angle = 2.0f * glm::pi<float>() * k / kGillCount;
			std::vector<glm::vec3> points;
			std::vector<glm::vec4> colors;
			for (int i = 0; i < rows; ++i) {
				float t = float(i) / (rows - 1);
				float radius = glm::mix(glm::mix(inner, outer, start), outer, t);
				float taper = glm::min(1.0f, 4.0f * t);
				for (int j = -1; j <= 1; ++j) {
					float height = (j == 0 ? depth * taper : 0.0f) + lift;
					glm::vec3 p = undersidePoint(underside, radius, angle + j * halfWidth * taper, height);
					points.push_back(p + glm::vec3(s.bend, 0.0f, 0.0f));
					colors.push_back(glm::vec4(j == 0 ? kGillColor : undersideColor(s), 0.5f * s.glow));
				}
			}
			addGrid(points, colors, rows, 3, transform, vertices, indices);
		}
	}

	static void addMushroom(const Shape &s, const glm::mat4 &transform,
		std::vector<Vertex> &vertices, std::vector<GLuint> &indices) {
		float h = s.stemHeight, r = s.stemRadius, R = s.capRadius, H = s.capHeight, b = s.bend;
		float rim = h - 0.3f * H;
		// Each mushroom picks a painted cap disc (from its size, so the layout stays the same)
		int pick = static_cast<int>(s.capRadius * 1000.0f);
		glm::vec3 disc = kCapDiscs[pick % kCapDiscCount] / kAtlasSize;
		// Caps: projected from above onto the disc
		UvFunction capUv = [&](float around, glm::vec2 point) {
			float angle = 2.0f * glm::pi<float>() * around;
			return glm::vec2(disc) + glm::vec2(cos(angle), sin(angle)) * disc.z * kDiscFill * point.x / R;
		};
		// Stem: no texture, it uses its colour
		UvFunction noUv = [](float, glm::vec2) { return glm::vec2(-1.0f); };
		// Stem rooted on the seabed (kSeabedDepth under its foot at the water) with a flared base there,
		// narrowing towards the cap
		float sand = -kSeabedDepth;
		addLathe({{r * 1.6f, sand}, {r * 1.15f, sand + 0.06f * h}, {r, 0.3f * h}, {r * 0.9f, 0.7f * h}, {r * 0.8f, h}},
			glm::vec4(s.stemColor, 0.2f), transform, b, h, noUv, vertices, indices);
		// Underside of the cap, from the stem out to the rim, with gills on it.
		// The cap is bent as one piece (bendHeight = rim) so its rings stay lined up.
		std::vector<glm::vec2> underside = {{r * 0.8f, h}, {R * 0.6f, h - 0.12f * H}, {R, rim}};
		addLathe(underside, glm::vec4(undersideColor(s), 0.5f * s.glow), transform, b, rim, capUv, vertices, indices);
		addGills(s, underside, transform, vertices, indices);
		// Bell-shaped cap, from the rim up to the tip
		std::vector<glm::vec2> bell;
		for (int i = 0; i <= 10; ++i) {
			float a = 0.5f * glm::pi<float>() * i / 10.0f;
			// max() because cos(90 degrees) comes out slightly negative, and pow() of that is NaN
			bell.push_back({R * pow(glm::max(cos(a), 0.0f), 1.4f), rim + 1.3f * H * sin(a)});
		}
		addLathe(bell, glm::vec4(s.capColor, s.glow), transform, b, rim, capUv, vertices, indices);
	}

	static Shape randomShape(std::mt19937 &rng, float size) {
		std::uniform_real_distribution<float> unit(0.0f, 1.0f);
		Shape s;
		s.stemHeight = size * (0.7f + 0.6f * unit(rng));
		s.stemRadius = size * (0.035f + 0.03f * unit(rng));
		s.capRadius = size * (0.25f + 0.2f * unit(rng));
		s.capHeight = s.capRadius * (0.6f + 0.6f * unit(rng));
		s.bend = s.stemHeight * (unit(rng) - 0.5f) * 0.4f;
		// Teal to blue to violet caps, pale stems
		glm::vec3 teal(0.25f, 0.85f, 0.8f), violet(0.55f, 0.35f, 0.9f);
		s.capColor = glm::mix(teal, violet, unit(rng) * unit(rng));
		s.stemColor = glm::mix(glm::vec3(0.75f, 0.8f, 0.95f), s.capColor, 0.3f);
		s.glow = 1.0f;
		return s;
	}

	// Lamp mushrooms, about twice the character's height, with bright cyan caps
	static Shape lampShape(std::mt19937 &rng) {
		std::uniform_real_distribution<float> unit(0.0f, 1.0f);
		Shape s;
		s.stemHeight = 150.0f + 40.0f * unit(rng);
		s.stemRadius = 5.0f + 1.5f * unit(rng);
		s.capRadius = 45.0f + 10.0f * unit(rng);
		s.capHeight = s.capRadius * 0.8f;
		s.bend = 0.0f;
		s.capColor = glm::vec3(0.3f, 1.0f, 0.95f);
		s.stemColor = glm::vec3(0.7f, 0.85f, 0.95f);
		s.glow = 5.0f;
		return s;
	}

	// Two lamps beside junctions, in diagonally opposite blocks, each leaning at a random angle
	static void buildLamps(float groundHeight, std::vector<Vertex> &vertices, std::vector<GLuint> &indices,
		std::vector<glm::vec3> &lights) {
		std::mt19937 rng(kMushroomSeed + 1);
		std::uniform_real_distribution<float> lean(-kLampLeanDegrees, kLampLeanDegrees);
		const glm::vec2 positions[] = {{kLampOffset, kCrossPathZ - kLampOffset},
			{-kLampOffset, kCrossPathZ - kBlockSize - kLampOffset}};
		for (const glm::vec2 &position : positions) {
			Shape s = lampShape(rng);
			glm::mat4 transform = glm::translate(glm::mat4(1.0f), glm::vec3(position.x, groundHeight, position.y));
			transform = glm::rotate(transform, glm::radians(lean(rng)), glm::vec3(0.0f, 0.0f, 1.0f));
			size_t first = vertices.size();
			addMushroom(s, transform, vertices, indices);
			setSway(vertices, first, glm::vec4(position.x, groundHeight, position.y, -(s.stemHeight + s.capHeight)));   // wind
			for (int k = 0; k < kLampLightCount; ++k) {
				float angle = 2.0f * glm::pi<float>() * k / kLampLightCount;
				glm::vec3 light(kLampLightRing * s.capRadius * cos(angle), s.stemHeight - kLampLightDrop * s.capHeight,
					kLampLightRing * s.capRadius * sin(angle));
				lights.push_back(glm::vec3(transform * glm::vec4(light, 1.0f)));
			}
		}
	}

	// A box from centre - half to centre + half, without its bottom face (it lies on the ground)
	static void addBox(const glm::vec3 &centre, const glm::vec3 &half, const glm::vec4 &color,
		std::vector<Vertex> &vertices, std::vector<GLuint> &indices) {
		const glm::vec3 x(1.0f, 0.0f, 0.0f), y(0.0f, 1.0f, 0.0f), z(0.0f, 0.0f, 1.0f);
		// Each face: outward normal n and two edge directions r, c with cross(r, c) = n, so the
		// triangles face outwards (the path tracer only hits front faces)
		const glm::vec3 faces[5][3] = {{y, z, x}, {x, y, z}, {-x, z, y}, {z, x, y}, {-z, y, x}};
		for (const auto &face : faces) {
			glm::vec3 n = face[0], r = face[1] * glm::dot(face[1], half), c = face[2] * glm::dot(face[2], half);
			glm::vec3 corner = centre + n * std::fabs(glm::dot(n, half)) - r - c;
			std::vector<glm::vec3> points = {corner, corner + 2.0f * c, corner + 2.0f * r, corner + 2.0f * r + 2.0f * c};
			addGrid(points, std::vector<glm::vec4>(4, color), 2, 2, glm::mat4(1.0f), vertices, indices);
		}
	}

	// Wooden planks along the tile's paths
	static void buildBoardwalk(float groundHeight, std::vector<Vertex> &vertices, std::vector<GLuint> &indices) {
		std::mt19937 rng(kMushroomSeed + 2);
		std::uniform_real_distribution<float> shade(1.0f - kPlankShadeVariation, 1.0f + kPlankShadeVariation);
		float y = groundHeight + 0.5f * kPlankThickness;
		float pitch = plankPitch(kTileSize);
		// Paths along z, at x = 0 and on the tile's edge (x = +-475 is shared with the next tile)
		glm::vec3 half(kPlankHalfWidth, 0.5f * kPlankThickness, 0.5f * (pitch - kPlankGap));
		for (float x : {0.0f, -kBlockSize}) {
			for (float z = -0.5f * pitch; z > -kTileSize; z -= pitch) {
				size_t first = vertices.size();
				addBox(glm::vec3(x, y, z), half, plankColor(shade(rng)), vertices, indices);
				setPlankUVs(glm::vec3(x, y, z), half, rng, vertices, first);
			}
		}
		// Paths along x, with the planks turned 90 degrees; none where they cross the paths along z
		glm::vec3 crossHalf(0.5f * (pitch - kPlankGap), 0.5f * kPlankThickness, kPlankHalfWidth);
		for (float z : {kCrossPathZ, kCrossPathZ - kBlockSize}) {
			for (float x = -0.5f * kTileSize + 0.5f * pitch; x < 0.5f * kTileSize; x += pitch) {
				if (distanceToPath(x, 0.0f) - 0.5f * pitch < kPlankHalfWidth) continue;
				size_t first = vertices.size();
				addBox(glm::vec3(x, y, z), crossHalf, plankColor(shade(rng)), vertices, indices);
				setPlankUVs(glm::vec3(x, y, z), crossHalf, rng, vertices, first);
			}
		}
	}

	// A plank's texture coordinates (vertices from `first` on): one board of the texture, at a
	// random place along it, u along the plank's length and v across it (and up its sides)
	static void setPlankUVs(const glm::vec3 &centre, const glm::vec3 &half, std::mt19937 &rng,
		std::vector<Vertex> &vertices, size_t first) {
		bool alongX = half.x > half.z;
		float halfLength = alongX ? half.x : half.z, halfWidth = alongX ? half.z : half.x;
		float scale = kPlankBoardFill / kPlankBoards / (2.0f * halfWidth);   // uv per scene unit
		int board = std::uniform_int_distribution<int>(0, kPlankBoards - 1)(rng);
		float start = std::uniform_real_distribution<float>(0.0f, 1.0f - 2.0f * halfLength * scale)(rng);
		for (size_t i = first; i < vertices.size(); ++i) {
			glm::vec3 p = vertices[i].position - centre;
			float along = alongX ? p.x : p.z, across = alongX ? p.z : p.x;
			vertices[i].uv = glm::vec2(kPlankUVShift + start + (along + halfLength) * scale,
				(board + 0.5f) / kPlankBoards + (across + p.y) * scale);
		}
	}

	// Plank spacing (plank + gap) close to the wanted one, with a whole number of planks in `length`
	static float plankPitch(float length) {
		return length / std::round(length / (kPlankLength + kPlankGap));
	}

	static glm::vec4 plankColor(float shade) {
		return glm::vec4(glm::min(kPlankColor * shade, glm::vec3(1.0f)), 0.0f);
	}

	// Distance from v to the nearest of the parallel paths at offset + k * kBlockSize
	static float distanceToPath(float v, float offset) {
		float d = std::fmod(std::fabs(v - offset), kBlockSize);
		return std::min(d, kBlockSize - d);
	}

	// Distance from a point on the ground (x, z) to the nearest path, along x or along z
	static float distanceToPaths(const glm::vec2 &p) {
		return std::min(distanceToPath(p.x, 0.0f), distanceToPath(p.y, kCrossPathZ));
	}

	// A tapered tube swept along `spine`, with five shallow flutes. Each ring turns to follow
	// the spine's tangent.
	static void addLimb(const std::vector<glm::vec3> &spine, const std::vector<float> &radii, const glm::vec3 &tint,
		int sides, std::vector<Vertex> &vertices, std::vector<GLuint> &indices) {
		GLuint first = static_cast<GLuint>(vertices.size());
		int rings = static_cast<int>(spine.size());
		glm::vec3 axis(1.0f, 0.0f, 0.0f);
		for (int i = 0; i < rings; ++i) {
			glm::vec3 along = glm::normalize(spine[std::min(i + 1, rings - 1)] - spine[std::max(i - 1, 0)]);
			glm::vec3 side = glm::normalize(glm::cross(axis, along));
			axis = glm::cross(along, side);
			for (int j = 0; j <= sides; ++j) {
				float angle = 2.0f * kPi * j / sides;
				glm::vec3 normal = axis * std::cos(angle) + side * std::sin(angle);
				float ridge = 0.88f + 0.12f * std::cos(5.0f * angle);
				vertices.push_back({spine[i] + normal * (radii[i] * ridge), normal, glm::vec4(tint * ridge, 0.0f), kLimbUV});
			}
		}
		addGridIndices(first, rings, sides + 1, indices);
	}

	// Marks the vertices from `first` on as one plant that sways about `sway` (see Vertex::sway)
	static void setSway(std::vector<Vertex> &vertices, size_t first, const glm::vec4 &sway) {
		for (size_t v = first; v < vertices.size(); ++v) vertices[v].sway = sway;
	}

	static glm::vec3 radial(float angle) {
		return glm::vec3(std::cos(angle), 0.0f, std::sin(angle));
	}

	// One tree standing at `base`: a trunk that bends out to a fork, then rises and narrows to a point,
	// with roots, branches, crowns and trailing moss
	static void addTree(const glm::vec3 &base, std::mt19937 &rng, std::uniform_real_distribution<float> &unit,
		std::vector<Vertex> &vertices, std::vector<GLuint> &indices) {
		float r = 13.0f + 23.0f * unit(rng);
		glm::vec3 bend = radial(6.28f * unit(rng)) * r;
		glm::vec3 fork = base + kUp * (145.0f + 145.0f * unit(rng)) + bend;
		// Trunk and roots reach down to the seabed
		float sand = kGroundHeight - kSeabedDepth;
		addLimb({glm::vec3(base.x, sand, base.z), base, base + kUp * 40.0f, fork - bend * 0.4f - kUp * 65.0f, fork,
			fork + kUp * 125.0f - bend, fork + kUp * 390.0f + bend},
			{2.0f * r, 2.0f * r, r, 0.82f * r, 0.72f * r, 0.52f * r, 0.24f * r}, kBarkColor, 12, vertices, indices);
		for (int j = 0; j < 5; ++j) {
			glm::vec3 dir = radial(1.257f * j + 0.7f * unit(rng));
			// Root arching from the water into the trunk
			glm::vec3 rootEnd = base + dir * 65.0f;
			addLimb({glm::vec3(rootEnd.x, sand, rootEnd.z), rootEnd, base + dir * 32.0f + kUp * 18.0f, base + kUp * 65.0f},
				{3.0f, 3.0f, 0.44f * r, 0.65f * r}, kBarkColor, 5, vertices, indices);
			// Branch from higher up the trunk, sagging in the middle and turning up at the end
			glm::vec3 start = fork + kUp * (29.0f * j);
			float reach = 95.0f + 84.0f * unit(rng);
			float rise = 48.0f + 70.0f * unit(rng);
			glm::vec3 end = start + dir * reach + kUp * rise;
			glm::vec3 joint = glm::mix(start, end, 0.55f) - kUp * 30.0f;
			addLimb({start, joint, end, end + dir * 40.0f + kUp * 75.0f},
				{0.62f * r, 0.39f * r, 5.0f, 0.6f}, kBarkColor, 7, vertices, indices);
			// Crown on the branch's end (overlapping its neighbours) and strands of moss hanging from the branch
			glm::vec3 leaf(0.12f, 0.32f + 0.18f * unit(rng), 0.37f);
			addLimb({end, end + kUp * 23.0f, end + kUp * 60.0f, end + kUp * 85.0f},
				{1.0f, 76.0f, 62.0f, 1.0f}, leaf, 9, vertices, indices);
			for (int k = 0; k < 4; ++k) {
				glm::vec3 p = glm::mix(joint, end, unit(rng));
				float hang = 40.0f + 85.0f * unit(rng);
				size_t first = vertices.size();
				addLimb({p, p - kUp * 33.0f + dir * 4.0f, p - kUp * hang}, {2.0f, 1.3f, 0.2f}, leaf, 4, vertices, indices);
				setSway(vertices, first, glm::vec4(p, -hang));   // swings in the wind from where it hangs
			}
		}
	}

	// Fans of reed blades breaking up the shoreline, off the paths
	static void addReeds(float waterHeight, std::mt19937 &rng, std::uniform_real_distribution<float> &unit,
		std::vector<Vertex> &vertices, std::vector<GLuint> &indices) {
		for (int i = 0; i < kReedFans; ++i) {
			float x = (unit(rng) - 0.5f) * kTileSize;
			float z = -unit(rng) * kTileSize;
			if (distanceToPaths(glm::vec2(x, z)) < kReedPathClearance) continue;
			glm::vec3 p(x, waterHeight - 1.0f, z);
			size_t first = vertices.size();
			for (int j = 0; j < 9; ++j) {
				glm::vec3 dir = radial(2.4f * j);
				float h = 9.0f + 23.0f * unit(rng);
				// From the seabed up through the water, then fanning out
				addLimb({glm::vec3(p.x, waterHeight - kSeabedDepth, p.z), p, p + dir * 6.0f + kUp * (0.55f * h), p + dir * 17.0f + kUp * h},
					{1.0f, 1.0f, 2.4f, 0.08f}, kReedColor, 3, vertices, indices);
			}
			setSway(vertices, first, glm::vec4(p, kReedHeight));
		}
	}

	// Trees on a jittered grid, clear of the paths and the junction's lamp, then reeds
	static void buildForest(float waterHeight, std::vector<Vertex> &vertices, std::vector<GLuint> &indices) {
		std::mt19937 rng(kTreeSeed);
		std::uniform_real_distribution<float> unit(0.0f, 1.0f);
		for (int i = 0; i < kTreeGrid * kTreeGrid; ++i) {
			float x = ((i % kTreeGrid + unit(rng)) / kTreeGrid - 0.5f) * kTileSize;
			float z = -(i / kTreeGrid + unit(rng)) / kTreeGrid * kTileSize;
			bool nearLamp = std::fabs(x) < 140.0f && std::fabs(z - (kCrossPathZ - kLampOffset)) < 90.0f;
			if (distanceToPaths(glm::vec2(x, z)) < kTreePathClearance || nearLamp) continue;
			addTree(glm::vec3(x, waterHeight - 6.0f, z), rng, unit, vertices, indices);
		}
		addReeds(waterHeight, rng, unit, vertices, indices);
	}

	// Moss strands that would hang into a mushroom cap (in this tile or the next, allowing for their
	// swing in the wind) are shortened to end just above it. Caps are the textured vertices.
	static void keepMossAboveCaps(std::vector<Vertex> &vertices) {
		std::vector<glm::vec3> caps;
		for (const Vertex &v : vertices) {
			if (v.uv.x >= 0.0f && v.uv.x < kPlankUVShift) caps.push_back(v.position);
		}
		size_t first = 0;
		while (first < vertices.size()) {
			size_t last = first + 1;
			while (last < vertices.size() && vertices[last].sway == vertices[first].sway) ++last;
			shortenStrand(vertices, first, last, caps);
			first = last;
		}
	}

	// Vertices [first, last) share one sway; if they are a moss strand (hanging below its pivot)
	// over a cap, squash it upwards towards its pivot to end above the cap
	static void shortenStrand(std::vector<Vertex> &vertices, size_t first, size_t last, const std::vector<glm::vec3> &caps) {
		float hang = -vertices[first].sway.w;
		if (hang <= 0.0f) return;
		glm::vec3 top(vertices[first].sway);
		float lowest = top.y;
		for (size_t v = first; v < last; ++v) lowest = std::min(lowest, vertices[v].position.y);
		if (lowest > top.y - 0.5f * hang) return;   // a lamp (pivot at its foot), not moss
		float reach = 6.0f + kMossWind * hang;      // the strand's bend and radius, and its swing
		float highestCap = -FLT_MAX;
		for (const glm::vec3 &c : caps) {
			glm::vec2 d = glm::vec2(c.x, c.z) - glm::vec2(top.x, top.z);
			d -= kTileSize * glm::round(d / kTileSize);   // the nearest tile copy
			if (glm::length(d) < reach && c.y < top.y && c.y > lowest - kMossCapClearance) highestCap = std::max(highestCap, c.y);
		}
		if (highestCap == -FLT_MAX) return;
		float newHang = std::max(top.y - (highestCap + kMossCapClearance), 1.0f);
		float scale = newHang / hang;
		for (size_t v = first; v < last; ++v) {
			vertices[v].position.y = top.y - (top.y - vertices[v].position.y) * scale;
			vertices[v].sway.w = -newHang;
		}
	}

	// Glow the caps cast onto low surfaces and the water: soft pools baked once into a map of the
	// tile (repeating with it), used by both the OpenGL shaders and the path tracer
	std::vector<glm::vec3> spill;
	GLuint spillTextureID = 0;
	void bakePool(const glm::vec3 &cap, const Shape &shape) {
		const int n = kSpillSize;
		float radius = 19.0f + shape.capRadius * 2.7f;
		for (int y = 0; y < n; ++y) {
			for (int x = 0; x < n; ++x) {
				glm::vec2 d = glm::vec2(x + 0.5f, y + 0.5f) * (kTileSize / n) - glm::vec2(cap.x, cap.z);
				d -= glm::round(d / kTileSize) * kTileSize;
				float w = std::max(0.0f, 1.0f - glm::dot(d, d) / (radius * radius));
				spill[y * n + x] += shape.capColor * shape.capColor * (0.24f * w * w * w);
			}
		}
	}

	// Clusters of mushrooms spread evenly over the tile, off the paths
	void buildScene(float groundHeight, std::vector<Vertex> &vertices, std::vector<GLuint> &indices) {
		std::mt19937 rng(kMushroomSeed);
		std::uniform_real_distribution<float> unit(0.0f, 1.0f);
		for (int cluster = 0; cluster < kClustersPerTile; ++cluster) {
			glm::vec2 centre(kTileSize * (unit(rng) - 0.5f), -kTileSize * unit(rng));
			// Mushrooms further from the paths can grow bigger
			float clusterSize = 15.0f + 50.0f * unit(rng) * glm::min(distanceToPaths(centre) / (0.5f * kBlockSize), 1.0f);
			int count = 1 + static_cast<int>(unit(rng) * 5.0f);
			for (int k = 0; k < count; ++k) {
				float size = clusterSize * (0.4f + 0.8f * unit(rng));
				float angle = 2.0f * glm::pi<float>() * unit(rng);
				glm::vec2 offset = glm::vec2(cos(angle), sin(angle)) * clusterSize * 0.8f * unit(rng);
				glm::vec2 p = centre + offset;
				if (distanceToPaths(p) < kPathHalfWidth) continue;
				float tilt = glm::radians(12.0f) * unit(rng);
				glm::mat4 transform = glm::translate(glm::mat4(1.0f), glm::vec3(p.x, groundHeight, p.y));
				transform = glm::rotate(transform, tilt, glm::vec3(cos(angle), 0.0f, sin(angle)));
				transform = glm::rotate(transform, angle, glm::vec3(0.0f, 1.0f, 0.0f));
				Shape shape = randomShape(rng, size);
				size_t first = vertices.size();
				addMushroom(shape, transform, vertices, indices);
				bakePool(glm::vec3(transform * glm::vec4(shape.bend, shape.stemHeight, 0.0f, 1.0f)), shape);
				float height = shape.stemHeight + shape.capHeight;
				setSway(vertices, first, glm::vec4(p.x, groundHeight, p.y, height));
			}
		}
	}

	void initialize(float groundHeight) {
		std::vector<Vertex> vertices;
		std::vector<GLuint> indices;
		buildForest(groundHeight, vertices, indices);
		spill.assign(kSpillSize * kSpillSize, glm::vec3(0.0f));
		buildScene(groundHeight, vertices, indices);
		glGenTextures(1, &spillTextureID);
		glActiveTexture(GL_TEXTURE9);
		glBindTexture(GL_TEXTURE_2D, spillTextureID);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB16F, kSpillSize, kSpillSize, 0, GL_RGB, GL_FLOAT, spill.data());
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glActiveTexture(GL_TEXTURE0);
		buildLamps(groundHeight, vertices, indices, lampLights);
		buildBoardwalk(groundHeight, vertices, indices);
		keepMossAboveCaps(vertices);
		indexCount = static_cast<GLsizei>(indices.size());
		meshVertices = vertices;
		meshIndices = indices;
		// The gill ridges go last, so far tiles and shadow passes can leave them out (the underside stays).
		// Not the lamps' (alpha 2.5): their glowing gills are seen from far away
		std::vector<GLuint> ridges;
		size_t write = 0;
		for (size_t i = 0; i < indices.size(); i += 3) {
			const Vertex &v = vertices[indices[i]];
			if (v.uv.x < 0.0f && v.color.a > 0.2f && v.color.a < 1.0f) {
				ridges.insert(ridges.end(), indices.begin() + i, indices.begin() + i + 3);
			} else {
				for (int k = 0; k < 3; ++k) indices[write++] = indices[i + k];
			}
		}
		coarseCount = static_cast<GLsizei>(write);
		std::copy(ridges.begin(), ridges.end(), indices.begin() + write);

		glGenVertexArrays(1, &vertexArrayID);
		glBindVertexArray(vertexArrayID);
		glGenBuffers(1, &vertexBufferID);
		glBindBuffer(GL_ARRAY_BUFFER, vertexBufferID);
		glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STATIC_DRAW);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)offsetof(Vertex, position));
		glEnableVertexAttribArray(1);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)offsetof(Vertex, normal));
		glEnableVertexAttribArray(2);
		glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)offsetof(Vertex, color));
		glEnableVertexAttribArray(3);
		glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)offsetof(Vertex, uv));
		glEnableVertexAttribArray(4);
		glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)offsetof(Vertex, sway));
		glGenBuffers(1, &indexBufferID);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indexBufferID);
		glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(GLuint), indices.data(), GL_STATIC_DRAW);
		glBindVertexArray(0);

		programID = LoadShadersFromFile(mushroomVertPath, mushroomFragPath);
		if (programID == 0) {
			std::cerr << "Failed to load mushroom shaders." << std::endl;
			return;
		}
		mvpMatrixID = glGetUniformLocation(programID, "MVP");
		textureSamplerID = glGetUniformLocation(programID, "textureSampler");
		textureID = LoadTextureTileBox(mushroomTexturePath);
		plankTextureID = LoadTextureTileBox(plankTexturePath);
		glUseProgram(programID);
		glUniform1i(glGetUniformLocation(programID, "plankSampler"), kPlankTextureUnit - GL_TEXTURE0);
		glUniform1f(glGetUniformLocation(programID, "plankUVShift"), kPlankUVShift);
	}

	// The lights are set beforehand (setFrameLights, setTileLamps). detailed: with the gill ridges
	void render(const glm::mat4 &viewProjection, bool detailed) {
		if (programID == 0) {
			return;
		}
		glUseProgram(programID);
		glUniformMatrix4fv(mvpMatrixID, 1, GL_FALSE, &viewProjection[0][0]);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, textureID);
		glUniform1i(textureSamplerID, 0);
		glActiveTexture(kPlankTextureUnit);
		glBindTexture(GL_TEXTURE_2D, plankTextureID);
		glActiveTexture(GL_TEXTURE0);
		glBindVertexArray(vertexArrayID);
		glDrawElements(GL_TRIANGLES, detailed ? indexCount : coarseCount, GL_UNSIGNED_INT, nullptr);
		glBindVertexArray(0);
	}

	void cleanup() {
		glDeleteBuffers(1, &vertexBufferID);
		glDeleteBuffers(1, &indexBufferID);
		glDeleteVertexArrays(1, &vertexArrayID);
		glDeleteTextures(1, &textureID);
		glDeleteTextures(1, &plankTextureID);
		glDeleteTextures(1, &spillTextureID);
		glDeleteProgram(programID);
	}
};

struct Character {
	// Shader variable IDs
	GLuint mvpMatrixID;
	GLuint modelMatrixID;
	GLuint jointMatricesID;
	GLuint lightPositionID;
	GLuint lightIntensityID;
	GLuint textureSamplerID;
	GLuint lampCountID;
	GLuint lampPositionsID;
	GLuint lampIntensitiesID;
	GLuint lampRangeID;
	GLuint programID;
	GLuint textureID = 0;

	tinygltf::Model model;

	// Placement of the character in the world (identity for now)
	glm::mat4 modelMatrix = glm::mat4(1.0f);

	// Each VAO corresponds to each mesh primitive in the GLTF model
	struct PrimitiveObject {
		GLuint vao;
		std::map<int, GLuint> vbos;
	};
	std::vector<PrimitiveObject> primitiveObjects;

	// Skinning 
	struct SkinObject {
		// Transforms the geometry into the space of the respective joint
		std::vector<glm::mat4> inverseBindMatrices;  

		// Transforms the geometry following the movement of the joints
		std::vector<glm::mat4> globalJointTransforms;

		// Combined transforms
		std::vector<glm::mat4> jointMatrices;
	};
	std::vector<SkinObject> skinObjects;

	// Animation 
	struct SamplerObject {
		std::vector<float> input;
		std::vector<glm::vec4> output;
		int interpolation;
	};
	struct ChannelObject {
		int sampler;
		std::string targetPath;
		int targetNode;
	}; 
	struct AnimationObject {
		std::vector<SamplerObject> samplers;	// Animation data
	};
	std::vector<AnimationObject> animationObjects;

	glm::mat4 getNodeTransform(const tinygltf::Node& node) {
		glm::mat4 transform(1.0f); 

		if (node.matrix.size() == 16) {
			transform = glm::make_mat4(node.matrix.data());
		} else {
			if (node.translation.size() == 3) {
				transform = glm::translate(transform, glm::vec3(node.translation[0], node.translation[1], node.translation[2]));
			}
			if (node.rotation.size() == 4) {
				glm::quat q(node.rotation[3], node.rotation[0], node.rotation[1], node.rotation[2]);
				transform *= glm::mat4_cast(q);
			}
			if (node.scale.size() == 3) {
				transform = glm::scale(transform, glm::vec3(node.scale[0], node.scale[1], node.scale[2]));
			}
		}
		return transform;
	}

	void computeLocalNodeTransform(const tinygltf::Model& model, 
		int nodeIndex, 
		std::vector<glm::mat4> &localTransforms)
	{
		localTransforms[nodeIndex] = getNodeTransform(model.nodes[nodeIndex]);
		for(int i : model.nodes[nodeIndex].children){
			computeLocalNodeTransform(model, i, localTransforms);
		}
	}

	void computeGlobalNodeTransform(const tinygltf::Model& model, 
		const std::vector<glm::mat4> &localTransforms,
		int nodeIndex, const glm::mat4& parentTransform, 
		std::vector<glm::mat4> &globalTransforms)
	{
		glm::mat4 global = parentTransform * localTransforms[nodeIndex];
		globalTransforms[nodeIndex] = global;
		for(int i : model.nodes[nodeIndex].children){
			computeGlobalNodeTransform(model, localTransforms, i, global, globalTransforms);
		}
	}

	int findRootIndex(const tinygltf::Model &model) {
		for (size_t i = 0; i < model.nodes.size(); ++i) {
			if (model.nodes[i].name == "Hips") {
				return static_cast<int>(i);
			}
		}
		return -1;
	}

	std::vector<SkinObject> prepareSkinning(const tinygltf::Model &model) {
		std::vector<SkinObject> skinObjects;

		// In our Blender exporter, the default number of joints that may influence a vertex is set to 4, just for convenient implementation in shaders.

		for (size_t i = 0; i < model.skins.size(); i++) {
			SkinObject skinObject;

			const tinygltf::Skin &skin = model.skins[i];

			// Read inverseBindMatrices
			const tinygltf::Accessor &accessor = model.accessors[skin.inverseBindMatrices];
			assert(accessor.type == TINYGLTF_TYPE_MAT4);
			const tinygltf::BufferView &bufferView = model.bufferViews[accessor.bufferView];
			const tinygltf::Buffer &buffer = model.buffers[bufferView.buffer];
			const float *ptr = reinterpret_cast<const float *>(
            	buffer.data.data() + accessor.byteOffset + bufferView.byteOffset);
			
			skinObject.inverseBindMatrices.resize(accessor.count);
			for (size_t j = 0; j < accessor.count; j++) {
				float m[16];
				memcpy(m, ptr + j * 16, 16 * sizeof(float));
				skinObject.inverseBindMatrices[j] = glm::make_mat4(m);
			}

			assert(skin.joints.size() == accessor.count);

			skinObject.globalJointTransforms.resize(skin.joints.size());
			skinObject.jointMatrices.resize(skin.joints.size());

			int rootIndex = findRootIndex(model);
			if (rootIndex == -1){
				std::cerr << "Root not found" << std::endl;
				return skinObjects;
			}
			std::vector<glm::mat4> local(model.nodes.size());
			std::vector<glm::mat4> global(model.nodes.size());
			computeLocalNodeTransform(model, rootIndex, local);
			computeGlobalNodeTransform(model, local, rootIndex, glm::mat4(1.0f), global);

			for (size_t j = 0; j < skin.joints.size(); ++j) {
				skinObject.globalJointTransforms[j] = global[skin.joints[j]];
				skinObject.jointMatrices[j] = global[skin.joints[j]] * skinObject.inverseBindMatrices[j];
			}

			skinObjects.push_back(skinObject);
		}
		return skinObjects;
	}

	int findKeyframeIndex(const std::vector<float>& times, float animationTime) 
	{
		int left = 0;
		int right = times.size() - 1;

		while (left <= right) {
			int mid = (left + right) / 2;

			if (mid + 1 < times.size() && times[mid] <= animationTime && animationTime < times[mid + 1]) {
				return mid;
			}
			else if (times[mid] > animationTime) {
				right = mid - 1;
			}
			else { // animationTime >= times[mid + 1]
				left = mid + 1;
			}
		}

		// Target not found
		return times.size() - 2;
	}

	std::vector<AnimationObject> prepareAnimation(const tinygltf::Model &model) 
	{
		std::vector<AnimationObject> animationObjects;
		for (const auto &anim : model.animations) {
			AnimationObject animationObject;
			
			for (const auto &sampler : anim.samplers) {
				SamplerObject samplerObject;

				const tinygltf::Accessor &inputAccessor = model.accessors[sampler.input];
				const tinygltf::BufferView &inputBufferView = model.bufferViews[inputAccessor.bufferView];
				const tinygltf::Buffer &inputBuffer = model.buffers[inputBufferView.buffer];

				assert(inputAccessor.componentType == TINYGLTF_COMPONENT_TYPE_FLOAT);
				assert(inputAccessor.type == TINYGLTF_TYPE_SCALAR);

				// Input (time) values
				samplerObject.input.resize(inputAccessor.count);

				const unsigned char *inputPtr = &inputBuffer.data[inputBufferView.byteOffset + inputAccessor.byteOffset];
				const float *inputBuf = reinterpret_cast<const float*>(inputPtr);

				// Read input (time) values
				int stride = inputAccessor.ByteStride(inputBufferView);
				for (size_t i = 0; i < inputAccessor.count; ++i) {
					samplerObject.input[i] = *reinterpret_cast<const float*>(inputPtr + i * stride);
				}
				
				const tinygltf::Accessor &outputAccessor = model.accessors[sampler.output];
				const tinygltf::BufferView &outputBufferView = model.bufferViews[outputAccessor.bufferView];
				const tinygltf::Buffer &outputBuffer = model.buffers[outputBufferView.buffer];

				assert(outputAccessor.componentType == TINYGLTF_COMPONENT_TYPE_FLOAT);

				const unsigned char *outputPtr = &outputBuffer.data[outputBufferView.byteOffset + outputAccessor.byteOffset];
				const float *outputBuf = reinterpret_cast<const float*>(outputPtr);

				int outputStride = outputAccessor.ByteStride(outputBufferView);
				
				// Output values
				samplerObject.output.resize(outputAccessor.count);
				
				for (size_t i = 0; i < outputAccessor.count; ++i) {

					if (outputAccessor.type == TINYGLTF_TYPE_VEC3) {
						memcpy(&samplerObject.output[i], outputPtr + i * 3 * sizeof(float), 3 * sizeof(float));
					} else if (outputAccessor.type == TINYGLTF_TYPE_VEC4) {
						memcpy(&samplerObject.output[i], outputPtr + i * 4 * sizeof(float), 4 * sizeof(float));
					} else {
						std::cout << "Unsupport accessor type ..." << std::endl;
					}

				}

				animationObject.samplers.push_back(samplerObject);			
			}

			animationObjects.push_back(animationObject);
		}
		return animationObjects;
	}

	void updateAnimation(
		const tinygltf::Model &model, 
		const tinygltf::Animation &anim, 
		const AnimationObject &animationObject, 
		float time,
		std::vector<glm::mat4> &nodeTransforms) 
	{
		// There are many channels so we have to accumulate the transforms 
		for (const auto &channel : anim.channels) {
			
			int targetNodeIndex = channel.target_node;
			const auto &sampler = anim.samplers[channel.sampler];
			
			// Access output (value) data for the channel
			const tinygltf::Accessor &outputAccessor = model.accessors[sampler.output];
			const tinygltf::BufferView &outputBufferView = model.bufferViews[outputAccessor.bufferView];
			const tinygltf::Buffer &outputBuffer = model.buffers[outputBufferView.buffer];

			// Calculate current animation time (wrap if necessary)
			const std::vector<float> &times = animationObject.samplers[channel.sampler].input;
			float animationTime = fmod(time, times.back());
			
			int keyframeIndex = findKeyframeIndex(times, animationTime); 
			int nextIndex = keyframeIndex + 1;
			float t0 = times[keyframeIndex];
			float t1 = times[nextIndex];
			float t = (animationTime - t0) / (t1 - t0);
			
			const unsigned char *outputPtr = &outputBuffer.data[outputBufferView.byteOffset + outputAccessor.byteOffset];
			const float *outputBuf = reinterpret_cast<const float*>(outputPtr);

			if (channel.target_path == "translation") {
				glm::vec3 translation0, translation1;
				memcpy(&translation0, outputPtr + keyframeIndex * 3 * sizeof(float), 3 * sizeof(float));
				memcpy(&translation1, outputPtr + nextIndex * 3 * sizeof(float), 3 * sizeof(float));
				glm::vec3 translation = glm::mix(translation0, translation1, t);
				if (model.nodes[targetNodeIndex].name == "Hips") {
					// Jog on the spot: drop sideways/forward travel, keep the vertical bounce
					translation.x = 0.0f;
					translation.z = 0.0f;
				}
				nodeTransforms[targetNodeIndex] = glm::translate(nodeTransforms[targetNodeIndex], translation);
			} else if (channel.target_path == "rotation") {
				glm::quat rotation0, rotation1;
				memcpy(&rotation0, outputPtr + keyframeIndex * 4 * sizeof(float), 4 * sizeof(float));
				memcpy(&rotation1, outputPtr + nextIndex * 4 * sizeof(float), 4 * sizeof(float));
				glm::quat rotation = glm::slerp(rotation0, rotation1, t);
				if (model.nodes[targetNodeIndex].name == "Hips") {
					// Drop the whole Hips rotation (turn, lean and sway) so the body stays upright and facing one way
					rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
				}
				nodeTransforms[targetNodeIndex] *= glm::mat4_cast(rotation);
			} else if (channel.target_path == "scale") {
				glm::vec3 scale0, scale1;
				memcpy(&scale0, outputPtr + keyframeIndex * 3 * sizeof(float), 3 * sizeof(float));
				memcpy(&scale1, outputPtr + nextIndex * 3 * sizeof(float), 3 * sizeof(float));
				glm::vec3 scale = glm::mix(scale0, scale1, t);
				nodeTransforms[targetNodeIndex] = glm::scale(nodeTransforms[targetNodeIndex], scale);
			}
		}
	}

	void updateSkinning(const std::vector<glm::mat4> &nodeTransforms) {

		int rootIndex = findRootIndex(model);
		if (rootIndex < 0 || skinObjects.empty()) {
			return;
		}
		std::vector<glm::mat4> global(model.nodes.size(), glm::mat4(1.0f));
		computeGlobalNodeTransform(model, nodeTransforms, rootIndex, glm::mat4(1.0f), global);

		const tinygltf::Skin &skin = model.skins[0];
		SkinObject &skinObject = skinObjects[0];
		for (size_t j = 0; j < skin.joints.size(); ++j) {
			skinObject.globalJointTransforms[j] = global[skin.joints[j]];
			skinObject.jointMatrices[j] = global[skin.joints[j]] * skinObject.inverseBindMatrices[j];
		}
	}

	int findNodeIndex(const std::string &name) const {
		for (size_t i = 0; i < model.nodes.size(); ++i) {
			if (model.nodes[i].name == name) {
				return static_cast<int>(i);
			}
		}
		return -1;
	}

	// Swings the upper arm down at the shoulder
	void lowerArm(const std::string &armName, const std::string &foreArmName,
		const std::vector<glm::mat4> &global, std::vector<glm::mat4> &local) const
	{
		const float gapDegrees = 8.0f;
		int arm = findNodeIndex(armName), foreArm = findNodeIndex(foreArmName);
		if (arm < 0 || foreArm < 0) {
			return;
		}
		glm::vec3 shoulder(global[arm][3]);
		glm::vec3 current = glm::normalize(glm::vec3(global[foreArm][3]) - shoulder);
		float side = current.x >= 0.0f ? 1.0f : -1.0f;
		float gap = glm::radians(gapDegrees);
		glm::vec3 target(side * sin(gap), -cos(gap), 0.0f);
		glm::vec3 axis = glm::cross(current, target);
		if (glm::length(axis) < 1e-6f) {
			return;
		}
		float angle = acos(glm::clamp(glm::dot(current, target), -1.0f, 1.0f));
		glm::mat4 swing = glm::translate(glm::mat4(1.0f), shoulder) *
			glm::mat4_cast(glm::angleAxis(angle, glm::normalize(axis))) *
			glm::translate(glm::mat4(1.0f), -shoulder);
		local[arm] = local[arm] * glm::inverse(global[arm]) * swing * global[arm];
	}

	// T-pose with arms down
	std::vector<glm::mat4> standingNodeTransforms() {
		std::vector<glm::mat4> local(model.nodes.size(), glm::mat4(1.0f));
		int rootIndex = findRootIndex(model);
		if (rootIndex < 0) {
			return local;
		}
		std::vector<glm::mat4> global(model.nodes.size(), glm::mat4(1.0f));
		computeLocalNodeTransform(model, rootIndex, local);
		computeGlobalNodeTransform(model, local, rootIndex, glm::mat4(1.0f), global);
		lowerArm("LeftArm", "LeftForeArm", global, local);
		lowerArm("RightArm", "RightForeArm", global, local);
		return local;
	}

	void updateStandingPose() {
		updateSkinning(standingNodeTransforms());
	}

	static glm::mat4 blendTransform(const glm::mat4 &a, const glm::mat4 &b, float t) {
		glm::vec3 scaleA(glm::length(glm::vec3(a[0])), glm::length(glm::vec3(a[1])), glm::length(glm::vec3(a[2])));
		glm::vec3 scaleB(glm::length(glm::vec3(b[0])), glm::length(glm::vec3(b[1])), glm::length(glm::vec3(b[2])));
		glm::quat rotationA = glm::quat_cast(glm::mat3(glm::vec3(a[0]) / scaleA.x, glm::vec3(a[1]) / scaleA.y, glm::vec3(a[2]) / scaleA.z));
		glm::quat rotationB = glm::quat_cast(glm::mat3(glm::vec3(b[0]) / scaleB.x, glm::vec3(b[1]) / scaleB.y, glm::vec3(b[2]) / scaleB.z));
		glm::vec3 translation = glm::mix(glm::vec3(a[3]), glm::vec3(b[3]), t);
		return glm::translate(glm::mat4(1.0f), translation) *
			glm::mat4_cast(glm::slerp(rotationA, rotationB, t)) *
			glm::scale(glm::mat4(1.0f), glm::mix(scaleA, scaleB, t));
	}

	// 0 = jog, 1 = standing
	void updateBlended(float time, float standingWeight) {
		if (model.animations.empty() || animationObjects.empty()) {
			return;
		}
		std::vector<glm::mat4> jog(model.nodes.size(), glm::mat4(1.0f));
		updateAnimation(model, model.animations[0], animationObjects[0], time, jog);
		std::vector<glm::mat4> standing = standingNodeTransforms();
		std::vector<glm::mat4> blended(model.nodes.size());
		for (size_t i = 0; i < blended.size(); ++i) {
			blended[i] = blendTransform(jog[i], standing[i], standingWeight);
		}
		updateSkinning(blended);
	}

	float lowestFootHeight() const {
		const tinygltf::Skin &skin = model.skins[0];
		float lowest = 1e30f;
		for (size_t j = 0; j < skin.joints.size(); ++j) {
			const std::string &name = model.nodes[skin.joints[j]].name;
			if (name.find("Foot") != std::string::npos || name.find("ToeBase") != std::string::npos) {
				lowest = glm::min(lowest, skinObjects[0].globalJointTransforms[j][3].y);
			}
		}
		return lowest;
	}

	void update(float time) {

		if (model.animations.empty() || animationObjects.empty()) {
			return;
		}

		// Start from identity: updateAnimation builds T * R * S onto these
		std::vector<glm::mat4> nodeTransforms(model.nodes.size(), glm::mat4(1.0f));
		updateAnimation(model, model.animations[0], animationObjects[0], time, nodeTransforms);
		updateSkinning(nodeTransforms);
	}

	bool loadModel(tinygltf::Model &model, const char *filename) {
		tinygltf::TinyGLTF loader;
		std::string err;
		std::string warn;

		bool res = loader.LoadASCIIFromFile(&model, &err, &warn, filename);
		if (!warn.empty()) {
			std::cout << "WARN: " << warn << std::endl;
		}

		if (!err.empty()) {
			std::cout << "ERR: " << err << std::endl;
		}

		if (!res)
			std::cout << "Failed to load glTF: " << filename << std::endl;
		else
			std::cout << "Loaded glTF: " << filename << std::endl;

		return res;
	}

	void initialize() {
		// Modify your path if needed
		if (!loadModel(model, "../project/model/mycena/mycena.gltf")) {
			return;
		}

		// Prepare buffers for rendering 
		primitiveObjects = bindModel(model);

		// Prepare joint matrices
		skinObjects = prepareSkinning(model);

		// Prepare animation data 
		animationObjects = prepareAnimation(model);

		// Create and compile our GLSL program from the shaders
		programID = LoadShadersFromFile(botVertPath, botFragPath);
		if (programID == 0)
		{
			std::cerr << "Failed to load shaders." << std::endl;
			return;
		}

		// Get a handle for GLSL variables
		mvpMatrixID = glGetUniformLocation(programID, "MVP");
		modelMatrixID = glGetUniformLocation(programID, "modelMatrix");
		lightPositionID = glGetUniformLocation(programID, "lightPosition");
		lightIntensityID = glGetUniformLocation(programID, "lightIntensity");
		jointMatricesID = glGetUniformLocation(programID, "jointMatrices");
		textureSamplerID = glGetUniformLocation(programID, "textureSampler");
		lampCountID = glGetUniformLocation(programID, "lampCount");
		lampPositionsID = glGetUniformLocation(programID, "lampPositions");
		lampIntensitiesID = glGetUniformLocation(programID, "lampIntensities");
		lampRangeID = glGetUniformLocation(programID, "lampRange");

		textureID = loadBaseColorTexture(model);
	}

	// Uploads the first glTF image (the colour atlas) as an OpenGL texture
	static GLuint loadBaseColorTexture(const tinygltf::Model &model) {
		if (model.images.empty() || model.images[0].image.empty()) {
			std::cerr << "Model has no texture image." << std::endl;
			return 0;
		}
		const tinygltf::Image &image = model.images[0];
		GLenum format = image.component == 4 ? GL_RGBA : GL_RGB;
		GLuint texture;
		glGenTextures(1, &texture);
		glBindTexture(GL_TEXTURE_2D, texture);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glTexImage2D(GL_TEXTURE_2D, 0, format, image.width, image.height, 0,
			format, GL_UNSIGNED_BYTE, image.image.data());
		glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
		glGenerateMipmap(GL_TEXTURE_2D);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		return texture;
	}

	void bindMesh(std::vector<PrimitiveObject> &primitiveObjects,
				tinygltf::Model &model, tinygltf::Mesh &mesh) {

		std::map<int, GLuint> vbos;
		for (size_t i = 0; i < model.bufferViews.size(); ++i) {
			const tinygltf::BufferView &bufferView = model.bufferViews[i];

			int target = bufferView.target;
			
			if (bufferView.target == 0) { 
				// The bufferView with target == 0 in our model refers to 
				// the skinning weights, for 25 joints, each 4x4 matrix (16 floats), totaling to 400 floats or 1600 bytes. 
				// So it is considered safe to skip the warning.
				//std::cout << "WARN: bufferView.target is zero" << std::endl;
				continue;
			}

			const tinygltf::Buffer &buffer = model.buffers[bufferView.buffer];
			GLuint vbo;
			glGenBuffers(1, &vbo);
			glBindBuffer(target, vbo);
			glBufferData(target, bufferView.byteLength,
						&buffer.data.at(0) + bufferView.byteOffset, GL_STATIC_DRAW);
			
			vbos[i] = vbo;
		}

		// Each mesh can contain several primitives (or parts), each we need to 
		// bind to an OpenGL vertex array object
		for (size_t i = 0; i < mesh.primitives.size(); ++i) {

			tinygltf::Primitive primitive = mesh.primitives[i];
			tinygltf::Accessor indexAccessor = model.accessors[primitive.indices];

			GLuint vao;
			glGenVertexArrays(1, &vao);
			glBindVertexArray(vao);

			for (auto &attrib : primitive.attributes) {
				tinygltf::Accessor accessor = model.accessors[attrib.second];
				int byteStride =
					accessor.ByteStride(model.bufferViews[accessor.bufferView]);
				glBindBuffer(GL_ARRAY_BUFFER, vbos[accessor.bufferView]);

				int size = 1;
				if (accessor.type != TINYGLTF_TYPE_SCALAR) {
					size = accessor.type;
				}

				int vaa = -1;
				if (attrib.first.compare("POSITION") == 0) vaa = 0;
				if (attrib.first.compare("NORMAL") == 0) vaa = 1;
				if (attrib.first.compare("TEXCOORD_0") == 0) vaa = 2;
				if (attrib.first.compare("JOINTS_0") == 0) vaa = 3;
				if (attrib.first.compare("WEIGHTS_0") == 0) vaa = 4;
				if (vaa > -1) {
					glEnableVertexAttribArray(vaa);
					glVertexAttribPointer(vaa, size, accessor.componentType,
										accessor.normalized ? GL_TRUE : GL_FALSE,
										byteStride, BUFFER_OFFSET(accessor.byteOffset));
				} else {
					std::cout << "vaa missing: " << attrib.first << std::endl;
				}
			}

			// Record VAO for later use
			PrimitiveObject primitiveObject;
			primitiveObject.vao = vao;
			primitiveObject.vbos = vbos;
			primitiveObjects.push_back(primitiveObject);

			glBindVertexArray(0);
		}
	}

	void bindModelNodes(std::vector<PrimitiveObject> &primitiveObjects, 
						tinygltf::Model &model,
						tinygltf::Node &node) {
		// Bind buffers for the current mesh at the node
		if ((node.mesh >= 0) && (node.mesh < model.meshes.size())) {
			bindMesh(primitiveObjects, model, model.meshes[node.mesh]);
		}

		// Recursive into children nodes
		for (size_t i = 0; i < node.children.size(); i++) {
			assert((node.children[i] >= 0) && (node.children[i] < model.nodes.size()));
			bindModelNodes(primitiveObjects, model, model.nodes[node.children[i]]);
		}
	}

	std::vector<PrimitiveObject> bindModel(tinygltf::Model &model) {
		std::vector<PrimitiveObject> primitiveObjects;

		const tinygltf::Scene &scene = model.scenes[model.defaultScene];
		for (size_t i = 0; i < scene.nodes.size(); ++i) {
			assert((scene.nodes[i] >= 0) && (scene.nodes[i] < model.nodes.size()));
			bindModelNodes(primitiveObjects, model, model.nodes[scene.nodes[i]]);
		}

		return primitiveObjects;
	}

	void drawMesh(const std::vector<PrimitiveObject> &primitiveObjects,
				tinygltf::Model &model, tinygltf::Mesh &mesh) {
		
		for (size_t i = 0; i < mesh.primitives.size(); ++i) 
		{
			GLuint vao = primitiveObjects[i].vao;
			std::map<int, GLuint> vbos = primitiveObjects[i].vbos;

			glBindVertexArray(vao);

			tinygltf::Primitive primitive = mesh.primitives[i];
			tinygltf::Accessor indexAccessor = model.accessors[primitive.indices];

			glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, vbos.at(indexAccessor.bufferView));

			glDrawElements(primitive.mode, indexAccessor.count,
						indexAccessor.componentType,
						BUFFER_OFFSET(indexAccessor.byteOffset));

			glBindVertexArray(0);
		}
	}

	void drawModelNodes(const std::vector<PrimitiveObject>& primitiveObjects,
						tinygltf::Model &model, tinygltf::Node &node) {
		// Draw the mesh at the node, and recursively do so for children nodes
		if ((node.mesh >= 0) && (node.mesh < model.meshes.size())) {
			drawMesh(primitiveObjects, model, model.meshes[node.mesh]);
		}
		for (size_t i = 0; i < node.children.size(); i++) {
			drawModelNodes(primitiveObjects, model, model.nodes[node.children[i]]);
		}
	}
	void drawModel(const std::vector<PrimitiveObject>& primitiveObjects,
				tinygltf::Model &model) {
		// Draw all nodes
		const tinygltf::Scene &scene = model.scenes[model.defaultScene];
		for (size_t i = 0; i < scene.nodes.size(); ++i) {
			drawModelNodes(primitiveObjects, model, model.nodes[scene.nodes[i]]);
		}
	}

	void render(const glm::mat4 &viewProjection,
	            const glm::vec3 &lightPosition, const glm::vec3 &lightIntensity) {
		glUseProgram(programID);

		// Set camera and model placement
		glm::mat4 mvp = viewProjection * modelMatrix;
		glUniformMatrix4fv(mvpMatrixID, 1, GL_FALSE, &mvp[0][0]);
		glUniformMatrix4fv(modelMatrixID, 1, GL_FALSE, &modelMatrix[0][0]);


		const SkinObject &skin = skinObjects[0];
		glUniformMatrix4fv(jointMatricesID,
			static_cast<GLsizei>(skin.jointMatrices.size()),
			GL_FALSE,
			glm::value_ptr(skin.jointMatrices[0]));
		

		// Set light data 
		glUniform3fv(lightPositionID, 1, &lightPosition[0]);
		glUniform3fv(lightIntensityID, 1, &lightIntensity[0]);

		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, textureID);
		glUniform1i(textureSamplerID, 0);

		// Draw the GLTF model
		drawModel(primitiveObjects, model);
	}

	// Lamp lights; each intensity already includes how much of that lamp the character can see
	void setLamps(const std::vector<glm::vec3> &positions, const std::vector<glm::vec3> &intensities, float range) {
		int count = std::min(static_cast<int>(std::min(positions.size(), intensities.size())), kMaxCharacterLamps);
		glUseProgram(programID);
		glUniform1i(lampCountID, count);
		if (count > 0) {
			glUniform3fv(lampPositionsID, count, &positions[0][0]);
			glUniform3fv(lampIntensitiesID, count, &intensities[0][0]);
		}
		glUniform1f(lampRangeID, range);
	}

	// Mesh data read once from the glTF, for skinning on the CPU (path tracer shadows)
	struct TraceMesh {
		std::vector<glm::vec4> positions, uvs, joints, weights;
		std::vector<unsigned int> indices;
	};
	TraceMesh traceMesh;

	// Element i of an accessor as a vec4 (float, unsigned byte, short or int components)
	glm::vec4 readElement(const tinygltf::Accessor &accessor, size_t i) const {
		const tinygltf::BufferView &view = model.bufferViews[accessor.bufferView];
		const unsigned char *data = model.buffers[view.buffer].data.data() + view.byteOffset +
			accessor.byteOffset + i * accessor.ByteStride(view);
		glm::vec4 value(0.0f, 0.0f, 0.0f, 1.0f);
		for (int c = 0; c < tinygltf::GetNumComponentsInType(accessor.type); ++c) {
			switch (accessor.componentType) {
			case TINYGLTF_COMPONENT_TYPE_FLOAT: value[c] = reinterpret_cast<const float *>(data)[c]; break;
			case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE: value[c] = data[c] / (accessor.normalized ? 255.0f : 1.0f); break;
			case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: value[c] = reinterpret_cast<const uint16_t *>(data)[c] / (accessor.normalized ? 65535.0f : 1.0f); break;
			default: value[c] = static_cast<float>(reinterpret_cast<const uint32_t *>(data)[c]); break;
			}
		}
		return value;
	}

	void loadTraceMesh() {
		for (const tinygltf::Primitive &primitive : model.meshes[0].primitives) {
			unsigned int first = static_cast<unsigned int>(traceMesh.positions.size());
			const tinygltf::Accessor &positions = model.accessors[primitive.attributes.at("POSITION")];
			for (size_t v = 0; v < positions.count; ++v) {
				traceMesh.positions.push_back(readElement(positions, v));
				traceMesh.uvs.push_back(readElement(model.accessors[primitive.attributes.at("TEXCOORD_0")], v));
				traceMesh.joints.push_back(readElement(model.accessors[primitive.attributes.at("JOINTS_0")], v));
				traceMesh.weights.push_back(readElement(model.accessors[primitive.attributes.at("WEIGHTS_0")], v));
			}
			const tinygltf::Accessor &indices = model.accessors[primitive.indices];
			for (size_t i = 0; i < indices.count; ++i) {
				traceMesh.indices.push_back(first + static_cast<unsigned int>(readElement(indices, i).x));
			}
		}
	}

	// The character in its current pose as triangles for the path tracer's shadow rays, moved by
	// `transform` after the model matrix (same skinning as bot.vert). Shadow rays don't use
	// normals, so they are left out.
	std::vector<RtTriangle> tracedTriangles(const glm::mat4 &transform, int texture) {
		if (traceMesh.positions.empty()) {
			loadTraceMesh();
		}
		const std::vector<glm::mat4> &jointMatrices = skinObjects[0].jointMatrices;
		glm::mat4 toTarget = transform * modelMatrix;
		std::vector<glm::vec3> positions(traceMesh.positions.size());
		for (size_t v = 0; v < positions.size(); ++v) {
			glm::mat4 skin(0.0f);
			for (int k = 0; k < 4; ++k) {
				skin += traceMesh.weights[v][k] * jointMatrices[static_cast<int>(traceMesh.joints[v][k])];
			}
			positions[v] = glm::vec3(toTarget * skin * glm::vec4(glm::vec3(traceMesh.positions[v]), 1.0f));
		}
		std::vector<RtTriangle> triangles;
		for (size_t i = 0; i + 2 < traceMesh.indices.size(); i += 3) {
			unsigned int a = traceMesh.indices[i], b = traceMesh.indices[i + 1], c = traceMesh.indices[i + 2];
			RtTriangle t;
			t.p0 = positions[a]; t.p1 = positions[b]; t.p2 = positions[c];
			t.n0 = t.n1 = t.n2 = glm::vec3(0.0f, 1.0f, 0.0f);
			t.t0 = glm::vec2(traceMesh.uvs[a]); t.t1 = glm::vec2(traceMesh.uvs[b]); t.t2 = glm::vec2(traceMesh.uvs[c]);
			t.color = glm::vec3(0.0f);
			t.texture = texture;
			triangles.push_back(t);
		}
		return triangles;
	}

	// World position of a joint in the current pose
	glm::vec3 jointWorldPosition(const std::string &name) const {
		const tinygltf::Skin &skin = model.skins[0];
		for (size_t j = 0; j < skin.joints.size(); ++j) {
			if (model.nodes[skin.joints[j]].name == name) {
				return glm::vec3(modelMatrix * skinObjects[0].globalJointTransforms[j][3]);
			}
		}
		return glm::vec3(modelMatrix[3]);
	}

	void cleanup() {
		glDeleteTextures(1, &textureID);
		glDeleteProgram(programID);
	}
};

// ---- Scene for the path tracer

static glm::vec3 srgbToLinear(const glm::vec3 &c) {
	return glm::pow(c, glm::vec3(2.2f));
}

static RtTriangle plainTriangle(const glm::vec3 &p0, const glm::vec3 &p1, const glm::vec3 &p2,
	const glm::vec3 &normal, const glm::vec3 &color) {
	RtTriangle t;
	t.p0 = p0; t.p1 = p1; t.p2 = p2;
	t.n0 = t.n1 = t.n2 = normal;
	t.t0 = t.t1 = t.t2 = glm::vec2(0.0f);
	t.color = color;
	t.texture = -1;
	return t;
}

// The ground: two triangles facing up, under the traced tiles (OpenGL draws the ground past them)
static std::vector<RtTriangle> groundTriangles() {
	float x = (kTracedTileCopies + 0.5f) * kTileSize, y = kGroundHeight;
	float zNear = kTracedTileCopies * kTileSize, zFar = -(kTracedTileCopies + 1) * kTileSize;   // a tile spans z in [-kTileSize, 0]
	glm::vec3 a(-x, y, zFar), b(-x, y, zNear), c(x, y, zNear), d(x, y, zFar), up(0.0f, 1.0f, 0.0f);
	std::vector<RtTriangle> triangles = {plainTriangle(a, b, c, up, kGroundColor), plainTriangle(a, c, d, up, kGroundColor)};
	for (RtTriangle &t : triangles) t.water = true;
	return triangles;
}

// Mushrooms: textured parts (caps) use `texture`, the rest their vertex colour
// blockingOnly: just what blocks the character (for collision), without the plants it pushes
static void addMushroomTriangles(const Mushrooms &mushrooms, int texture, std::vector<RtTriangle> &triangles,
	bool blockingOnly) {
	const std::vector<Mushrooms::Vertex> &v = mushrooms.meshVertices;
	const std::vector<GLuint> &index = mushrooms.meshIndices;
	for (size_t i = 0; i + 2 < index.size(); i += 3) {
		const Mushrooms::Vertex &a = v[index[i]], &b = v[index[i + 1]], &c = v[index[i + 2]];
		bool pushed = a.sway.w > 0.0f;   // swayed by the character (mushroom.vert)
		bool small = a.sway.w < kSwayMaxHeight || a.uv.x == kLimbUV.x;   // small mushrooms and reeds
		if (pushed && (blockingOnly || small)) continue;
		glm::vec4 color = (a.color + b.color + c.color) / 3.0f;   // rgb + glow amount
		RtTriangle t = plainTriangle(a.position, b.position, c.position, a.normal, srgbToLinear(glm::vec3(color)));
		t.n1 = b.normal;
		t.n2 = c.normal;
		bool plank = a.uv.x >= kPlankUVShift;
		glm::vec2 shift = plank ? glm::vec2(kPlankUVShift, 0.0f) : glm::vec2(0.0f);
		t.t0 = a.uv - shift; t.t1 = b.uv - shift; t.t2 = c.uv - shift;
		t.texture = plank ? kPlankTextureIndex : a.uv.x >= 0.0f ? texture : -1;
		t.glow = color.a;
		triangles.push_back(t);
	}
}

// The six faces of the sky cube, read from the skybox's own vertices and texture coordinates
static std::vector<SkyFace> skyFaces(const Skybox &skybox) {
	std::vector<SkyFace> faces;
	for (int f = 0; f < 6; ++f) {
		glm::vec3 corner[4];
		glm::vec2 uv[4];
		for (int k = 0; k < 4; ++k) {
			const GLfloat *p = &skybox.vertex_buffer_data[(f * 4 + k) * 3];
			const GLfloat *t = &skybox.uv_buffer_data[(f * 4 + k) * 2];
			corner[k] = glm::vec3(p[0], p[1], p[2]);
			uv[k] = glm::vec2(t[0], t[1]);
		}
		faces.push_back({corner[0], corner[1] - corner[0], corner[3] - corner[0], uv[0], uv[1] - uv[0], uv[3] - uv[0]});
	}
	return faces;
}

// The sky the OpenGL water reflects (ground.frag), the same as the path tracer's (texture unit 2)
static void setSkyReflection(GLuint program, const Skybox &skybox) {
	std::vector<glm::vec3> corners, edgesU, edgesV;
	std::vector<glm::vec2> uvCorners, uvEdgesU, uvEdgesV;
	for (const SkyFace &face : skyFaces(skybox)) {
		corners.push_back(face.corner);
		edgesU.push_back(face.edgeU);
		edgesV.push_back(face.edgeV);
		uvCorners.push_back(face.uvCorner);
		uvEdgesU.push_back(face.uvEdgeU);
		uvEdgesV.push_back(face.uvEdgeV);
	}
	glUseProgram(program);
	glUniform3fv(glGetUniformLocation(program, "skyCorners"), 6, &corners[0][0]);
	glUniform3fv(glGetUniformLocation(program, "skyEdgesU"), 6, &edgesU[0][0]);
	glUniform3fv(glGetUniformLocation(program, "skyEdgesV"), 6, &edgesV[0][0]);
	glUniform2fv(glGetUniformLocation(program, "skyUVCorners"), 6, &uvCorners[0][0]);
	glUniform2fv(glGetUniformLocation(program, "skyUVEdgesU"), 6, &uvEdgesU[0][0]);
	glUniform2fv(glGetUniformLocation(program, "skyUVEdgesV"), 6, &uvEdgesV[0][0]);
	glUniform3fv(glGetUniformLocation(program, "skyShift"), 1, &kSkylineShift[0]);
	glUniform1f(glGetUniformLocation(program, "skyBrightness"), kSkyBrightness);
	glUniform1i(glGetUniformLocation(program, "skySampler"), 2);
}

// The water's look, shared by ground.frag and display.frag (constants in path_tracer.h)
static void setWaterConstants(GLuint program) {
	glUseProgram(program);
	glUniform1f(glGetUniformLocation(program, "waterReflectance"), kWaterReflectance);
	glUniform1f(glGetUniformLocation(program, "waterIor"), kWaterIor);
	glUniform1f(glGetUniformLocation(program, "seabedDepth"), kSeabedDepth);
	glUniform3fv(glGetUniformLocation(program, "waterAbsorption"), 1, &kWaterAbsorption[0]);
	glUniform3fv(glGetUniformLocation(program, "waterScatter"), 1, &kWaterScatter[0]);
	glUniform3fv(glGetUniformLocation(program, "seabedDark"), 1, &kSeabedDark[0]);
	glUniform3fv(glGetUniformLocation(program, "seabedLight"), 1, &kSeabedLight[0]);
	glUniform1f(glGetUniformLocation(program, "glintStrength"), kGlintStrength);
	glUniform1f(glGetUniformLocation(program, "glintShininess"), kGlintShininess);
}

// What display.frag needs to ripple the traced water: the tracer's water textures, its camera
// (to find where each pixel meets the water) and the lights (for the glints), in scene space
static void setDisplayRipples(TraceDisplay &display, const PathTracer &tracer, const TraceCamera &camera, float time,
	const glm::vec3 &capLight, const std::vector<glm::vec3> &lampLights) {
	display.uploadWater(tracer.water(), tracer.underwater(), kTraceWidth, kTraceHeight);
	glm::vec3 right = glm::normalize(glm::cross(camera.forward, camera.up));
	glm::vec3 up = glm::cross(right, camera.forward);
	GLuint program = display.programID;
	glUseProgram(program);
	glUniform1f(glGetUniformLocation(program, "time"), time);
	glUniform1f(glGetUniformLocation(program, "waterHeight"), kGroundHeight);
	glUniform1f(glGetUniformLocation(program, "waterReflectance"), kWaterReflectance);
	glUniform3fv(glGetUniformLocation(program, "cameraPosition"), 1, &camera.position[0]);
	glUniform3fv(glGetUniformLocation(program, "cameraForward"), 1, &camera.forward[0]);
	glUniform3fv(glGetUniformLocation(program, "cameraRight"), 1, &right[0]);
	glUniform3fv(glGetUniformLocation(program, "cameraUp"), 1, &up[0]);
	glUniform1f(glGetUniformLocation(program, "tanHalfFov"), std::tan(glm::radians(camera.fovYDegrees) * 0.5f));
	glUniform1f(glGetUniformLocation(program, "aspect"), camera.aspect);
	glUniform3fv(glGetUniformLocation(program, "lightPosition"), 1, &capLight[0]);
	glUniform3fv(glGetUniformLocation(program, "lightIntensity"), 1, &kLightIntensity[0]);
	glUniform1f(glGetUniformLocation(program, "lightRange"), kLightRange);
	GLint lampCount = static_cast<GLint>(std::min<size_t>(lampLights.size(), kMaxDisplayLamps));
	glUniform1i(glGetUniformLocation(program, "lampCount"), lampCount);
	if (lampCount > 0) glUniform3fv(glGetUniformLocation(program, "lampPositions"), lampCount, &lampLights[0][0]);
	glm::vec3 lampIntensity = kLampLightIntensity / float(kLampLightCount);
	glUniform3fv(glGetUniformLocation(program, "lampIntensity"), 1, &lampIntensity[0]);
	glUniform1f(glGetUniformLocation(program, "lampRange"), kLampLightRange);
	glUniform1f(glGetUniformLocation(program, "tileSize"), kTileSize);
}

// A glTF image (already decoded by tinygltf) as a path tracer texture
static CpuImage imageFromGltf(const tinygltf::Image &image) {
	CpuImage result;
	result.width = image.width;
	result.height = image.height;
	result.channels = image.component;
	result.pixels = image.image;
	return result;
}

static void key_callback(GLFWwindow *window, int key, int scancode, int action, int mode)
{
	if (key == GLFW_KEY_H && action == GLFW_PRESS)
		softShadows = !softShadows;

	if (key == GLFW_KEY_W && action == GLFW_PRESS)
	{
		// Second press soon after the first one = double-tap, so sprint
		double now = glfwGetTime();
		bool isDoubleTap = (lastWPressTime >= 0.0) && (now - lastWPressTime < doubleTapWindow);
		runSpeed = isDoubleTap ? sprintRunSpeed : normalRunSpeed;
		lastWPressTime = now;
	}

	if (key == GLFW_KEY_W && action == GLFW_RELEASE)
		runSpeed = normalRunSpeed;

	if (key == GLFW_KEY_A && action == GLFW_PRESS)
		targetHeadingDegrees -= kTurnStepDegrees;
	if (key == GLFW_KEY_D && action == GLFW_PRESS)
		targetHeadingDegrees += kTurnStepDegrees;

	if (action == GLFW_PRESS || action == GLFW_REPEAT)
	{
		if (key == GLFW_KEY_LEFT)
			cameraYaw -= cameraStepDegrees;
		if (key == GLFW_KEY_RIGHT)
			cameraYaw += cameraStepDegrees;
		if (key == GLFW_KEY_UP)
			cameraPitch = glm::min(cameraPitch + cameraStepDegrees, maxCameraPitch);
		if (key == GLFW_KEY_DOWN)
			cameraPitch = glm::max(cameraPitch - cameraStepDegrees, -maxCameraPitch);
	}




	if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS)
		glfwSetWindowShouldClose(window, GL_TRUE);
}

static GLFWwindow *createWindow()
{
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
	glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE); // For MacOS
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

	GLFWwindow *window = glfwCreateWindow(kWindowWidth, kWindowHeight, kWindowTitle, NULL, NULL);
	if (window == NULL)
		return NULL;

	glfwMakeContextCurrent(window);
	glfwSetInputMode(window, GLFW_STICKY_KEYS, GL_TRUE);
	glfwSetKeyCallback(window, key_callback);
	return window;
}

// Keeps the player inside the first tile: x in [-kTileSize/2, kTileSize/2), z in [-kTileSize, 0)
static glm::vec3 wrapToTile(glm::vec3 p) {
	p.x -= kTileSize * std::floor((p.x + 0.5f * kTileSize) / kTileSize);
	p.z -= kTileSize * std::floor((p.z + kTileSize) / kTileSize);
	return p;
}

// A texel per scene unit on the plank tops around the player. Snap the grid to the
// scene so camera motion and sub-texel movement do not shift the sampling positions.
static const int kPlankMapSize = 128;
static const float kPlankTop = kGroundHeight + kPlankThickness;
static const double kPlankTraceInterval = 1.0 / 15.0;   // while the character moves, re-traced at most this often

static void tracePlanks(const PathTracer &tracer, glm::vec2 centre, std::vector<glm::vec3> &pixels) {
	const int threads = std::max(1, int(std::thread::hardware_concurrency()));
	std::vector<std::thread> workers;
	for (int i = 0; i < threads; ++i) {
		workers.emplace_back([&, i] {
			for (int z = i; z < kPlankMapSize; z += threads) {
				for (int x = 0; x < kPlankMapSize; ++x) {
					glm::vec2 p = centre + glm::vec2(x, z) + (0.5f - kPlankMapSize * 0.5f);
					// Include a texel beyond the wood for bilinear filtering at the edges.
					if (Mushrooms::distanceToPaths(p) > kPlankHalfWidth + 1.0f) continue;
					pixels[z * kPlankMapSize + x] = tracer.plankLighting(glm::vec3(p.x, kPlankTop, p.y));
				}
			}
		});
	}
	for (auto &worker : workers) worker.join();
}

// Whether the scene point p is on a boardwalk's planks
static bool onBoardwalk(const glm::vec3 &p) {
	return Mushrooms::distanceToPaths(glm::vec2(p.x, p.z)) <= kPlankHalfWidth;
}

// How far above the seabed the character's soles rest at p: the planks' top or the seabed itself
static float standingHeight(const glm::vec3 &p) {
	return onBoardwalk(p) ? kSeabedDepth + kPlankThickness : 0.0f;
}

// How far the character reaches: from its soles (bottom) to the top of its cap, and out from its
// vertical axis (radius), in the standing pose
struct Footprint {
	float bottom, top, radius;
};

static Footprint characterFootprint(Character &bot) {
	Footprint f = {FLT_MAX, -FLT_MAX, 0.0f};
	for (const RtTriangle &t : bot.tracedTriangles(glm::mat4(1.0f), 1)) {
		for (const glm::vec3 &p : {t.p0, t.p1, t.p2}) {
			f.bottom = std::min(f.bottom, p.y);
			f.top = std::max(f.top, p.y);
			f.radius = std::max(f.radius, glm::length(glm::vec2(p.x, p.z)));
		}
	}
	return f;
}

// Whether the character at `position` (scene space) can move `distance` along `direction` without
// running into the traced mushrooms and trees: rays fanned ahead from its axis at a few heights
static bool pathClear(const PathTracer &tracer, const Footprint &f, const glm::vec3 &position,
	const glm::vec3 &direction, float distance) {
	glm::vec3 side = glm::normalize(glm::cross(direction, kUp)) * f.radius;
	glm::vec3 ahead = direction * (distance + f.radius + kCollisionMargin);
	for (float height : kCollisionHeights) {
		glm::vec3 from(position.x, glm::mix(f.bottom, f.top, height), position.z);
		for (float s : {-1.0f, 0.0f, 1.0f}) {
			if (!tracer.visible(from, from + ahead + side * s)) return false;
		}
	}
	return true;
}

// Lamp lights for the OpenGL character: one light per lamp in range, at the centre of its ring,
// dimmed by the fraction of the ring's lights that shadow rays from `from` reach through the
// traced ground and mushrooms
static void characterLamps(const PathTracer &tracer, const std::vector<glm::vec3> &lampLights, const glm::vec3 &from,
	std::vector<glm::vec3> &positions, std::vector<glm::vec3> &intensities) {
	positions.clear();
	intensities.clear();
	for (size_t first = 0; first + kLampLightCount <= lampLights.size(); first += kLampLightCount) {
		glm::vec3 centre(0.0f);
		for (int k = 0; k < kLampLightCount; ++k) centre += lampLights[first + k];
		centre /= float(kLampLightCount);
		glm::vec3 shift = tracer.nearestCopy(centre, from) - centre;   // the lamp's nearest tile copy
		centre += shift;
		if (glm::length(centre - from) >= kCharacterLampRange) continue;
		int visible = 0;
		for (int k = 0; k < kLampLightCount; ++k) {
			if (tracer.visible(from, lampLights[first + k] + shift)) ++visible;
		}
		if (visible == 0) continue;
		positions.push_back(centre);
		intensities.push_back(kLampLightIntensity * (float(visible) / kLampLightCount));
	}
}

// Can a light at `point` reach any part of the tile copy at `offset`?
// Decides which lamps to send to each tile's shader
static bool tileReaches(const glm::vec3 &offset, const glm::vec3 &point, float range) {
	float half = 0.5f * kTileSize + kTileOverhang;
	float dx = std::max(std::fabs(point.x - offset.x) - half, 0.0f);
	float dz = std::max(std::fabs(point.z - (offset.z - 0.5f * kTileSize)) - half, 0.0f);
	return dx * dx + dz * dz < range * range;
}

// Constant light settings of a program that uses the lighting in mushroom.frag / ground.frag
static void setLightConstants(GLuint program) {
	glUseProgram(program);
	glUniform3fv(glGetUniformLocation(program, "lightIntensity"), 1, &kLightIntensity[0]);
	glUniform1f(glGetUniformLocation(program, "lightRange"), kLightRange);
	glm::vec3 lampIntensity = kLampLightIntensity / float(kLampLightCount);   // shared by the ring
	glUniform3fv(glGetUniformLocation(program, "lampIntensity"), 1, &lampIntensity[0]);
	glUniform1f(glGetUniformLocation(program, "lampRange"), kLampLightRange);
	glUniform1i(glGetUniformLocation(program, "shadowMap"), 1);
	glUniform1i(glGetUniformLocation(program, "lampShadowMaps"), 3);
	glUniform1f(glGetUniformLocation(program, "lampShadowNear"), kLampShadowNear);
	glUniform1f(glGetUniformLocation(program, "lampShadowFar"), kLampLightRange);
	glUniform1i(glGetUniformLocation(program, "spillMap"), 9);
	glUniform1f(glGetUniformLocation(program, "tileSize"), kTileSize);
}

// This frame's cap light and its shadow map's light matrix (scene space)
static void setFrameLights(GLuint program, const glm::vec3 &capLight, const glm::mat4 &lightMatrix) {
	glUseProgram(program);
	glUniform1i(glGetUniformLocation(program, "softShadows"), softShadows);
	glUniform3fv(glGetUniformLocation(program, "lightPosition"), 1, &capLight[0]);
	glUniformMatrix4fv(glGetUniformLocation(program, "lightMatrix"), 1, GL_FALSE, &lightMatrix[0][0]);
}

static void setUnderwaterPass(GLuint program, bool underwaterPass) {
	glUseProgram(program);
	glUniform1i(glGetUniformLocation(program, "underwaterPass"), underwaterPass);
}

// While drawing into the shadow map, its unit (1) is empty, so shadowMap points at unit 0 instead
static void setDepthPass(GLuint program, bool depthPass) {
	glUseProgram(program);
	glUniform1i(glGetUniformLocation(program, "depthPass"), depthPass);
	glUniform1i(glGetUniformLocation(program, "shadowMap"), depthPass ? 0 : 1);
}

struct LampCopy {
	float distance;
	size_t first;   // its first ring light in lampLights
	glm::vec3 shift;
};

// Every lamp's copies in the drawn tiles, nearest `point` first
static std::vector<LampCopy> sortedLampCopies(const std::vector<glm::vec3> &lampLights, const glm::vec3 &point) {
	std::vector<LampCopy> copies;
	for (size_t first = 0; first + kLampLightCount <= lampLights.size(); first += kLampLightCount) {
		glm::vec3 centre(0.0f);
		for (int k = 0; k < kLampLightCount; ++k) centre += lampLights[first + k];
		centre /= float(kLampLightCount);
		for (int i = -kTileCopies; i <= kTileCopies; ++i) {
			for (int k = -kTileCopies; k <= kTileCopies; ++k) {
				glm::vec3 shift(i * kTileSize, 0.0f, k * kTileSize);
				copies.push_back({glm::length(centre + shift - point), first, shift});
			}
		}
	}
	std::sort(copies.begin(), copies.end(), [](const LampCopy &a, const LampCopy &b) { return a.distance < b.distance; });
	return copies;
}

// The ring lights (scene space, any tile copy) of the kShadowedLamps lamps nearest `point`
static std::vector<glm::vec3> nearestLampLights(const std::vector<glm::vec3> &lampLights, const glm::vec3 &point) {
	const std::vector<LampCopy> copies = sortedLampCopies(lampLights, point);
	std::vector<glm::vec3> lights;
	for (size_t c = 0; c < copies.size() && c < static_cast<size_t>(kShadowedLamps); ++c) {
		for (int k = 0; k < kLampLightCount; ++k) lights.push_back(lampLights[copies[c].first + k] + copies[c].shift);
	}
	return lights;
}

// How strong each of nearestLampLights' shadows is: full, except the furthest lamp's, which fades
// out as the next lamp nears it, so they swap without the area around them suddenly lighting up
static std::vector<float> lampShadowStrengths(const std::vector<glm::vec3> &lampLights, const glm::vec3 &point) {
	const std::vector<LampCopy> copies = sortedLampCopies(lampLights, point);
	const size_t shadowed = std::min(copies.size(), static_cast<size_t>(kShadowedLamps));
	std::vector<float> strengths(shadowed * kLampLightCount, 1.0f);
	if (shadowed > 0 && copies.size() > shadowed) {
		float gap = copies[shadowed].distance - copies[shadowed - 1].distance;
		float fade = glm::smoothstep(0.0f, 1.0f, gap / kLampShadowFade);
		for (int k = 0; k < kLampLightCount; ++k) strengths[(shadowed - 1) * kLampLightCount + k] = fade;
	}
	return strengths;
}

// Index of the shadow map of the light at `position`, or -1 if it has none
static GLint shadowLayer(const std::vector<glm::vec3> &shadowedLights, const glm::vec3 &position) {
	for (size_t layer = 0; layer < shadowedLights.size(); ++layer) {
		if (glm::distance(shadowedLights[layer], position) < 1e-2f) return static_cast<GLint>(layer);
	}
	return -1;
}

// Whether any of a tile's box (around `centre`, scene space, up to the treetops) is on screen
static bool tileInView(const glm::mat4 &sceneViewProjection, const glm::vec3 &centre) {
	int outside = 15;   // a bit per side of the screen that every corner is beyond
	for (float x : {-850.0f, 850.0f}) {
		for (float y : {0.0f, 800.0f}) {
			for (float z : {-850.0f, 850.0f}) {
				glm::vec4 p = sceneViewProjection * glm::vec4(centre + glm::vec3(x, y, z), 1.0f);
				outside &= (p.x < -p.w ? 1 : 0) | (p.x > p.w ? 2 : 0) | (p.y < -p.w ? 4 : 0) | (p.y > p.w ? 8 : 0);
			}
		}
	}
	return outside == 0;
}

// The lamps that reach tile copy `offset` (from it and its neighbours); `lightingOffset` is where
// the drawn mesh is in the scene. A light in `shadowedLights` uses the shadow map with its index.
static void setTileLamps(GLuint program, const glm::vec3 &offset, const glm::vec3 &lightingOffset,
	const std::vector<glm::vec3> &lights, const std::vector<glm::vec3> &shadowedLights) {
	std::vector<glm::vec3> positions;
	std::vector<GLint> shadowLayers;
	for (int i = -1; i <= 1; ++i) {
		for (int k = -1; k <= 1; ++k) {
			for (const glm::vec3 &light : lights) {
				glm::vec3 position = light + offset + glm::vec3(i * kTileSize, 0.0f, k * kTileSize);
				if (tileReaches(offset, position, kLampLightRange) && static_cast<int>(positions.size()) < kMaxTileLamps) {
					positions.push_back(position);
					shadowLayers.push_back(shadowLayer(shadowedLights, position));
				}
			}
		}
	}
	glUseProgram(program);
	glUniform3fv(glGetUniformLocation(program, "tileOffset"), 1, &lightingOffset[0]);
	glUniform1i(glGetUniformLocation(program, "lampCount"), static_cast<GLint>(positions.size()));
	if (!positions.empty()) {
		glUniform3fv(glGetUniformLocation(program, "lampPositions"), static_cast<GLsizei>(positions.size()), &positions[0][0]);
		glUniform1iv(glGetUniformLocation(program, "lampShadowLayers"), static_cast<GLsizei>(shadowLayers.size()), shadowLayers.data());
	}
}

int main(void)
{
	if (!glfwInit())
	{
		std::cerr << "Failed to initialize GLFW." << std::endl;
		return -1;
	}

	GLFWwindow *window = createWindow();
	if (window == NULL)
	{
		std::cerr << "Failed to open a GLFW window." << std::endl;
		glfwTerminate();
		return -1;
	}

	// Load OpenGL functions, gladLoadGL returns the loaded version, 0 on error.
	if (gladLoadGL(glfwGetProcAddress) == 0)
	{
		std::cerr << "Failed to initialize OpenGL context." << std::endl;
		glfwTerminate();
		return -1;
	}

	glClearColor(0.2f, 0.2f, 0.25f, 0.0f);
	glEnable(GL_DEPTH_TEST);
	glEnable(GL_CULL_FACE);

	Skybox skybox;
	skybox.initialize();

	Character bot;
	bot.initialize();
	glUseProgram(bot.programID);
	glUniform1f(glGetUniformLocation(bot.programID, "lightRange"), kLightRange);
	glUniform1f(glGetUniformLocation(bot.programID, "waterHeight"), kGroundHeight);

	// Applied bottom to top: move centre to origin, turn around, move back
	glm::mat4 botModel(1.0f);
	botModel = glm::translate(botModel, botCentre);
	botModel = glm::rotate(botModel, glm::radians(180.0f), kUp);
	botModel = glm::translate(botModel, -botCentre);
	bot.modelMatrix = botModel;

	// Lift the standing pose so its feet match the jog's
	float jogFootHeight = 1e30f;
	for (int i = 0; i < 40; ++i) {
		bot.update(kStartPoseTime + i * 0.05f);
		jogFootHeight = glm::min(jogFootHeight, bot.lowestFootHeight());
	}
	bot.updateStandingPose();
	float standingLift = jogFootHeight - bot.lowestFootHeight();
	// Lowered so its soles rest on the seabed, kSeabedDepth under the water
	bot.modelMatrix = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, standingLift, 0.0f)) * botModel;
	const Footprint dryFootprint = characterFootprint(bot);
	const float sink = dryFootprint.bottom - (kGroundHeight - kSeabedDepth);
	const glm::mat4 runningModel = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -sink, 0.0f)) * botModel;
	bot.modelMatrix = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, standingLift, 0.0f)) * runningModel;
	const Footprint footprint = {dryFootprint.bottom - sink, dryFootprint.top - sink, dryFootprint.radius};
	// It starts at the scene's origin, on the boardwalk
	bot.modelMatrix = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, standingLift + standingHeight(glm::vec3(0.0f)), 0.0f)) * runningModel;

	Mushrooms mushrooms;
	mushrooms.initialize(kGroundHeight);
	glUseProgram(mushrooms.programID);
	glUniform1f(glGetUniformLocation(mushrooms.programID, "waterHeight"), kGroundHeight);

	// OpenGL draws the ground under the tiles it draws (all of them without path tracing, else the
	// ones past the traced tiles), one tile at a time in scene space, like the mushrooms
	Ground ground;
	ground.initialize(kGroundHeight, 0.5f * kTileSize);

	// OpenGL lights, with the same ranges as the path tracer's
	for (GLuint program : {mushrooms.programID, ground.programID}) setLightConstants(program);
	const std::vector<glm::vec3> &lamps = mushrooms.lampLights;
	ShadowMap capShadow;
	capShadow.initialize(kCapShadowMapSize);
	ShadowMapArray lampShadows;
	lampShadows.initialize(kLampShadowMapSize, kLampShadowLayers);
	setSkyReflection(ground.programID, skybox);

	// The ground and mushrooms are path traced on the CPU (texture 0 = mushrooms); OpenGL draws
	// the sky behind them and the character on top
	PathTracer tracer;
	// Texture 0 = mushrooms, 1 = the character (its alpha decides where it casts shadows)
	std::vector<CpuImage> textures(3);
	textures[0].load(mushroomTexturePath);
	textures[1] = imageFromGltf(bot.model.images[0]);
	textures[kPlankTextureIndex].load(plankTexturePath);
	tracer.setTextures(textures);
	tracer.setSpill(mushrooms.spill, kGroundHeight);
	// The sky, for reflections in the water (same shift and brightness as box.vert / box.frag)
	CpuImage skyImage;
	skyImage.load(skyTexturePath);
	tracer.setSky(skyImage, skyFaces(skybox), kSkylineShift, kSkyBrightness);
	glm::vec3 capLight = bot.jointWorldPosition("Head") + kCapLightOffset;
	tracer.setLight(capLight, kLightIntensity, kLightRange);
	// The mushrooms (and their lamp lights) repeat on a grid of tiles. The traced scene stays put;
	// the camera and cap light move through it instead.
	tracer.setLampLights(mushrooms.lampLights, kLampLightIntensity / float(kLampLightCount), kLampLightRange);
	tracer.setStaticScene(groundTriangles());
	std::vector<RtTriangle> tileTriangles;
	addMushroomTriangles(mushrooms, 0, tileTriangles, false);
	tracer.setTiledScene(tileTriangles, glm::vec2(kTileSize), glm::ivec2(kTracedTileCopies));
	// For collision: only the trees, lamps and boardwalk (the character walks through the mushrooms)
	PathTracer collision;
	std::vector<RtTriangle> blockingTriangles;
	addMushroomTriangles(mushrooms, 0, blockingTriangles, true);
	collision.setTiledScene(blockingTriangles, glm::vec2(kTileSize), glm::ivec2(kTracedTileCopies));

	TraceDisplay display;
	display.initialize(displayVertPath, displayFragPath);
	SsaoPost ssao;
	if (!ssao.initialize(displayVertPath, ssaoFragPath, highlightsFragPath)) return -1;
	// Fireflies and butterflies, instanced from a buffer of their positions and velocities updated every frame
	GLuint firefliesProgramID = LoadShadersFromFile(firefliesVertPath, firefliesFragPath);
	if (firefliesProgramID == 0) {
		std::cerr << "Failed to load firefly shaders." << std::endl;
		return -1;
	}
	Swarm swarm(kTileSize);
	GLuint fireflyArrayID = 0, fireflyBufferID = 0;
	glGenVertexArrays(1, &fireflyArrayID);
	glGenBuffers(1, &fireflyBufferID);
	glBindVertexArray(fireflyArrayID);
	glBindBuffer(GL_ARRAY_BUFFER, fireflyBufferID);
	for (GLuint attribute : {0u, 1u}) {
		glEnableVertexAttribArray(attribute);
		glVertexAttribDivisor(attribute, 1);
	}
	glBindVertexArray(0);
	// Points the instance attributes at bugs[first, ...) and picks fireflies or butterflies
	auto selectBugs = [&](int first, bool butterflies) {
		glUniform1i(glGetUniformLocation(firefliesProgramID, "butterfly"), butterflies);
		size_t start = first * sizeof(Swarm::Bug);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Swarm::Bug), (void *)(start + offsetof(Swarm::Bug, position)));
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Swarm::Bug), (void *)(start + offsetof(Swarm::Bug, velocity)));
	};
	for (GLuint program : {ground.programID, display.programID}) setWaterConstants(program);
	// Keep the plank sampler bound even during the first shadow depth pass.
	glActiveTexture(GL_TEXTURE10);
	GLuint plankTexture = 0;
	glGenTextures(1, &plankTexture);
	TraceDisplay::setupTexture(plankTexture, GL_LINEAR);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB32F, kPlankMapSize, kPlankMapSize, 0, GL_RGB, GL_FLOAT, nullptr);
	glUseProgram(mushrooms.programID);
	glUniform1i(glGetUniformLocation(mushrooms.programID, "plankLighting"), 10);
	glUniform1f(glGetUniformLocation(mushrooms.programID, "plankTop"), kPlankTop);
	std::vector<glm::vec3> plankPixels(kPlankMapSize * kPlankMapSize, glm::vec3(0));
	bool planksDirty = true;
	double lastPlankTrace = -1.0;

	// Traced reflections for OpenGL's water (texture unit 4)
	glActiveTexture(GL_TEXTURE0);
	GLuint reflectionTextureID = 0;
	glGenTextures(1, &reflectionTextureID);
	TraceDisplay::setupTexture(reflectionTextureID, GL_LINEAR);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB32F, kReflectionWidth, kReflectionHeight, 0, GL_RGB, GL_FLOAT, tracer.waterReflections().data());
	glUseProgram(ground.programID);
	glUniform1i(glGetUniformLocation(ground.programID, "reflectionSampler"), 4);
	glUniform1i(glGetUniformLocation(ground.programID, "refractionSampler"), 7);
	glUniform1i(glGetUniformLocation(ground.programID, "refractionDepthSampler"), 8);
	glUniform1f(glGetUniformLocation(ground.programID, "zNear"), kZNear);
	glUniform1f(glGetUniformLocation(ground.programID, "zFar"), kZFar);
	RefractionTarget refraction;
	bool reflectionsOutOfDate = true;
	bool reflectionsForPathTracing = true;   // which mode they were traced for
	float tracedYaw = cameraYaw, tracedPitch = cameraPitch;
	float tracedAspect = 0.0f;
	std::vector<glm::vec3> lampPositions, lampIntensities;
	// The player's position in the scene (kept inside the first tile) and heading (0 = down the
	// path, along -z), and the values the traced samples were made with
	glm::vec3 playerPosition(0.0f), tracedPosition(0.0f);
	float soleLift = standingHeight(playerPosition);   // how far the soles are above the seabed
	ReedSway reedSway(glm::vec2(playerPosition.x, playerPosition.z), kTileSize, float(glfwGetTime()));
	float heading = 0.0f, tracedHeading = 0.0f;
	bool characterMoved = true;   // the path tracer's copy of the character is out of date

	// Animation clock: only advances while W is held, so releasing W freezes the pose.
	float animTime = kStartPoseTime;
	float standingWeight = 1.0f;
	double lastTime = glfwGetTime();

	// Frame rate shown in the window title, averaged over about a second (as in Lab 4)
	double fpsTimer = lastTime;
	int fpsFrames = 0;
	int shownFps = 0;
	std::string shownMode;
	// The same, once a second, in a CSV file in the build folder (rewritten each run), for testing
	std::ofstream fpsLog(kFpsLogPath);
	if (fpsLog) {
		fpsLog << "seconds,fps,min_frame_ms,max_frame_ms,shadows,reflections,movement\n";
	} else {
		std::cerr << "Can't write " << kFpsLogPath << ", FPS not logged" << std::endl;
	}
	const double startTime = lastTime;
	float minFrameSeconds = FLT_MAX, maxFrameSeconds = 0.0f;

	while (!glfwWindowShouldClose(window))
	{
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

		double now = glfwGetTime();
		float deltaTime = float(now - lastTime);
		lastTime = now;

		// W = forwards, S = backwards (same run animation); A/D presses turn (see key_callback)
		float moveDirection = (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS ? 1.0f : 0.0f) -
			(glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS ? 1.0f : 0.0f);
		bool isRunning = moveDirection != 0.0f;
		float weightStep = deltaTime / kPoseBlendSeconds;
		float previousWeight = standingWeight;
		if (isRunning) {
			animTime += deltaTime * runSpeed;
			standingWeight = glm::max(standingWeight - weightStep, 0.0f);
		} 
		else {
			standingWeight = glm::min(standingWeight + weightStep, 1.0f);
			if (standingWeight == 1.0f) {
				animTime = kStartPoseTime;
			}
		}
		// The player stands at the world origin facing -z; the scene moves and turns around it
		float turnLeft = glm::radians(targetHeadingDegrees) - heading;
		float turnStep = glm::radians(kTurnDegreesPerSecond) * deltaTime;
		heading = std::fabs(turnLeft) <= turnStep ? glm::radians(targetHeadingDegrees) : heading + glm::sign(turnLeft) * turnStep;
		glm::mat4 worldToSceneRotation = glm::rotate(glm::mat4(1.0f), -heading, kUp);
		if (isRunning) {
			glm::vec3 forward(worldToSceneRotation * glm::vec4(0.0f, 0.0f, -1.0f, 0.0f));
			float distance = moveDirection * deltaTime * runSpeed * kRunDistancePerSpeed;
			Footprint standing = {footprint.bottom + soleLift, footprint.top + soleLift, footprint.radius};
			if (distance != 0.0f && pathClear(collision, standing, playerPosition, forward * glm::sign(distance), std::fabs(distance)))
				playerPosition = wrapToTile(playerPosition + forward * distance);
		}
		// Step up onto the planks or down onto the seabed
		float liftLeft = standingHeight(playerPosition) - soleLift;
		float liftStep = kStepSpeed * deltaTime;
		bool stepping = liftLeft != 0.0f;
		soleLift = std::fabs(liftLeft) <= liftStep ? soleLift + liftLeft : soleLift + glm::sign(liftLeft) * liftStep;
		// Reeds and small mushrooms the character walks through lean away, and sway back once it has passed
		reedSway.update(glm::vec2(playerPosition.x, playerPosition.z), float(now));
		std::vector<glm::vec3> reedTrail = reedSway.uniforms(float(now));
		glUseProgram(mushrooms.programID);
		glUniform3fv(glGetUniformLocation(mushrooms.programID, "reedTrail"), ReedSway::kSamples, &reedTrail[0][0]);
		glUniform1f(glGetUniformLocation(mushrooms.programID, "time"), float(now));   // wind
		glm::mat4 worldToScene = glm::translate(glm::mat4(1.0f), playerPosition) * worldToSceneRotation;
		glm::mat4 sceneToWorld = glm::inverse(worldToScene);
		if (isRunning || standingWeight != previousWeight || stepping) {
			float smoothWeight = glm::smoothstep(0.0f, 1.0f, standingWeight);
			bot.updateBlended(animTime, smoothWeight);
			bot.modelMatrix = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, standingLift * smoothWeight + soleLift, 0.0f)) * runningModel;
		}

		// Follow the window's size, so resizing doesn't stretch the picture
		int framebufferWidth, framebufferHeight;
		glfwGetFramebufferSize(window, &framebufferWidth, &framebufferHeight);
		if (framebufferWidth == 0 || framebufferHeight == 0) {
			glfwPollEvents();   // minimised
			continue;
		}
		// The frame is drawn offscreen, for the ambient occlusion pass at the end
		ssao.bind(framebufferWidth, framebufferHeight);
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
		float aspect = (float)framebufferWidth / framebufferHeight;

		// View direction from yaw/pitch (0, 0 = horizontal along -z); camera position stays fixed
		float yaw = glm::radians(cameraYaw);
		float pitch = glm::radians(cameraPitch);
		glm::vec3 viewDirection(cos(pitch) * sin(yaw),
			sin(pitch),
			-cos(pitch) * cos(yaw));
		// Old samples belong to a different view, so start again when the camera turns
		if (cameraYaw != tracedYaw || cameraPitch != tracedPitch || aspect != tracedAspect) {
			tracer.reset();
			tracedYaw = cameraYaw;
			tracedPitch = cameraPitch;
			tracedAspect = aspect;
			reflectionsOutOfDate = true;
		}
		// The light moves with the character's head, and the mushrooms move when running: old
		// samples are out of date
		glm::vec3 headLight = bot.jointWorldPosition("Head") + kCapLightOffset;
		// A new pose only changes the character's shadow on the planks
		if (isRunning || standingWeight != previousWeight || stepping) {
			characterMoved = true;
			planksDirty = true;
		}
		if (headLight != capLight || playerPosition != tracedPosition || heading != tracedHeading) {
			capLight = headLight;
			tracedPosition = playerPosition;
			tracedHeading = heading;
			tracer.setLight(glm::vec3(worldToScene * glm::vec4(capLight, 1.0f)), kLightIntensity, kLightRange);
			tracer.reset();
			characterMoved = true;
			planksDirty = true;
			reflectionsOutOfDate = true;
		}
		glm::mat4 projectionMatrix = glm::perspective(glm::radians(kFoV), aspect, kZNear, kZFar);
		glm::mat4 viewMatrix = glm::lookAt(kEyeCenter, kEyeCenter + viewDirection, kUp);
		glm::mat4 viewProjection = projectionMatrix * viewMatrix;
		// The sky turns with the scene (only the rotation of sceneToWorld is used)
		skybox.render(projectionMatrix, viewMatrix * sceneToWorld);
		// OpenGL ground and mushrooms, lit in scene space as in the path tracer
		glm::vec3 sceneCapLight(worldToScene * glm::vec4(capLight, 1.0f));
		// The cap light's shadow map, looking down from it (as in Lab 3). The head and cap within
		// kCapLightClearance of the light cast no shadow from it, as in the path tracer.
		glm::mat4 capLightMatrix = glm::perspective(glm::radians(kCapShadowFoV), 1.0f, kCapShadowNear, kLightRange) *
			glm::lookAt(sceneCapLight, sceneCapLight - kUp, glm::vec3(0.0f, 0.0f, -1.0f));
		// Shadow casters: the character and the mushrooms of the tiles the light reaches
		// (the character's parts within `clearance` of the light left out)
		auto drawShadowCasters = [&](const glm::mat4 &lightMatrix, const glm::vec3 &light, float range, float clearance) {
			for (int i = -kTileCopies; i <= kTileCopies; ++i) {
				for (int k = -kTileCopies; k <= kTileCopies; ++k) {
					glm::vec3 offset(i * kTileSize, 0.0f, k * kTileSize);
					if (tileReaches(offset, light, range)) {
						// The tile copy's offset, so plants sway here exactly as in the main pass
						glUseProgram(mushrooms.programID);
						glUniform3fv(glGetUniformLocation(mushrooms.programID, "tileOffset"), 1, &offset[0]);
						mushrooms.render(lightMatrix * glm::translate(glm::mat4(1.0f), offset), false);
					}
				}
			}
			glm::vec3 worldLight(sceneToWorld * glm::vec4(light, 1.0f));
			glUseProgram(bot.programID);
			glUniform3fv(glGetUniformLocation(bot.programID, "shadowLightPosition"), 1, &worldLight[0]);
			glUniform1f(glGetUniformLocation(bot.programID, "shadowClearance"), clearance);
			bot.render(lightMatrix * worldToScene, capLight, kLightIntensity);
		};
		for (GLuint program : {mushrooms.programID, bot.programID}) setDepthPass(program, true);
		capShadow.beginDepthPass();
		drawShadowCasters(capLightMatrix, sceneCapLight, kLightRange, kCapLightClearance);
		capShadow.endDepthPass(framebufferWidth, framebufferHeight);
		ssao.bind(framebufferWidth, framebufferHeight);
		// The nearest lamps' ring lights, each with its own map looking down from it (OpenGL mode
		// only: with path tracing, OpenGL draws only tiles too far from the character)
		std::vector<glm::vec3> shadowedLights;
		if (!usePathTracing) {
			shadowedLights = nearestLampLights(lamps, playerPosition);
			const std::vector<float> shadowStrengths = lampShadowStrengths(lamps, playerPosition);
			std::vector<glm::mat4> lampLightMatrices;
			for (size_t layer = 0; layer < shadowedLights.size(); ++layer) {
				const glm::vec3 &light = shadowedLights[layer];
				lampLightMatrices.push_back(glm::perspective(glm::radians(kLampShadowFoV), 1.0f, kLampShadowNear, kLampLightRange) *
					glm::lookAt(light, light - kUp, glm::vec3(0.0f, 0.0f, -1.0f)));
				lampShadows.beginDepthPass(static_cast<int>(layer));
				drawShadowCasters(lampLightMatrices.back(), light, kLampLightRange, 0.0f);
			}
			lampShadows.endDepthPasses(framebufferWidth, framebufferHeight);
			ssao.bind(framebufferWidth, framebufferHeight);
			for (GLuint program : {mushrooms.programID, ground.programID}) {
				glUseProgram(program);
				glUniformMatrix4fv(glGetUniformLocation(program, "lampLightMatrices"),
					static_cast<GLsizei>(lampLightMatrices.size()), GL_FALSE, &lampLightMatrices[0][0][0]);
				glUniform1fv(glGetUniformLocation(program, "lampShadowStrength"),
					static_cast<GLsizei>(shadowStrengths.size()), shadowStrengths.data());
			}
		}
		for (GLuint program : {mushrooms.programID, bot.programID}) setDepthPass(program, false);

		for (GLuint program : {mushrooms.programID, ground.programID}) setFrameLights(program, sceneCapLight, capLightMatrix);
		glm::vec3 sceneCamera(worldToScene * glm::vec4(kEyeCenter, 1.0f));
		TraceCamera camera = {sceneCamera, glm::vec3(worldToSceneRotation * glm::vec4(viewDirection, 0.0f)), kUp, kFoV, aspect};
		// The character's shadow (and reflection): its mesh, skinned on the CPU, in the tracer's
		// (scene) space
		auto updateTracedCharacter = [&]() {
			if (characterMoved) {
				tracer.setCharacter(bot.tracedTriangles(worldToScene, 1), kCapLightClearance);
				characterMoved = false;
			}
		};
		glActiveTexture(GL_TEXTURE10);
		glBindTexture(GL_TEXTURE_2D, plankTexture);
		if (!softShadows) planksDirty = true;   // traced again when H turns them back on
		if (softShadows && planksDirty && now - lastPlankTrace >= kPlankTraceInterval) {
			lastPlankTrace = now;
			updateTracedCharacter();
			glm::vec2 centre = glm::round(glm::vec2(playerPosition.x, playerPosition.z));
			tracePlanks(tracer, centre, plankPixels);
			glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kPlankMapSize, kPlankMapSize, GL_RGB, GL_FLOAT, plankPixels.data());
			glUseProgram(mushrooms.programID);
			glUniform2fv(glGetUniformLocation(mushrooms.programID, "plankCentre"), 1, &centre[0]);
			planksDirty = false;
		}
		glActiveTexture(GL_TEXTURE0);
		if (usePathTracing) {
			updateTracedCharacter();
			tracer.renderFrame(camera);
		}
		// The OpenGL water's reflections are ray traced too (unless R turned them off), only after
		// something changed. With path tracing, only where the traced image doesn't cover the water.
		bool tracedReflections = useTracedReflections;
		if (!tracedReflections || usePathTracing != reflectionsForPathTracing) {
			reflectionsOutOfDate = true;
		}
		if (tracedReflections && reflectionsOutOfDate) {
			updateTracedCharacter();
			tracer.renderWaterReflections(camera, kGroundHeight, usePathTracing);
			reflectionsForPathTracing = usePathTracing;
			glBindTexture(GL_TEXTURE_2D, reflectionTextureID);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB32F, kReflectionWidth, kReflectionHeight, 0, GL_RGB, GL_FLOAT,
				tracer.waterReflections().data());
			reflectionsOutOfDate = false;
		}
		glActiveTexture(GL_TEXTURE4);
		glBindTexture(GL_TEXTURE_2D, reflectionTextureID);
		glActiveTexture(GL_TEXTURE0);
		// The character's lamp lights, then its parts under the water drawn offscreen, for the
		// water to show them refracted
		glm::vec3 head(worldToScene * glm::vec4(bot.jointWorldPosition("Head"), 1.0f));
		characterLamps(tracer, mushrooms.lampLights, head, lampPositions, lampIntensities);
		for (glm::vec3 &position : lampPositions) position = glm::vec3(sceneToWorld * glm::vec4(position, 1.0f));
		bot.setLamps(lampPositions, lampIntensities, kCharacterLampRange);
		glm::vec3 moonDirection = glm::mat3(sceneToWorld) * glm::normalize(glm::vec3(-0.45f, 0.74f, 0.5f));
		glUseProgram(bot.programID);
		glUniform3fv(glGetUniformLocation(bot.programID, "moonDirection"), 1, &moonDirection[0]);
		if (refraction.begin(framebufferWidth, framebufferHeight)) {
			setUnderwaterPass(bot.programID, true);
			bot.render(viewProjection, capLight, kLightIntensity);
			setUnderwaterPass(bot.programID, false);
			// The plants' stems, trunks and reeds under the water, in the tiles around the character
			// (further away the water reflects nearly everything)
			setUnderwaterPass(mushrooms.programID, true);
			for (int i = -kTracedTileCopies; i <= kTracedTileCopies; ++i) {
				for (int k = -kTracedTileCopies; k <= kTracedTileCopies; ++k) {
					glm::vec3 offset(i * kTileSize, 0.0f, k * kTileSize);
					setTileLamps(mushrooms.programID, offset, offset, lamps, shadowedLights);
					mushrooms.render(viewProjection * sceneToWorld * glm::translate(glm::mat4(1.0f), offset), false);
				}
			}
			setUnderwaterPass(mushrooms.programID, false);
		}
		refraction.end();
		ssao.bind(framebufferWidth, framebufferHeight);
		glActiveTexture(GL_TEXTURE7);
		glBindTexture(GL_TEXTURE_2D, refraction.textureID);
		glActiveTexture(GL_TEXTURE8);
		glBindTexture(GL_TEXTURE_2D, refraction.depthTextureID);
		glActiveTexture(GL_TEXTURE0);
		glm::vec2 viewportSize(framebufferWidth, framebufferHeight);
		glUseProgram(ground.programID);
		glUniform3fv(glGetUniformLocation(ground.programID, "cameraPosition"), 1, &sceneCamera[0]);
		glUniform1i(glGetUniformLocation(ground.programID, "tracedReflections"), tracedReflections);
		glUniform2fv(glGetUniformLocation(ground.programID, "viewportSize"), 1, &viewportSize[0]);
		glm::mat4 sceneViewProjection = viewProjection * sceneToWorld;
		glUniformMatrix4fv(glGetUniformLocation(ground.programID, "sceneViewProjection"), 1, GL_FALSE, &sceneViewProjection[0][0]);
		glUniform1f(glGetUniformLocation(ground.programID, "time"), float(now));
		glActiveTexture(GL_TEXTURE2);
		glBindTexture(GL_TEXTURE_2D, skybox.textureID);
		glActiveTexture(GL_TEXTURE0);
		const glm::vec3 groundCentre(0.0f, 0.0f, -0.5f * kTileSize);   // a tile spans z in [-kTileSize, 0]
		for (int i = -kTileCopies; i <= kTileCopies; ++i) {
			for (int k = -kTileCopies; k <= kTileCopies; ++k) {
				// With path tracing, only the tiles past the traced ones
				if (usePathTracing && std::abs(i) <= kTracedTileCopies && std::abs(k) <= kTracedTileCopies) {
					continue;
				}
				glm::vec3 offset(i * kTileSize, 0.0f, k * kTileSize);
				if (!tileReaches(offset, sceneCamera, kTileDrawDistance) || !tileInView(sceneViewProjection, offset + groundCentre)) {
					continue;
				}
				glm::mat4 tileToWorld = sceneToWorld * glm::translate(glm::mat4(1.0f), offset);
				setTileLamps(ground.programID, offset, offset + groundCentre, lamps, shadowedLights);
				ground.render(viewProjection * tileToWorld * glm::translate(glm::mat4(1.0f), groundCentre));
				setTileLamps(mushrooms.programID, offset, offset, lamps, shadowedLights);
				mushrooms.render(viewProjection * tileToWorld, tileReaches(offset, sceneCamera, kGillDetailRange));
			}
		}
		if (usePathTracing) {
			// Traced ground and mushrooms over the sky and the far OpenGL tiles; they write depth, so
			// mushrooms in front of the character hide it
			setDisplayRipples(display, tracer, camera, float(now), sceneCapLight, mushrooms.lampLights);
			display.draw(tracer.image(), tracer.depth(), kTraceWidth, kTraceHeight, kZNear, kZFar);
		}
		bot.render(viewProjection, capLight, kLightIntensity);

		// Butterflies (two-sided, blended), then fireflies, added onto the frame without hiding what is behind them
		swarm.update(deltaTime);
		glBindVertexArray(fireflyArrayID);
		glBindBuffer(GL_ARRAY_BUFFER, fireflyBufferID);
		glBufferData(GL_ARRAY_BUFFER, sizeof(Swarm::Bug) * swarm.bugs.size(), swarm.bugs.data(), GL_STREAM_DRAW);
		glUseProgram(firefliesProgramID);
		glUniformMatrix4fv(glGetUniformLocation(firefliesProgramID, "sceneViewProjection"), 1, GL_FALSE, &sceneViewProjection[0][0]);
		glUniform3fv(glGetUniformLocation(firefliesProgramID, "eye"), 1, &sceneCamera[0]);
		glUniform1f(glGetUniformLocation(firefliesProgramID, "tileSize"), kTileSize);
		glUniform1f(glGetUniformLocation(firefliesProgramID, "time"), float(now));
		glUniform1f(glGetUniformLocation(firefliesProgramID, "height"), float(framebufferHeight));
		glEnable(GL_BLEND);
		selectBugs(Swarm::kFlies, true);
		GLboolean culling = glIsEnabled(GL_CULL_FACE);
		glDisable(GL_CULL_FACE);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		glDrawArraysInstanced(GL_TRIANGLES, 0, 12, Swarm::kButterflies);
		if (culling) glEnable(GL_CULL_FACE);
		selectBugs(0, false);
		glEnable(GL_PROGRAM_POINT_SIZE);
		glBlendFunc(GL_ONE, GL_ONE);
		glDepthMask(GL_FALSE);
		glDrawArraysInstanced(GL_POINTS, 0, 1, Swarm::kFlies);
		glDepthMask(GL_TRUE);
		glDisable(GL_BLEND);
		glDisable(GL_PROGRAM_POINT_SIZE);
		glBindVertexArray(0);

		ssao.finish(framebufferWidth, framebufferHeight, kZNear, kZFar, std::tan(glm::radians(kFoV) * 0.5f), pitch);

		glfwSwapBuffers(window);

		// Title: the mode (at once when H changes it) and the frame rate, once a second
		++fpsFrames;
		minFrameSeconds = std::min(minFrameSeconds, deltaTime);
		maxFrameSeconds = std::max(maxFrameSeconds, deltaTime);
		bool newSecond = now - fpsTimer >= 1.0;
		if (newSecond) {
			double fps = fpsFrames / (now - fpsTimer);
			shownFps = int(fps + 0.5);
			if (fpsLog) {
				const char *movement = !isRunning ? "standing" : runSpeed == sprintRunSpeed ? "sprinting" : "running";
				fpsLog << (now - startTime) << ',' << fps << ',' << minFrameSeconds * 1000.0f << ','
					<< maxFrameSeconds * 1000.0f << ',' << (softShadows ? "soft" : "hard") << ','
					<< (useTracedReflections ? "traced" : "off") << ',' << movement << std::endl;
			}
			fpsTimer = now;
			fpsFrames = 0;
			minFrameSeconds = FLT_MAX;
			maxFrameSeconds = 0.0f;
		}
		std::string mode = usePathTracing ? "ray traced + path traced" : useTracedReflections ? "ray traced" : "OpenGL";
		mode += softShadows ? " | Ray-traced soft shadows on planks (H)" : " | Hard shadows (H)";
		if (newSecond || mode != shownMode) {
			shownMode = mode;
			std::string title = std::string(kWindowTitle) + " | " + mode + " | " + std::to_string(shownFps) + " FPS";
			glfwSetWindowTitle(window, title.c_str());
		}
		glfwPollEvents();
	}

	bot.cleanup();
	mushrooms.cleanup();
	ground.cleanup();
	refraction.cleanup();
	ssao.cleanup();
	glDeleteProgram(firefliesProgramID);
	glDeleteVertexArrays(1, &fireflyArrayID);
	glDeleteBuffers(1, &fireflyBufferID);
	capShadow.cleanup();
	glDeleteTextures(1, &plankTexture);
	glDeleteTextures(1, &reflectionTextureID);
	lampShadows.cleanup();
	display.cleanup();
	skybox.cleanup();
	glfwTerminate();
	return 0;
}
