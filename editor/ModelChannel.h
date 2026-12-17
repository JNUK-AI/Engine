#pragma once
#include <engine/Control.h>
#include <engine/Renderer.h>

namespace Studio {
/// Render a clean 16:9 image of engine content, excluding desktop and editor panels.
std::string capturePng(Engine::Renderer&, const Engine::Frame&);

/// Single-client stdio transport. Reads and writes in small chunks to avoid blocking UI.
class ModelChannel {
public:
    /// Bind the initial editor state before accepting the first message.
    explicit ModelChannel(Engine::ControlTarget);
    /// Service at most one message. Return false on EOF after flushing queued replies.
    bool pump(bool busy, int waitMs);
    /// Fixed status message to show alongside local UI feedback.
    const std::string& status() const { return m_server.status(); }

private:
    bool flush(int waitMs);
    Engine::ModelControl m_server;
    std::string m_input;
    std::string m_output;
    size_t m_written { 0 };
    bool m_discarding { false };
};
}
