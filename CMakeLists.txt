cmake_minimum_required(VERSION 3.10)

project(GLCraft)
file(GLOB_RECURSE SRC_FILES "src/*.cpp" "src/*.h" "src/*.hpp")

add_subdirectory(3rdparty)
add_executable(GLCraft ${SRC_FILES})
target_compile_features(GLCraft PRIVATE cxx_std_17)

target_link_libraries(GLCraft PRIVATE	glad
										glfw
										SQLiteCpp
										imgui
)
target_include_directories(GLCraft PRIVATE	"3rdparty/glad/include"
											"3rdparty/glfw/include"
											"3rdparty/glm"
											"3rdparty/stb_image"
											"3rdparty/FastNoise"
											"3rdparty/SQLiteCpp/include"
											"3rdparty/imgui/include"
)
add_custom_target(GLCraftResources
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${PROJECT_SOURCE_DIR}/resources" "${CMAKE_BINARY_DIR}/resources"
)
add_dependencies(GLCraft GLCraftResources)

include(CTest)
if(BUILD_TESTING)
    add_executable(GLCraftWorldLogicTests
        tests/WorldLogicTests.cpp
        src/World/Block.cpp
        src/World/Chunk.cpp
        src/Math/Noise/PerlinNoise.cpp
    )
    target_compile_features(GLCraftWorldLogicTests PRIVATE cxx_std_17)
    target_include_directories(GLCraftWorldLogicTests PRIVATE
        src 3rdparty/glm 3rdparty/glad/include 3rdparty/FastNoise)
    add_test(NAME WorldLogic COMMAND GLCraftWorldLogicTests)
endif()
