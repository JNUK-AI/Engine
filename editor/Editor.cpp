#include "Editor.h"
#include <chrono>
#include <imgui_internal.h>
#include <iostream>
#include <misc/cpp/imgui_stdlib.h>
#include <orion/Project.h>
#include <utility>

namespace Studio {
namespace UI = ImGui;
namespace {
constexpr ImVec4 accent { .33f, .87f, .74f, 1 }; ///< Highlight colour for the editor toolbar.
}

Editor::Editor(const Orion::Registry& registry, int samples)
    : m_registry(registry)
{
    m_renderer.setSamples(samples);
}

void Editor::start(const fs::path& path, bool createFile)
{
    if (createFile) {
        if (fs::exists(path))
            throw std::runtime_error("Creating a project requires a new output path");
        m_file = path;
    } else
        open(path);
}

void Editor::enableModelControl()
{
    Orion::ControlTarget target { m_registry, m_document, m_simulation, m_selected, m_view, m_file,
        [this](const Orion::Frame& frame) { return capturePng(m_renderer, frame); } };
    m_channel = std::make_unique<ModelChannel>(std::move(target));
}

void Editor::serveHidden()
{
    /// @brief Measure hidden preview time.
    /// @details Monotonic timestamps prevent wall-clock changes from affecting simulation advances.
    using Clock            = std::chrono::steady_clock;
    Clock::time_point last = Clock::now();
    for (;;) {
        bool running = m_simulation.active() && !m_simulation.paused();
        if (!m_channel->pump(false, running ? 12 : -1))
            break;
        Clock::time_point now = Clock::now();
        if (running && m_simulation.active() && !m_simulation.paused()) {
            try {
                m_simulation.advance(std::chrono::duration<double>(now - last).count(), { });
            } catch (const std::exception& error) {
                m_simulation.stop();
                std::cerr << "Preview stopped: " << error.what() << '\n';
            }
        }
        last = now;
    }
}

void Editor::open(const fs::path& path)
{
    Orion::World candidate = loadProject(path, m_registry);
    m_document             = Orion::Document(std::move(candidate));
    m_selected             = 0;
    m_view                 = { };
    m_file                 = path;
    m_status               = "Opened " + path.filename().string();
}

void Editor::saveAs(const fs::path& path)
{
    saveProject(path, world());
    m_file = path;
    m_document.markSaved();
    m_status = "Saved " + path.filename().string();
}

void Editor::save()
{
    if (m_file.empty()) {
        request(Action::SaveAs);
        return;
    }
    try {
        saveAs(m_file);
    } catch (const std::exception& error) {
        m_error = error.what();
    }
}

void Editor::import(const fs::path& path)
{
    Orion::Surface surface         = Orion::importObj(path);
    m_selected                     = world().create(path.stem().string());
    world().at(m_selected).surface = std::move(surface);
    m_document.commit();
    focus();
    m_status = "Linked " + path.filename().string();
}

void Editor::requestClose()
{
    request(Action::Close);
}

void Editor::drop(const fs::path& path)
{
    if (m_simulation.active() || (m_action != Action::None))
        return;
    if ((path.extension() == ".obj") || (path.extension() == ".OBJ")) {
        try {
            import(path);
        } catch (const std::exception& error) {
            m_error = error.what();
        }
    } else {
        m_drop = path;
        request(Action::Open);
    }
}

// Resolve destructive actions only after the user discards pending edits.
void Editor::request(Action action)
{
    if (action == Action::Close)
        m_simulation.stop();
    if (m_document.dirty() && ((action == Action::Close) || (action == Action::Open) || (action == Action::New))) {
        m_confirmDiscard = true;
        m_action         = action;
    } else
        execute(action);
}

void Editor::execute(Action action)
{
    m_action         = Action::None;
    m_confirmReplace = false;
    m_confirmDiscard = false;
    if (action == Action::Close)
        m_closed = true;
    else if (action == Action::New) {
        m_document = Orion::Document();
        m_view     = { };
        m_selected = 0;
        m_file.clear();
        m_status = "New project";
    } else if ((action == Action::Open) && !m_drop.empty()) {
        std::filesystem::path file = std::exchange(m_drop, { });
        try {
            open(file);
        } catch (const std::exception& error) {
            m_error = error.what();
        }
    } else {
        m_action = action;
        m_path   = action == Action::SaveAs ? (m_file.empty() ? "Untitled.world" : m_file.string()) : "";
    }
}

void Editor::submitPath(bool saving, bool importing)
{
    try {
        fs::path path = m_path;
        if (saving && !path.has_extension())
            path += ".world";
        if (saving && fs::exists(path) && path != m_file && !m_confirmReplace)
            m_confirmReplace = true;
        else {
            if (saving)
                saveAs(path);
            else if (importing)
                import(path);
            else
                open(path);
            m_action = Action::None;
        }
    } catch (const std::exception& error) {
        m_error = error.what();
    }
}

bool Editor::pathPrompt()
{
    bool saving       = m_action == Action::SaveAs;
    bool importing    = m_action == Action::Import;
    const char* title = saving ? "Save project" : importing ? "Link OBJ mesh" : "Open project";
    UI::Text("%s   /   %s", title, importing ? ".obj" : ".world");
    UI::TextDisabled("Working directory   %s", fs::current_path().c_str());
    UI::SetNextItemWidth(-1);
    if (UI::IsWindowAppearing())
        UI::SetKeyboardFocusHere();
    bool enter = UI::InputText("##path", &m_path, ImGuiInputTextFlags_EnterReturnsTrue);
    if (UI::IsItemEdited())
        m_confirmReplace = false;
    if (m_confirmReplace)
        UI::TextUnformatted("That file already exists.");
    if ((UI::Button(m_confirmReplace ? "Replace file" : title) || enter) && !m_path.empty()) {
        submitPath(saving, importing);
    }
    UI::SameLine();
    return UI::Button("Cancel");
}

bool Editor::hasDialog() const
{
    return (m_action != Action::None) || !m_error.empty();
}

void Editor::dialogs()
{
    if (!hasDialog())
        return;
    UI::OpenPopup("Project");
    UI::SetNextWindowSize({ 540, 0 });
    if (!UI::BeginPopupModal("Project", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    bool cancel = UI::IsKeyPressed(ImGuiKey_Escape);
    if (!m_error.empty()) {
        UI::TextWrapped("%s", m_error.c_str());
        if (UI::Button("Back") || cancel)
            m_error.clear();
    } else if (m_confirmDiscard) {
        UI::TextUnformatted("Discard unsaved changes?");
        if (UI::Button("Discard changes"))
            execute(m_action);
        UI::SameLine();
        cancel = cancel || UI::Button("Cancel");
    } else {
        cancel = cancel || pathPrompt();
    }
    if (cancel) {
        m_error.clear();
        m_drop.clear();
        execute(Action::None);
    }
    if (!hasDialog())
        UI::CloseCurrentPopup();
    UI::EndPopup();
}

void Editor::play()
{
    if (m_simulation.active()) {
        m_simulation.stop();
        m_status = "Preview stopped";
    } else {
        m_document.commit();
        try {
            m_simulation.play(world(), m_registry);
            m_status = "Previewing a runtime copy";
        } catch (const std::exception& error) {
            m_error = error.what();
        }
    }
}

void Editor::history(bool redo)
{
    if (redo ? m_document.redo() : m_document.undo()) {
        select(m_selected);
        m_status = redo ? "Redo" : "Undo";
    }
}

namespace {
/// @brief Check the initial key press.
/// @details Suppresses autorepeat for editor commands.
/// @param key ImGui key to query.
/// @return True on the first pressed frame.
bool pressed(ImGuiKey key)
{
    return UI::IsKeyPressed(key, false);
}
}

void Editor::controlShortcuts()
{
    if (pressed(ImGuiKey_N))
        request(Action::New);
    if (pressed(ImGuiKey_O))
        request(Action::Open);
    if (pressed(ImGuiKey_S)) {
        if (UI::GetIO().KeyShift)
            request(Action::SaveAs);
        else
            save();
    }
    if (pressed(ImGuiKey_Z))
        history(UI::GetIO().KeyShift);
    if (pressed(ImGuiKey_Y))
        history(true);
    if (pressed(ImGuiKey_D))
        duplicate();
    if (pressed(ImGuiKey_1))
        create("Cube");
    if (pressed(ImGuiKey_I))
        request(Action::Import);
}

void Editor::selectionShortcuts()
{
    if (pressed(ImGuiKey_Delete))
        erase();
    if (pressed(ImGuiKey_F))
        focus();
    if (pressed(ImGuiKey_W))
        m_tool = ImGuizmo::TRANSLATE;
    if (pressed(ImGuiKey_E))
        m_tool = ImGuizmo::ROTATE;
    if (pressed(ImGuiKey_R))
        m_tool = ImGuizmo::SCALE;
    if (pressed(ImGuiKey_Escape))
        select(0);
}

void Editor::shortcuts()
{
    if (UI::GetIO().WantTextInput || UI::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId))
        return;

    if (pressed(ImGuiKey_F5) || (m_simulation.active() && pressed(ImGuiKey_Escape)))
        play();
    if (m_simulation.active()) {
        if (pressed(ImGuiKey_F6))
            m_simulation.pause(!m_simulation.paused());
        return;
    }
    if (UI::GetIO().KeyCtrl) {
        controlShortcuts();
    } else if (!UI::IsMouseDown(ImGuiMouseButton_Right)) {
        selectionShortcuts();
    } else {
        // Right-button camera drag suppresses selection shortcuts.
    }
}

void Editor::fileMenu(bool active)
{
    if (UI::BeginMenu("File")) {
        if (UI::MenuItem("New", "Ctrl+N", false, !active))
            request(Action::New);
        if (UI::MenuItem("Open...", "Ctrl+O", false, !active))
            request(Action::Open);
        if (UI::MenuItem("Save", "Ctrl+S", false, !active))
            save();
        if (UI::MenuItem("Save as...", "Ctrl+Shift+S", false, !active))
            request(Action::SaveAs);
        if (UI::MenuItem("Link OBJ...", "Ctrl+I", false, !active))
            request(Action::Import);
        UI::Separator();
        if (UI::MenuItem("Quit"))
            requestClose();
        UI::EndMenu();
    }
}

void Editor::editMenu(bool active)
{
    if (UI::BeginMenu("Edit", !active)) {
        if (UI::MenuItem("Undo", "Ctrl+Z"))
            history(false);
        if (UI::MenuItem("Redo", "Ctrl+Y"))
            history(true);
        if (UI::MenuItem("Duplicate", "Ctrl+D", false, static_cast<bool>(m_selected)))
            duplicate();
        if (UI::MenuItem("Delete", "Del", false, static_cast<bool>(m_selected)))
            erase();
        UI::EndMenu();
    }
}

void Editor::viewMenu()
{
    if (UI::BeginMenu("View")) {
        if (UI::MenuItem("Focus selection", "F"))
            focus();
        if (UI::MenuItem("Reset camera"))
            m_view = { };
        if (UI::MenuItem("Reset layout"))
            m_resetLayout = true;
        UI::MenuItem("Grid", nullptr, &m_grid);
        if (UI::BeginMenu("MSAA")) {
            for (int count : { 2, 4, 8 }) {
                std::string label = std::to_string(count) + "×";
                if (UI::MenuItem(
                        label.c_str(), nullptr, m_renderer.samples() == count, count <= m_renderer.maxSamples()))
                    m_renderer.setSamples(count);
            }
            UI::EndMenu();
        }
        UI::EndMenu();
    }
}

void Editor::playControls(bool active)
{
    UI::SetCursorPosX(UI::GetWindowWidth() * .43f);
    UI::PushStyleColor(ImGuiCol_Text, active ? ImVec4(1, .56f, .49f, 1) : accent);
    if (UI::MenuItem(active ? "Stop   F5" : "Play   F5"))
        play();
    UI::PopStyleColor();
    if (UI::MenuItem(m_simulation.paused() ? "Resume" : "Pause", nullptr, false, active))
        m_simulation.pause(!m_simulation.paused());
    if (UI::MenuItem("Step", nullptr, false, m_simulation.paused()))
        m_singleStep = true;
}

void Editor::statusBar()
{
    if (UI::BeginViewportSideBar("##status", UI::GetMainViewport(), ImGuiDir_Down, UI::GetFrameHeight(),
            static_cast<ImGuiWindowFlags>(static_cast<unsigned>(ImGuiWindowFlags_NoScrollbar)
                | static_cast<unsigned>(ImGuiWindowFlags_NoSavedSettings)
                | static_cast<unsigned>(ImGuiWindowFlags_MenuBar)))) {
        if (UI::BeginMenuBar()) {
            if (m_channel)
                UI::TextColored(accent, "%s   |   ", m_channel->status().c_str());
            UI::TextColored(accent, "%s", m_status.c_str());
            UI::SetCursorPosX(std::max(UI::GetCursorPosX(), UI::GetWindowWidth() - 340));
            UI::TextDisabled("%zu %s     %u triangles     %.0f fps", world().entities().size(),
                world().entities().size() == 1 ? "entity" : "entities", m_triangles, UI::GetIO().Framerate);
            UI::EndMenuBar();
        }
    }
    UI::End();
}

void Editor::menu()
{
    bool active = m_simulation.active();
    if (UI::BeginMainMenuBar()) {
        UI::TextColored(accent, "  ORION  ");
        fileMenu(active);
        editMenu(active);
        viewMenu();
        playControls(active);
        std::string title = m_file.empty() ? std::string("Untitled") : m_file.filename().string();
        if (m_document.dirty())
            title += "  *";
        UI::SetCursorPosX(std::max(UI::GetCursorPosX(), UI::GetWindowWidth() - UI::CalcTextSize(title.c_str()).x - 20));
        UI::TextDisabled("%s", title.c_str());
        UI::EndMainMenuBar();
    }
    statusBar();
}

// Build the default dock tree once. Subsequent frames respect manual rearrangement.
void Editor::layout()
{
    ImGuiID id = UI::GetID("Workspace");
    if (m_resetLayout) {
        UI::DockBuilderRemoveNode(id);
        UI::DockBuilderAddNode(id, ImGuiDockNodeFlags_DockSpace);
        UI::DockBuilderSetNodeSize(id, UI::GetMainViewport()->WorkSize);
        ImGuiID center = id;
        ImGuiID right  = UI::DockBuilderSplitNode(center, ImGuiDir_Right, .225f, nullptr, &center);
        ImGuiID left   = UI::DockBuilderSplitNode(center, ImGuiDir_Left, .225f, nullptr, &center);
        ImGuiID lower  = UI::DockBuilderSplitNode(left, ImGuiDir_Down, .48f, nullptr, &left);
        UI::DockBuilderDockWindow("Hierarchy", left);
        UI::DockBuilderDockWindow("Create", lower);
        UI::DockBuilderDockWindow("Inspector", right);
        UI::DockBuilderDockWindow("Viewport", center);
        UI::DockBuilderFinish(id);
        m_resetLayout = false;
    }
    UI::DockSpaceOverViewport(id);
}

void Editor::pumpChannel()
{
    if (m_channel) {
        bool busy = UI::IsAnyItemActive() || ImGuizmo::IsUsing() || (m_action != Action::None) || !m_error.empty()
            || UI::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId);
        if (!m_channel->pump(busy, 0)) {
            m_channel.reset();
            m_status = "MCP disconnected";
            requestClose();
        }
    }
}

void Editor::draw(double seconds, Orion::Desktop& desktop)
{
    pumpChannel();
    shortcuts();
    menu();
    layout();
    glm::vec3 movement       = desktop.movement();
    Orion::Controls controls = desktop.controls(seconds, m_registry, m_simulation);
    if (m_simulation.active()) {
        try {
            if (std::exchange(m_singleStep, false))
                m_simulation.step(movement, controls);
            else
                m_simulation.advance(seconds, movement, controls);
            if (!m_simulation.world().sounds.empty())
                desktop.updateAmbience(m_simulation);
        } catch (const std::exception& error) {
            m_simulation.stop();
            m_error = error.what();
        }
    }
    UI::BeginDisabled(m_simulation.active());
    hierarchy();
    palette();
    inspector();
    UI::EndDisabled();
    viewport(seconds, movement);
    if (!UI::IsAnyItemActive() && !ImGuizmo::IsUsing())
        m_document.commit();
    dialogs();
}

bool Editor::closed() const
{
    return m_closed;
}

ImVec2 Editor::viewportCenter() const
{
    return m_center;
}

Orion::World& Editor::world()
{
    return m_document.draft();
}
}
