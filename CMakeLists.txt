cmake_minimum_required(VERSION 3.5)
project(project)

find_package(OpenGL REQUIRED)
find_package(Threads REQUIRED)
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

# The CPU path tracer is far too slow in Debug, so default to Release
if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE Release)
endif()

# Bundled glad/glfw declare old CMake minimums that CMake 4 rejects
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
add_subdirectory(external)

include_directories(
	external/glfw-3.1.2/include/
	external/glm-0.9.7.1/
	external/glad-3.3/include/
	external/tinygltf-2.9.3/
	project/
)

add_executable(project_main
	project/main.cpp
	project/render/shader.cpp
)
target_link_libraries(project_main
	${OPENGL_LIBRARY}
	glfw
	glad
	Threads::Threads
)
