#include "FrameProbe.h"
#include <chrono>

FrameProbe::FrameProbe()
{
    glGenQueries(1, &m_query);
}

FrameProbe::~FrameProbe()
{
    glDeleteQueries(1, &m_query);
}

FrameProbe::Sample FrameProbe::measure(
    Orion::Renderer& renderer, const Orion::Frame& frame, int width, int height) const
{
    glFinish();
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    glBeginQuery(GL_PRIMITIVES_GENERATED, m_query);
    renderer.render(frame, width, height);
    glEndQuery(GL_PRIMITIVES_GENERATED);
    glFinish();
    std::chrono::duration<double, std::milli> elapsed = std::chrono::steady_clock::now() - start;
    GLuint triangles                                  = 0;
    glGetQueryObjectuiv(m_query, GL_QUERY_RESULT, &triangles);
    return { triangles, elapsed.count() };
}
