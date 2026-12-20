cmake_minimum_required(VERSION 3.25)
project(Orion VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(ORION_BUILD_HOSTS "Build the editor, player and desktop integration" ${PROJECT_IS_TOP_LEVEL})
set(ORION_EXTENSION "" CACHE FILEPATH "Optional C++ source defining Orion::extendProject(Registry&)")
if(PROJECT_IS_TOP_LEVEL)
    include(CTest)
endif()
include(cmake/Dependencies.cmake)
find_package(yaml-cpp CONFIG REQUIRED)
find_package(OpenGL REQUIRED)

add_library(orion_options INTERFACE)
target_compile_options(orion_options INTERFACE -Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor)
add_library(orion_core STATIC
    src/core/World.cpp src/core/Simulation.cpp src/core/Mesh.cpp
    src/core/Project.cpp src/core/Frame.cpp
    src/core/Lettering.cpp src/core/Materials.cpp
    src/core/Environment.cpp src/core/Transmission.cpp src/core/Terrain.cpp src/core/Character.cpp src/core/Motion.cpp src/core/MeshBuilder.cpp src/core/Navigation.cpp src/core/Vehicle.cpp)
target_compile_features(orion_core PUBLIC cxx_std_23)
target_include_directories(orion_core PUBLIC include)
target_link_libraries(orion_core PUBLIC orion_math PRIVATE yaml-cpp::yaml-cpp orion_options)
add_library(Orion::Core ALIAS orion_core)

add_library(orion_graphics STATIC src/graphics/Renderer.cpp src/graphics/Shaders.cpp)
target_link_libraries(orion_graphics PUBLIC orion_core PRIVATE OpenGL::GL orion_options)
add_library(Orion::Graphics ALIAS orion_graphics)

if(ORION_BUILD_HOSTS)
    find_package(SDL2 CONFIG REQUIRED)
    orion_ui()
    find_package(ZLIB REQUIRED)
    orion_source(json https://codeload.github.com/nlohmann/json/tar.gz/refs/tags/v3.12.0
        4b92eb0c06d10683f7447ce9406cb97cd4b453be18d7279320f7b2f025c10187)
    add_library(orion_json INTERFACE)
    target_include_directories(orion_json SYSTEM INTERFACE "${json_DIR}/include")
    add_library(orion_control STATIC src/control/Control.cpp src/control/Schema.cpp src/control/Tools.cpp)
    target_link_libraries(orion_control PUBLIC orion_core PRIVATE orion_json orion_options)
    add_library(Orion::Control ALIAS orion_control)
    add_library(project_module STATIC extensions/Project.cpp)
    if(ORION_EXTENSION)
        cmake_path(ABSOLUTE_PATH ORION_EXTENSION NORMALIZE OUTPUT_VARIABLE extension_source)
        if(extension_source STREQUAL "${PROJECT_SOURCE_DIR}/projects/Courageous/Courageous.cpp")
            include(projects/Courageous/Library.cmake)
            target_link_libraries(project_module PRIVATE courageous)
        else()
            target_sources(project_module PRIVATE "${ORION_EXTENSION}")
        endif()
        target_compile_definitions(project_module PRIVATE ORION_HAS_EXTENSION)
    endif()
    target_link_libraries(project_module PUBLIC orion_core PRIVATE orion_options)
    add_library(orion_desktop STATIC src/desktop/Desktop.cpp)
    target_link_libraries(orion_desktop PUBLIC orion_graphics SDL2::SDL2 PRIVATE orion_options OpenGL::GL)
    add_executable(player player/Main.cpp)
    target_link_libraries(player PRIVATE orion_desktop project_module orion_options)
    add_executable(editor editor/Main.cpp editor/Editor.cpp editor/Inspector.cpp editor/Viewport.cpp
        editor/ModelChannel.cpp editor/Capture.cpp)
    add_executable(orion-codex tools/Codex.cpp tools/Settings.cpp)
    target_link_libraries(orion-codex PRIVATE orion_json orion_options)
    add_dependencies(orion-codex editor)
    target_link_libraries(editor PRIVATE orion_desktop project_module orion_control orion_ui OpenGL::GL ZLIB::ZLIB orion_options)
endif()

if(NOT PROJECT_IS_TOP_LEVEL)
    return()
endif()

include(cmake/SourceChecks.cmake)
add_dependencies(orion_core check-source)

if(BUILD_TESTING)
    find_package(GTest CONFIG REQUIRED)
    include(GoogleTest)
    add_executable(core_tests tests/CoreTests.cpp tests/DataTests.cpp tests/ComponentTests.cpp)
    target_link_libraries(core_tests PRIVATE orion_core GTest::gtest_main orion_options)
    gtest_discover_tests(core_tests DISCOVERY_MODE PRE_TEST)
    option(ORION_BUILD_DEMO_TESTS "Include regression tests for bundled demonstrations" ON)
    if(ORION_BUILD_DEMO_TESTS AND EXISTS "${PROJECT_SOURCE_DIR}/projects/Courageous/CMakeLists.txt")
        add_subdirectory(projects/Courageous)
    endif()
    if(ORION_BUILD_HOSTS)
        add_executable(control_tests tests/ControlTests.cpp tools/Settings.cpp)
        target_link_libraries(control_tests PRIVATE orion_control orion_json project_module GTest::gtest_main orion_options)
        gtest_discover_tests(control_tests DISCOVERY_MODE PRE_TEST)
        add_executable(graphics_tests tests/GraphicsTests.cpp tests/FrameProbe.cpp)
        target_link_libraries(graphics_tests PRIVATE orion_desktop project_module GTest::gtest_main OpenGL::GL orion_options)
        gtest_discover_tests(graphics_tests DISCOVERY_MODE PRE_TEST)
        add_executable(host_tests tests/HostTests.cpp)
        target_link_libraries(host_tests PRIVATE orion_core GTest::gtest_main orion_options)
        target_compile_definitions(host_tests PRIVATE EDITOR_PATH="$<TARGET_FILE:editor>"
            PLAYER_PATH="$<TARGET_FILE:player>" LAUNCHER_PATH="$<TARGET_FILE:orion-codex>"
            VALIDATION_FIXTURE="${PROJECT_SOURCE_DIR}/tests/test_geometry.py"
            FEATURE_FIXTURE="${PROJECT_SOURCE_DIR}/tests/test_features.py"
            PYTHON_PATH="${Python3_EXECUTABLE}" TERRAIN_FIXTURE="${PROJECT_SOURCE_DIR}/tests/test_terrain.py"
            CMAKE_PATH="${CMAKE_COMMAND}" SOURCE_FIXTURE="${PROJECT_SOURCE_DIR}/tests/SourceChecks.cmake")
        add_dependencies(host_tests editor player orion-codex)
        gtest_discover_tests(host_tests DISCOVERY_MODE PRE_TEST)
        add_test(NAME ModelHost.EditorOverStdio COMMAND ${CMAKE_COMMAND}
            -DEDITOR=$<TARGET_FILE:editor> -P ${PROJECT_SOURCE_DIR}/tests/Mcp.cmake)
        add_test(NAME Design.Traceability COMMAND ${CMAKE_COMMAND}
            -DMODEL=${PROJECT_SOURCE_DIR}/model/Orion.sysml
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
    add_custom_target(check-format COMMAND "${CLANG_FORMAT}" --dry-run --Werror ${orion_sources})
endif()
