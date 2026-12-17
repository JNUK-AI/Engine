#pragma once
#include "ModelChannel.h"
#include <engine/Desktop.h>
#include <engine/Document.h>
#include <engine/Renderer.h>
#include <imgui.h>

#include <ImGuizmo.h>

namespace Studio {
using namespace Engine;
namespace fs = std::filesystem;

/// Owns edit-mode state. No UI types appear in the core or the standalone player.
class Editor {
public:
    /// The populated registry and current GL context must outlive the editor.
    explicit Editor(const Registry&);
    /// Enable standard-I/O tool control, bound to the initial project only.
    void enableModelControl();
    /// Drive preview and tool requests with no visible window or continuous redraw.
    void serveHidden();
    /// Render a complete interactive frame on the current context.
    void draw(double seconds, glm::vec3 movement);
    /// Queue native drop and close events through the same guarded paths as menu actions.
    void drop(const fs::path&);
    /// Prompt for pending authoring changes before exit.
    void requestClose();
    /// True once the host can safely tear down the UI.
    bool closed() const { return m_closed; }
    /// Open an initial project or set the destination for the automation fixture.
    void start(const fs::path&, bool create);
    /// Screen-space centre of the last viewport for input replay.
    ImVec2 viewportCenter() const { return m_center; }
    /// Check the results of automated keyboard and pointer interactions.
    void checkSmoke(int frame) const;

private:
    enum class Action { None,
        New,
        Open,
        SaveAs,
        Import,
        Close };
    void request(Action);
    void execute(Action);
    void open(const fs::path&);
    void save();
    void saveAs(const fs::path&);
    void import(const fs::path&);
    void dialogs();
    void shortcuts();
    void menu();
    void layout();
    void hierarchy();
    void row(Id, const std::multimap<Id, Id>&);
    void inspector();
    void componentMenu(Entity&);
    void material(Surface&);
    void scripts(Entity&);
    void viewport(double seconds, glm::vec3 movement);
    void navigate(double seconds, glm::vec3 movement);
    void manipulate(ImVec2 origin, ImVec2 size);
    void markers(const Frame&, ImVec2 origin, ImVec2 size);
    void palette();
    void play();
    void focus();
    void create(const std::string& kind);
    void duplicate();
    void erase();
    void select(Id);
    void history(bool redo);
    World& world() { return m_document.draft(); }
    const Registry& m_registry;
    Renderer m_renderer;
    Document m_document;
    Simulation m_simulation;
    Id m_selected { 0 };
    View m_view;
    ImVec2 m_center;
    ImGuizmo::OPERATION m_tool { ImGuizmo::TRANSLATE };
    bool m_grid { true };
    bool m_local { false };
    bool m_snap { false };
    bool m_resetLayout { true };
    bool m_singleStep { false };
    bool m_closed { false };
    bool m_confirmDiscard { false };
    bool m_confirmReplace { false };
    Action m_action { Action::None };
    fs::path m_file;
    fs::path m_drop;
    std::string m_path;
    std::string m_status { "Ready" };
    std::string m_error;
    unsigned m_triangles { 0 };
    std::unique_ptr<ModelChannel> m_channel;
};
}
