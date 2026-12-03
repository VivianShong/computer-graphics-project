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

#include <cassert>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <iostream>
#include <map>
#include <string>
#include <vector>

#define BUFFER_OFFSET(i) ((char *)NULL + (i))

static const int kWindowWidth = 1024;
static const int kWindowHeight = 768;
static const char *kWindowTitle = "Project";

// Asset paths, relative to the build directory
static const char *botModelPath = "../project/model/bot/bot.gltf";
static const char *botVertPath = "../project/shader/bot.vert";
static const char *botFragPath = "../project/shader/bot.frag";


// Skinned bot is centred at about (0, 32, 0)
static const glm::vec3 botCentre(0.0f, 32.0f, 0.0f);
// Fixed camera position: raised and pulled back so a horizontal view shows the
// character in the lower half of the screen
static const glm::vec3 kEyeCenter(0.0f, 80.0f, 250.0f);
static const glm::vec3 kUp(0.0f, 1.0f, 0.0f);
static const float kFoV = 45.0f;
static const float kZNear = 10.0f;
static const float kZFar = 1500.0f;

// Lighting, in front of and above the character
static const glm::vec3 kLightIntensity(5e6f, 5e6f, 5e6f);
static const glm::vec3 kLightPosition(0.0f, 500.0f, 800.0f);

// Run speed: 1.0 = original mocap speed. Hold W to run; double-tap W and hold to sprint.
static const float normalRunSpeed = 2.5f;
static const float sprintRunSpeed = 4.0f;
static const double doubleTapWindow = 0.3;   // seconds between the two W presses
static float runSpeed = normalRunSpeed;
static double lastWPressTime = -1.0;

// Jog start time with an upright body
static const float kStartPoseTime = 1.36f;
static const float kPoseBlendSeconds = 0.4f;

// View angle: the camera stays at kEyeCenter and arrow keys turn where it looks.
// Yaw 0, pitch 0 = looking horizontally along -z, towards the character.
static const float cameraStepDegrees = 1.0f;
static const float maxCameraPitch = 80.0f;   // stop before looking straight down/up
static float cameraYaw = 0.0f;               // Left/Right
static float cameraPitch = 0.0f;             // Up/Down

struct Character {
	// Shader variable IDs
	GLuint mvpMatrixID;
	GLuint modelMatrixID;
	GLuint jointMatricesID;
	GLuint lightPositionID;
	GLuint lightIntensityID;
	GLuint programID;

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
		if (!loadModel(model, "../project/model/bot/bot.gltf")) {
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

		// Draw the GLTF model
		drawModel(primitiveObjects, model);
	}

	void cleanup() {
		glDeleteProgram(programID);
	}
}; 

static void key_callback(GLFWwindow *window, int key, int scancode, int action, int mode)
{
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

	Character bot;
	bot.initialize();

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
	const glm::mat4 runningModel = botModel;
	bot.modelMatrix = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, standingLift, 0.0f)) * runningModel;

	glm::mat4 projectionMatrix = glm::perspective(glm::radians(kFoV),
		(float)kWindowWidth / kWindowHeight, kZNear, kZFar);

	// Animation clock: only advances while W is held, so releasing W freezes the pose.
	float animTime = kStartPoseTime;
	float standingWeight = 1.0f;
	double lastTime = glfwGetTime();

	while (!glfwWindowShouldClose(window))
	{
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

		double now = glfwGetTime();
		float deltaTime = float(now - lastTime);
		lastTime = now;

		bool isRunning = glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS;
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
		if (isRunning || standingWeight != previousWeight) {
			float smoothWeight = glm::smoothstep(0.0f, 1.0f, standingWeight);
			bot.updateBlended(animTime, smoothWeight);
			bot.modelMatrix = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, standingLift * smoothWeight, 0.0f)) * runningModel;
		}

		// View direction from yaw/pitch (0, 0 = horizontal along -z); camera position stays fixed
		float yaw = glm::radians(cameraYaw);
		float pitch = glm::radians(cameraPitch);
		glm::vec3 viewDirection(cos(pitch) * sin(yaw),
			sin(pitch),
			-cos(pitch) * cos(yaw));
		glm::mat4 viewMatrix = glm::lookAt(kEyeCenter, kEyeCenter + viewDirection, kUp);
		glm::mat4 viewProjection = projectionMatrix * viewMatrix;

		bot.render(viewProjection, kLightPosition, kLightIntensity);

		glfwSwapBuffers(window);
		glfwPollEvents();
	}

	bot.cleanup();
	glfwTerminate();
	return 0;
}
