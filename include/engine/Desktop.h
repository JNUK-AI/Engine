#pragma once
#include <SDL.h>
#include <engine/Simulation.h>
#include <optional>
#include <span>

namespace Engine {
/// @brief Own the SDL video session, window and OpenGL context.
/// @details Keep the host alive and its context current until all graphics and UI resources have been
/// released.
class Desktop {
public:
    /// @brief Parse the optional leading MSAA setting shared by the desktop hosts.
    /// @details Consume only a valid --msaa option and its value. No window is required.
    /// @param arguments Command-line arguments after the executable name, advanced on success.
    /// @return Requested samples, the renderer default if omitted, or no value for invalid input.
    static std::optional<int> takeSamples(std::span<char*>& arguments);

    /// @brief Create the desktop drawable.
    /// @details Initializes SDL and a core OpenGL context. Text input starts disabled for gameplay.
    /// Initialization failures throw std::runtime_error.
    /// @param title Window title as a null-terminated string.
    /// @param hidden Create an invisible drawable for automation.
    explicit Desktop(const char* title, bool hidden = false);

    /// @brief Shut down the desktop host.
    /// @details Releases relative mouse mode before deleting the context, window and SDL video session.
    ~Desktop();

    /// @brief Disallow copying the host.
    /// @details Two owners cannot safely shut down the same SDL session.
    /// @param other Host whose resources would be shared.
    Desktop(const Desktop& other) = delete;

    /// @brief Disallow replacing the host by copy.
    /// @details The window and context belong to a single lifetime.
    /// @param other Proposed source host.
    /// @return No result is available because assignment is deleted.
    Desktop& operator=(const Desktop& other) = delete;

    /// @brief Access the SDL window.
    /// @details Use on the host thread while this desktop remains alive.
    /// @return Borrowed window handle.
    SDL_Window* window() const { return m_window; }

    /// @brief Access the current graphics context.
    /// @details The desktop retains ownership through shutdown.
    /// @return Borrowed SDL OpenGL context.
    SDL_GLContext context() const { return m_context; }

    /// @brief Measure the drawable.
    /// @details The result accounts for display scaling and can differ from logical window size.
    /// @return Width and height in device pixels.
    glm::ivec2 size() const;

    /// @brief Sample keyboard movement.
    /// @details WASD controls the horizontal plane and Q and E move vertically. Diagonals are normalized.
    /// @return World-axis direction of length at most one.
    glm::vec3 movement() const;

    /// @brief Accumulate window and mouse events.
    /// @details Forward events before controls(). Focus loss releases capture and clears pending motion.
    /// @param event SDL event borrowed for this call.
    void handleEvent(const SDL_Event& event);

    /// @brief Check whether the camera owns pointer motion.
    /// @details The host tracks the requested mode even when native capture is unavailable.
    /// @return True if mouse look is enabled.
    bool mouseLook() const { return m_mouseLook; }

    /// @brief Sample camera input and synchronize mouse capture.
    /// @details Focused, running sessions can request relative motion. Each sample consumes the pending mouse
    /// deltas once.
    /// @param seconds Elapsed seconds for arrow-key rotation.
    /// @param registry Behaviour pointer policies.
    /// @param session Simulation supplying the active camera.
    /// @return Look displacement in degrees and the current Shift modifier.
    Controls controls(double seconds, const Registry& registry, const Simulation& session);

    /// @brief Present the completed frame.
    /// @details Swaps the window’s OpenGL buffers on the host thread.
    void swap() const;

private:
    /// @brief Change relative mouse mode.
    /// @details Drops stale deltas on transitions and logs SDL errors so window motion can still be used.
    /// @param enabled Whether to capture pointer motion.
    void setMouseLook(bool enabled);
    bool m_focused { false }; ///< Keyboard focus of the host window.
    bool m_mouseLook { false }; ///< Requested relative motion mode.
    unsigned m_actions { 0 }; ///< Number key presses since the last input sample.
    glm::vec2 m_motion { 0 }; ///< Accumulated rightward and upward motion in pixels.
    SDL_Window* m_window { nullptr }; ///< Owned SDL drawable.
    SDL_GLContext m_context { nullptr }; ///< Owned core-profile context.
};
}
