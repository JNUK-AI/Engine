#pragma once
#include <orion/Document.h>
#include <orion/Frame.h>
#include <orion/Simulation.h>
#include <string_view>

namespace orion::control {
/// @brief Connect model control to live host state.
/// @details The registry and all referenced editor objects must outlive the ModelControl session.
struct ControlTarget {
    const Registry& registry; ///< Available geometry and behaviour definitions.
    Document& document; ///< Shares undo and redo with the human editor.
    Simulation& simulation; ///< Shares the same disposable Play session.
    Id& selected; ///< Selection in the authored world, zero for none.
    View& view; ///< Editor navigation camera, independent of runtime lenses.
    const std::filesystem::path& file; ///< Only the initially bound project can be saved.
    std::function<std::string(const Frame&)> capture; ///< Render an isolated frame to a base64 PNG.
};

/// @brief Process a single MCP client session.
/// @details Use on the host thread between gestures. Revisions track the shared authored document.
class ModelControl {
public:
    /// Input limit in bytes, excluding the stdio delimiter.
    static constexpr size_t maxRequest = static_cast<unsigned long>(256 * 1024);

    /// @brief Bind a session to an editor.
    /// @details Pins the initial project path for saves. An empty path disables model saves.
    /// @param target Borrowed host state and optional capture callback.
    explicit ModelControl(ControlTarget target);

    /// @brief Release protocol state.
    /// @details The editor retains its document, selection and simulation.
    ~ModelControl();

    /// @brief Disable copy construction.
    /// @details Each connection owns one protocol session.
    /// @param other Source object.
    ModelControl(const ModelControl& other) = delete;
    /// @brief Disable copy assignment.
    /// @details Each connection owns one protocol session.
    /// @param other Source object.
    /// @return No result because assignment is deleted.
    ModelControl& operator=(const ModelControl& other) = delete;
    /// @brief Disable move construction.
    /// @details Each connection owns one protocol session.
    /// @param other Source object.
    ModelControl(ModelControl&& other) = delete;
    /// @brief Disable move assignment.
    /// @details Each connection owns one protocol session.
    /// @param other Source object.
    /// @return No result because assignment is deleted.
    ModelControl& operator=(ModelControl&& other) = delete;

    /// @brief Process one JSON-RPC message.
    /// @details Enforces the request size limit and reports malformed messages as protocol errors.
    /// @param line UTF-8 input without the transport newline.
    /// @param busy Whether the host is handling a gesture and cannot accept tool calls.
    /// @return Serialised response or an empty string for a notification.
    std::string request(std::string_view line, bool busy = false);

    /// @brief Read the latest tool status.
    /// @details Messages exclude untrusted project labels and can change on the next request.
    /// @return Reference to the session’s status text.
    const std::string& status() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl; ///< Protocol state for the connected client.
};
}
