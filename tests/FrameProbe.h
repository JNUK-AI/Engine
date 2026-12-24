#pragma once
#define GL_GLEXT_PROTOTYPES
#include <SDL_opengl.h>
#include <orion/Renderer.h>

/// @brief Measure drawing work in a test's current OpenGL context.
/// @details Owns one primitive query. The context must outlive the probe.
class FrameProbe {
public:
    /// @brief Allocate a reusable query.
    /// @details The query measures all passes of a single render call.
    FrameProbe();

    /// @brief Release the query.
    /// @details Runs with the creating context current.
    ~FrameProbe();

    /// @brief Prevent copying a query handle.
    /// @details The probe has exclusive ownership.
    /// @param other Source probe.
    FrameProbe(const FrameProbe& other) = delete;

    /// @brief Prevent assigning a query handle.
    /// @details The probe has exclusive ownership.
    /// @param other Source probe.
    /// @return No result because assignment is deleted.
    FrameProbe& operator=(const FrameProbe& other) = delete;

    /// @brief Disable move construction.
    /// @details Only the creating probe may delete the query.
    /// @param other Source object.
    FrameProbe(FrameProbe&& other) = delete;
    /// @brief Disable move assignment.
    /// @details Only the creating probe may delete the query.
    /// @param other Source object.
    /// @return No result because assignment is deleted.
    FrameProbe& operator=(FrameProbe&& other) = delete;

    /// @brief Record a synchronized frame measurement.
    /// @details Counts include colour, ambient and shadow passes.
    struct Sample {
        GLuint triangles; ///< Primitives before clipping.
        double milliseconds; ///< Wall time through completion of the draw.
    };

    /// @brief Count generated triangles and time a complete frame.
    /// @details Drain earlier work before timing and wait for the frame to finish before reading the query.
    /// @param renderer Renderer with its owning context current.
    /// @param frame Snapshot borrowed for this call.
    /// @param width Target width in pixels.
    /// @param height Target height in pixels.
    /// @return Triangle count and elapsed milliseconds.
    Sample measure(Orion::Renderer& renderer, const Orion::Frame& frame, int width, int height) const;

private:
    GLuint m_query { 0 }; ///< Context-local primitive query.
};
