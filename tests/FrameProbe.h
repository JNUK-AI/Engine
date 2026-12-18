#pragma once
#define GL_GLEXT_PROTOTYPES
#include <SDL_opengl.h>
#include <chrono>
#include <engine/Renderer.h>

/// @brief Measure drawing work in a test's current OpenGL context.
/// @details Owns one primitive query. The context must outlive the probe.
class FrameProbe {
public:
    /// @brief Allocate a reusable query.
    /// @details The query measures all passes of a single render call.
    FrameProbe() { glGenQueries(1, &m_query); }

    /// @brief Release the query.
    /// @details Runs with the creating context current.
    ~FrameProbe() { glDeleteQueries(1, &m_query); }

    /// @brief Prevent copying a query handle.
    /// @details The probe has exclusive ownership.
    /// @param other Source probe.
    FrameProbe(const FrameProbe& other) = delete;

    /// @brief Prevent assigning a query handle.
    /// @details The probe has exclusive ownership.
    /// @param other Source probe.
    /// @return No result because assignment is deleted.
    FrameProbe& operator=(const FrameProbe& other) = delete;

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
    Sample measure(Engine::Renderer& renderer, const Engine::Frame& frame, int width, int height) const
    {
        glFinish();
        std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        glBeginQuery(GL_PRIMITIVES_GENERATED, m_query);
        renderer.render(frame, width, height);
        glEndQuery(GL_PRIMITIVES_GENERATED);
        glFinish();
        std::chrono::duration<double, std::milli> elapsed = std::chrono::steady_clock::now() - start;
        GLuint triangles = 0;
        glGetQueryObjectuiv(m_query, GL_QUERY_RESULT, &triangles);
        return { triangles, elapsed.count() };
    }

private:
    GLuint m_query { 0 }; ///< Context-local primitive query.
};
