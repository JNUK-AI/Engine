cmake_minimum_required(VERSION 3.25)
project(Engine VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(ENGINE_BUILD_HOSTS "Build the editor, player and desktop integration" ${PROJECT_IS_TOP_LEVEL})
set(ENGINE_EXTENSION "" CACHE FILEPATH "Optional C++ source defining Engine::extendProject(Registry&)")
if(PROJECT_IS_TOP_LEVEL)
    include(CTest)
endif()
include(cmake/Dependencies.cmake)
find_package(yaml-cpp CONFIG REQUIRED)
find_package(OpenGL REQUIRED)

add_library(engine_options INTERFACE)
target_compile_options(engine_options INTERFACE -Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor)
add_library(engine_core STATIC
    src/core/World.cpp src/core/Simulation.cpp src/core/Mesh.cpp
    src/core/Project.cpp src/core/Frame.cpp
    src/core/Lettering.cpp src/core/Materials.cpp
    src/core/Character.cpp src/core/Motion.cpp src/core/MeshBuilder.cpp src/core/Navigation.cpp src/core/Vehicle.cpp)
target_compile_features(engine_core PUBLIC cxx_std_23)
target_include_directories(engine_core PUBLIC include)
target_link_libraries(engine_core PUBLIC engine_math PRIVATE yaml-cpp::yaml-cpp engine_options)
add_library(Engine::Core ALIAS engine_core)

add_library(engine_graphics STATIC src/graphics/Renderer.cpp src/graphics/Shaders.cpp)
target_link_libraries(engine_graphics PUBLIC engine_core PRIVATE OpenGL::GL engine_options)
add_library(Engine::Graphics ALIAS engine_graphics)

if(ENGINE_BUILD_HOSTS)
    find_package(SDL2 CONFIG REQUIRED)
    engine_ui()
    find_package(ZLIB REQUIRED)
    engine_source(json https://codeload.github.com/nlohmann/json/tar.gz/refs/tags/v3.12.0
        4b92eb0c06d10683f7447ce9406cb97cd4b453be18d7279320f7b2f025c10187)
    add_library(engine_json INTERFACE)
    target_include_directories(engine_json SYSTEM INTERFACE "${json_DIR}/include")
    add_library(engine_control STATIC src/control/Control.cpp src/control/Schema.cpp src/control/Tools.cpp)
    target_link_libraries(engine_control PUBLIC engine_core PRIVATE engine_json engine_options)
    add_library(Engine::Control ALIAS engine_control)
    add_library(project_module STATIC extensions/Project.cpp)
    if(ENGINE_EXTENSION)
        cmake_path(ABSOLUTE_PATH ENGINE_EXTENSION NORMALIZE OUTPUT_VARIABLE extension_source)
        if(extension_source STREQUAL "${PROJECT_SOURCE_DIR}/projects/Courageous/Courageous.cpp")
            include(projects/Courageous/Library.cmake)
            target_link_libraries(project_module PRIVATE courageous)
        else()
            target_sources(project_module PRIVATE "${ENGINE_EXTENSION}")
        endif()
        target_compile_definitions(project_module PRIVATE ENGINE_HAS_EXTENSION)
    endif()
    target_link_libraries(project_module PUBLIC engine_core PRIVATE engine_options)
    add_library(engine_desktop STATIC src/desktop/Desktop.cpp)
    target_link_libraries(engine_desktop PUBLIC engine_graphics SDL2::SDL2 PRIVATE engine_options OpenGL::GL)
    add_executable(player player/Main.cpp)
    target_link_libraries(player PRIVATE engine_desktop project_module engine_options)
    add_executable(editor editor/Main.cpp editor/Editor.cpp editor/Inspector.cpp editor/Viewport.cpp
        editor/ModelChannel.cpp editor/Capture.cpp)
    add_executable(engine-codex tools/Codex.cpp tools/Settings.cpp)
    target_link_libraries(engine-codex PRIVATE engine_json engine_options)
    add_dependencies(engine-codex editor)
    target_link_libraries(editor PRIVATE engine_desktop project_module engine_control engine_ui OpenGL::GL ZLIB::ZLIB engine_options)
endif()

if(NOT PROJECT_IS_TOP_LEVEL)
    return()
endif()

include(cmake/SourceChecks.cmake)
add_dependencies(engine_core check-source)

if(BUILD_TESTING)
    find_package(GTest CONFIG REQUIRED)
    include(GoogleTest)
    add_executable(core_tests tests/CoreTests.cpp tests/DataTests.cpp tests/ComponentTests.cpp)
    target_link_libraries(core_tests PRIVATE engine_core GTest::gtest_main engine_options)
    gtest_discover_tests(core_tests DISCOVERY_MODE PRE_TEST)
    option(ENGINE_BUILD_DEMO_TESTS "Include regression tests for bundled demonstrations" ON)
    if(ENGINE_BUILD_DEMO_TESTS AND EXISTS "${PROJECT_SOURCE_DIR}/projects/Courageous/CMakeLists.txt")
        add_subdirectory(projects/Courageous)
    endif()
    if(ENGINE_BUILD_HOSTS)
        add_executable(control_tests tests/ControlTests.cpp tools/Settings.cpp)
        target_link_libraries(control_tests PRIVATE engine_control engine_json project_module GTest::gtest_main engine_options)
        gtest_discover_tests(control_tests DISCOVERY_MODE PRE_TEST)
        add_executable(graphics_tests tests/GraphicsTests.cpp tests/FrameProbe.cpp)
        target_link_libraries(graphics_tests PRIVATE engine_desktop project_module GTest::gtest_main OpenGL::GL engine_options)
        gtest_discover_tests(graphics_tests DISCOVERY_MODE PRE_TEST)
        add_executable(host_tests tests/HostTests.cpp)
        target_link_libraries(host_tests PRIVATE engine_core GTest::gtest_main engine_options)
        target_compile_definitions(host_tests PRIVATE EDITOR_PATH="$<TARGET_FILE:editor>"
            PLAYER_PATH="$<TARGET_FILE:player>" LAUNCHER_PATH="$<TARGET_FILE:engine-codex>"
            VALIDATION_FIXTURE="${PROJECT_SOURCE_DIR}/tests/test_geometry.py"
            FEATURE_FIXTURE="${PROJECT_SOURCE_DIR}/tests/test_features.py"
            PYTHON_PATH="${Python3_EXECUTABLE}" TERRAIN_FIXTURE="${PROJECT_SOURCE_DIR}/tests/test_terrain.py"
            CMAKE_PATH="${CMAKE_COMMAND}" SOURCE_FIXTURE="${PROJECT_SOURCE_DIR}/tests/SourceChecks.cmake")
        add_dependencies(host_tests editor player engine-codex)
        gtest_discover_tests(host_tests DISCOVERY_MODE PRE_TEST)
        add_test(NAME ModelHost.EditorOverStdio COMMAND ${CMAKE_COMMAND}
            -DEDITOR=$<TARGET_FILE:editor> -P ${PROJECT_SOURCE_DIR}/tests/Mcp.cmake)
        add_test(NAME Design.Traceability COMMAND ${CMAKE_COMMAND}
            -DMODEL=${PROJECT_SOURCE_DIR}/model/Engine.sysml
            -DCONTROL=$<TARGET_FILE:control_tests>
            -DCORE=$<TARGET_FILE:core_tests> -DGRAPHICS=$<TARGET_FILE:graphics_tests> -DHOSTS=$<TARGET_FILE:host_tests>
            -P ${PROJECT_SOURCE_DIR}/cmake/Trace.cmake)
    endif()
    find_program(SYSML sysml HINTS "${PROJECT_SOURCE_DIR}/build/model-tools/bin")
    if(SYSML)
        add_test(NAME Design.Syntax COMMAND "${SYSML}" check "${PROJECT_SOURCE_DIR}/model")
        add_test(NAME Design.Requirements COMMAND "${SYSML}" validate
            --profile sysml-2.0-requirements-structure-v1 "${PROJECT_SOURCE_DIR}/model")
    endif()
endif()

add_custom_target(api COMMAND "${DOXYGEN}" Doxyfile WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
add_dependencies(api check-source)
find_program(CLANG_FORMAT clang-format)
if(CLANG_FORMAT)
    add_custom_target(check-format COMMAND "${CLANG_FORMAT}" --dry-run --Werror ${engine_sources})
endif()
