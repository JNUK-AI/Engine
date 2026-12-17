#pragma once
#include <engine/Document.h>
#include <engine/Frame.h>
#include <engine/Simulation.h>
#include <string_view>

namespace Engine {
/// Borrowed live editor state. All references must outlive ModelControl.
struct ControlTarget {
    const Registry& registry; ///< Available geometry and behaviour definitions.
    Document& document; ///< Shares undo and redo with the human editor.
    Simulation& simulation; ///< Shares the same disposable Play session.
    Id& selected; ///< Selection in the authored world, zero for none.
    View& view; ///< Editor navigation camera, independent of runtime lenses.
    const std::filesystem::path& file; ///< Only the initially bound project can be saved.
    std::function<std::string(const Frame&)> capture; ///< Render an isolated frame to a base64 PNG.
};

/// One MCP client session. Invoke on the host thread between editor gestures.
class ModelControl {
public:
    /// Input limit in bytes, excluding the stdio delimiter.
    static constexpr size_t maxRequest = 256 * 1024;
    /// Pin the initial file path. An empty launch path disables model saves.
    explicit ModelControl(ControlTarget);
    ~ModelControl();
    /// Process one JSON-RPC message. Notifications return an empty string.
    std::string request(std::string_view line, bool busy = false);
    /// Last tool outcome for the editor status bar, without model-supplied content.
    const std::string& status() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};
}
