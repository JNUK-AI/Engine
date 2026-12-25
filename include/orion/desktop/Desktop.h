#pragma once
#include <SDL.h>
#include <mutex>
#include <optional>
#include <orion/Simulation.h>
#include <span>

namespace orion::desktop {
/// @brief Stream a continuous ambient loop.
/// @details The audio thread owns the cursor and filter history for one device.
class AmbientPlayer {
public:
    /// @brief Fill a mono output buffer at 48 kHz.
    /// @details Preserve playback position across blocks and control changes.
    /// @param loop Nonempty fixed recording borrowed for the device lifetime.
    /// @param target Current level and brightness targets.
    /// @param output Destination samples.
    /// @param accumulate Add to existing samples instead of replacing them.
    void render(std::span<const float> loop, AmbientMix target, std::span<float> output, bool accumulate = false);

private:
    double m_cursor { 0 }; ///< Fractional playback position in samples.
    AmbientMix m_current { 0, 0 }; ///< Smoothed controls, fading in from silence.
    float m_low { 0 }; ///< History of the low-pass filter.
};

/// @brief Mix independently controlled loops and finite sounds into a desktop output.
/// @details Key voices by entity ID, reserving zero for global ambience.
/// Only the host thread changes ownership of sample storage.
class AmbientMixer {
public:
    /// @brief Synchronise active loops and playback targets.
    /// @details Retain the cursor and filter of every unchanged recording.
    /// @param world Borrowed runtime snapshot or null on stop.
    /// @return True when a loop or finite sound needs playback.
    bool sync(const World* world);

    /// @brief Mix active loops without allocating on the audio thread.
    /// @details Limit the sum to the normalised sample range.
    /// @param output Mono samples at 48 kHz to overwrite.
    void render(std::span<float> output);

    /// @brief Fill an SDL device buffer with native mono floats.
    /// @details No alignment is required. Silence the whole buffer without advancing
    /// playback if its length is not a multiple of the sample size.
    /// @param output Writable bytes borrowed for one callback at 48 kHz.
    void renderDevice(std::span<Uint8> output);

private:
    /// @brief Mix a block under the existing device or host lock.
    /// @details Advance active loops and finite cues once for each output sample.
    /// @param output Mono float samples at 48 kHz.
    void mix(std::span<float> output);

    /// @brief Update loop ownership from a runtime snapshot.
    /// @details Caller holds the mixer lock. A null snapshot releases all loop sources.
    /// @param world Borrowed runtime state or null on stop.
    void updateLoops(const World* world);

    /// @brief Pair a recording with its continuous playback state.
    /// @details The mixer retains a shared recording until the source disappears.
    struct Voice {
        AmbientLayer source; ///< Current recording and controls.
        AmbientPlayer player; ///< Independent phase and filter.
        bool active { false }; ///< Source present in the latest snapshot.
    };
    /// @brief Play a finite sound independently of looping voices.
    /// @details A negative sample cursor delays the onset within a group of ticks.
    struct Impact {
        std::shared_ptr<const std::vector<float>> samples; ///< Shared mono PCM.
        std::ptrdiff_t cursor; ///< Signed sample offset from the start.
        float gain; ///< Amplitude at the listener when the cue was emitted.
    };
    std::vector<Impact> m_impacts; ///< Overlapping one-shot sounds.
    double m_lastCue { -1 }; ///< Most recent submitted simulation time in seconds.
    std::map<Id, Voice> m_voices; ///< Live sources.
    std::mutex m_mutex; ///< Serializes host updates with audio blocks.
};

/// @brief Own the SDL video session, window and OpenGL context.
/// @details Keep the host alive and its context current until the caller releases all graphics and UI resources
/// released.
class Desktop {
public:
    /// @brief Parse the optional leading MSAA setting shared by the desktop hosts.
    /// @details Consume only a valid --msaa option and its value. No window is required.
    /// @param arguments Command-line arguments after the executable name, advanced on success.
    /// @return If omitted, the renderer default; otherwise requested samples or no value for invalid input.
    static std::optional<int> takeSamples(std::span<char*>& arguments);

    /// @brief Create the desktop drawable.
    /// @details Initialises SDL and a core OpenGL context. Text input starts disabled for gameplay.
    /// Initialisation failures throw std::runtime_error.
    /// @param title Window title as a null-terminated string.
    /// @param hidden Create an invisible drawable for automation.
    explicit Desktop(const char* title, bool hidden = false);

    /// @brief Shut down the desktop host.
    /// @details Releases relative mouse mode before deleting the context, window and SDL video session.
    ~Desktop();

    /// @brief Disallow copying the host.
    /// @details Two owners cannot safely shut down the same SDL session.
    /// @param other Source host sharing resources.
    Desktop(const Desktop& other) = delete;

    /// @brief Disallow replacing the host by copy.
    /// @details The window and context belong to a single lifetime.
    /// @param other Proposed source host.
    /// @return No result is available because assignment is deleted.
    Desktop& operator=(const Desktop& other) = delete;

    /// @brief Disable move construction.
    /// @details The window and context belong to this host.
    /// @param other Source object.
    Desktop(Desktop&& other) = delete;
    /// @brief Disable move assignment.
    /// @details The window and context belong to this host.
    /// @param other Source object.
    /// @return No result because assignment is deleted.
    Desktop& operator=(Desktop&& other) = delete;

    /// @brief Access the SDL window.
    /// @details Use on the host thread while this desktop remains alive.
    /// @return Borrowed window handle.
    SDL_Window* window() const;

    /// @brief Access the current graphics context.
    /// @details The desktop retains ownership through shutdown.
    /// @return Borrowed SDL OpenGL context.
    SDL_GLContext context() const;

    /// @brief Measure the drawable.
    /// @details The result accounts for display scaling and can differ from logical window size.
    /// @return Width and height in device pixels.
    glm::ivec2 size() const;

    /// @brief Sample keyboard movement.
    /// @details WASD controls the horizontal plane and Q and E move vertically. Diagonals are normalised.
    /// @return World-axis direction of length at most one.
    glm::vec3 movement() const;

    /// @brief Accumulate window and mouse events.
    /// @details Forward events before controls(). Focus loss releases capture and clears pending motion.
    /// @param event SDL event borrowed for this call.
    void handleEvent(const SDL_Event& event);

    /// @brief Check whether the camera owns pointer motion.
    /// @details The host tracks the requested mode even when native capture is unavailable.
    /// @return True if mouse look is enabled.
    bool mouseLook() const;

    /// @brief Query ambient playback.
    /// @details A missing output device or paused session reports silence.
    /// @return True while the device is playing.
    bool playingAmbience() const;

    /// @brief Sample camera input and synchronise mouse capture and ambient playback.
    /// @details Focused, running sessions can request relative motion. Each sample consumes the pending mouse
    /// deltas once.
    /// @param seconds Elapsed seconds for arrow-key rotation.
    /// @param registry Behaviour pointer policies.
    /// @param session Simulation supplying the active camera.
    /// @return Look displacement in degrees and the current Shift modifier.
    Controls controls(double seconds, const Registry& registry, const Simulation& session);

    /// @brief Synchronise the desktop audio device with the session.
    /// @details Call after a sound-producing update to avoid a frame of latency.
    /// Repeated calls at the same tick leave active cues playing.
    /// @param session Current host session, possibly inactive.
    void updateAmbience(const Simulation& session);

    /// @brief Present the completed frame.
    /// @details Swaps the window’s OpenGL buffers on the host thread.
    void swap() const;

private:
    /// @brief Change relative mouse mode.
    /// @details Drops stale deltas on transitions and logs SDL errors to preserve window motion.
    /// @param enabled Whether to capture pointer motion.
    void setMouseLook(bool enabled);
    SDL_AudioDeviceID m_audio { 0 }; ///< Optional playback device.
    AmbientMixer m_mixer; ///< Shared desktop output for all active sources.
    bool m_audioUnavailable { false }; ///< Suppress repeated open attempts until playback stops.
    bool m_focused { false }; ///< Keyboard focus of the host window.
    bool m_mouseLook { false }; ///< Requested relative motion mode.
    unsigned m_actions { 0 }; ///< Number key presses since the last input sample.
    glm::vec2 m_motion { 0 }; ///< Accumulated rightward and upward motion in pixels.
    SDL_Window* m_window { nullptr }; ///< Owned SDL drawable.
    SDL_GLContext m_context { nullptr }; ///< Owned core-profile context.
};
}
