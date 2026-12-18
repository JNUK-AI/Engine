#pragma once
#include <SDL.h>
#include <engine/Simulation.h>

namespace Engine {
/// Single-window host. Owns SDL video and the current core-profile GL context.
class Desktop {
public:
    /// Use a hidden drawable for automated integration tests.
    explicit Desktop(const char* title, bool hidden = false);
    ~Desktop();
    Desktop(const Desktop&) = delete;
    Desktop& operator=(const Desktop&) = delete;
    /// Borrow the window for event and UI integration.
    SDL_Window* window() const { return m_window; }
    /// Borrow the current context for the host thread.
    SDL_GLContext context() const { return m_context; }
    /// Actual drawable resolution, including display scaling.
    glm::ivec2 size() const;
    /// Normalized WASD and Q/E movement in world coordinates.
    glm::vec3 movement() const;
    /// Forward window focus and mouse motion events before sampling controls.
    void handleEvent(const SDL_Event&);
    /// Whether mouse motion currently belongs to the running camera.
    bool mouseLook() const { return m_mouseLook; }
    /// Update capture for focused Play and consume motion once per frame.
    /// If native capture is unavailable, use the relative deltas delivered by the window.
    Controls controls(double seconds, const Registry&, const Simulation&);
    /// Present one completed frame.
    void swap() const;

private:
    void setMouseLook(bool);
    bool m_focused { false };
    bool m_mouseLook { false };
    glm::vec2 m_motion { 0 };
    SDL_Window* m_window { nullptr };
    SDL_GLContext m_context { nullptr };
};
}
