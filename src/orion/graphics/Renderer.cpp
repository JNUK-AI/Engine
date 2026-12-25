#include "RendererImpl.h"

namespace orion::graphics {
Renderer::Renderer()
    : m_impl(std::make_unique<Impl>())
{
}

Renderer::~Renderer() = default;

void Renderer::setSamples(int count)
{
    if ((count != 2) && (count != 4) && (count != 8))
        throw std::invalid_argument("MSAA requires 2, 4 or 8 samples");
    m_impl->msaa.samples = std::min(count, maxSamples());
    if (count != samples())
        std::clog << "Requested " << count << "x MSAA, using " << samples() << " sample(s) per pixel on this device\n";
}

std::size_t Renderer::translucentDraws() const
{
    return m_impl->translucentDraws;
}

int Renderer::samples() const
{
    return m_impl->msaa.samples;
}

int Renderer::maxSamples() const
{
    return m_impl->msaa.maximum;
}

void Renderer::render(const Frame& frame, int width, int height, bool grid, Id selected)
{
    m_impl->bind(width, height);
    m_impl->draw(frame, grid, selected);
}

Id Renderer::pick(int x, int y) const
{
    Id id = 0;
    m_impl->read(x, y, true, &id);
    return id;
}

glm::u8vec4 Renderer::pixel(int x, int y) const
{
    glm::u8vec4 color(0);
    m_impl->read(x, y, false, &color);
    return color;
}

unsigned Renderer::texture() const
{
    return m_impl->colors[0];
}

void Renderer::present(int width, int height) const
{
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_impl->target);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBlitFramebuffer(0, 0, m_impl->width, m_impl->height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
}
}
