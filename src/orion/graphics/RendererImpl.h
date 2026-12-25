#pragma once
#include "RendererTargets.h"

namespace orion::graphics {
/// @brief Manage context-local renderer resources.
/// @details Keeps OpenGL types, shader programs and mesh caches inside the graphics implementation.
struct Renderer::Impl {
    const bool separateBinding
        = supportsFeature(3, "GL_ARB_vertex_attrib_binding"); ///< Numeric vertex offsets available.
    const bool nativeDepth
        = supportsFeature(5, "GL_ARB_clip_control"); ///< Native reversed camera projection available.
    /// Fullscreen fill and optional analytic grid.
    Program background { backgroundVertex, backgroundFragment };
    /// Shared lighting and object identity for both geometry passes.
    Program material { meshVertex, geometryFragment(meshFragment, nativeDepth).c_str() };
    /// Camera-space normals and depth for visible solids.
    Program surfaces { meshVertex, geometryFragment(surfaceFragment, nativeDepth).c_str() };
    /// Estimate ambient visibility from the camera-space surface texture.
    Program ambient { backgroundVertex, occlusionFragment };
    /// Multisample scene attachments and the colour and picking resolve.
    MultisampleTarget msaa;
    /// Stabilized sunlight and omnidirectional lamp depth maps.
    ShadowMaps shadows;
    /// Weak ownership permits collection after the last snapshot expires.
    std::map<std::weak_ptr<const std::vector<Vertex>>, Geometry, std::owner_less<>> cache;
    /// Share one upload across meshes and instances using the same material library.
    std::map<std::weak_ptr<const DetailMaps>, DetailTexture, std::owner_less<>> tiles;
    /// Previous solid instances. Their uploads remain valid through the next shadow update.
    Casters previous;
    size_t translucentDraws { 0 }; ///< Individual blended draws in the current frame.
    GLuint layerBuffer; ///< Shared vertex indices in back-to-front order.
    /// Core profile requires a bound vertex array object (`VAO`) even for generated fullscreen vertices.
    GLuint emptyArray;
    /// Offscreen framebuffer shared by colour and picking.
    GLuint target;
    /// RGBA8 display texture followed by `R32UI` identity.
    GLuint colors[2];
    /// Shared floating-point camera depth attachment.
    GLuint depth;
    /// Full-resolution surface and half-resolution ambient visibility framebuffers.
    GLuint visibilityTargets[2];
    /// Normal with depth, followed by visibility with depth and reflected tint.
    GLuint visibilityTextures[3];
    GLuint lightBuffer; ///< Cell headers and packed world positions.
    GLuint lightTexture; ///< Buffer texture for receiver-based lookup.
    std::weak_ptr<const Downlights> uploadedLights; ///< Last immutable lighting layout.
    GLuint rainTexture; ///< Local rain grid in XZ order.
    std::weak_ptr<const RainField> uploadedRain; ///< Skip uploads of unchanged immutable snapshots.
    /// Allocated width in device pixels.
    int width { 0 };
    /// Allocated height in device pixels.
    int height { 0 };

    /// @brief Allocate renderer object names.
    /// @details Initialises the fullscreen array and offscreen targets before the first resize.
    Impl()
    {
        glGenVertexArrays(1, &emptyArray);
        glGenFramebuffers(1, &target);
        glGenTextures(2, colors);
        glGenRenderbuffers(1, &depth);
        glGenFramebuffers(2, visibilityTargets);
        glGenTextures(3, visibilityTextures);
        glGenBuffers(1, &layerBuffer);
        glGenBuffers(1, &lightBuffer);
        glGenTextures(1, &lightTexture);
        glGenTextures(1, &rainTexture);
    }

    /// @brief Release context-local targets.
    /// @details Deletes the framebuffer, attachments and fullscreen array while the context is current.
    ~Impl()
    {
        glDeleteVertexArrays(1, &emptyArray);
        glDeleteFramebuffers(1, &target);
        glDeleteTextures(2, colors);
        glDeleteRenderbuffers(1, &depth);
        glDeleteFramebuffers(2, visibilityTargets);
        glDeleteTextures(3, visibilityTextures);
        glDeleteTextures(1, &lightTexture);
        glDeleteBuffers(1, &layerBuffer);
        glDeleteBuffers(1, &lightBuffer);
        glDeleteTextures(1, &rainTexture);
    }

    /// @brief Disable copy construction.
    /// @details All context resources belong to the same renderer.
    /// @param other Source object.
    Impl(const Impl& other) = delete;
    /// @brief Disable copy assignment.
    /// @details All context resources belong to the same renderer.
    /// @param other Source object.
    /// @return No result because assignment is deleted.
    Impl& operator=(const Impl& other) = delete;
    /// @brief Disable move construction.
    /// @details All context resources belong to the same renderer.
    /// @param other Source object.
    Impl(Impl&& other) = delete;
    /// @brief Disable move assignment.
    /// @details All context resources belong to the same renderer.
    /// @param other Source object.
    /// @return No result because assignment is deleted.
    Impl& operator=(Impl&& other) = delete;

    /// @brief Resize visibility.
    /// @details Allocate depth and colour attachments for ambient passes.
    /// @param w Viewport width in pixels.
    /// @param h Viewport height in pixels.
    void resizeVisibility(int w, int h) const
    {
        GLenum buffers[] { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };

        for (int i = 0; i < 2; ++i) {
            glBindFramebuffer(GL_FRAMEBUFFER, visibilityTargets[i]);
            glBindTexture(GL_TEXTURE_2D, visibilityTextures[i]);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexImage2D(GL_TEXTURE_2D, 0, static_cast<bool>(i) ? GL_RG16F : GL_RGBA16F,
                static_cast<bool>(i) ? (w + 1) / 2 : w, static_cast<bool>(i) ? (h + 1) / 2 : h, 0,
                static_cast<bool>(i) ? static_cast<GLenum>(GL_RG) : static_cast<GLenum>(GL_RGBA), GL_FLOAT, nullptr);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, visibilityTextures[i], 0);
            if (!static_cast<bool>(i)) {
                glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
                glBindTexture(GL_TEXTURE_2D, visibilityTextures[2]);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, visibilityTextures[2], 0);
                glDrawBuffers(2, buffers);
            }
            checkTarget("ambient");
        }
    }

    /// @brief Resize viewport.
    /// @details Allocate scene colour and depth attachments.
    /// @param w Viewport width in pixels.
    /// @param h Viewport height in pixels.
    void resizeViewport(int w, int h) const
    {
        glBindFramebuffer(GL_FRAMEBUFFER, target);
        GLenum buffers[] { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };
        for (int i = 0; i < 2; ++i) {
            glBindTexture(GL_TEXTURE_2D, colors[i]);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, static_cast<bool>(i) ? GL_NEAREST : GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, static_cast<bool>(i) ? GL_NEAREST : GL_LINEAR);
            glTexImage2D(GL_TEXTURE_2D, 0, static_cast<bool>(i) ? GL_R32UI : GL_RGBA8, w, h, 0,
                static_cast<bool>(i) ? static_cast<GLenum>(GL_RED_INTEGER) : static_cast<GLenum>(GL_RGBA),
                static_cast<bool>(i) ? static_cast<GLenum>(GL_UNSIGNED_INT) : static_cast<GLenum>(GL_UNSIGNED_BYTE),
                nullptr);
            glFramebufferTexture2D(GL_FRAMEBUFFER, buffers[i], GL_TEXTURE_2D, colors[i], 0);
        }
        glBindTexture(GL_TEXTURE_2D, 0);
        glBindRenderbuffer(GL_RENDERBUFFER, depth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT32F, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
        glDrawBuffers(2, buffers);
        checkTarget("viewport");
    }

    /// @brief Prepare the viewport and ambient visibility buffers.
    /// @details Selects texture unit zero and reallocates attachments only on resize. Rejects empty
    /// dimensions and throws on incomplete framebuffer allocation. Each pass binds its own target.
    /// @param w Requested width in device pixels.
    /// @param h Requested height in device pixels.
    void bind(int w, int h)
    {
        if ((w <= 0) || (h <= 0))
            throw std::invalid_argument("Empty viewport");
        glActiveTexture(GL_TEXTURE0);
        if ((msaa.samples > 1) && ((w != width) || (h != height) || (msaa.samples != msaa.allocated)))
            msaa.allocate(w, h);
        if ((w == width) && (h == height))
            return;
        resizeViewport(w, h);
        resizeVisibility(w, h);
        glBindTexture(GL_TEXTURE_2D, 0);
        width  = w;
        height = h;
    }

    /// @brief Upload new meshes and collect the solid instances for the visibility passes.
    /// @details Extracted frames already use ID order. Accept manually reordered draws as well.
    /// @param frame Current geometry and transforms.
    /// @return Solid instances in ID order borrowing entries from the geometry cache.
    Casters prepareGeometry(const Frame& frame)
    {
        Casters current;
        current.reserve(frame.draws.size());
        for (const Draw& item : frame.draws) {
            const Mesh& mesh = item.surface.mesh;
            if (!mesh)
                continue;
            const Geometry& geometry = cache.try_emplace(mesh, mesh, separateBinding).first->second;
            if (geometry.casts()) {
                const std::shared_ptr<const DetailMaps>& maps = item.surface.details;
                GLuint leaves                                 = maps ? maps->foliageLayers : 0;

                GLuint texture = static_cast<bool>(leaves) ? tiles.try_emplace(maps, *maps).first->second.name : 0;
                current.push_back({ item.id, &geometry, item.model, item.surface.color, leaves, texture,
                    static_cast<bool>(leaves) ? item.surface.wind : glm::vec3(0), item.surface.foliageFade,
                    item.coverageBand });
            }
        }
        if (!std::ranges::is_sorted(current, { }, &Caster::id))
            std::ranges::stable_sort(current, { }, &Caster::id);
        return current;
    }

    /// @brief Estimate screen-space ambient occlusion from visible solids.
    /// @details Store full-resolution normals and view depths, then integrate at half resolution.
    /// Only the geometry pass needs depth testing. Neither pass writes to the picking attachment.
    /// @param camera World-space eye and orientation.
    /// @param view World-to-eye transform.
    /// @param projection Perspective projection for the current aspect ratio.
    /// @param casters All current solid instances, independent of light visibility.
    void drawAmbient(const View& camera, const glm::mat4& view, const glm::mat4& projection, const Casters& casters)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, visibilityTargets[0]);
        glViewport(0, 0, width, height);
        constexpr GLfloat empty[4] { };
        glClearBufferfv(GL_COLOR, 0, empty);
        glClear(GL_DEPTH_BUFFER_BIT);
        surfaces.use();
        surfaces.set("view", view);
        surfaces.set("vp", projection * view);
        surfaces.set("eye", camera.eye);
        for (const Caster& caster : casters) {
            caster.bind(surfaces);
            surfaces.set("tintScale", caster.colour);
            caster.geometry->drawSolid();
        }

        glBindFramebuffer(GL_FRAMEBUFFER, visibilityTargets[1]);
        glViewport(0, 0, (width + 1) / 2, (height + 1) / 2);
        glDisable(GL_DEPTH_TEST);
        ambient.use();
        glUniform2f(ambient.location("projectionScale"), projection[0][0], projection[1][1]);
        glBindTexture(GL_TEXTURE_2D, visibilityTextures[0]);
        glUniform1i(ambient.location("surfaces"), 0);
        glBindVertexArray(emptyArray);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    static constexpr int detailUnit = ShadowMaps::firstUnit + ShadowMaps::maxLights; ///< First material sampler.

    /// @brief Bind rooms.
    /// @details Bind the tile array and interior probe coordinates.
    /// @param maps Surface texture and lighting data.
    void bindRooms(const std::shared_ptr<const DetailMaps>& maps)
    {
        if (maps) {
            const DetailTexture& texture = tiles.try_emplace(maps, *maps).first->second;
            glBindTexture(GL_TEXTURE_2D_ARRAY, texture.name);
            if (static_cast<bool>(texture.probes)) {
                glActiveTexture(GL_TEXTURE0 + detailUnit + 1);
                glBindTexture(GL_TEXTURE_2D_ARRAY, texture.probes);
                glActiveTexture(GL_TEXTURE0 + detailUnit);
                int i        = 0;
                int transfer = static_cast<int>(6 * maps->interiors.size());
                for (const Interior& room : maps->interiors) {
                    std::string index = "[" + std::to_string(i++) + "]";
                    glUniform1i(material.location("blendBelow" + index), int(room.blendBelow) - 1);
                    glUniform1i(material.location("transferBase" + index), room.daylight.empty() ? -1 : transfer);
                    if (!room.daylight.empty())
                        transfer += 6;
                    material.set("roomLow" + index, room.low);
                    material.set("roomHigh" + index, room.high);
                    glUniform1f(material.location("fogDensity" + index), room.extinction);
                }
            }
        }
    }

    /// @brief Bind detail layers.
    /// @details Select per-layer material effects and environment slices.
    /// @param item Input item.
    void bindDetailLayers(const Draw& item)
    {
        const std::shared_ptr<const DetailMaps>& maps = item.surface.details;
        glUniform1i(material.location("hasDetails"), maps != nullptr);
        glUniform1ui(material.location("reflectiveLayers"), maps ? maps->reflectiveLayers : 0);
        material.set("wind", item.surface.wind);
        glUniform1ui(material.location("foliageLayers"), maps ? maps->foliageLayers : 0);
        glUniform1ui(material.location("wetLayers"), maps ? maps->wetLayers : 0);
        glUniform1ui(material.location("puddleLayers"), maps ? maps->puddleLayers : 0);
        glUniform1f(material.location("shoreDepth"), maps ? maps->shoreDepth : 0.f);
        glUniform1ui(material.location("waterLayer"), maps ? maps->waterLayer : 0);
        glUniform1ui(material.location("skyLayer"), maps ? maps->skyLayer : 0);
        glUniform1f(material.location("diffuseFill"), maps ? maps->diffuseFill : 1.f);
        glUniform1f(material.location("panoramaSlice"),
            ((maps != nullptr) && static_cast<bool>(maps->environment)) ? float(2 * (maps->environment - 1)) : 0.f);
        glUniform1i(material.location("roomCount"), static_cast<int>(maps ? maps->interiors.size() : 0));
        bindRooms(maps);
    }

    /// @brief Prepare one surface for drawing.
    /// @details Binds the instance transform, material, picking ID and vertex array.
    /// @param item Material and transformation snapshot.
    /// @param geometry Uploaded mesh for this instance.
    void bindSurface(const Draw& item, const Geometry& geometry)
    {
        material.set("model", item.model);
        glUniform4fv(material.location("foliageFade"), 1, glm::value_ptr(item.surface.foliageFade));
        glUniform2fv(material.location("coverageBand"), 1, glm::value_ptr(item.coverageBand));
        material.set("albedo", item.surface.color);
        material.set("swell", item.surface.swell);
        glm::vec3 current(0);
        if (item.surface.whitewater) {
            const Whitewater& flow = *item.surface.whitewater;
            current                = glm::vec3(flow.velocity, flow.phase);
            glUniform3fv(material.location("breakers[0]"), static_cast<int>(flow.obstacles.size()),
                glm::value_ptr(flow.obstacles.front()));
        }
        material.set("current", current);
        material.set("chop", item.surface.chop);
        glUniform2fv(material.location("amplitudes"), 1, glm::value_ptr(item.surface.amplitudes));
        glUniform2fv(material.location("drift"), 1, glm::value_ptr(item.surface.drift));
        glUniform1f(material.location("metallic"), item.surface.metallic);
        glUniform1f(material.location("roughness"), item.surface.roughness);
        glUniform1ui(material.location("id"), item.id);
        bindDetailLayers(item);

        geometry.bind();
    }

    /// @brief Schedule a single translucent triangle.
    /// @details Stores the instance and GPU geometry alongside the eye-space depth for a stable
    /// back-to-front sort.
    struct Layer {
        float z; ///< Eye-space depth in metres.
        const Draw* item; ///< Instance borrowed from the current frame.
        const Geometry* geometry; ///< Cached geometry retained through submission.
        GLint first; ///< First vertex of the triangle.
    };

    /// @brief Submit layers.
    /// @details Upload sorted triangle indices and group consecutive draws.
    /// @param layers Input layers.
    void submitLayers(const std::vector<Layer>& layers)
    {
        // Keep one draw per consecutive instance run. Each upload starts
        // at index zero so the draw never needs a pointer-shaped byte offset.
        std::vector<GLuint> indices;
        for (size_t i = 0; i < layers.size();) {
            const Layer& first = layers[i];
            indices.clear();
            do {
                const GLuint index = static_cast<GLuint>(layers[i].first);
                indices.insert(indices.end(), { index, index + 1, index + 2 });
                ++i;
            } while ((i < layers.size()) && (layers[i].item == first.item));
            bindSurface(*first.item, *first.geometry);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, layerBuffer);
            glBufferData(
                GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(indices.size() * sizeof(GLuint)), indices.data(), GL_STREAM_DRAW);
            glDrawElements(GL_TRIANGLES, GLsizei(indices.size()), GL_UNSIGNED_INT, nullptr);
            ++translucentDraws;
        }
        glDisablei(GL_BLEND, 0);
    }

    /// @brief Draw opaque and blended surfaces.
    /// @details Sorts translucent triangles across all instances by camera-space depth and blends only the
    /// colour attachment.
    /// @param draws Visible draws for one depth layer.
    /// @param view World-to-eye transform for depth ordering.
    void drawSurfaces(const std::vector<Draw>& draws, const glm::mat4& view)
    {

        std::vector<Layer> layers;
        glUniform1i(material.location("translucent"), GL_FALSE);
        for (const Draw& item : draws) {
            const Mesh& mesh = item.surface.mesh;
            if (!mesh)
                continue;
            const Geometry& geometry = cache.at(mesh);
            bindSurface(item, geometry);
            geometry.drawOpaque();
            if (geometry.translucent().empty())
                continue;
            glm::mat4 modelView = view * item.model;
            for (const Geometry::Triangle& triangle : geometry.translucent()) {
                glm::vec4 eye = modelView * glm::vec4(triangle.centre, 1);
                layers.push_back({ eye.z, &item, &geometry, triangle.first });
            }
        }
        if (layers.empty())
            return;

        // The camera looks along -Z. Blend only the colour attachment. Keep
        // depth writes on so the nearest visible fragment owns the integer ID.
        std::ranges::stable_sort(layers, { }, &Layer::z);
        glUniform1i(material.location("translucent"), GL_TRUE);
        glEnablei(GL_BLEND, 0);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        submitLayers(layers);
    }

    /// @brief Light cells.
    /// @details Index each light into its neighbourhood of wrapped cells.
    /// @param group Input group.
    /// @return Nearby fixtures indexed by wrapped grid cell.
    static std::vector<std::vector<glm::vec4>> lightCells(const std::shared_ptr<const Downlights>& group)
    {
        std::vector<std::vector<glm::vec4>> cells(static_cast<unsigned long>(64 * 64));
        for (glm::vec3 position : group->positions) {
            glm::vec2 cell = glm::floor(glm::vec2(position.x, position.z) / group->range);
            if (!((glm::abs(cell.x) < 1e7f) && (glm::abs(cell.y) < 1e7f) && std::isfinite(position.y)))
                throw std::invalid_argument("Invalid fixed light position");
            for (int z = int(cell.y) - 1; z <= int(cell.y) + 1; ++z)
                for (int x = int(cell.x) - 1; x <= int(cell.x) + 1; ++x)
                    cells[(static_cast<unsigned>(z) & 63u) * 64u + (static_cast<unsigned>(x) & 63u)].emplace_back(
                        position, 0);
        }
        return cells;
    }

    /// @brief Index fixed emitters by receiver cell, independent of camera motion.
    /// @details Each light overlaps at most nine cells. A wrapping 64 by 64 index
    /// bounds storage for sparse worlds. The shader rejects distant aliases by range.
    /// @param group Immutable layout. Throws on invalid dimensions or device overflow.
    void bindDownlights(const std::shared_ptr<const Downlights>& group)
    {
        glUniform1i(material.location("fixedLights"), detailUnit + 5);
        glUniform1i(material.location("hasFixedLights"), group != nullptr);
        if (!group)
            return;
        glActiveTexture(GL_TEXTURE0 + detailUnit + 5);
        glBindTexture(GL_TEXTURE_BUFFER, lightTexture);
        if (uploadedLights.lock() != group) {
            if (!((group->range > 0) && std::isfinite(group->range) && (group->halfAngle >= 1)
                    && (group->halfAngle <= 89)))
                throw std::invalid_argument("Invalid fixed light profile");
            std::vector<std::vector<glm::vec4>> cells = lightCells(group);
            std::vector<glm::vec4> data(cells.size());
            for (size_t i = 0; i < cells.size(); ++i) {
                data[i] = { float(data.size()), float(cells[i].size()), 0, 0 };
                data.insert(data.end(), cells[i].begin(), cells[i].end());
            }
            GLint limit = 0;
            glGetIntegerv(GL_MAX_TEXTURE_BUFFER_SIZE, &limit);
            if (data.size() > size_t(std::min(limit, static_cast<GLint>(1u << 24u))))
                throw std::length_error("Fixed light grid exceeds buffer capacity");
            glBindBuffer(GL_TEXTURE_BUFFER, lightBuffer);
            glBufferData(GL_TEXTURE_BUFFER, GLsizeiptr(data.size() * sizeof(glm::vec4)), data.data(), GL_STATIC_DRAW);
            glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, lightBuffer);
            glBindBuffer(GL_TEXTURE_BUFFER, 0);
            uploadedLights = group;
        }
        material.set("fixedEnergy", group->energy);
        glUniform1f(material.location("fixedRange"), group->range);
        glUniform1f(material.location("fixedLimit"), glm::cos(glm::radians(group->halfAngle)));
    }

    /// @brief Select sky.
    /// @details Use weather and overlays from the densest cloud layer.
    /// @param frame Frame for the current operation.
    /// @param weather Updated weather.
    /// @param hazeDistance Updated haze distance.
    /// @param fixed Updated fixed.
    /// @param field Updated field.
    static void selectSky(const Frame& frame, Weather& weather, float& hazeDistance,
        std::shared_ptr<const Downlights>& fixed, std::shared_ptr<const RainField>& field)
    {
        for (const Draw& item : frame.draws) {
            const Surface& surface = item.surface;
            if (!surface.mesh || !surface.details || !static_cast<bool>(surface.details->skyLayer))
                continue;
            Weather sky = surface.weather.value_or(Weather { surface.details->cloudCover });
            if (sky.cloudCover >= weather.cloudCover) {
                weather      = sky;
                hazeDistance = surface.details->hazeDistance;
                fixed        = sky.lampPower > 0 ? surface.downlights : nullptr;
                field        = surface.rainField;
            }
        }
    }

    /// @brief Shadow lights.
    /// @details Fill spare shadow slots with nearby fixed lamps.
    /// @param frame Frame for the current operation.
    /// @param count Input count.
    /// @param fixed Input fixed.
    /// @return Lights ordered by shadow slot.
    static std::vector<PointLight> shadowLights(
        const Frame& frame, int count, const std::shared_ptr<const Downlights>& fixed)
    {
        std::vector<PointLight> lights(frame.lights.begin(), frame.lights.begin() + count);
        // Only occlusion uses the limited shadow pool. Fade shadows before
        // reassignment without fading the fixture's direct illumination.
        if ((fixed != nullptr) && (count < ShadowMaps::maxLights)) {
            int slots = std::min(4, ShadowMaps::maxLights - count);
            std::vector<std::pair<float, size_t>> nearest(
                static_cast<unsigned long>(slots + 1), { 85.f, fixed->positions.size() });
            for (size_t i = 0; i < fixed->positions.size(); ++i) {
                float distance = glm::distance(frame.view.eye, fixed->positions[i]);
                if (distance < nearest.back().first) {
                    nearest.back() = { distance, i };
                    std::ranges::sort(nearest);
                }
            }
            for (int i = 0; i < slots; ++i) {
                auto [distance, index] = nearest[static_cast<unsigned long>(i)];
                if (index < fixed->positions.size()) {
                    float weight = glm::smoothstep(0.f, 8.f, nearest.back().first - distance);
                    lights.push_back({ fixed->positions[index], Light { glm::vec3(1), weight } });
                }
            }
        }
        return lights;
    }

    /// @brief Update depth.
    /// @details Establish depth state and refresh shadows before camera drawing.
    /// @param frame Frame for the current operation.
    /// @param lights Ordered lights for this frame.
    /// @param projection Input projection.
    /// @param casters Objects contributing to the shadow pass.
    void updateDepth(
        const Frame& frame, const std::vector<PointLight>& lights, const glm::mat4& projection, const Casters& casters)
    {
        glDisable(GL_BLEND);
        glDisable(GL_CULL_FACE);
        glDisable(GL_SCISSOR_TEST);
        glDepthMask(GL_TRUE);
        glDepthFunc(GL_LESS);
        if (!casters.empty()) {
            glEnable(GL_DEPTH_TEST);
            shadows.update(frame, lights, projection, casters, previous);
        }
    }

    /// @brief Draw background.
    /// @details Clear depth and draw the background before opaque surfaces.
    /// @param projection Input projection.
    /// @param view Current camera view.
    /// @param grid Input grid.
    void drawBackground(const glm::mat4& projection, const glm::mat4& view, bool grid)
    {
        msaa.begin(target);
        glViewport(0, 0, width, height);
        glDisable(GL_DEPTH_TEST);
        glClear(GL_DEPTH_BUFFER_BIT);
        background.use();
        background.set("inverseVP", glm::inverse(projection * view));
        glUniform1i(background.location("showGrid"), grid);
        glBindVertexArray(emptyArray);
        glDrawArrays(GL_TRIANGLES, 0, 3);

        glEnable(GL_DEPTH_TEST);
        material.use();
    }

    /// @brief Bind rain.
    /// @details Upload changed rain cells and bind the surface grid.
    /// @param field Input field.
    void bindRain(const std::shared_ptr<const RainField>& field)
    {
        glUniform1i(material.location("rainGrid"), detailUnit + 4);
        glUniform1i(material.location("hasRainGrid"), field != nullptr);
        if (field) {
            glActiveTexture(GL_TEXTURE0 + detailUnit + 4);
            glBindTexture(GL_TEXTURE_2D, rainTexture);
            if (uploadedRain.lock() != field) {
                // Keep infiltration and stored canopy water on the CPU.
                std::vector<glm::vec4> columns;
                columns.reserve(field->cells.size());
                for (const RainCell& cell : field->cells)
                    columns.emplace_back(cell.elevation, cell.cover, cell.water, cell.canopy);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, RainField::side, RainField::side, 0, GL_RGBA, GL_FLOAT,
                    columns.data());
                uploadedRain = field;
            }
            material.set("rainOrigin", glm::vec3(field->origin, 1.f / RainField::spacing));
        }
    }

    /// @brief Bind scene.
    /// @details Bind camera, lights and visibility textures for the material pass.
    /// @param frame Frame for the current operation.
    /// @param selected Input selected.
    /// @param count Input count.
    /// @param lights Ordered lights for this frame.
    /// @param vp Combined view and projection matrix.
    void bindScene(
        const Frame& frame, Id selected, int count, const std::vector<PointLight>& lights, const glm::mat4& vp)
    {
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, visibilityTextures[1]);
        glUniform1i(material.location("occlusion"), 1);
        material.set("vp", vp);
        material.set("eye", frame.view.eye);
        material.set("apertures", glm::clamp(frame.apertures, 0.f, 1.f));
        glUniform1ui(material.location("selected"), selected);
        glUniform1i(material.location("lightCount"), count);
        glUniform1i(material.location("shadowCount"), int(lights.size()));
        for (size_t i = 0; i < lights.size(); ++i) {
            const PointLight& light = lights[i];
            material.set("positions[" + std::to_string(i) + "]", light.position);
            material.set("energies[" + std::to_string(i) + "]", light.light.color * light.light.intensity);
            material.set("beamDirection[" + std::to_string(i) + "]", light.direction);
            glUniform1f(material.location("beamLimit[" + std::to_string(i) + "]"),
                glm::cos(glm::radians(light.light.halfAngle)));
        }
        glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
        glUniform1i(material.location("rooms"), detailUnit + 1);
        glActiveTexture(GL_TEXTURE0 + detailUnit + 2);
        glBindTexture(GL_TEXTURE_2D, visibilityTextures[0]);
        glUniform1i(material.location("hitDepth"), detailUnit + 2);
        glActiveTexture(GL_TEXTURE0 + detailUnit + 3);
        glBindTexture(GL_TEXTURE_2D, visibilityTextures[2]);
        glUniform1i(material.location("hitColour"), detailUnit + 3);
        glActiveTexture(GL_TEXTURE0 + detailUnit);
        glUniform1i(material.location("detailMaps"), detailUnit);
    }

    /// @brief Draw inspection layers.
    /// @details Reserve a separate depth range when inspection is enabled.
    /// @param frame Frame for the current operation.
    /// @param view Current camera view.
    void drawInspectionLayers(const Frame& frame, const glm::mat4& view)
    {
        translucentDraws = 0;
        // Keep scene sample depths for the identity resolve. Reserve the upper
        // range for inspection so crossing pipes still occlude one another.
        bool inspecting        = (frame.inspection != nullptr) && !frame.inspection->empty();
        constexpr double split = 1.0 / 1024;
        if (inspecting)
            glDepthRange(0, split);
        drawSurfaces(frame.draws, view);
        if (inspecting) {
            for (const Draw& item : *frame.inspection) {
                if (item.surface.mesh)
                    cache.try_emplace(item.surface.mesh, item.surface.mesh, separateBinding);
            }
            glDepthRange(split, 1);
            drawSurfaces(*frame.inspection, view);
            glDepthRange(0, 1);
        }
    }

    /// @brief Finish scene.
    /// @details Release texture bindings and resolve multisample targets.
    /// @param lights Ordered lights for this frame.
    void finishScene(const std::vector<PointLight>& lights) const
    {
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        glActiveTexture(GL_TEXTURE0 + detailUnit + 5);
        glBindTexture(GL_TEXTURE_BUFFER, 0);
        glActiveTexture(GL_TEXTURE0 + detailUnit + 4);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0 + detailUnit + 3);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0 + detailUnit + 2);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0 + detailUnit + 1);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        glActiveTexture(GL_TEXTURE1);
        glDisable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
        glBindTexture(GL_TEXTURE_2D, 0);
        for (size_t i = 0; i < lights.size(); ++i) {
            glActiveTexture(GL_TEXTURE0 + ShadowMaps::firstUnit + i);
            glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
        }
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        if (msaa.samples > 1)
            msaa.finish(target, emptyArray);
        glBindVertexArray(0);
        glUseProgram(0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    /// @brief Render the scene into the offscreen viewport.
    /// @details Updates shadow maps and ambient visibility before drawing the background and lighting
    /// the scene. Only the final pass writes picking IDs.
    /// @param frame Snapshot supplying camera, lights and surfaces.
    /// @param grid Draw the editor grid behind geometry.
    /// @param selected Entity to highlight, or zero for none.
    void draw(const Frame& frame, bool grid, Id selected)
    {
        Casters casters = prepareGeometry(frame);
        int count       = static_cast<int>(
            std::min<size_t>(static_cast<unsigned long>(ShadowMaps::maxLights), frame.lights.size()));
        Weather weather;
        float hazeDistance = 680;
        std::shared_ptr<const Downlights> fixed;
        std::shared_ptr<const RainField> field;
        selectSky(frame, weather, hazeDistance, fixed, field);
        std::vector<PointLight> lights = shadowLights(frame, count, fixed);
        glm::mat4 view                 = frame.view.view();
        glm::mat4 projection           = frame.view.projection(float(width) / height);
        // Grid unprojection and shadow fitting use the public projection.
        glm::mat4 camera = projection;
        if (nativeDepth) {
            // Form the reverse coefficients directly. Subtracting conventional
            // projected Z from W would already have lost distant detail.
            camera[2][2] = View::nearPlane / (frame.view.clipDistance - View::nearPlane);
            camera[3][2] = frame.view.clipDistance * camera[2][2];
        }
        updateDepth(frame, lights, projection, casters);
        CameraDepth depthState(nativeDepth);
        if (!casters.empty())
            drawAmbient(frame.view, view, camera, casters);

        drawBackground(projection, view, grid);
        shadows.bind(material, !casters.empty());
        glUniform1i(material.location("hasSolids"), !casters.empty());
        bindDownlights(fixed);
        glUniform1f(material.location("lampPower"), std::clamp(weather.lampPower, 0.f, 1.f));
        bindRain(field);
        glUniform1f(material.location("hazeDistance"), hazeDistance);
        glUniform1f(material.location("cloudCover"), std::min(weather.cloudCover, 1.f));
        glUniform1f(material.location("night"), std::clamp(weather.night, 0.f, 1.f));
        material.set("precipitation", glm::clamp(glm::vec3(weather.rain, weather.wetness, weather.phase), 0.f, 1.f));
        bindScene(frame, selected, count, lights, camera * view);
        drawInspectionLayers(frame, view);
        finishScene(lights);
        // Keep removed meshes alive through the comparison of old and new bounds.
        previous = std::move(casters);
        std::erase_if(cache, [](const decltype(cache)::value_type& entry) { return entry.first.expired(); });
        std::erase_if(tiles, [](const decltype(tiles)::value_type& entry) { return entry.first.expired(); });
    }

    /// @brief Read one offscreen pixel.
    /// @details Converts the top-left origin to OpenGL coordinates. Out-of-bounds requests leave the
    /// destination unchanged.
    /// @param x Column in pixels.
    /// @param y Row in pixels.
    /// @param identity Read integer identity when true, otherwise RGBA8.
    /// @param result Writable storage for one ID or four colour bytes.
    void read(int x, int y, bool identity, void* result) const
    {
        if ((x < 0) || (y < 0) || (x >= width) || (y >= height))
            return;
        glBindFramebuffer(GL_READ_FRAMEBUFFER, target);
        glReadBuffer(static_cast<unsigned int>(identity ? GL_COLOR_ATTACHMENT1 : GL_COLOR_ATTACHMENT0));
        glReadPixels(x, height - 1 - y, 1, 1, static_cast<unsigned int>(identity ? GL_RED_INTEGER : GL_RGBA),
            static_cast<unsigned int>(identity ? GL_UNSIGNED_INT : GL_UNSIGNED_BYTE), result);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    }
};
} // namespace orion::graphics
