cmake_minimum_required(VERSION 3.16)
project(gltf_viewer_c C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

find_package(OpenGL REQUIRED)
find_package(glfw3 3.3 QUIET)

if(NOT glfw3_FOUND)
    include(FetchContent)
    set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(
        glfw
        GIT_REPOSITORY https://github.com/glfw/glfw.git
        GIT_TAG 3.4
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(glfw)
endif()

add_library(stb_image_lib STATIC src/stb_image_impl.c)
target_include_directories(stb_image_lib PUBLIC src)
if(MSVC)
    target_compile_options(stb_image_lib PRIVATE /w /std:c11)
else()
    target_compile_options(stb_image_lib PRIVATE -w)
endif()

add_executable(gltf_viewer
    src/main.c
    src/math3d.c
    src/base64.c
    src/json.c
    src/gltf.c
    src/camera.c
    src/gl_loader.c
    src/hud_gl.c
    src/renderer_gl.c
)

target_include_directories(gltf_viewer PRIVATE src)
target_link_libraries(gltf_viewer PRIVATE stb_image_lib glfw OpenGL::GL)

if(WIN32)
    target_link_libraries(gltf_viewer PRIVATE gdi32 user32 shell32)
elseif(UNIX AND NOT APPLE)
    target_link_libraries(gltf_viewer PRIVATE m dl)
elseif(UNIX)
    target_link_libraries(gltf_viewer PRIVATE m)
endif()

if(MSVC)
    target_compile_definitions(gltf_viewer PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_options(gltf_viewer PRIVATE /W4 /std:c11)
else()
    target_compile_options(gltf_viewer PRIVATE -Wall -Wextra -Wshadow -Wno-unused-parameter)
endif()

# Pure C sample glTF/GLB generator
add_executable(gen_samples
    src/gen_samples.c
    src/math3d.c
    src/base64.c
)
target_include_directories(gen_samples PRIVATE src)
if(MSVC)
    target_compile_definitions(gen_samples PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_options(gen_samples PRIVATE /W4 /std:c11)
elseif(UNIX)
    target_link_libraries(gen_samples PRIVATE m)
    target_compile_options(gen_samples PRIVATE -Wall -Wextra -Wshadow -Wno-unused-parameter)
endif()

# Headless parser & software rasterizer test target
add_executable(test_gltf
    src/test_gltf.c
    src/software_renderer.c
    src/math3d.c
    src/base64.c
    src/json.c
    src/gltf.c
    src/camera.c
)
target_include_directories(test_gltf PRIVATE src)
target_link_libraries(test_gltf PRIVATE stb_image_lib)
if(MSVC)
    target_compile_definitions(test_gltf PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_options(test_gltf PRIVATE /W4 /std:c11)
elseif(UNIX)
    target_link_libraries(test_gltf PRIVATE m)
    target_compile_options(test_gltf PRIVATE -Wall -Wextra -Wshadow -Wno-unused-parameter)
endif()
