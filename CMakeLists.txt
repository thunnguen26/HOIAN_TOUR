cmake_minimum_required(VERSION 3.22)

project(VirtualLandmarkTour
    VERSION 0.1.0
    DESCRIPTION "Virtual landmark tour application (C++17 / OpenGL 3.3)"
    LANGUAGES C CXX)

# ---------------------------------------------------------------------------
# Build settings
# ---------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_RUNTIME_OUTPUT_DIRECTORY)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endif()

# Keep single-config and multi-config generators in predictable folders.
foreach(config IN ITEMS DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${config} "${CMAKE_BINARY_DIR}/bin")
endforeach()

# ---------------------------------------------------------------------------
# Dependencies
#
# See docs/BUILD.md for dependency versions and reasons. Runtime dependencies
# are pinned and fetched at configure time; to build offline, point CMake at
# existing checkouts with FETCHCONTENT_SOURCE_DIR_<NAME>.
# ---------------------------------------------------------------------------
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

# GLAD 2.0.8 loader for OpenGL 3.3 core, generated ahead of time and vendored in
# external/glad (see external/glad/README.md for the exact command). Generating
# it with FetchContent at configure time would require Python + jinja2 on every
# developer machine, so the reproducible output is committed instead.
add_library(glad STATIC external/glad/src/gl.c)
target_include_directories(glad PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/external/glad/include")

FetchContent_Declare(
    glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG 1.0.1
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(glm)

# JSON parser used by the shared map manifest loader (pinned, header-only).
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(nlohmann_json)

# Assimp is built with only the glTF importer enabled to keep the shared model
# loader focused and reduce build time for contributors.
set(ASSIMP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_ASSIMP_TOOLS OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_SAMPLES OFF CACHE BOOL "" FORCE)
set(ASSIMP_INSTALL OFF CACHE BOOL "" FORCE)
set(ASSIMP_NO_EXPORT ON CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_ALL_IMPORTERS_BY_DEFAULT OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_GLTF_IMPORTER ON CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_ALL_EXPORTERS_BY_DEFAULT OFF CACHE BOOL "" FORCE)
set(ASSIMP_WARNINGS_AS_ERRORS OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_USE_CCACHE OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_ZLIB ON CACHE BOOL "" FORCE)
set(ASSIMP_IGNORE_GIT_HASH ON CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    assimp
    GIT_REPOSITORY https://github.com/assimp/assimp.git
    GIT_TAG v5.4.3
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(assimp)

# Minimal shared information UI. The OpenGL backend uses the project's GLAD
# loader rather than a second independently embedded GL loader.
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.91.9b
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(imgui)

# Standalone Hoi An tour runner
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/maps/hoian/demo/CMakeLists.txt")
    add_subdirectory(assets/maps/hoian/demo)
endif()

# Standalone Hoi An 3D model generator (C++ replacement for python builder)
add_executable(hoian_builder tools/build_hoian_model.cpp)
target_link_libraries(hoian_builder PRIVATE nlohmann_json::nlohmann_json)

add_library(vlt_imgui STATIC
    "${imgui_SOURCE_DIR}/imgui.cpp"
    "${imgui_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_SOURCE_DIR}/imgui_tables.cpp"
    "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp"
    src/ui/ImGuiOpenGL3Backend.cpp
)
target_include_directories(vlt_imgui PUBLIC "${imgui_SOURCE_DIR}")
target_include_directories(vlt_imgui PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_definitions(vlt_imgui PRIVATE
    GLFW_INCLUDE_NONE
    IMGUI_IMPL_OPENGL_LOADER_CUSTOM
)
target_link_libraries(vlt_imgui PUBLIC glfw glad)

# ---------------------------------------------------------------------------
# Shared world data (map manifest loader, no OpenGL dependency)
# ---------------------------------------------------------------------------
add_library(vlt_world STATIC
    src/world/MapLoader.cpp
    src/world/Picking.cpp
)
target_include_directories(vlt_world PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(vlt_world PUBLIC nlohmann_json::nlohmann_json glm::glm)

# CPU-side model import is independent of an OpenGL context so it can be
# validated by tests without opening a window.
add_library(vlt_model_assets STATIC
    src/graphics/ModelAsset.cpp
    src/graphics/WireframeEdges.cpp
)
target_include_directories(vlt_model_assets PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(vlt_model_assets PUBLIC assimp glm::glm)

# ---------------------------------------------------------------------------
# Application target
# ---------------------------------------------------------------------------
set(VLT_SOURCES
    src/main.cpp
    src/core/Application.cpp
    src/core/Input.cpp
    src/core/Log.cpp
    src/core/Paths.cpp
    src/core/SceneManager.cpp
    src/core/Time.cpp
    src/core/Window.cpp
    src/graphics/Camera.cpp
    src/graphics/DirectionalShadowMap.cpp
    src/graphics/HotspotRenderer.cpp
    src/graphics/ImageWriter.cpp
    src/graphics/Model.cpp
    src/graphics/ShaderProgram.cpp
    src/graphics/TestCube.cpp
    src/scenes/MainMenuScene.cpp
    src/scenes/MapScene.cpp
    src/ui/ImGuiLayer.cpp
)

add_executable(vlt ${VLT_SOURCES})

target_include_directories(vlt PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/external/stb"
    "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(vlt PRIVATE
    glfw glad glm::glm vlt_world vlt_model_assets vlt_imgui)

# GLAD replaces the legacy GL declarations that GLFW would otherwise include.
target_compile_definitions(vlt PRIVATE GLFW_INCLUDE_NONE)
target_compile_definitions(vlt PRIVATE VLT_EMBEDDED)

if(WIN32)
    # Static GLFW does not propagate the OpenGL import library.
    target_link_libraries(vlt PRIVATE opengl32)
endif()

if(MSVC)
    target_compile_options(vlt PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(vlt PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(MSVC)
    set_property(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" PROPERTY VS_STARTUP_PROJECT vlt)
endif()

# ---------------------------------------------------------------------------
# Tests (tiny assert-based harness, no external framework)
# ---------------------------------------------------------------------------
enable_testing()

add_executable(vlt_map_tests tests/map_loader_tests.cpp)
target_link_libraries(vlt_map_tests PRIVATE vlt_world)

add_test(NAME map_loader
         COMMAND vlt_map_tests "${CMAKE_CURRENT_SOURCE_DIR}/assets")

add_executable(vlt_model_tests tests/model_asset_tests.cpp)
target_link_libraries(vlt_model_tests PRIVATE vlt_model_assets vlt_world)

add_test(NAME model_asset
         COMMAND vlt_model_tests "${CMAKE_CURRENT_SOURCE_DIR}/assets")

add_executable(vlt_picking_tests tests/picking_tests.cpp)
target_link_libraries(vlt_picking_tests PRIVATE vlt_world)

add_test(NAME picking COMMAND vlt_picking_tests)

add_executable(vlt_input_tests tests/input_tests.cpp src/core/Input.cpp)
target_include_directories(vlt_input_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(vlt_input_tests PRIVATE glfw)

add_test(NAME input_state COMMAND vlt_input_tests)

add_executable(vlt_wireframe_tests tests/wireframe_edges_tests.cpp)
target_include_directories(vlt_wireframe_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(vlt_wireframe_tests PRIVATE vlt_model_assets)

add_test(NAME wireframe_edges COMMAND vlt_wireframe_tests)

add_executable(vlt_material_tests tests/material_tests.cpp)
target_include_directories(vlt_material_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src")

add_test(NAME material_class COMMAND vlt_material_tests)

add_executable(vlt_camera_tests
    tests/camera_tests.cpp
    src/graphics/Camera.cpp
    src/core/Input.cpp)
target_include_directories(vlt_camera_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(vlt_camera_tests PRIVATE glfw glad glm::glm)
add_test(NAME camera_controls COMMAND vlt_camera_tests)
