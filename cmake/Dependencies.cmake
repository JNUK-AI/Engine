# Use a shared local archive cache for all presets. Verify every source on configure.
function(engine_source name url digest)
    set(archive "${PROJECT_SOURCE_DIR}/build/downloads/${name}.tar.gz")
    set(dir "${CMAKE_BINARY_DIR}/vendor/${name}-${digest}")
    if(NOT EXISTS "${archive}")
        file(MAKE_DIRECTORY "${PROJECT_SOURCE_DIR}/build/downloads")
        file(DOWNLOAD "${url}" "${archive}" EXPECTED_HASH "SHA256=${digest}" TLS_VERIFY ON)
    endif()
    file(SHA256 "${archive}" actual)
    if(NOT actual STREQUAL digest)
        message(FATAL_ERROR "Unexpected checksum for ${archive}")
    endif()
    if(NOT EXISTS "${dir}")
        file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${dir}")
    endif()
    file(GLOB children "${dir}/*")
    set(${name}_DIR "${children}" PARENT_SCOPE)
endfunction()

engine_source(glm https://codeload.github.com/g-truc/glm/tar.gz/refs/tags/1.0.1
    9f3174561fd26904b23f0db5e560971cbf9b3cbda0b280f04d5c379d03bf234c)
add_library(engine_math INTERFACE)
target_include_directories(engine_math SYSTEM INTERFACE "${glm_DIR}")

function(engine_ui)
    engine_source(imgui https://codeload.github.com/ocornut/imgui/tar.gz/refs/tags/v1.91.9b-docking
        466fdef9b18de15f0bb6e288e3d00ffa3d82200ec458ce5e4f724a161d9528a5)
    engine_source(guizmo https://codeload.github.com/CedricGuillemet/ImGuizmo/tar.gz/5963494a945f0e67a2bdace9cdb7f7d39c87bd9d
        4e1a14d41f49996d81391438e334fca14a004bd7961d3474712a12dd31ecd93a)
    add_library(engine_ui STATIC
        ${imgui_DIR}/imgui.cpp ${imgui_DIR}/imgui_draw.cpp
        ${imgui_DIR}/imgui_widgets.cpp ${imgui_DIR}/imgui_tables.cpp
        ${imgui_DIR}/backends/imgui_impl_sdl2.cpp
        ${imgui_DIR}/backends/imgui_impl_opengl3.cpp
        ${imgui_DIR}/misc/cpp/imgui_stdlib.cpp
        ${guizmo_DIR}/ImGuizmo.cpp)
    target_include_directories(engine_ui SYSTEM PUBLIC ${imgui_DIR} ${guizmo_DIR})
    target_link_libraries(engine_ui PRIVATE SDL2::SDL2 OpenGL::GL ${CMAKE_DL_LIBS})
endfunction()
