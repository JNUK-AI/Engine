#pragma once
#include "RendererSupport.h"

namespace orion::graphics {
/// @brief Own the multisample colour, identity and depth buffers for the material pass.
/// @details The single-sample target stays available for readback, the editor and presentation.
/// Each instance belongs to one renderer and its current graphics context.
struct MultisampleTarget {
    Program resolve { backgroundVertex, resolveFragment }; ///< Fullscreen resolve.
    GLuint target { 0 }; ///< Framebuffer for the final scene pass.
    GLuint textures[3] { }; ///< RGBA8, R32UI and depth in resolve texture-unit order.
    int maximum { 1 }; ///< Highest common setting supported by this context.
    int samples { 1 }; ///< Effective sample count for the next draw.
    int allocated { 0 }; ///< Setting used to configure the current attachments.
    GLbitfield mask { 0 }; ///< Active sample bits when storage exceeds the requested count.

    /// @brief Find a common sample limit and allocate object names.
    /// @details Storage is deferred until the first viewport size is known.
    MultisampleTarget()
    {
        GLint limit = 8;
        for (GLenum parameter :
            { static_cast<GLenum>(GL_MAX_SAMPLES), static_cast<GLenum>(GL_MAX_COLOR_TEXTURE_SAMPLES),
                static_cast<GLenum>(GL_MAX_INTEGER_SAMPLES), static_cast<GLenum>(GL_MAX_DEPTH_TEXTURE_SAMPLES) }) {
            GLint value = 0;
            glGetIntegerv(parameter, &value);
            limit = std::min(limit, value);
        }
        for (int count : { 2, 4, 8 }) {
            if (count <= limit)
                maximum = count;
        }
        samples = std::min(maximum, Renderer::defaultSamples);
        glGenFramebuffers(1, &target);
        glGenTextures(3, textures);
    }

    /// @brief Free the multisample attachments.
    /// @details Requires the owning context to remain current.
    ~MultisampleTarget()
    {
        glDeleteFramebuffers(1, &target);
        glDeleteTextures(3, textures);
    }

    /// @brief Disable copy construction.
    /// @details Framebuffer and texture names belong to one render target.
    /// @param other Source object.
    MultisampleTarget(const MultisampleTarget& other) = delete;
    /// @brief Disable copy assignment.
    /// @details Framebuffer and texture names belong to one render target.
    /// @param other Source object.
    /// @return No result because assignment is deleted.
    MultisampleTarget& operator=(const MultisampleTarget& other) = delete;
    /// @brief Disable move construction.
    /// @details Framebuffer and texture names belong to one render target.
    /// @param other Source object.
    MultisampleTarget(MultisampleTarget&& other) = delete;
    /// @brief Disable move assignment.
    /// @details Framebuffer and texture names belong to one render target.
    /// @param other Source object.
    /// @return No result because assignment is deleted.
    MultisampleTarget& operator=(MultisampleTarget&& other) = delete;

    /// @brief Select coverage positions for the requested quality.
    /// @details Drivers can round storage up, for example from two to four samples. In
    /// that case choose samples near opposite quarter points to avoid a directional bias.
    /// @param storage Number of samples per pixel in the bound draw framebuffer.
    /// @return Indices for the resolve shader, with only the first samples entries used.
    std::array<GLint, 8> sampleIndices(int storage) const
    {
        std::array<GLint, 8> indices { 0, 1, 2, 3, 4, 5, 6, 7 };
        if (storage == samples)
            return indices;
        constexpr glm::vec2 points[] { { .25f, .25f }, { .75f, .75f }, { .75f, .25f }, { .25f, .75f }, { .5f, .125f },
            { .5f, .875f }, { .125f, .5f }, { .875f, .5f } };
        for (int i = 0; i < samples; ++i) {
            float best = std::numeric_limits<float>::max();
            for (int j = 0; j < storage; ++j) {
                if (std::find(indices.begin(), indices.begin() + i, j) != indices.begin() + i)
                    continue;
                glm::vec2 position;
                glGetMultisamplefv(GL_SAMPLE_POSITION, static_cast<unsigned int>(j), glm::value_ptr(position));
                glm::vec2 delta = position - points[i];
                float distance  = glm::dot(delta, delta);
                if (distance < best) {
                    best                                   = distance;
                    indices[static_cast<unsigned long>(i)] = j;
                }
            }
        }
        return indices;
    }

    /// @brief Configure multisample storage and the resolve shader.
    /// @details All formats use fixed locations so colour, depth and identity agree.
    /// Throws std::runtime_error for incomplete attachments.
    /// @param width Viewport width in pixels.
    /// @param height Viewport height in pixels.
    void allocate(int width, int height)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, target);
        constexpr GLenum formats[] { GL_RGBA8, GL_R32UI, GL_DEPTH_COMPONENT32F };
        constexpr GLenum attachments[] { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_DEPTH_ATTACHMENT };
        for (int i = 0; i < 3; ++i) {
            glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, textures[i]);
            glTexImage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, samples, formats[i], width, height, GL_TRUE);
            glFramebufferTexture2D(GL_FRAMEBUFFER, attachments[i], GL_TEXTURE_2D_MULTISAMPLE, textures[i], 0);
        }
        glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, 0);
        glDrawBuffers(2, attachments);
        checkTarget("multisample");
        GLint storage = 0;
        glGetIntegerv(GL_SAMPLES, &storage);
        std::array<GLint, 8> indices = sampleIndices(storage);
        mask                         = 0;
        if ((storage > samples) && (storage <= 32)) {
            for (int i = 0; i < samples; ++i)
                mask |= 1u << static_cast<unsigned>(indices[static_cast<unsigned long>(i)]);
        }
        resolve.use();
        glUniform1i(resolve.location("colours"), 0);
        glUniform1i(resolve.location("identities"), 1);
        glUniform1i(resolve.location("depths"), 2);
        glUniform1i(resolve.location("samples"), samples);
        glUniform1iv(resolve.location("indices[0]"), samples, indices.data());
        allocated = samples;
    }

    /// @brief Start drawing the colour and identity pass.
    /// @details When storage is rounded up, limit coverage to the samples used for resolve.
    /// @param destination Single-sample framebuffer for devices without multisampling.
    void begin(GLuint destination) const
    {
        glBindFramebuffer(GL_FRAMEBUFFER, samples > 1 ? target : destination);
        glEnable(GL_MULTISAMPLE);
        if (static_cast<bool>(mask)) {
            glSampleMaski(0, mask);
            glEnable(GL_SAMPLE_MASK);
        }
    }

    /// @brief Resolve the scene into the two single-sample output textures.
    /// @details Reads all three attachments with depth testing and blending disabled.
    /// @param destination Framebuffer for display and picking.
    /// @param array Empty vertex array for the fullscreen triangle.
    void finish(GLuint destination, GLuint array) const
    {
        if (static_cast<bool>(mask)) {
            glDisable(GL_SAMPLE_MASK);
            glSampleMaski(0, ~0u);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, destination);
        glDisable(GL_DEPTH_TEST);
        resolve.use();
        glBindVertexArray(array);
        for (int i = 0; i < 3; ++i) {
            glActiveTexture(GL_TEXTURE0 + i);
            glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, textures[i]);
        }
        glDrawArrays(GL_TRIANGLES, 0, 3);
        for (int i = 2; i >= 0; --i) {
            glActiveTexture(GL_TEXTURE0 + i);
            glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, 0);
        }
    }
};

/// @brief Describe one solid instance for visibility testing.
/// @details The renderer defers eviction until comparing both snapshots.
struct Caster {
    Id id; ///< Entity identity across frames.
    const Geometry* geometry; ///< Borrowed upload, shared by instances.
    glm::mat4 model; ///< Object-to-world transform for this snapshot.
    glm::vec3 colour; ///< Tint for screen-space reflections.
    GLuint leaves; ///< Masked layer bits.
    GLuint texture; ///< Borrowed array for the current draw.
    glm::vec3 wind; ///< Local leaf displacement amplitudes and phase.

    glm::vec4 foliageFade; ///< World XZ centre and horizontal fade radii.
    glm::vec2 coverageBand; ///< Same pixel interval as the material pass.

    /// @brief Bound moving tips for shadow culling.
    /// @details The vertex wave is bounded by one in either direction.
    /// @return Absolute excursion in local metres.
    glm::vec3 reach() const
    {
        return glm::abs(glm::vec3(wind.x, 0, wind.y));
    }

    /// @brief Match the material pass for depth and visibility.
    /// @details Both auxiliary shaders sample the array on unit zero.
    /// @param shader Active program receiving instance uniforms.
    void bind(Program& shader) const
    {
        shader.set("model", model);
        shader.set("wind", wind);
        glUniform4fv(shader.location("foliageFade"), 1, glm::value_ptr(foliageFade));
        glUniform2fv(shader.location("coverageBand"), 1, glm::value_ptr(coverageBand));
        glUniform1ui(shader.location("foliageLayers"), leaves);
        if (static_cast<bool>(leaves))
            glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
        geometry->bind();
    }
};

/// @brief Collect solid instances in entity order.
/// @details A frame can contain multiple instances of the same geometry.
using Casters = std::vector<Caster>;

/// @brief Same caster.
/// @details Compare every attribute that affects shadow coverage.
/// @param prior Previous state used for comparison.
/// @param caster Current shadow caster.
/// @return Whether the cached geometry and shadow parameters still match.
static bool sameCaster(const Caster& prior, const Caster& caster)
{
    return ((prior.geometry == caster.geometry) && (prior.model == caster.model) && (prior.wind == caster.wind)
        && (prior.leaves == caster.leaves) && (prior.texture == caster.texture)
        && (prior.foliageFade == caster.foliageFade) && (prior.coverageBand == caster.coverageBand));
}

/// @brief Collect the old and new locations that can change shadow depth.
/// @details Merge in ID order so inserting or removing one instance leaves unrelated
/// instances untouched. A mesh replacement at a fixed pose changes both bounds.
/// @param previous Solid instances of the last frame.
/// @param current Solid instances of the new frame.
/// @return Removed and added instances, with both poses of each moved instance.
Casters changedCasters(const Casters& previous, const Casters& current)
{
    Casters changes;
    Casters::const_iterator old = previous.begin();
    for (const Caster& caster : current) {
        while (old != previous.end() && (old->id < caster.id))
            changes.push_back(*old++);
        if (old != previous.end() && (old->id == caster.id)) {
            const Caster& prior = *old++;
            if (sameCaster(prior, caster))
                continue;
            changes.push_back(prior);
        }
        changes.push_back(caster);
    }
    changes.insert(changes.end(), old, previous.end());
    return changes;
}

/// @brief Check whether a stationary light view needs fresh depth.
/// @details A departing caster must also invalidate its former shadow.
/// @param matrix World-to-light clip transform.
/// @param changes Previous and current instances of changed casters.
/// @return True if any affected bounds overlap the view.
bool needsRedraw(const glm::mat4& matrix, const Casters& changes)
{
    return std::ranges::any_of(changes,
        [&](const Caster& caster) { return caster.geometry->intersects(matrix * caster.model, caster.reach()); });
}

/// @brief Manage directional and point-light shadows for a single rendering context.
/// @details Both kinds of light share a depth shader, framebuffer and solid geometry.
/// The camera affects only the directional projections.
struct ShadowMaps {
    static constexpr int resolution = 1536; ///< Square depth layer width in texels.
    static constexpr glm::vec4 splits { 10, 35, 105, 350 }; ///< Far view depths in metres.
    static constexpr int lampResolution = 512; ///< Texels per side of each point-light face.
    static constexpr int maxLights      = 8; ///< Point lights evaluated by the material shader.
    static constexpr int firstUnit      = 2; ///< Texture units zero and one hold sunlight and ambient visibility.
    const glm::mat4 lampProjection
        = glm::perspective(glm::radians(90.f), 1.f, .02f, 2000.f); ///< Cube face frustum in metres.
    std::array<GLuint, static_cast<unsigned long>(maxLights)> cubes { }; ///< Depth cubes allocated on demand.
    std::array<glm::vec3, static_cast<unsigned long>(maxLights)>
        origins { }; ///< World-space lamp positions used for the cached cubes.
    int cachedLights { 0 }; ///< Valid leading slots from the last frame with solid geometry.
    const glm::vec3 sun   = glm::normalize(glm::vec3(.5f, .9f, .4f)); ///< Direction towards the sun.
    const glm::mat4 basis = glm::lookAt(glm::vec3(0), -sun, glm::vec3(0, 1, 0)); ///< World to light axes.
    Program program { meshVertex, geometryFragment(shadowFragment, true).c_str() }; ///< Depth-only shader.
    GLuint target { 0 }; ///< Lazily allocated depth-only framebuffer.
    GLuint maps { 0 }; ///< Depth texture array with hardware comparison filtering.
    std::array<glm::mat4, 4> matrices { }; ///< Last world-to-clip transforms for the layers.
    glm::vec4 texels { 0 }; ///< World-space width of a texel per layer in metres.

    /// @brief Release the shadow resources.
    /// @details The OpenGL context that allocated the array must remain current.
    ~ShadowMaps()
    {
        glDeleteFramebuffers(1, &target);
        glDeleteTextures(1, &maps);
        glDeleteTextures(maxLights, cubes.data());
    }

    /// @brief Initialise empty shadow storage.
    /// @details Allocate textures on demand in the current context.
    ShadowMaps() = default;
    /// @brief Disable copy construction.
    /// @details The shadow pass owns its framebuffer and textures.
    /// @param other Source object.
    ShadowMaps(const ShadowMaps& other) = delete;
    /// @brief Disable copy assignment.
    /// @details The shadow pass owns its framebuffer and textures.
    /// @param other Source object.
    /// @return No result because assignment is deleted.
    ShadowMaps& operator=(const ShadowMaps& other) = delete;
    /// @brief Disable move construction.
    /// @details The shadow pass owns its framebuffer and textures.
    /// @param other Source object.
    ShadowMaps(ShadowMaps&& other) = delete;
    /// @brief Disable move assignment.
    /// @details The shadow pass owns its framebuffer and textures.
    /// @param other Source object.
    /// @return No result because assignment is deleted.
    ShadowMaps& operator=(ShadowMaps&& other) = delete;

    /// @brief Configure comparison filtering on a depth texture.
    /// @details Linear filtering interpolates the results of four depth comparisons.
    /// @param type Texture binding target of the currently bound depth map.
    static void configureDepth(GLenum type)
    {
        glTexParameteri(type, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTexParameteri(type, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        glTexParameteri(type, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(type, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(type, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(type, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }

    /// @brief Allocate the directional depth array.
    /// @details Set up a depth-only target on the first frame with solid geometry.
    void allocate()
    {
        glGenFramebuffers(1, &target);
        glBindFramebuffer(GL_FRAMEBUFFER, target);
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
        glGenTextures(1, &maps);
        glBindTexture(GL_TEXTURE_2D_ARRAY, maps);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, resolution, resolution, 4, 0, GL_DEPTH_COMPONENT,
            GL_UNSIGNED_INT, nullptr);
        configureDepth(GL_TEXTURE_2D_ARRAY);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    }

    /// @brief Allocate the depth faces for one lamp.
    /// @details The texture is retained for reuse until the renderer is destroyed.
    /// @param index Unallocated slot in the point-light array.
    void allocateCube(int index)
    {
        glGenTextures(1, &cubes[static_cast<unsigned long>(index)]);
        glBindTexture(GL_TEXTURE_CUBE_MAP, cubes[static_cast<unsigned long>(index)]);
        for (int face = 0; face < 6; ++face)
            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 0, GL_DEPTH_COMPONENT24, lampResolution, lampResolution,
                0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
        configureDepth(GL_TEXTURE_CUBE_MAP);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    }

    /// @brief Draw two-sided solids into the attached shadow layer or cube face.
    /// @details A single sheet of plating blocks light from either side, even outside the camera view.
    /// @param matrix World-to-light clip transform.
    /// @param casters Solid instances in the current frame.
    void drawDepth(const glm::mat4& matrix, const Casters& casters)
    {
        checkTarget("shadow");
        program.set("vp", matrix);
        glClear(GL_DEPTH_BUFFER_BIT);
        for (const Caster& caster : casters) {
            glm::mat4 lightModel = matrix * caster.model;
            if (!caster.geometry->intersects(lightModel, caster.reach()))
                continue;
            caster.bind(program);
            caster.geometry->drawSolid(&lightModel, caster.reach());
        }
    }

    /// @brief Reorder lamps.
    /// @details Preserve cached shadow depths by light position.
    /// @param lights Ordered lights for this frame.
    /// @param count Input count.
    void reorderLamps(const std::vector<PointLight>& lights, int count)
    {
        // Reuse depth by position when lamp distance order changes.
        // Complete the permutation before overwriting any departed light.
        for (int i = 0; i < std::min(count, cachedLights); ++i) {
            if (origins[static_cast<unsigned long>(i)] == lights[static_cast<unsigned long>(i)].position)
                continue;
            for (int j = 0; j < cachedLights; ++j) {
                if ((origins[static_cast<unsigned long>(j)] == lights[static_cast<unsigned long>(i)].position)
                    && ((j >= count)
                        || (origins[static_cast<unsigned long>(j)]
                            != lights[static_cast<unsigned long>(j)].position))) {
                    std::swap(origins[static_cast<unsigned long>(i)], origins[static_cast<unsigned long>(j)]);
                    std::swap(cubes[static_cast<unsigned long>(i)], cubes[static_cast<unsigned long>(j)]);
                    break;
                }
            }
        }
    }

    /// @brief Refresh all faces for moved lamps and individual faces for changed casters.
    /// @details Orient the six 90-degree views in OpenGL cube lookup order. Colour, intensity
    /// and camera motion leave the stored depths valid. Dropped slots are invalidated.
    /// @param lights Visible lamps in the material shader's order.
    /// @param count Number of active slots, bounded by maxLights.
    /// @param casters Opaque lighting geometry for all faces.
    /// @param changes Old and new instances that can affect stationary lamps.
    void updateLamps(const std::vector<PointLight>& lights, int count, const Casters& casters, const Casters& changes)
    {
        constexpr glm::vec3 x(1, 0, 0), y(0, 1, 0), z(0, 0, 1);
        constexpr glm::vec3 directions[] { x, -x, y, -y, z, -z };
        constexpr glm::vec3 up[] { -y, -y, z, -z, -y, -y };
        reorderLamps(lights, count);
        glViewport(0, 0, lampResolution, lampResolution);
        for (int i = 0; i < count; ++i) {
            glm::vec3 origin = lights[static_cast<unsigned long>(i)].position;
            bool stationary  = (i < cachedLights) && (origins[static_cast<unsigned long>(i)] == origin);
            if (stationary && changes.empty())
                continue;
            if (!static_cast<bool>(cubes[static_cast<unsigned long>(i)]))
                allocateCube(i);
            for (int face = 0; face < 6; ++face) {
                glm::mat4 matrix = lampProjection * glm::lookAt(origin, origin + directions[face], up[face]);
                if (stationary && !needsRedraw(matrix, changes))
                    continue;
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_CUBE_MAP_POSITIVE_X + face,
                    cubes[static_cast<unsigned long>(i)], 0);
                drawDepth(matrix, casters);
            }
            origins[static_cast<unsigned long>(i)] = origin;
        }
        cachedLights = count;
    }

    /// @brief Fit a stable orthographic projection to part of the perspective view.
    /// @details Bound the view from the eye through the far corners of this split with a sphere.
    /// Snap in blocks of 64 texels with a guard band so small camera steps reuse the same grid.
    /// Keep extra depth on the sunward side for casters outside the camera frustum.
    /// @param view Frame camera in world space.
    /// @param projection Camera perspective projection for the current viewport.
    /// @param layer Index of the split whose texel width changes.
    /// @return World-to-light clip transform.
    glm::mat4 fit(const View& view, const glm::mat4& projection, int layer)
    {
        float farDepth   = splits[layer];
        float extent     = 1.06f * farDepth * glm::length(glm::vec3(1 / projection[0][0], 1 / projection[1][1], .5f));
        texels[layer]    = 2 * extent / resolution;
        glm::vec3 middle = view.eye + glm::normalize(view.target - view.eye) * (.5f * farDepth);
        glm::vec3 centre(basis * glm::vec4(middle, 1));
        glm::vec3 stride(64 * texels[layer], 64 * texels[layer], 128);
        centre = glm::round(centre / stride) * stride;
        return glm::ortho(centre.x - extent, centre.x + extent, centre.y - extent, centre.y + extent, -centre.z - 2048,
                   -centre.z + 2048)
            * basis;
    }

    /// @brief Refresh changed directional layers and lamp cubes.
    /// @details Reuse depth when the projection and the casters within it are unchanged.
    /// @param frame Camera and visible lamps.
    /// @param lights Dynamic lamps followed by nearby fixed shadow casters.
    /// @param projection Perspective transform of the viewport.
    /// @param casters Nonempty sequence of uploaded geometry and object-to-world transforms.
    /// @param previous Solid instances from the preceding frame, or empty when no depth pass ran.
    void update(const Frame& frame, const std::vector<PointLight>& lights, const glm::mat4& projection,
        const Casters& casters, const Casters& previous)
    {
        // An empty frame skips shadow rendering, so no old depth is valid on re-entry.
        Casters changes;
        if (previous.empty())
            cachedLights = 0;
        else
            changes = changedCasters(previous, casters);
        if (!static_cast<bool>(target))
            allocate();
        glBindFramebuffer(GL_FRAMEBUFFER, target);
        glViewport(0, 0, resolution, resolution);
        program.use();
        for (int layer = 0; layer < 4; ++layer) {
            glm::mat4 matrix = fit(frame.view, projection, layer);
            if (!previous.empty() && (matrix == matrices[static_cast<unsigned long>(layer)])
                && !needsRedraw(matrix, changes))
                continue;
            glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, maps, 0, layer);
            drawDepth(matrix, casters);
            matrices[static_cast<unsigned long>(layer)] = matrix;
        }
        updateLamps(lights, int(lights.size()), casters, changes);
    }

    /// @brief Bind shadow sampling inputs to the material program.
    /// @details A zero shadow range disables sampling for frames without any casters.
    /// @param material Active lighting program.
    /// @param enabled True when the layers contain current geometry.
    void bind(Program& material, bool enabled) const
    {
        material.set("sun", sun);
        glBindTexture(GL_TEXTURE_2D_ARRAY, maps);
        glUniform1i(material.location("shadows"), 0);
        glUniform4fv(material.location("splitDepths"), 1, glm::value_ptr(enabled ? splits : glm::vec4(0)));
        if (enabled) {
            glUniformMatrix4fv(material.location("lightVP[0]"), 4, GL_FALSE, glm::value_ptr(matrices.front()));
            glUniform4fv(material.location("texels"), 1, glm::value_ptr(texels));
        }
        // Window depth at face distance d is A + B/d. Use the same projection as the six draws.
        material.set("lampDepth",
            glm::vec3(
                .5f - .5f * lampProjection[2][2], .5f * lampProjection[3][2], enabled ? 2.f / lampResolution : 0.f));
        std::array<GLint, static_cast<unsigned long>(maxLights)> units;
        for (int i = 0; i < maxLights; ++i) {
            units[static_cast<unsigned long>(i)] = firstUnit + i;
            if (enabled && (i < cachedLights)) {
                glActiveTexture(GL_TEXTURE0 + units[static_cast<unsigned long>(i)]);
                glBindTexture(GL_TEXTURE_CUBE_MAP, cubes[static_cast<unsigned long>(i)]);
            }
        }
        // Even unused cube samplers must not alias a sampler of a different type.
        glUniform1iv(material.location("lampMaps[0]"), maxLights, units.data());
    }
};
} // namespace orion::graphics
