#include "ModelChannel.h"
#include <algorithm>
#include <array>
#include <cerrno>
#include <csignal>
#include <poll.h>
#include <stdexcept>
#include <unistd.h>

namespace Studio {
namespace {
    /// @brief Poll a transport descriptor.
    /// @details Hangups can still leave readable bytes. Interruptions are retryable and other poll failures
    /// throw std::runtime_error.
    /// @param fd File descriptor to check.
    /// @param events Requested poll event mask.
    /// @param waitMs Timeout in milliseconds, negative for an unlimited wait.
    /// @return True when poll reports an event, including hangup.
    bool ready(int fd, short events, int waitMs)
    {
        pollfd descriptor { fd, events, 0 };
        int count = poll(&descriptor, 1, waitMs);
        if (count < 0 && errno != EINTR)
            throw std::runtime_error("MCP stdio poll failed");
        return count > 0;
    }
}

ModelChannel::ModelChannel(Engine::ControlTarget target)
    : m_server(std::move(target))
{
    // A disconnected client must not terminate a visible editor with unsaved work.
    std::signal(SIGPIPE, SIG_IGN);
}

bool ModelChannel::flush(int waitMs)
{
    while (m_written < m_output.size()) {
        if (!ready(STDOUT_FILENO, POLLOUT, waitMs))
            return true;
        size_t bytes = std::min<size_t>(4096, m_output.size() - m_written);
        ssize_t sent = write(STDOUT_FILENO, m_output.data() + m_written, bytes);
        if (sent < 0 && (errno == EAGAIN || errno == EINTR))
            return true;
        if (sent <= 0)
            return false;
        m_written += static_cast<size_t>(sent);
    }
    m_output.clear();
    m_written = 0;
    return true;
}

bool ModelChannel::pump(bool busy, int waitMs)
{
    if (!m_output.empty())
        return flush(waitMs);
    size_t end = m_input.find('\n');
    if (end == std::string::npos) {
        if (!ready(STDIN_FILENO, POLLIN, waitMs))
            return true;
        std::array<char, 16384> buffer;
        ssize_t count = read(STDIN_FILENO, buffer.data(), buffer.size());
        if (count < 0 && (errno == EINTR || errno == EAGAIN))
            return true;
        if (count <= 0)
            return false;
        m_input.append(buffer.data(), static_cast<size_t>(count));
        end = m_input.find('\n');
        if (end == std::string::npos) {
            if (m_input.size() > Engine::ModelControl::maxRequest) {
                m_input.clear();
                m_discarding = true;
            }
            return true;
        }
    }
    // Discard the rest of an oversized record, then resume at the next delimiter.
    if (m_discarding)
        m_output = R"({"jsonrpc":"2.0","id":null,"error":{"code":-32600,"message":"Request too large"}})";
    else
        m_output = m_server.request(std::string_view(m_input).substr(0, end), busy);
    m_input.erase(0, end + 1);
    m_discarding = false;
    if (!m_output.empty())
        m_output += '\n';
    return flush(0);
}

const std::string& ModelChannel::status() const { return m_server.status(); }
}
