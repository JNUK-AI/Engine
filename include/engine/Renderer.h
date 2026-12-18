#pragma once
#include <engine/Frame.h>

namespace Engine {
/// Offscreen OpenGL 3.3 renderer. Keep its context current for the entire lifetime.
class Renderer {
public:
    Renderer();
    ~Renderer();
    /// Draw opaque geometry and blend translucent triangles by descending
    /// camera-space centre depth. Intersecting layers may require subdivision.
    void render(const Frame&, int width, int height, bool grid = false, Id selected = 0);
    /// Query the nearest nonzero-opacity surface in top-left pixel coordinates.
    /// Background and the optional editor grid return zero.
    Id pick(int x, int y) const;
    /// Read one display-encoded colour for diagnostics and tests.
    glm::u8vec4 pixel(int x, int y) const;
    /// Borrow the GL colour texture until resize or destruction.
    unsigned texture() const;
    /// Scale the last frame to the default framebuffer.
    void present(int width, int height) const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};
}
