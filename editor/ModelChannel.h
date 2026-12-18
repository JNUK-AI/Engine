#pragma once
#include <engine/Control.h>
#include <engine/Renderer.h>

namespace Studio {
/// @brief Capture a scene as a base64 PNG.
/// @details Renders a 640 by 360 frame without editor panels. Readback or compression failures throw
/// std::runtime_error.
/// @param renderer Active renderer whose target will be redrawn.
/// @param frame Scene and camera to capture.
/// @return Encoded PNG bytes without a data URL prefix.
std::string capturePng(Engine::Renderer& renderer, const Engine::Frame& frame);

/// @brief Transport one model session over standard I/O.
/// @details Buffers partial lines and replies so the visible editor can poll between frames.
class ModelChannel {
public:
    /// @brief Attach the protocol session to the editor.
    /// @details Ignores broken-pipe signals so a disconnected client cannot terminate the host.
    /// @param target Live bindings that must outlast the channel.
    explicit ModelChannel(Engine::ControlTarget target);

    /// @brief Service at most one request.
    /// @details Drains queued output first and skips oversized input through its next delimiter.
    /// @param busy Whether local input currently prevents tool execution.
    /// @param waitMs Poll timeout in milliseconds, zero to poll or negative to wait indefinitely.
    /// @return False on end of input or a closed transport.
    bool pump(bool busy, int waitMs);

    /// @brief Expose the latest session status.
    /// @details The editor displays this trusted message alongside local feedback.
    /// @return Borrowed protocol status string.
    const std::string& status() const { return m_server.status(); }

private:
    /// @brief Write queued reply bytes.
    /// @details Preserves the unwritten suffix when the pipe cannot accept more data.
    /// @param waitMs Poll timeout in milliseconds per write attempt.
    /// @return True when complete or retryable, false on write failure.
    bool flush(int waitMs);
    Engine::ModelControl m_server; ///< Client protocol session.
    std::string m_input; ///< Partial input and queued records.
    std::string m_output; ///< Serialized reply awaiting transmission.
    size_t m_written { 0 }; ///< Bytes already written from the reply.
    bool m_discarding { false }; ///< Skipping an oversized line until its delimiter.
};
}
