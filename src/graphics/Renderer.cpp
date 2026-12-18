#include "Shaders.h"
#include <engine/Renderer.h>
#define GL_GLEXT_PROTOTYPES
#include <GL/glcorearb.h>
#include <algorithm>
#include <glm/gtc/type_ptr.hpp>
#include <stdexcept>

namespace Engine {
namespace {
    /// @brief Compile one OpenGL shader stage.
    /// @details Deletes a failed shader and throws std::runtime_error containing the compiler log.
    /// @param type OpenGL stage enumeration.
    /// @param source Null-terminated GLSL source.
    /// @return Compiled shader handle whose deletion belongs to the caller.
    GLuint compile(GLenum type, const char* source)
    {
        GLuint shader = glCreateShader(type);
        glShaderSource(shader, 1, &source, nullptr);
        glCompileShader(shader);
        GLint ok = 0;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[4096] { };
            glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
            glDeleteShader(shader);
            throw std::runtime_error(log);
        }
        return shader;
    }

    /// @brief Own a linked program and its uniform cache.
    /// @details The creating context must remain current while using or destroying the program.
    class Program {
    public:
        /// @brief Link vertex and fragment stages.
        /// @details Releases intermediate handles on failure and reports shader diagnostics through
        /// std::runtime_error.
        /// @param vertex Null-terminated vertex shader source.
        /// @param fragment Null-terminated fragment shader source.
        Program(const char* vertex, const char* fragment)
        {
            GLuint program = glCreateProgram();
            try {
                for (auto [type, source] : { std::pair(GL_VERTEX_SHADER, vertex), std::pair(GL_FRAGMENT_SHADER, fragment) }) {
                    GLuint stage = compile(type, source);
                    glAttachShader(program, stage);
                    glDeleteShader(stage);
                }
                glLinkProgram(program);
                GLint ok = 0;
                glGetProgramiv(program, GL_LINK_STATUS, &ok);
                if (!ok) {
                    char log[4096] { };
                    glGetProgramInfoLog(program, sizeof(log), nullptr, log);
                    throw std::runtime_error(log);
                }
                m_name = program;
            } catch (...) {
                glDeleteProgram(program);
                throw;
            }
        }

        /// @brief Release the linked program.
        /// @details Deletes the OpenGL name on the current context.
        ~Program() { glDeleteProgram(m_name); }

        /// @brief Disallow program copying.
        /// @details One wrapper owns the linked program name.
        /// @param other Source that would share the handle.
        Program(const Program& other) = delete;

        /// @brief Disallow program copy assignment.
        /// @details Copying would duplicate ownership of the GL name.
        /// @param other Proposed source program.
        /// @return No result is available because assignment is deleted.
        Program& operator=(const Program& other) = delete;

        /// @brief Activate the linked program.
        /// @details Subsequent uniform updates and draws use this program until another is bound.
        void use() const { glUseProgram(m_name); }

        /// @brief Look up a uniform location.
        /// @details Queries the driver once per name and caches inactive locations as well.
        /// @param key Uniform name in the linked shaders.
        /// @return Uniform location or negative one for an inactive name.
        GLint location(const std::string& key)
        {
            auto [it, added] = m_locations.try_emplace(key);
            if (added)
                it->second = glGetUniformLocation(m_name, key.c_str());
            return it->second;
        }

        /// @brief Upload a matrix uniform.
        /// @details The current program receives one column-major matrix without transposition.
        /// @param key Shader uniform name.
        /// @param matrix Matrix to upload.
        void set(const std::string& key, const glm::mat4& matrix) { glUniformMatrix4fv(location(key), 1, GL_FALSE, glm::value_ptr(matrix)); }

        /// @brief Upload a vector uniform.
        /// @details Writes the three components to the currently bound program.
        /// @param key Shader uniform name.
        /// @param value Vector to upload.
        void set(const std::string& key, glm::vec3 value) { glUniform3fv(location(key), 1, glm::value_ptr(value)); }

    private:
        GLuint m_name; ///< Owned linked program name.
        std::map<std::string, GLint> m_locations; ///< Cached locations including inactive uniforms.
    };

    /// @brief Own a GPU copy of a shared mesh.
    /// @details Precomputes opaque ranges and translucent triangle centres once per upload.
    class Geometry {
    public:
        /// @brief Index a translucent triangle for sorting.
        /// @details The same object-space centre can be transformed independently for each draw instance.
        struct Triangle {
            GLint first; ///< First vertex offset in the buffer.
            glm::vec3 centre; ///< Average object-space position of the three corners.
        };

        /// @brief Upload and classify a mesh.
        /// @details Partitions fully opaque runs, records partly visible triangles and skips fully
        /// transparent faces.
        /// @param mesh Non-null CPU mesh borrowed for upload.
        explicit Geometry(const Mesh& mesh)
        {
            // Partition once on upload. An all-opaque mesh keeps its single draw.
            GLsizei count = static_cast<GLsizei>(mesh->size());
            GLint begin = 0;
            for (GLint i = 0; i + 2 < count; i += 3) {
                const Vertex& a = (*mesh)[i];
                const Vertex& b = (*mesh)[i + 1];
                const Vertex& c = (*mesh)[i + 2];
                if (a.opacity == 1 && b.opacity == 1 && c.opacity == 1)
                    continue;
                if (i > begin)
                    m_opaque.emplace_back(begin, i - begin);
                begin = i + 3;
                if (a.opacity > 0 || b.opacity > 0 || c.opacity > 0)
                    m_translucent.push_back({ i, (a.position + b.position + c.position) / 3.f });
            }
            if (count > begin)
                m_opaque.emplace_back(begin, count - begin);

            glGenVertexArrays(1, &m_array);
            glGenBuffers(1, &m_buffer);
            glBindVertexArray(m_array);
            glBindBuffer(GL_ARRAY_BUFFER, m_buffer);
            glBufferData(GL_ARRAY_BUFFER, count * sizeof(Vertex), mesh->data(), GL_STATIC_DRAW);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, normal)));
            glEnableVertexAttribArray(2);
            glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, tint)));
            glEnableVertexAttribArray(3);
            glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, unlit)));
            glEnableVertexAttribArray(4);
            glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, opacity)));
            glBindBuffer(GL_ARRAY_BUFFER, 0);
        }

        /// @brief Disallow geometry copying.
        /// @details The vertex array and buffer have one owner.
        /// @param other Proposed source geometry.
        Geometry(const Geometry& other) = delete;

        /// @brief Disallow geometry copy assignment.
        /// @details Copying the OpenGL handles would duplicate deletion responsibility.
        /// @param other Proposed source geometry.
        /// @return No result is available because assignment is deleted.
        Geometry& operator=(const Geometry& other) = delete;

        /// @brief Release uploaded geometry.
        /// @details Deletes the vertex array and buffer on the owning context.
        ~Geometry()
        {
            glDeleteBuffers(1, &m_buffer);
            glDeleteVertexArrays(1, &m_array);
        }

        /// @brief Bind vertex attributes for drawing.
        /// @details Selects the uploaded vertex array on the current context.
        void bind() const { glBindVertexArray(m_array); }

        /// @brief Submit the opaque ranges.
        /// @details Requires this geometry’s array and the instance uniforms to be bound first.
        void drawOpaque() const
        {
            for (auto [first, count] : m_opaque)
                glDrawArrays(GL_TRIANGLES, first, count);
        }

        /// @brief Expose triangles requiring blending.
        /// @details Centres stay in object space until an instance supplies its transform.
        /// @return Read-only list owned by this geometry.
        const std::vector<Triangle>& translucent() const { return m_translucent; }

    private:
        std::vector<std::pair<GLint, GLsizei>> m_opaque; ///< Opaque runs as first vertex and count.
        std::vector<Triangle> m_translucent; ///< Visible triangles requiring blending.
        GLuint m_array; ///< Vertex array name.
        GLuint m_buffer; ///< Interleaved vertex buffer name.
    };
}

/// @brief Manage context-local renderer resources.
/// @details Keeps OpenGL types, shader programs and mesh caches inside the graphics implementation.
struct Renderer::Impl {
    /// Fullscreen fill and optional analytic grid.
    Program background { Shader::backgroundVertex, Shader::backgroundFragment };
    /// Shared lighting and object identity for both geometry passes.
    Program material { Shader::meshVertex, Shader::meshFragment };
    /// Weak ownership permits collection after the last snapshot expires.
    std::map<std::weak_ptr<const std::vector<Vertex>>, Geometry, std::owner_less<>> cache;
    /// Core profile requires a bound VAO even for generated fullscreen vertices.
    GLuint emptyArray;
    /// Offscreen framebuffer shared by colour and picking.
    GLuint target;
    /// RGBA8 display texture followed by R32UI identity.
    GLuint colors[2];
    /// Shared 24-bit depth attachment.
    GLuint depth;
    /// Allocated width in device pixels.
    int width { 0 };
    /// Allocated height in device pixels.
    int height { 0 };

    /// @brief Allocate renderer object names.
    /// @details Initializes the fullscreen array and offscreen targets before the first resize.
    Impl()
    {
        glGenVertexArrays(1, &emptyArray);
        glGenFramebuffers(1, &target);
        glGenTextures(2, colors);
        glGenRenderbuffers(1, &depth);
    }

    /// @brief Release context-local targets.
    /// @details Deletes the framebuffer, attachments and fullscreen array while the context is current.
    ~Impl()
    {
        glDeleteVertexArrays(1, &emptyArray);
        glDeleteFramebuffers(1, &target);
        glDeleteTextures(2, colors);
        glDeleteRenderbuffers(1, &depth);
    }

    /// @brief Bind and resize the offscreen framebuffer.
    /// @details Colour and identity share depth testing. Rejects empty dimensions and throws on incomplete
    /// framebuffer allocation.
    /// @param w Requested width in device pixels.
    /// @param h Requested height in device pixels.
    void bind(int w, int h)
    {
        if (w <= 0 || h <= 0)
            throw std::invalid_argument("Empty viewport");
        glBindFramebuffer(GL_FRAMEBUFFER, target);
        if (w == width && h == height)
            return;
        GLenum buffers[] { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };
        for (int i = 0; i < 2; ++i) {
            glBindTexture(GL_TEXTURE_2D, colors[i]);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, i ? GL_NEAREST : GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, i ? GL_NEAREST : GL_LINEAR);
            glTexImage2D(GL_TEXTURE_2D, 0, i ? GL_R32UI : GL_RGBA8, w, h, 0, i ? GL_RED_INTEGER : GL_RGBA, i ? GL_UNSIGNED_INT : GL_UNSIGNED_BYTE, nullptr);
            glFramebufferTexture2D(GL_FRAMEBUFFER, buffers[i], GL_TEXTURE_2D, colors[i], 0);
        }
        glBindTexture(GL_TEXTURE_2D, 0);
        glBindRenderbuffer(GL_RENDERBUFFER, depth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
        glDrawBuffers(2, buffers);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Cannot allocate viewport framebuffer");
        width = w;
        height = h;
    }

    /// @brief Prepare one surface for drawing.
    /// @details Binds the instance transform, material, picking ID and vertex array.
    /// @param item Material and transformation snapshot.
    /// @param geometry Uploaded mesh for this instance.
    void bindSurface(const Draw& item, const Geometry& geometry)
    {
        material.set("model", item.model);
        material.set("albedo", item.surface.color);
        glUniform1f(material.location("metallic"), item.surface.metallic);
        glUniform1f(material.location("roughness"), item.surface.roughness);
        glUniform1ui(material.location("id"), item.id);
        geometry.bind();
    }

    /// @brief Draw opaque and blended surfaces.
    /// @details Sorts translucent triangles across all instances by camera-space depth and blends only the
    /// colour attachment.
    /// @param frame Scene containing visible draws.
    /// @param view World-to-eye transform for depth ordering.
    void drawSurfaces(const Frame& frame, const glm::mat4& view)
    {
        /// @brief Schedule a single translucent triangle.
        /// @details Stores the instance and GPU geometry alongside the eye-space depth for a stable
        /// back-to-front sort.
        struct Layer {
            float z;
            const Draw* item;
            const Geometry* geometry;
            GLint first;
        };
        std::vector<Layer> layers;
        for (const Draw& item : frame.draws) {
            const Mesh& mesh = item.surface.mesh;
            if (!mesh)
                continue;
            const Geometry& geometry = cache.try_emplace(mesh, mesh).first->second;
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
        glEnablei(GL_BLEND, 0);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        const Draw* bound = nullptr;
        for (const Layer& layer : layers) {
            if (bound != layer.item) {
                bindSurface(*layer.item, *layer.geometry);
                bound = layer.item;
            }
            glDrawArrays(GL_TRIANGLES, layer.first, 3);
        }
        glDisablei(GL_BLEND, 0);
    }

    /// @brief Render into the bound target.
    /// @details Evicts expired meshes and draws the background before lighting the scene and writing picking
    /// IDs.
    /// @param frame Snapshot supplying camera, lights and surfaces.
    /// @param grid Draw the editor grid behind geometry.
    /// @param selected Entity to highlight, or zero for none.
    void draw(const Frame& frame, bool grid, Id selected)
    {
        std::erase_if(cache, [](const decltype(cache)::value_type& entry) { return entry.first.expired(); });
        glm::mat4 view = frame.view.view();
        glm::mat4 vp = frame.view.projection(float(width) / height) * view;
        glViewport(0, 0, width, height);
        glDisable(GL_BLEND);
        glDisable(GL_CULL_FACE);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glClear(GL_DEPTH_BUFFER_BIT);
        background.use();
        background.set("inverseVP", glm::inverse(vp));
        glUniform1i(background.location("showGrid"), grid);
        glBindVertexArray(emptyArray);
        glDrawArrays(GL_TRIANGLES, 0, 3);

        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        material.use();
        material.set("vp", vp);
        material.set("eye", frame.view.eye);
        glUniform1ui(material.location("selected"), selected);
        int count = static_cast<int>(std::min<size_t>(8, frame.lights.size()));
        glUniform1i(material.location("lightCount"), count);
        for (int i = 0; i < count; ++i) {
            const PointLight& light = frame.lights[i];
            material.set("positions[" + std::to_string(i) + "]", light.position);
            material.set("energies[" + std::to_string(i) + "]", light.light.color * light.light.intensity);
        }
        drawSurfaces(frame, view);
        glBindVertexArray(0);
        glUseProgram(0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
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
        if (x < 0 || y < 0 || x >= width || y >= height)
            return;
        glBindFramebuffer(GL_READ_FRAMEBUFFER, target);
        glReadBuffer(identity ? GL_COLOR_ATTACHMENT1 : GL_COLOR_ATTACHMENT0);
        glReadPixels(x, height - 1 - y, 1, 1, identity ? GL_RED_INTEGER : GL_RGBA, identity ? GL_UNSIGNED_INT : GL_UNSIGNED_BYTE, result);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    }
};

Renderer::Renderer()
    : m_impl(std::make_unique<Impl>())
{
}

Renderer::~Renderer() = default;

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
