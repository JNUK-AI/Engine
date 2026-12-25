#include "Editor.h"
#include <SDL_opengl.h>
#include <algorithm>
#include <backends/imgui_impl_opengl3.h>
#include <backends/imgui_impl_sdl2.h>
#include <chrono>
#include <fstream>
#include <iostream>

namespace {
namespace UI = ImGui;

/// @brief Configure the editor appearance.
/// @details Loads system typography when available and retains ImGui’s built-in font as a fallback.
void theme()
{
    ImGuiIO& io                          = UI::GetIO();
    io.ConfigFlags                       = static_cast<ImGuiConfigFlags>(static_cast<unsigned>(io.ConfigFlags)
        | static_cast<unsigned>(ImGuiConfigFlags_DockingEnable)
        | static_cast<unsigned>(ImGuiConfigFlags_NavEnableKeyboard));
    io.ConfigWindowsMoveFromTitleBarOnly = true;
    io.IniFilename                       = nullptr;
    const char* font                     = "/usr/share/fonts/adwaita-sans-fonts/AdwaitaSans-Regular.ttf";
    if (Studio::fs::exists(font))
        io.Fonts->AddFontFromFileTTF(font, 17.f);
    ImGuiStyle& style                  = UI::GetStyle();
    style.FrameRounding                = 4;
    style.PopupRounding                = 6;
    style.GrabRounding                 = 3;
    style.TabRounding                  = 4;
    style.FramePadding                 = { 9, 6 };
    style.WindowPadding                = { 13, 12 };
    style.ItemSpacing                  = { 8, 7 };
    style.WindowMinSize                = { 165, 110 };
    style.ScrollbarSize                = 12;
    ImVec4* colors                     = style.Colors;
    colors[ImGuiCol_Text]              = { .88f, .90f, .93f, 1 };
    colors[ImGuiCol_TextDisabled]      = { .59f, .64f, .70f, 1 };
    colors[ImGuiCol_WindowBg]          = { .105f, .116f, .137f, 1 };
    colors[ImGuiCol_PopupBg]           = { .125f, .14f, .16f, 1 };
    colors[ImGuiCol_MenuBarBg]         = { .075f, .083f, .10f, 1 };
    colors[ImGuiCol_TitleBg]           = colors[ImGuiCol_MenuBarBg];
    colors[ImGuiCol_TitleBgActive]     = colors[ImGuiCol_MenuBarBg];
    colors[ImGuiCol_Border]            = { .22f, .24f, .28f, 1 };
    colors[ImGuiCol_Separator]         = colors[ImGuiCol_Border];
    colors[ImGuiCol_FrameBg]           = { .16f, .18f, .21f, 1 };
    colors[ImGuiCol_Button]            = { .19f, .21f, .25f, 1 };
    colors[ImGuiCol_Tab]               = colors[ImGuiCol_MenuBarBg];
    colors[ImGuiCol_TabDimmed]         = colors[ImGuiCol_MenuBarBg];
    colors[ImGuiCol_TabSelected]       = colors[ImGuiCol_FrameBg];
    colors[ImGuiCol_TabDimmedSelected] = colors[ImGuiCol_FrameBg];
    colors[ImGuiCol_Header]            = { .12f, .31f, .305f, 1 };
    for (ImGuiCol_ slot :
        { ImGuiCol_ButtonHovered, ImGuiCol_HeaderHovered, ImGuiCol_TabHovered, ImGuiCol_FrameBgHovered })
        colors[slot] = { .19f, .36f, .39f, 1 };
    for (ImGuiCol_ slot :
        { ImGuiCol_ButtonActive, ImGuiCol_HeaderActive, ImGuiCol_FrameBgActive, ImGuiCol_SliderGrabActive })
        colors[slot] = { .13f, .50f, .46f, 1 };
    for (ImGuiCol_ slot :
        { ImGuiCol_CheckMark, ImGuiCol_TabSelectedOverline, ImGuiCol_SliderGrab, ImGuiCol_TabDimmedSelectedOverline })
        colors[slot] = { .33f, .87f, .74f, 1 };
}

/// @brief Manage the desktop UI backends.
/// @details The UI must shut down while the host window and graphics context remain alive.
struct Interface {
    /// @brief Initialise the ImGui session.
    /// @details Binds the SDL and OpenGL backends to the desktop host.
    /// @param desktop Host whose window and current context outlive the session.
    explicit Interface(const Orion::Desktop& desktop)
    {
        IMGUI_CHECKVERSION();
        UI::CreateContext();
        theme();
        ImGui_ImplSDL2_InitForOpenGL(desktop.window(), desktop.context());
        SDL_StartTextInput();
        ImGui_ImplOpenGL3_Init("#version 330 core");
    }

    /// @brief Release UI resources.
    /// @details Shuts down both platform backends before destroying the ImGui context.
    ~Interface()
    {
        ImGui_ImplOpenGL3_Shutdown();
        SDL_StopTextInput();
        ImGui_ImplSDL2_Shutdown();
        UI::DestroyContext();
    }

    /// @brief Disable copy construction.
    /// @details The UI context and SDL input session have one owner.
    /// @param other Source object.
    Interface(const Interface& other) = delete;
    /// @brief Disable copy assignment.
    /// @details The UI context and SDL input session have one owner.
    /// @param other Source object.
    /// @return No result because assignment is deleted.
    Interface& operator=(const Interface& other) = delete;
    /// @brief Disable move construction.
    /// @details The UI context and SDL input session have one owner.
    /// @param other Source object.
    Interface(Interface&& other) = delete;
    /// @brief Disable move assignment.
    /// @details The UI context and SDL input session have one owner.
    /// @param other Source object.
    /// @return No result because assignment is deleted.
    Interface& operator=(Interface&& other) = delete;
};

/// @brief Drain pending SDL events.
/// @details Forwards input to the UI and camera while routing drops and shutdown through editor guards.
/// @param editor Editor receiving file and lifecycle commands.
/// @param desktop Desktop receiving focus and motion events.
void events(Studio::Editor& editor, Orion::Desktop& desktop)
{
    SDL_Event event;
    while (static_cast<bool>(SDL_PollEvent(&event))) {
        desktop.handleEvent(event);
        ImGui_ImplSDL2_ProcessEvent(&event);
        if ((event.type == SDL_QUIT)
            || ((event.type == SDL_WINDOWEVENT) && (event.window.event == SDL_WINDOWEVENT_CLOSE)))
            editor.requestClose();
        if (event.type == SDL_DROPFILE) {
            Studio::fs::path path(event.drop.file);
            SDL_free(event.drop.file);
            editor.drop(path);
        }
    }
}

/// @brief Replay the selection and drag gesture.
/// @details Use distinct mouse transitions around the viewport centre.
/// @param frame Zero-based automation frame.
/// @param center Previous viewport centre in screen coordinates.
void dragCube(int frame, ImVec2 center)
{
    ImGuiIO& io = UI::GetIO();
    // Select the visible mesh, release, then drag the centre translation handle.
    float offset = std::clamp(frame - 21, 0, 2) * 24.f;
    io.AddMousePosEvent(center.x + offset, center.y - offset);
    if ((frame == 18) || (frame == 21))
        io.AddMouseButtonEvent(0, true);
    if ((frame == 19) || (frame == 24))
        io.AddMouseButtonEvent(0, false);
}

/// @brief Replay smoke-test input.
/// @details Feeds the normal shortcut and pointer paths with distinct press and release frames.
/// @param frame Zero-based automation frame.
/// @param center Last viewport centre in screen coordinates.
void automate(int frame, ImVec2 center)
{
    ImGuiIO& io = UI::GetIO();
    if ((frame >= 17) && (frame <= 24)) {
        dragCube(frame, center);
        return;
    }
    if (frame >= 31) {
        io.AddKeyEvent(ImGuiKey_F, frame == 31);
        return;
    }
    if (frame >= 25) {
        constexpr ImGuiKey finalKeys[] = { ImGuiKey_Z, ImGuiKey_Y, ImGuiKey_S };
        io.AddKeyEvent(ImGuiMod_Ctrl, static_cast<bool>(frame % 2));
        io.AddKeyEvent(finalKeys[(frame - 25) / 2], static_cast<bool>(frame % 2));
        return;
    }
    constexpr ImGuiKey keys[]
        = { ImGuiKey_1, ImGuiKey_Z, ImGuiKey_Y, ImGuiKey_F5, ImGuiKey_F6, ImGuiKey_F5, ImGuiKey_S };
    int index = (frame - 3) / 2;
    if ((frame < 3) || (index >= int(std::size(keys))))
        return;
    bool pressed = static_cast<bool>(frame % 2);
    if ((index < 3) || (index == 6))
        io.AddKeyEvent(ImGuiMod_Ctrl, pressed);
    io.AddKeyEvent(keys[index], pressed);
}

/// @brief Write optional smoke-test screenshots.
/// @details Reads selected frames before presentation and writes top-down portable pixmap (`PPM`) files under
/// ORION_CAPTURE_DIR.
/// @param size Drawable dimensions in pixels.
/// @param frame Replay frame used for selection and naming.
void capture(glm::ivec2 size, int frame)
{
    char* directory = std::getenv("ORION_CAPTURE_DIR");
    if (!static_cast<bool>(directory) || ((frame != 2) && (frame != 4) && (frame != 10)))
        return;
    const size_t rowBytes = static_cast<size_t>(size.x) * 3;
    std::vector<char> pixels(rowBytes * static_cast<unsigned long>(size.y));
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, size.x, size.y, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    std::ofstream file(Studio::fs::path(directory) / ("editor-" + std::to_string(frame) + ".ppm"), std::ios::binary);
    file << "P6\n" << size.x << ' ' << size.y << "\n255\n";
    for (int y = size.y - 1; y >= 0; --y)
        file.write(pixels.data() + static_cast<unsigned long>(y) * rowBytes, static_cast<std::streamsize>(rowBytes));
}
}

namespace Studio {
void Editor::checkSmokeSelection(int frame, bool hasCube) const
{
    const Orion::World& draft = m_document.draft();
    if (draft.entities().size() != (hasCube ? 1u : 0u))
        throw std::runtime_error("Unexpected entity count at frame " + std::to_string(frame));
    if ((frame >= 19) && !static_cast<bool>(m_selected))
        throw std::runtime_error("Viewport picking failed");
    if ((frame >= 31) && (glm::distance(m_view.target, draft.at(m_selected).transform.position) > .0001f))
        throw std::runtime_error("Focus missed the translated cube");
}

void Editor::checkSmokeState(int frame, bool hasCube) const
{
    bool playing = (frame >= 9) && (frame < 13);
    bool paused  = (frame >= 11) && (frame < 13);

    bool edited = (hasCube && (frame < 15)) || (frame == 24) || (frame == 27) || (frame == 28);
    if ((m_document.dirty() != edited) || (m_simulation.active() != playing) || (m_simulation.paused() != paused)
        || !m_error.empty())
        throw std::runtime_error("Unexpected editor state at frame " + std::to_string(frame) + " " + m_error);
}

void Editor::checkSmoke(int frame) const
{
    bool hasCube = (frame >= 3) && ((frame < 5) || (frame >= 7));

    checkSmokeSelection(frame, hasCube);
    if ((frame == 22) || (frame == 23))
        return;
    checkSmokeState(frame, hasCube);
}
}

namespace {
/// @brief Interpret command line arguments after removing the MSAA option.
/// @details Borrow the argument array for the duration of editor startup.
struct Launch {
    std::span<char*> arguments; ///< Mode and optional project path.
    std::string_view option = arguments.empty() ? std::string_view() : arguments.front(); ///< Leading token.
    bool smoke              = (arguments.size() == 2) && (option == "--smoke"); ///< Replay the editor fixture.
    bool hidden             = option == "--mcp-headless"; ///< Serve requests without interactive frames.
    bool controlled         = hidden || (option == "--mcp"); ///< Enable the model control channel.

    /// @brief Validate the selected mode and argument count.
    /// @details Project paths for model control are checked when opening the project.
    /// @return Whether this is a supported invocation.
    bool valid() const
    {
        if (controlled || smoke)
            return arguments.size() <= 2;
        return (arguments.size() <= 1) && !option.starts_with("--");
    }

    /// @brief Open the requested project before enabling model control.
    /// @details Reject unsupported MCP extensions and initialise missing MCP projects.
    /// @param editor Fresh editor to configure after argument validation.
    void start(Studio::Editor& editor) const
    {
        if (arguments.size() > (controlled ? 1u : 0u)) {
            Studio::fs::path path = arguments.back();
            if (controlled && path.extension() != ".world")
                throw std::invalid_argument("MCP requires a .world project path");
            editor.start(path, smoke || (controlled && !Studio::fs::exists(path)));
        }
        if (controlled)
            editor.enableModelControl();
    }
};

/// @brief Present interactive frames or run the bounded smoke replay.
/// @details Dispatch input before drawing and check smoke frames before swapping buffers.
/// @param editor Active editor with a live interface.
/// @param desktop Window and graphics context for the session.
/// @param smoke Whether to replay and verify the fixture.
void runFrames(Studio::Editor& editor, Orion::Desktop& desktop, bool smoke)
{
    /// @brief Measure interactive frame intervals.
    /// @details Uses a monotonic clock so wall-clock adjustments cannot change elapsed frame time.
    using Clock            = std::chrono::steady_clock;
    Clock::time_point last = Clock::now();
    for (int frame = 0; !editor.closed() && (!smoke || (frame < 33)); ++frame) {
        events(editor, desktop);
        // The captured pointer must not activate the toolbar or editor panels.
        constexpr unsigned mouseFlags = static_cast<unsigned>(ImGuiConfigFlags_NoMouse)
            | static_cast<unsigned>(ImGuiConfigFlags_NoMouseCursorChange);
        ImGuiConfigFlags currentFlags = UI::GetIO().ConfigFlags;
        if (desktop.mouseLook()) {
            UI::GetIO().ConfigFlags = static_cast<ImGuiConfigFlags>(static_cast<unsigned>(currentFlags) | mouseFlags);
        } else {
            UI::GetIO().ConfigFlags = static_cast<ImGuiConfigFlags>(static_cast<unsigned>(currentFlags) & ~mouseFlags);
        }
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        if (smoke)
            automate(frame, editor.viewportCenter());
        UI::NewFrame();
        ImGuizmo::BeginFrame();
        Clock::time_point now = Clock::now();
        double seconds        = std::chrono::duration<double>(now - last).count();
        editor.draw(seconds, desktop);
        last = now;
        UI::Render();
        glm::ivec2 size = desktop.size();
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
        if (static_cast<bool>(SDL_GetWindowFlags(desktop.window()) & SDL_WINDOW_MINIMIZED))
            SDL_Delay(50);
    }
}
}

/// @brief Run the desktop or hidden editor.
/// @details Starts empty unless a launch path or automation fixture is supplied. Diagnostics go to standard
/// error.
/// @param argc Argument count including the executable.
/// @param argv Command line with optional mode and project path.
/// @return Zero on success, one on failure or two for invalid usage.
int main(int argc, char** argv)
try {
    std::span<char*> arguments(argv + 1, static_cast<unsigned long>(argc - 1));
    std::optional<int> samples = Orion::Desktop::takeSamples(arguments);
    const Launch launch { arguments };
    if (!samples || !launch.valid()) {
        std::cerr << "Usage: editor [--msaa 2|4|8] [--mcp | --mcp-headless] [path.world]\n";
        return 2;
    }
    Orion::Registry registry;
    registerProject(registry);
    Orion::Desktop desktop(launch.controlled ? "Orion | MCP" : "Orion", launch.smoke || launch.hidden);
    Interface interface(desktop);
    Studio::Editor editor(registry, *samples);
    launch.start(editor);
    if (launch.hidden) {
        editor.serveHidden();
        return 0;
    }

    runFrames(editor, desktop, launch.smoke);
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
