#include "Editor.h"
#include <SDL_opengl.h>
#include <algorithm>
#include <backends/imgui_impl_opengl3.h>
#include <backends/imgui_impl_sdl2.h>
#include <chrono>
#include <fstream>
#include <iostream>

namespace {
using namespace Studio;
namespace UI = ImGui;

/// Use system typography on Fedora with ImGui's built-in font as a portable fallback.
void theme()
{
    auto& io = UI::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigWindowsMoveFromTitleBarOnly = true;
    io.IniFilename = nullptr;
    const char* font = "/usr/share/fonts/adwaita-sans-fonts/AdwaitaSans-Regular.ttf";
    if (fs::exists(font))
        io.Fonts->AddFontFromFileTTF(font, 17.f);
    auto& style = UI::GetStyle();
    style.FrameRounding = 4;
    style.PopupRounding = 6;
    style.GrabRounding = 3;
    style.TabRounding = 4;
    style.FramePadding = { 9, 6 };
    style.WindowPadding = { 13, 12 };
    style.ItemSpacing = { 8, 7 };
    style.WindowMinSize = { 165, 110 };
    style.ScrollbarSize = 12;
    auto* colors = style.Colors;
    colors[ImGuiCol_Text] = { .88f, .90f, .93f, 1 };
    colors[ImGuiCol_TextDisabled] = { .59f, .64f, .70f, 1 };
    colors[ImGuiCol_WindowBg] = { .105f, .116f, .137f, 1 };
    colors[ImGuiCol_PopupBg] = { .125f, .14f, .16f, 1 };
    colors[ImGuiCol_MenuBarBg] = { .075f, .083f, .10f, 1 };
    colors[ImGuiCol_TitleBg] = colors[ImGuiCol_TitleBgActive] = colors[ImGuiCol_MenuBarBg];
    colors[ImGuiCol_Border] = { .22f, .24f, .28f, 1 };
    colors[ImGuiCol_Separator] = colors[ImGuiCol_Border];
    colors[ImGuiCol_FrameBg] = { .16f, .18f, .21f, 1 };
    colors[ImGuiCol_Button] = { .19f, .21f, .25f, 1 };
    colors[ImGuiCol_Tab] = colors[ImGuiCol_TabDimmed] = colors[ImGuiCol_MenuBarBg];
    colors[ImGuiCol_TabSelected] = colors[ImGuiCol_TabDimmedSelected] = colors[ImGuiCol_FrameBg];
    colors[ImGuiCol_Header] = { .12f, .31f, .305f, 1 };
    for (auto slot : { ImGuiCol_ButtonHovered, ImGuiCol_HeaderHovered, ImGuiCol_TabHovered, ImGuiCol_FrameBgHovered })
        colors[slot] = { .19f, .36f, .39f, 1 };
    for (auto slot : { ImGuiCol_ButtonActive, ImGuiCol_HeaderActive, ImGuiCol_FrameBgActive, ImGuiCol_SliderGrabActive })
        colors[slot] = { .13f, .50f, .46f, 1 };
    for (auto slot : { ImGuiCol_CheckMark, ImGuiCol_TabSelectedOverline, ImGuiCol_SliderGrab, ImGuiCol_TabDimmedSelectedOverline })
        colors[slot] = { .33f, .87f, .74f, 1 };
}

/// Shut down UI backends while their window and GL context are still alive.
struct Interface {
    explicit Interface(const Desktop& desktop)
    {
        IMGUI_CHECKVERSION();
        UI::CreateContext();
        theme();
        ImGui_ImplSDL2_InitForOpenGL(desktop.window(), desktop.context());
        ImGui_ImplOpenGL3_Init("#version 330 core");
    }

    ~Interface()
    {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        UI::DestroyContext();
    }
};

void events(Editor& editor, Desktop& desktop)
{
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        desktop.handleEvent(event);
        ImGui_ImplSDL2_ProcessEvent(&event);
        if (event.type == SDL_QUIT || (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_CLOSE))
            editor.requestClose();
        if (event.type == SDL_DROPFILE) {
            fs::path path(event.drop.file);
            SDL_free(event.drop.file);
            editor.drop(path);
        }
    }
}

/// Feed the normal shortcut pipeline with distinct press and release frames.
void automate(int frame, ImVec2 center)
{
    auto& io = UI::GetIO();
    if (frame >= 17 && frame <= 24) {
        // Select the visible mesh, release, then drag the centre translation handle.
        float offset = std::clamp(frame - 21, 0, 2) * 24.f;
        io.AddMousePosEvent(center.x + offset, center.y - offset);
        if (frame == 18 || frame == 21)
            io.AddMouseButtonEvent(0, true);
        if (frame == 19 || frame == 24)
            io.AddMouseButtonEvent(0, false);
        return;
    }
    if (frame >= 31) {
        io.AddKeyEvent(ImGuiKey_F, frame == 31);
        return;
    }
    if (frame >= 25) {
        constexpr ImGuiKey finalKeys[] = { ImGuiKey_Z, ImGuiKey_Y, ImGuiKey_S };
        io.AddKeyEvent(ImGuiMod_Ctrl, frame % 2);
        io.AddKeyEvent(finalKeys[(frame - 25) / 2], frame % 2);
        return;
    }
    constexpr ImGuiKey keys[] = { ImGuiKey_1, ImGuiKey_Z, ImGuiKey_Y, ImGuiKey_F5, ImGuiKey_F6, ImGuiKey_F5, ImGuiKey_S };
    int index = (frame - 3) / 2;
    if (frame < 3 || index >= int(std::size(keys)))
        return;
    bool pressed = frame % 2;
    if (index < 3 || index == 6)
        io.AddKeyEvent(ImGuiMod_Ctrl, pressed);
    io.AddKeyEvent(keys[index], pressed);
}

/// Optional smoke diagnostics, captured before presentation in top-left order.
void capture(glm::ivec2 size, int frame)
{
    auto directory = std::getenv("ENGINE_CAPTURE_DIR");
    if (!directory || (frame != 2 && frame != 4 && frame != 10))
        return;
    std::vector<unsigned char> pixels(size.x * size.y * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, size.x, size.y, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    std::ofstream file(fs::path(directory) / ("editor-" + std::to_string(frame) + ".ppm"), std::ios::binary);
    file << "P6\n"
         << size.x << ' ' << size.y << "\n255\n";
    for (int y = size.y - 1; y >= 0; --y)
        file.write(reinterpret_cast<char*>(pixels.data() + y * size.x * 3), size.x * 3);
}
}

namespace Studio {
void Editor::checkSmoke(int frame) const
{
    bool hasCube = frame >= 3 && (frame < 5 || frame >= 7);
    bool playing = frame >= 9 && frame < 13;
    bool paused = frame >= 11 && frame < 13;
    auto& draft = m_document.draft();
    if (draft.entities().size() != (hasCube ? 1u : 0u))
        throw std::runtime_error("Unexpected entity count at frame " + std::to_string(frame));
    if (frame >= 19 && !m_selected)
        throw std::runtime_error("Viewport picking failed");
    if (frame >= 31 && glm::distance(m_view.target, draft.at(m_selected).transform.position) > .0001f)
        throw std::runtime_error("Focus missed the translated cube");
    if (frame == 22 || frame == 23)
        return;
    bool edited = (hasCube && frame < 15) || frame == 24 || frame == 27 || frame == 28;
    if (m_document.dirty() != edited || m_simulation.active() != playing || m_simulation.paused() != paused || !m_error.empty())
        throw std::runtime_error("Unexpected editor state at frame " + std::to_string(frame) + " " + m_error);
}
}

/// Desktop editor entry. No content is created unless requested by the user or smoke test.
int main(int argc, char** argv)
try {
    using namespace Studio;
    auto option = argc > 1 ? std::string_view(argv[1]) : std::string_view();
    bool smoke = argc == 3 && option == "--smoke";
    bool hidden = option == "--mcp-headless";
    bool controlled = hidden || option == "--mcp";
    if (argc > 3 || (!controlled && !smoke && (argc > 2 || option.starts_with("--")))) {
        std::cerr << "Usage: editor [--mcp | --mcp-headless] [path.world]\n";
        return 2;
    }
    Registry registry;
    registerProject(registry);
    Desktop desktop(controlled ? "Engine | MCP" : "Engine", smoke || hidden);
    Interface interface(desktop);
    Editor editor(registry);
    if (argc > (controlled ? 2 : 1)) {
        fs::path path = argv[argc - 1];
        if (controlled && path.extension() != ".world")
            throw std::invalid_argument("MCP requires a .world project path");
        editor.start(path, smoke || (controlled && !fs::exists(path)));
    }
    if (controlled)
        editor.enableModelControl();
    if (hidden) {
        editor.serveHidden();
        return 0;
    }
    using Clock = std::chrono::steady_clock;
    auto last = Clock::now();
    for (int frame = 0; !editor.closed() && (!smoke || frame < 33); ++frame) {
        events(editor, desktop);
        // The captured pointer must not activate the toolbar or editor panels.
        constexpr auto mouseFlags = ImGuiConfigFlags_NoMouse | ImGuiConfigFlags_NoMouseCursorChange;
        if (desktop.mouseLook())
            UI::GetIO().ConfigFlags |= mouseFlags;
        else
            UI::GetIO().ConfigFlags &= ~mouseFlags;
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        if (smoke)
            automate(frame, editor.viewportCenter());
        UI::NewFrame();
        ImGuizmo::BeginFrame();
        auto now = Clock::now();
        double seconds = std::chrono::duration<double>(now - last).count();
        editor.draw(seconds, desktop);
        last = now;
        UI::Render();
        auto size = desktop.size();
        glViewport(0, 0, size.x, size.y);
        glClearColor(.1f, .1f, .12f, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(UI::GetDrawData());
        if (smoke) {
            capture(size, frame);
            editor.checkSmoke(frame);
            if (glGetError() != GL_NO_ERROR)
                throw std::runtime_error("OpenGL error in editor frame");
        }
        desktop.swap();
        if (SDL_GetWindowFlags(desktop.window()) & SDL_WINDOW_MINIMIZED)
            SDL_Delay(50);
    }
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
