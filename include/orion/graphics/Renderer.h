#pragma once
#include <orion/Frame.h>

namespace orion::graphics {
/// @brief Render frames to an offscreen OpenGL 3.3 target.
/// @details The owning context must be current for construction, all operations and destruction.
class Renderer {
public:
    static constexpr int defaultSamples = 4; ///< Requested samples per pixel on a new renderer.

    /// @brief Initialize the rendering pipeline.
    /// @details Creates context-local programs and framebuffer resources. Shader errors throw
    /// std::runtime_error.
    Renderer();

    /// @brief Release rendering resources.
    /// @details Deletes cached geometry and framebuffer objects on the current context.
    ~Renderer();

    /// @brief Disable copy construction.
    /// @details Context resources remain bound to the creating renderer.
    /// @param other Source object.
    Renderer(const Renderer& other) = delete;
    /// @brief Disable copy assignment.
    /// @details Context resources remain bound to the creating renderer.
    /// @param other Source object.
    /// @return No result because assignment is deleted.
    Renderer& operator=(const Renderer& other) = delete;
    /// @brief Disable move construction.
    /// @details Context resources remain bound to the creating renderer.
    /// @param other Source object.
    Renderer(Renderer&& other) = delete;
    /// @brief Disable move assignment.
    /// @details Context resources remain bound to the creating renderer.
    /// @param other Source object.
    /// @return No result because assignment is deleted.
    Renderer& operator=(Renderer&& other) = delete;

    /// @brief Select multisample anti-aliasing for subsequent frames.
    /// @details Applies at the next render, preserving the last resolved image and its IDs.
    /// Larger settings are capped at the device limit. Other values throw std::invalid_argument
    /// without changing the setting.
    /// @param count Requested samples per pixel, either 2, 4 or 8.
    void setSamples(int count);

    /// @brief Read the effective sample count.
    /// @details A new renderer requests four samples per pixel.
    /// @return Samples per pixel selected for the next draw.
    int samples() const;

    /// @brief Query the highest available setting.
    /// @details Colour, integer identity and depth attachments must support the same count.
    /// @return Maximum of 2, 4 or 8 samples, or 1 when multisampling is unavailable.
    int maxSamples() const;

    /// @brief Draw a frame into colour and ID attachments.
    /// @details Opaque lit triangles cast shadows from sunlight and the first eight point lights, and
    /// contribute to screen-space ambient occlusion. Translucent triangles follow in centre-depth
    /// order and can require subdivision where they intersect. Nonpositive dimensions throw
    /// std::invalid_argument. Incomplete framebuffers throw std::runtime_error.
    /// @param frame Submission borrowed for this draw.
    /// @param width Target width in pixels.
    /// @param height Target height in pixels.
    /// @param grid Show the editor ground grid.
    /// @param selected Entity to highlight, or zero for none.
    void render(const Frame& frame, int width, int height, bool grid = false, Id selected = 0);

    /// @brief Inspect translucent submission work.
    /// @details Counts individual draws within multi-draw commands. Excludes opaque and shadow passes.
    /// @return Translucent draws in the last rendered frame, or zero before rendering.
    std::size_t translucentDraws() const;

    /// @brief Read the picking attachment.
    /// @details Coordinates start at the top left. The nearest covered sample wins even at a
    /// partially covered edge. Zero-opacity fragments do not take part in picking.
    /// @param x Column in device pixels.
    /// @param y Row in device pixels.
    /// @return Nearest visible entity ID, or zero for background, grid or out-of-range pixels.
    Id pick(int x, int y) const;

    /// @brief Sample the display colour.
    /// @details Coordinates start at the top left of the rendered frame.
    /// @param x Column in device pixels.
    /// @param y Row in device pixels.
    /// @return Display-encoded RGBA bytes, all zero outside the target.
    glm::u8vec4 pixel(int x, int y) const;

    /// @brief Access the rendered colour texture.
    /// @details The caller may sample the borrowed texture until resize or destruction.
    /// @return OpenGL texture name.
    unsigned texture() const;

    /// @brief Present the most recent render.
    /// @details Linearly scales the colour attachment into the default framebuffer.
    /// @param width Destination width in device pixels.
    /// @param height Destination height in device pixels.
    void present(int width, int height) const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl; ///< Exclusive ownership of context-local resources.
};
}
