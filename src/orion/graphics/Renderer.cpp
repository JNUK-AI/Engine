#include "Shaders.h"
#include <orion/Renderer.h>
#define GL_GLEXT_PROTOTYPES
#include <GL/glcorearb.h>
#include <algorithm>
#include <array>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <type_traits>

namespace orion::graphics {
namespace {
    /// @brief Compare an OpenGL extension name with an ASCII identifier.
    /// @details Compare bytes up to the first terminator and reject partial matches.
    /// @param name Null-terminated bytes borrowed from the active context, or null on error.
    /// @param expected Exact extension identifier.
    /// @return Whether both names match in full.
    bool matchesExtension(const GLubyte* name, std::string_view expected)
    {
        if (!name)
            return false;
        for (const char character : expected) {
            if (!*name || *name != static_cast<GLubyte>(character))
                return false;
            ++name;
        }
        return *name == 0;
    }

    /// @brief Check a feature promoted to core in OpenGL 4.x.
    /// @details Older contexts may provide the equivalent ARB extension.
    /// @param minor First supporting minor version in the 4.x series.
    /// @param extension Exact extension identifier.
    /// @return Whether the active context supports the feature.
    bool supportsFeature(GLint minor, std::string_view extension)
    {
        GLint major, version, count;
        glGetIntegerv(GL_MAJOR_VERSION, &major);
        glGetIntegerv(GL_MINOR_VERSION, &version);
        if (major > 4 || (major == 4 && version >= minor))
            return true;
        glGetIntegerv(GL_NUM_EXTENSIONS, &count);
        for (int i = 0; i < count; ++i) {
            if (matchesExtension(glGetStringi(GL_EXTENSIONS, i), extension))
                return true;
        }
        return false;
    }

    /// @brief Share replacement coverage across all geometry passes.
    /// @details Without clip control, keep conventional clipping but derive
    /// reciprocal depth directly from fragment W before precision is lost.
    /// @param source GLSL starting with a version line.
    /// @param native Whether zero-to-one clipping is available.
    /// @return Shader source for compilation.
    std::string geometryFragment(std::string source, bool native)
    {
        if (!native)
            source.insert(source.find('\n') + 1, "#define CAMERA_NEAR " + std::to_string(View::nearPlane) + "\n");
        source.insert(source.find("void main()"), coverageTest);
        return source;
    }

    /// @brief Select reversed camera depth for the duration of the camera passes.
    /// @details Shadows and subsequent desktop draws use conventional OpenGL
    /// clipping, depth comparison and clear values, even after an exception.
    struct CameraDepth {
        bool native; ///< Context supports zero-to-one clipping.

        /// @brief Clear to the farthest value and accept closer fragments.
        /// @details Zero-to-one clipping avoids cancellation in the viewport transform.
        /// @param supported Whether glClipControl is available.
        explicit CameraDepth(bool supported)
            : native(supported)
        {
            if (native)
                glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);
            glClearDepth(0);
            glDepthFunc(GL_GREATER);
        }

        /// @brief Restore the renderer's conventional depth state.
        /// @details The creating context must still be current.
        ~CameraDepth()
        {
            if (native)
                glClipControl(GL_LOWER_LEFT, GL_NEGATIVE_ONE_TO_ONE);
            glDepthRange(0, 1);
            glClearDepth(1);
            glDepthFunc(GL_LESS);
        }

        /// @brief Disable copy construction.
        /// @details Only the original scope restores the depth state.
        /// @param other Source object.
        CameraDepth(const CameraDepth& other) = delete;
        /// @brief Disable copy assignment.
        /// @details Only the original scope restores the depth state.
        /// @param other Source object.
        /// @return No result because assignment is deleted.
        CameraDepth& operator=(const CameraDepth& other) = delete;
        /// @brief Disable move construction.
        /// @details Only the original scope restores the depth state.
        /// @param other Source object.
        CameraDepth(CameraDepth&& other) = delete;
        /// @brief Disable move assignment.
        /// @details Only the original scope restores the depth state.
        /// @param other Source object.
        /// @return No result because assignment is deleted.
        CameraDepth& operator=(CameraDepth&& other) = delete;
    };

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

        /// @brief Disable move construction.
        /// @details The linked program belongs to one OpenGL context.
        /// @param other Source object.
        Program(Program&& other) = delete;
        /// @brief Disable move assignment.
        /// @details The linked program belongs to one OpenGL context.
        /// @param other Source object.
        /// @return No result because assignment is deleted.
        Program& operator=(Program&& other) = delete;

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

    /// @brief Cache one array of repeating material tiles on the current context.
    /// @details Adjacent slices hold colour and response. Independent mip chains keep
    /// unrelated finishes from bleeding into each other as the camera recedes.
    struct DetailTexture {
        GLuint name { 0 }; ///< Array texture owned by this upload.
        GLuint probes { 0 }; ///< Six rectangular projections per lighting box.

        /// @brief Upload interiors.
        /// @details Upload ceiling blends before the optional daylight layers.
        /// @param maps Surface texture and lighting data.
        void uploadInteriors(const DetailMaps& maps)
        {
            if (!maps.interiors.empty()) {
                int edge = maps.interiors.front().resolution;
                glGenTextures(1, &probes);
                glBindTexture(GL_TEXTURE_2D_ARRAY, probes);
                size_t litRooms = std::ranges::count_if(maps.interiors, [](const Interior& room) { return !room.daylight.empty(); });
                bool blend = std::ranges::any_of(maps.interiors, [](const Interior& room) { return !room.ceilingBlend.empty(); });
                glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, blend ? GL_RGBA16F : GL_RGB16F, edge, edge, 6 * (maps.interiors.size() + litRooms), 0, GL_RGB, GL_FLOAT, nullptr);
                int face = 0;
                for (const Interior& room : maps.interiors) {
                    glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, face, edge, edge, 6, GL_RGB, GL_FLOAT, room.faces.data());
                    if (!room.ceilingBlend.empty()) {
                        // Alpha stores the normalized start height. Ordinary RGB uploads
                        // supply one, preserving a hard boundary for unmarked rooms.
                        std::vector<glm::vec4> ceiling;
                        ceiling.reserve(room.ceilingBlend.size());
                        for (size_t i = 0; i < room.ceilingBlend.size(); ++i)
                            ceiling.emplace_back(room.faces[3 * edge * edge + i], 1.f - room.ceilingBlend[i]);
                        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, face + 3, edge, edge, 1, GL_RGBA, GL_FLOAT, ceiling.data());
                    }
                    face += 6;
                }
                // Append transfer maps after the static cubemaps. Animation only changes a uniform.
                for (const Interior& room : maps.interiors) {
                    if (room.daylight.empty())
                        continue;
                    glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, face, edge, edge, 6, GL_RGB, GL_FLOAT, room.daylight.data());
                    face += 6;
                }
                glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
                glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
                glBindTexture(GL_TEXTURE_2D_ARRAY, name);
            }
        }

        /// @brief Upload all layers once and generate their mipmaps.
        /// @details Reject dimensions beyond the device limits before allocating storage.
        /// @param maps Validated images borrowed for the upload.
        explicit DetailTexture(const DetailMaps& maps)
        {
            maps.validate();
            GLint limit, depth;
            glGetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
            glGetIntegerv(GL_MAX_ARRAY_TEXTURE_LAYERS, &depth);
            if (maps.size > limit || maps.layers.size() > size_t(depth / 2))
                throw std::runtime_error("Detail maps exceed the device texture limits");
            glGenTextures(1, &name);
            glBindTexture(GL_TEXTURE_2D_ARRAY, name);
            glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, maps.size, maps.size, 2 * maps.layers.size(), 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            int slice = 0;
            for (const DetailLayer& layer : maps.layers) {
                for (const std::vector<glm::u8vec4>* image : { &layer.colour, &layer.response })
                    glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, slice++, maps.size, maps.size, 1, GL_RGBA, GL_UNSIGNED_BYTE, image->data());
            }
            glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            uploadInteriors(maps);
            // Preserve cross-grain detail at shallow viewing angles when supported.
            GLint extensions;
            glGetIntegerv(GL_NUM_EXTENSIONS, &extensions);
            for (int i = 0; i < extensions; ++i) {
                const GLubyte* extension = glGetStringi(GL_EXTENSIONS, i);
                if (matchesExtension(extension, "GL_EXT_texture_filter_anisotropic") || matchesExtension(extension, "GL_ARB_texture_filter_anisotropic")) {
                    GLfloat maximum;
                    glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &maximum);
                    glTexParameterf(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_ANISOTROPY, std::min(4.f, maximum));
                    break;
                }
            }
        }

        /// @brief Release the texture array.
        /// @details Runs on the owning graphics context.
        ~DetailTexture()
        {
            glDeleteTextures(1, &probes);
            glDeleteTextures(1, &name);
        }

        /// @brief Prevent shared ownership of an OpenGL name.
        /// @details Only the cache entry may delete the texture.
        /// @param other Texture that would be duplicated.
        DetailTexture(const DetailTexture& other) = delete;

        /// @brief Prevent overwriting a live texture name.
        /// @details Cache entries remain in place until eviction.
        /// @param other Texture that would be duplicated.
        /// @return No result because assignment is deleted.
        DetailTexture& operator=(const DetailTexture& other) = delete;

        /// @brief Disable move construction.
        /// @details Only the original owner may delete the texture names.
        /// @param other Source object.
        DetailTexture(DetailTexture&& other) = delete;
        /// @brief Disable move assignment.
        /// @details Only the original owner may delete the texture names.
        /// @param other Source object.
        /// @return No result because assignment is deleted.
        DetailTexture& operator=(DetailTexture&& other) = delete;
    };

    /// @brief Own a GPU copy of a shared mesh.
    /// @details Precomputes opaque ranges, solid bounds and translucent triangle centres once per upload.
    class Geometry {
    public:
        /// @brief Index a translucent triangle for sorting.
        /// @details The same object-space centre can be transformed independently for each draw instance.
        struct Triangle {
            GLint first; ///< First vertex offset in the buffer.
            glm::vec3 centre; ///< Average object-space position of the three corners.
        };

        /// @brief Include caster.
        /// @details Extend bounds for contiguous batches of lit triangles.
        /// @param a First operand.
        /// @param b Second operand.
        /// @param c Input c.
        /// @param i Current index.
        void includeCaster(const Vertex& a, const Vertex& b, const Vertex& c, const GLint& i)
        {
            // Fully unlit triangles can form a sky enclosure around the whole scene.
            if (a.unlit < 1 || b.unlit < 1 || c.unlit < 1) {
                m_low = glm::min(m_low, glm::min(a.position, glm::min(b.position, c.position)));
                m_high = glm::max(m_high, glm::max(a.position, glm::max(b.position, c.position)));
                // Bound contiguous batches separately so one nearby fitting
                // does not submit the entire building to every shadow face.
                if (m_solid.empty() || m_solid.back().first + m_solid.back().count != i || m_solid.back().count >= 768)
                    m_solid.push_back({ i, 0, a.position, a.position });
                Batch& batch = m_solid.back();
                batch.count += 3;
                batch.low = glm::min(batch.low, glm::min(a.position, glm::min(b.position, c.position)));
                batch.high = glm::max(batch.high, glm::max(a.position, glm::max(b.position, c.position)));
            }
        }

        /// @brief Configure one vertex input on the bound array.
        /// @details Interleaved arrays share binding zero. On OpenGL 3.3 each
        /// attribute starts at byte zero in a dedicated, tightly packed stream.
        /// @tparam T Storage type of the vertex member.
        /// @param mesh Source vertices for the separate streams.
        /// @param location Shader input location.
        /// @param components Scalar values per input.
        /// @param field Member copied for contexts without separate binding.
        /// @param offset Byte displacement within an interleaved vertex.
        template <typename T>
        void attribute(const Mesh& mesh, GLuint location, GLint components, T Vertex::* field, GLuint offset) const
        {
            glEnableVertexAttribArray(location);
            if (m_interleaved) {
                glVertexAttribBinding(location, 0);
                if constexpr (std::is_same_v<T, std::uint32_t>)
                    glVertexAttribIFormat(location, components, GL_UNSIGNED_INT, offset);
                else
                    glVertexAttribFormat(location, components, GL_FLOAT, GL_FALSE, offset);
                return;
            }
            std::vector<T> stream;
            stream.reserve(mesh->size());
            for (const Vertex& vertex : *mesh)
                stream.push_back(vertex.*field);
            glBindBuffer(GL_ARRAY_BUFFER, m_buffers[location]);
            glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(stream.size() * sizeof(T)), stream.data(), GL_STATIC_DRAW);
            if constexpr (std::is_same_v<T, std::uint32_t>)
                glVertexAttribIPointer(location, components, GL_UNSIGNED_INT, sizeof(T), nullptr);
            else
                glVertexAttribPointer(location, components, GL_FLOAT, GL_FALSE, sizeof(T), nullptr);
        }

        /// @brief Upload and bind the mesh vertex inputs.
        /// @details The bound vertex array retains the buffer associations.
        /// @param mesh Immutable geometry borrowed during upload.
        void uploadVertices(const Mesh& mesh)
        {
            glGenVertexArrays(1, &m_array);
            glGenBuffers(m_interleaved ? 1 : GLsizei(m_buffers.size()), m_buffers.data());
            glBindVertexArray(m_array);
            if (m_interleaved) {
                glBindBuffer(GL_ARRAY_BUFFER, m_buffers[0]);
                glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(mesh->size() * sizeof(Vertex)), mesh->data(), GL_STATIC_DRAW);
                glBindVertexBuffer(0, m_buffers[0], 0, sizeof(Vertex));
            }
            attribute(mesh, 0, 3, &Vertex::position, offsetof(Vertex, position));
            attribute(mesh, 1, 3, &Vertex::normal, offsetof(Vertex, normal));
            attribute(mesh, 2, 3, &Vertex::tint, offsetof(Vertex, tint));
            attribute(mesh, 3, 1, &Vertex::unlit, offsetof(Vertex, unlit));
            attribute(mesh, 4, 1, &Vertex::opacity, offsetof(Vertex, opacity));
            attribute(mesh, 5, 2, &Vertex::uv, offsetof(Vertex, uv));
            attribute(mesh, 6, 1, &Vertex::detail, offsetof(Vertex, detail));
            attribute(mesh, 7, 1, &Vertex::retroreflection, offsetof(Vertex, retroreflection));
            attribute(mesh, 8, 1, &Vertex::switched, offsetof(Vertex, switched));
            glBindBuffer(GL_ARRAY_BUFFER, 0);
        }

        /// @brief Release the vertex array and its streams.
        /// @details Unused buffer names stay zero and OpenGL ignores them.
        void releaseBuffers()
        {
            glDeleteBuffers(GLsizei(m_buffers.size()), m_buffers.data());
            glDeleteVertexArrays(1, &m_array);
        }

        /// @brief Upload and classify a mesh.
        /// @details Partitions fully opaque runs, records partly visible triangles and skips fully
        /// transparent faces.
        /// @param mesh Non-null CPU mesh borrowed for upload.
        /// @param separateBinding Whether this context accepts numeric vertex offsets.
        Geometry(const Mesh& mesh, bool separateBinding)
            : m_interleaved(separateBinding)
        {
            // Partition once on upload. An all-opaque mesh keeps its single draw.
            GLsizei count = static_cast<GLsizei>(mesh->size());
            GLint begin = 0;
            for (GLint i = 0; i + 2 < count; i += 3) {
                const Vertex& a = (*mesh)[i];
                const Vertex& b = (*mesh)[i + 1];
                const Vertex& c = (*mesh)[i + 2];
                if (a.opacity == 1 && b.opacity == 1 && c.opacity == 1) {
                    includeCaster(a, b, c, i);
                    continue;
                }
                if (i > begin)
                    m_opaque.emplace_back(begin, i - begin);
                begin = i + 3;
                if (a.opacity > 0 || b.opacity > 0 || c.opacity > 0)
                    m_translucent.push_back({ i, (a.position + b.position + c.position) / 3.f });
            }
            if (count > begin)
                m_opaque.emplace_back(begin, count - begin);

            try {
                uploadVertices(mesh);
            } catch (...) {
                releaseBuffers();
                throw;
            }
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

        /// @brief Disable move construction.
        /// @details The cache owns the vertex array and its streams.
        /// @param other Source object.
        Geometry(Geometry&& other) = delete;
        /// @brief Disable move assignment.
        /// @details The cache owns the vertex array and its streams.
        /// @param other Source object.
        /// @return No result because assignment is deleted.
        Geometry& operator=(Geometry&& other) = delete;

        /// @brief Release uploaded geometry.
        /// @details Deletes the vertex array and buffer on the owning context.
        ~Geometry()
        {
            releaseBuffers();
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

        /// @brief Check for lighting geometry.
        /// @details Glass and entirely unlit triangles are excluded from the visibility passes.
        /// @return True if any opaque triangle interacts with lighting.
        bool casts() const { return !m_solid.empty(); }

        /// @brief Test the solid bounds against one light's clip volume.
        /// @details Pull the six clip planes into mesh space so rotations, shear and nonuniform
        /// scale need no special cases. Reject only if the most positive corner is outside.
        /// @param lightModel Object-to-clip matrix also used by the depth shader.
        /// @param reach Maximum wind displacement per axis in local metres.
        /// @return True if the solid mesh could contribute depth to this view.
        bool intersects(const glm::mat4& lightModel, glm::vec3 reach) const
        {
            return visible(lightModel, m_low - reach, m_high + reach);
        }

        /// @brief Cull one axis-aligned batch against a light projection.
        /// @details Retain batches intersecting the numerical margin of a clip plane.
        /// @param lightModel Local coordinates to light clip space.
        /// @param low Local minimum corner.
        /// @param high Local maximum corner.
        /// @return True unless a plane excludes the complete batch.
        static bool visible(const glm::mat4& lightModel, glm::vec3 low, glm::vec3 high)
        {
            glm::mat4 rows = glm::transpose(lightModel);
            glm::vec4 magnitude(glm::max(glm::abs(low), glm::abs(high)), 1);
            for (int axis = 0; axis < 3; ++axis) {
                // Allow for rounding in both clip coordinates near shared edges.
                float margin = 8 * std::numeric_limits<float>::epsilon()
                    * glm::dot(glm::abs(rows[3]) + glm::abs(rows[axis]), magnitude);
                for (float sign : { -1.f, 1.f }) {
                    glm::vec4 plane = rows[3] + sign * rows[axis];
                    glm::vec3 corner = glm::mix(low, high, glm::greaterThan(glm::vec3(plane), glm::vec3(0)));
                    if (glm::dot(plane, glm::vec4(corner, 1)) < -margin)
                        return false;
                }
            }
            return true;
        }

        /// @brief Submit solid triangles for visibility testing.
        /// @details Requires this geometry's array and the light or camera transform to be bound.
        /// @param projection Optional light projection for per-batch rejection, borrowed for this draw.
        /// @param reach Maximum foliage excursion along local axes in metres.
        void drawSolid(const glm::mat4* projection = nullptr, glm::vec3 reach = { }) const
        {
            for (const Batch& batch : m_solid)
                if (!projection || visible(*projection, batch.low - reach, batch.high + reach))
                    glDrawArrays(GL_TRIANGLES, batch.first, batch.count);
        }

        /// @brief Expose triangles requiring blending.
        /// @details Centres stay in object space until an instance supplies its transform.
        /// @return Read-only list owned by this geometry.
        const std::vector<Triangle>& translucent() const { return m_translucent; }

    private:
        std::vector<std::pair<GLint, GLsizei>> m_opaque; ///< Opaque runs as first vertex and count.
        /// @brief Track a bounded consecutive run of shadow casters.
        /// @details Vertex offsets and bounds refer to the immutable mesh.
        struct Batch {
            GLint first; ///< First vertex in the shared buffer.
            GLsizei count; ///< Number of consecutive solid vertices.
            glm::vec3 low; ///< Minimum local corner in metres.
            glm::vec3 high; ///< Maximum local corner in metres.
        };
        std::vector<Batch> m_solid; ///< Opaque runs excluding fully unlit faces.
        glm::vec3 m_low { std::numeric_limits<float>::max() }; ///< Minimum solid coordinates in mesh space.
        glm::vec3 m_high { std::numeric_limits<float>::lowest() }; ///< Maximum solid coordinates in mesh space.
        std::vector<Triangle> m_translucent; ///< Visible triangles requiring blending.
        GLuint m_array; ///< Vertex array name.
        std::array<GLuint, 9> m_buffers { }; ///< Shared vertex storage or one buffer per attribute.
        bool m_interleaved; ///< Use a single binding with numeric member offsets.
    };

    /// @brief Validate the framebuffer under construction.
    /// @details Throws std::runtime_error on an incomplete set of attachments.
    /// @param name Diagnostic name of the current framebuffer.
    void checkTarget(const char* name)
    {
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error(std::string("Cannot allocate ") + name + " framebuffer");
    }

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
            for (GLenum parameter : { GL_MAX_SAMPLES, GL_MAX_COLOR_TEXTURE_SAMPLES, GL_MAX_INTEGER_SAMPLES, GL_MAX_DEPTH_TEXTURE_SAMPLES }) {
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
            constexpr glm::vec2 points[] { { .25f, .25f }, { .75f, .75f }, { .75f, .25f }, { .25f, .75f },
                { .5f, .125f }, { .5f, .875f }, { .125f, .5f }, { .875f, .5f } };
            for (int i = 0; i < samples; ++i) {
                float best = std::numeric_limits<float>::max();
                for (int j = 0; j < storage; ++j) {
                    if (std::find(indices.begin(), indices.begin() + i, j) != indices.begin() + i)
                        continue;
                    glm::vec2 position;
                    glGetMultisamplefv(GL_SAMPLE_POSITION, j, glm::value_ptr(position));
                    glm::vec2 delta = position - points[i];
                    float distance = glm::dot(delta, delta);
                    if (distance < best) {
                        best = distance;
                        indices[i] = j;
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
            mask = 0;
            if (storage > samples && storage <= 32) {
                for (int i = 0; i < samples; ++i)
                    mask |= 1u << indices[i];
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
            if (mask) {
                glSampleMaski(0, mask);
                glEnable(GL_SAMPLE_MASK);
            }
        }

        /// @brief Resolve the scene into the two single-sample output textures.
        /// @details Reads all three attachments with depth testing and blending disabled.
        /// @param destination Framebuffer for display and picking.
        /// @param array Empty vertex array for the fullscreen triangle.
        void finish(GLuint destination, GLuint array)
        {
            if (mask) {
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
    /// @details The renderer defers eviction until both snapshots have been compared.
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
        glm::vec3 reach() const { return glm::abs(glm::vec3(wind.x, 0, wind.y)); }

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
            if (leaves)
                glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
            geometry->bind();
        }
    };

    /// @brief Collect solid instances in entity order.
    /// @details A frame may contain multiple instances of the same geometry.
    using Casters = std::vector<Caster>;

    /// @brief Same caster.
    /// @details Compare every attribute that affects shadow coverage.
    /// @param prior Previous state used for comparison.
    /// @param caster Current shadow caster.
    /// @return Whether the cached geometry and shadow parameters still match.
    static bool sameCaster(const Caster& prior, const Caster& caster)
    {
        return (prior.geometry == caster.geometry && prior.model == caster.model && prior.wind == caster.wind && prior.leaves == caster.leaves && prior.texture == caster.texture && prior.foliageFade == caster.foliageFade && prior.coverageBand == caster.coverageBand);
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
        auto old = previous.begin();
        for (const Caster& caster : current) {
            while (old != previous.end() && old->id < caster.id)
                changes.push_back(*old++);
            if (old != previous.end() && old->id == caster.id) {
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
        return std::ranges::any_of(changes, [&](const Caster& caster) {
            return caster.geometry->intersects(matrix * caster.model, caster.reach());
        });
    }

    /// @brief Manage directional and point-light shadows for a single rendering context.
    /// @details Both kinds of light share a depth shader, framebuffer and solid geometry.
    /// The camera affects only the directional projections.
    struct ShadowMaps {
        static constexpr int resolution = 1536; ///< Square depth layer width in texels.
        static constexpr glm::vec4 splits { 10, 35, 105, 350 }; ///< Far view depths in metres.
        static constexpr int lampResolution = 512; ///< Texels per side of each point-light face.
        static constexpr int maxLights = 8; ///< Point lights evaluated by the material shader.
        static constexpr int firstUnit = 2; ///< Texture units zero and one hold sunlight and ambient visibility.
        const glm::mat4 lampProjection = glm::perspective(glm::radians(90.f), 1.f, .02f, 2000.f); ///< Cube face frustum in metres.
        std::array<GLuint, maxLights> cubes { }; ///< Depth cubes allocated on demand.
        std::array<glm::vec3, maxLights> origins { }; ///< World-space lamp positions used for the cached cubes.
        int cachedLights { 0 }; ///< Valid leading slots from the last frame with solid geometry.
        const glm::vec3 sun = glm::normalize(glm::vec3(.5f, .9f, .4f)); ///< Direction towards the sun.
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
            glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, resolution, resolution, 4, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
            configureDepth(GL_TEXTURE_2D_ARRAY);
            glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        }

        /// @brief Allocate the depth faces for one lamp.
        /// @details The texture is retained for reuse until the renderer is destroyed.
        /// @param index Unallocated slot in the point-light array.
        void allocateCube(int index)
        {
            glGenTextures(1, &cubes[index]);
            glBindTexture(GL_TEXTURE_CUBE_MAP, cubes[index]);
            for (int face = 0; face < 6; ++face)
                glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 0, GL_DEPTH_COMPONENT24, lampResolution, lampResolution, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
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
                if (origins[i] == lights[i].position)
                    continue;
                for (int j = 0; j < cachedLights; ++j) {
                    if (origins[j] == lights[i].position && (j >= count || origins[j] != lights[j].position)) {
                        std::swap(origins[i], origins[j]);
                        std::swap(cubes[i], cubes[j]);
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
        /// @param changes Old and new instances that may affect stationary lamps.
        void updateLamps(const std::vector<PointLight>& lights, int count, const Casters& casters, const Casters& changes)
        {
            constexpr glm::vec3 x(1, 0, 0), y(0, 1, 0), z(0, 0, 1);
            constexpr glm::vec3 directions[] { x, -x, y, -y, z, -z };
            constexpr glm::vec3 up[] { -y, -y, z, -z, -y, -y };
            reorderLamps(lights, count);
            glViewport(0, 0, lampResolution, lampResolution);
            for (int i = 0; i < count; ++i) {
                glm::vec3 origin = lights[i].position;
                bool stationary = i < cachedLights && origins[i] == origin;
                if (stationary && changes.empty())
                    continue;
                if (!cubes[i])
                    allocateCube(i);
                for (int face = 0; face < 6; ++face) {
                    glm::mat4 matrix = lampProjection * glm::lookAt(origin, origin + directions[face], up[face]);
                    if (stationary && !needsRedraw(matrix, changes))
                        continue;
                    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, cubes[i], 0);
                    drawDepth(matrix, casters);
                }
                origins[i] = origin;
            }
            cachedLights = count;
        }

        /// @brief Fit a stable orthographic projection to part of the perspective view.
        /// @details Bound the view from the eye through the far corners of this split with a sphere.
        /// Snap in blocks of 64 texels with a guard band so small camera steps reuse the same grid.
        /// Keep extra depth on the sunward side for casters outside the camera frustum.
        /// @param view Frame camera in world space.
        /// @param projection Camera perspective projection for the current viewport.
        /// @param layer Index of the split whose texel width will be updated.
        /// @return World-to-light clip transform.
        glm::mat4 fit(const View& view, const glm::mat4& projection, int layer)
        {
            float farDepth = splits[layer];
            float extent = 1.06f * farDepth * glm::length(glm::vec3(1 / projection[0][0], 1 / projection[1][1], .5f));
            texels[layer] = 2 * extent / resolution;
            glm::vec3 middle = view.eye + glm::normalize(view.target - view.eye) * (.5f * farDepth);
            glm::vec3 centre(basis * glm::vec4(middle, 1));
            glm::vec3 stride(64 * texels[layer], 64 * texels[layer], 128);
            centre = glm::round(centre / stride) * stride;
            return glm::ortho(centre.x - extent, centre.x + extent, centre.y - extent, centre.y + extent,
                       -centre.z - 2048, -centre.z + 2048)
                * basis;
        }

        /// @brief Refresh changed directional layers and lamp cubes.
        /// @details Reuse depth when the projection and the casters within it are unchanged.
        /// @param frame Camera and visible lamps.
        /// @param lights Dynamic lamps followed by nearby fixed shadow casters.
        /// @param projection Perspective transform of the viewport.
        /// @param casters Nonempty sequence of uploaded geometry and object-to-world transforms.
        /// @param previous Solid instances from the preceding frame, empty if no depth was drawn.
        void update(const Frame& frame, const std::vector<PointLight>& lights, const glm::mat4& projection, const Casters& casters, const Casters& previous)
        {
            // An empty frame skips shadow rendering, so no old depth is valid on re-entry.
            Casters changes;
            if (previous.empty())
                cachedLights = 0;
            else
                changes = changedCasters(previous, casters);
            if (!target)
                allocate();
            glBindFramebuffer(GL_FRAMEBUFFER, target);
            glViewport(0, 0, resolution, resolution);
            program.use();
            for (int layer = 0; layer < 4; ++layer) {
                glm::mat4 matrix = fit(frame.view, projection, layer);
                if (!previous.empty() && matrix == matrices[layer] && !needsRedraw(matrix, changes))
                    continue;
                glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, maps, 0, layer);
                drawDepth(matrix, casters);
                matrices[layer] = matrix;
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
            material.set("lampDepth", glm::vec3(.5f - .5f * lampProjection[2][2], .5f * lampProjection[3][2], enabled ? 2.f / lampResolution : 0.f));
            std::array<GLint, maxLights> units;
            for (int i = 0; i < maxLights; ++i) {
                units[i] = firstUnit + i;
                if (enabled && i < cachedLights) {
                    glActiveTexture(GL_TEXTURE0 + units[i]);
                    glBindTexture(GL_TEXTURE_CUBE_MAP, cubes[i]);
                }
            }
            // Even unused cube samplers must not alias a sampler of a different type.
            glUniform1iv(material.location("lampMaps[0]"), maxLights, units.data());
        }
    };
}

/// @brief Manage context-local renderer resources.
/// @details Keeps OpenGL types, shader programs and mesh caches inside the graphics implementation.
struct Renderer::Impl {
    const bool separateBinding = supportsFeature(3, "GL_ARB_vertex_attrib_binding"); ///< Numeric vertex offsets available.
    const bool nativeDepth = supportsFeature(5, "GL_ARB_clip_control"); ///< Native reversed camera projection available.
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
    /// Core profile requires a bound VAO even for generated fullscreen vertices.
    GLuint emptyArray;
    /// Offscreen framebuffer shared by colour and picking.
    GLuint target;
    /// RGBA8 display texture followed by R32UI identity.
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
    /// @details Initializes the fullscreen array and offscreen targets before the first resize.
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
            glTexImage2D(GL_TEXTURE_2D, 0, i ? GL_RG16F : GL_RGBA16F, i ? (w + 1) / 2 : w, i ? (h + 1) / 2 : h, 0, i ? GL_RG : GL_RGBA, GL_FLOAT, nullptr);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, visibilityTextures[i], 0);
            if (!i) {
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
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, i ? GL_NEAREST : GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, i ? GL_NEAREST : GL_LINEAR);
            glTexImage2D(GL_TEXTURE_2D, 0, i ? GL_R32UI : GL_RGBA8, w, h, 0, i ? GL_RED_INTEGER : GL_RGBA, i ? GL_UNSIGNED_INT : GL_UNSIGNED_BYTE, nullptr);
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
        if (w <= 0 || h <= 0)
            throw std::invalid_argument("Empty viewport");
        glActiveTexture(GL_TEXTURE0);
        if (msaa.samples > 1 && (w != width || h != height || msaa.samples != msaa.allocated))
            msaa.allocate(w, h);
        if (w == width && h == height)
            return;
        resizeViewport(w, h);
        resizeVisibility(w, h);
        glBindTexture(GL_TEXTURE_2D, 0);
        width = w;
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
                GLuint leaves = maps ? maps->foliageLayers : 0;
                GLuint texture = leaves ? tiles.try_emplace(maps, *maps).first->second.name : 0;
                current.push_back({ item.id, &geometry, item.model, item.surface.color, leaves, texture, leaves ? item.surface.wind : glm::vec3(0), item.surface.foliageFade, item.coverageBand });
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
            if (texture.probes) {
                glActiveTexture(GL_TEXTURE0 + detailUnit + 1);
                glBindTexture(GL_TEXTURE_2D_ARRAY, texture.probes);
                glActiveTexture(GL_TEXTURE0 + detailUnit);
                int i = 0;
                int transfer = 6 * maps->interiors.size();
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
        glUniform1f(material.location("panoramaSlice"), maps && maps->environment ? float(2 * (maps->environment - 1)) : 0.f);
        glUniform1i(material.location("roomCount"), maps ? maps->interiors.size() : 0);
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
            current = glm::vec3(flow.velocity, flow.phase);
            glUniform3fv(material.location("breakers[0]"), flow.obstacles.size(), glm::value_ptr(flow.obstacles.front()));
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
            } while (i < layers.size() && layers[i].item == first.item);
            bindSurface(*first.item, *first.geometry);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, layerBuffer);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(indices.size() * sizeof(GLuint)), indices.data(), GL_STREAM_DRAW);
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
        std::vector<std::vector<glm::vec4>> cells(64 * 64);
        for (glm::vec3 position : group->positions) {
            glm::vec2 cell = glm::floor(glm::vec2(position.x, position.z) / group->range);
            if (!(glm::abs(cell.x) < 1e7f && glm::abs(cell.y) < 1e7f && std::isfinite(position.y)))
                throw std::invalid_argument("Invalid fixed light position");
            for (int z = int(cell.y) - 1; z <= int(cell.y) + 1; ++z)
                for (int x = int(cell.x) - 1; x <= int(cell.x) + 1; ++x)
                    cells[(z & 63) * 64 + (x & 63)].emplace_back(position, 0);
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
            if (!(group->range > 0 && std::isfinite(group->range) && group->halfAngle >= 1 && group->halfAngle <= 89))
                throw std::invalid_argument("Invalid fixed light profile");
            std::vector<std::vector<glm::vec4>> cells = lightCells(group);
            std::vector<glm::vec4> data(cells.size());
            for (size_t i = 0; i < cells.size(); ++i) {
                data[i] = { float(data.size()), float(cells[i].size()), 0, 0 };
                data.insert(data.end(), cells[i].begin(), cells[i].end());
            }
            GLint limit = 0;
            glGetIntegerv(GL_MAX_TEXTURE_BUFFER_SIZE, &limit);
            if (data.size() > size_t(std::min(limit, 1 << 24)))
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
    static void selectSky(const Frame& frame, Weather& weather, float& hazeDistance, std::shared_ptr<const Downlights>& fixed, std::shared_ptr<const RainField>& field)
    {
        for (const Draw& item : frame.draws) {
            const Surface& surface = item.surface;
            if (!surface.mesh || !surface.details || !surface.details->skyLayer)
                continue;
            Weather sky = surface.weather.value_or(Weather { surface.details->cloudCover });
            if (sky.cloudCover >= weather.cloudCover) {
                weather = sky;
                hazeDistance = surface.details->hazeDistance;
                fixed = sky.lampPower > 0 ? surface.downlights : nullptr;
                field = surface.rainField;
            }
        }
    }

    /// @brief Shadow lights.
    /// @details Fill spare shadow slots with nearby fixed lamps.
    /// @param frame Frame for the current operation.
    /// @param count Input count.
    /// @param fixed Input fixed.
    /// @return Lights ordered by shadow slot.
    static std::vector<PointLight> shadowLights(const Frame& frame, int count, const std::shared_ptr<const Downlights>& fixed)
    {
        std::vector<PointLight> lights(frame.lights.begin(), frame.lights.begin() + count);
        // Only occlusion uses the limited shadow pool. Fade shadows before
        // reassignment without fading the fixture's direct illumination.
        if (fixed && count < ShadowMaps::maxLights) {
            int slots = std::min(4, ShadowMaps::maxLights - count);
            std::vector<std::pair<float, size_t>> nearest(slots + 1, { 85.f, fixed->positions.size() });
            for (size_t i = 0; i < fixed->positions.size(); ++i) {
                float distance = glm::distance(frame.view.eye, fixed->positions[i]);
                if (distance < nearest.back().first) {
                    nearest.back() = { distance, i };
                    std::ranges::sort(nearest);
                }
            }
            for (int i = 0; i < slots; ++i) {
                auto [distance, index] = nearest[i];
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
    void updateDepth(const Frame& frame, const std::vector<PointLight>& lights, const glm::mat4& projection, const Casters& casters)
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
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, RainField::side, RainField::side, 0, GL_RGBA, GL_FLOAT, columns.data());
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
    void bindScene(const Frame& frame, Id selected, int count, const std::vector<PointLight>& lights, const glm::mat4& vp)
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
            glUniform1f(material.location("beamLimit[" + std::to_string(i) + "]"), glm::cos(glm::radians(light.light.halfAngle)));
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
        bool inspecting = frame.inspection && !frame.inspection->empty();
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
    void finishScene(const std::vector<PointLight>& lights)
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
        int count = static_cast<int>(std::min<size_t>(ShadowMaps::maxLights, frame.lights.size()));
        Weather weather;
        float hazeDistance = 680;
        std::shared_ptr<const Downlights> fixed;
        std::shared_ptr<const RainField> field;
        selectSky(frame, weather, hazeDistance, fixed, field);
        std::vector<PointLight> lights = shadowLights(frame, count, fixed);
        glm::mat4 view = frame.view.view();
        glm::mat4 projection = frame.view.projection(float(width) / height);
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

void Renderer::setSamples(int count)
{
    if (count != 2 && count != 4 && count != 8)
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
