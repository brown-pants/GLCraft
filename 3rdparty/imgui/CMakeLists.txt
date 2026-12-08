project(imgui)

file(GLOB_RECURSE SRC src/*.cpp)

add_library(imgui STATIC ${SRC})
target_include_directories(imgui PRIVATE ./include/ImGui)

#link glfw
target_include_directories(imgui PRIVATE ../glfw/include)
target_link_libraries(imgui PRIVATE glfw)

#link opengl
if(WIN32)
    target_link_libraries(imgui PRIVATE opengl32)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        target_compile_definitions(imgui PRIVATE IMGUI_DISABLE_SSE)
    endif()
elseif(UNIX)
    target_link_libraries(imgui PRIVATE libGL.so)
else()
    message(FATAL_ERROR "Don't support this platform!")
endif()
