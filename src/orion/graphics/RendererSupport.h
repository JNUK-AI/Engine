#pragma once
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
/// @brief Compare an OpenGL extension name with an ASCII identifier.
/// @details Compare bytes up to the first terminator and reject partial matches.
/// @param name Null-terminated bytes borrowed from the active context, or null on error.
/// @param expected Exact extension identifier.
/// @return Whether both names match in full.
bool matchesExtension(const GLubyte* name, std::string_view expected)
{
    if (!static_cast<bool>(name))
        return false;
    for (const char character : expected) {
        if (!static_cast<bool>(*name) || (*name != static_cast<GLubyte>(character)))
            return false;
        ++name;
    }
    return *name == 0;
}

/// @brief Check a feature promoted to core in OpenGL 4.x.
/// @details Older contexts can provide the equivalent `ARB` extension.
/// @param minor First supporting minor version in the 4.x series.
/// @param extension Exact extension identifier.
/// @return Whether the active context supports the feature.
bool supportsFeature(GLint minor, std::string_view extension)
{
    GLint major;
    GLint version;
    GLint count;
    glGetIntegerv(GL_MAJOR_VERSION, &major);
    glGetIntegerv(GL_MINOR_VERSION, &version);
    if ((major > 4) || ((major == 4) && (version >= minor)))
        return true;
    glGetIntegerv(GL_NUM_EXTENSIONS, &count);
    for (int i = 0; i < count; ++i) {
        if (matchesExtension(glGetStringi(GL_EXTENSIONS, static_cast<unsigned int>(i)), extension))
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
    if (!static_cast<bool>(ok)) {
        char log[4096] { };
        glGetShaderInfoLog(shader, static_cast<int>(sizeof(log)), nullptr, log);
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
            for (auto [type, source] :
                { std::pair(GL_VERTEX_SHADER, vertex), std::pair(GL_FRAGMENT_SHADER, fragment) }) {
                GLuint stage = compile(static_cast<unsigned int>(type), source);
                glAttachShader(program, stage);
                glDeleteShader(stage);
            }
            glLinkProgram(program);
            GLint ok = 0;
            glGetProgramiv(program, GL_LINK_STATUS, &ok);
            if (!static_cast<bool>(ok)) {
                char log[4096] { };
                glGetProgramInfoLog(program, static_cast<int>(sizeof(log)), nullptr, log);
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
    ~Program()
    {
        glDeleteProgram(m_name);
    }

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
    void use() const
    {
        glUseProgram(m_name);
    }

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
    void set(const std::string& key, const glm::mat4& matrix)
    {
        glUniformMatrix4fv(location(key), 1, GL_FALSE, glm::value_ptr(matrix));
    }

    /// @brief Upload a vector uniform.
    /// @details Writes the three components to the currently bound program.
    /// @param key Shader uniform name.
    /// @param value Vector to upload.
    void set(const std::string& key, glm::vec3 value)
    {
        glUniform3fv(location(key), 1, glm::value_ptr(value));
    }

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
            size_t litRooms = static_cast<unsigned long>(
                std::ranges::count_if(maps.interiors, [](const Interior& room) { return !room.daylight.empty(); }));
            bool blend
                = std::ranges::any_of(maps.interiors, [](const Interior& room) { return !room.ceilingBlend.empty(); });
            glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, blend ? GL_RGBA16F : GL_RGB16F, edge, edge,
                static_cast<int>(6 * (maps.interiors.size() + litRooms)), 0, GL_RGB, GL_FLOAT, nullptr);
            int face = 0;
            for (const Interior& room : maps.interiors) {
                glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, face, edge, edge, 6, GL_RGB, GL_FLOAT, room.faces.data());
                if (!room.ceilingBlend.empty()) {
                    // Alpha stores the normalized start height. Ordinary RGB uploads
                    // supply one, preserving a hard boundary for unmarked rooms.
                    std::vector<glm::vec4> ceiling;
                    ceiling.reserve(room.ceilingBlend.size());
                    for (size_t i = 0; i < room.ceilingBlend.size(); ++i)
                        ceiling.emplace_back(
                            room.faces[static_cast<unsigned long>(3 * edge * edge) + i], 1.f - room.ceilingBlend[i]);
                    glTexSubImage3D(
                        GL_TEXTURE_2D_ARRAY, 0, 0, 0, face + 3, edge, edge, 1, GL_RGBA, GL_FLOAT, ceiling.data());
                }
                face += 6;
            }
            // Append transfer maps after the static cubemaps. Animation only changes a uniform.
            for (const Interior& room : maps.interiors) {
                if (room.daylight.empty())
                    continue;
                glTexSubImage3D(
                    GL_TEXTURE_2D_ARRAY, 0, 0, 0, face, edge, edge, 6, GL_RGB, GL_FLOAT, room.daylight.data());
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
        GLint limit;
        GLint depth;
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
        glGetIntegerv(GL_MAX_ARRAY_TEXTURE_LAYERS, &depth);
        if ((maps.size > limit) || (maps.layers.size() > size_t(depth / 2)))
            throw std::runtime_error("Detail maps exceed the device texture limits");
        glGenTextures(1, &name);
        glBindTexture(GL_TEXTURE_2D_ARRAY, name);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, maps.size, maps.size, static_cast<int>(2 * maps.layers.size()),
            0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        int slice = 0;
        for (const DetailLayer& layer : maps.layers) {
            for (const std::vector<glm::u8vec4>* image : { &layer.colour, &layer.response })
                glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, slice++, maps.size, maps.size, 1, GL_RGBA,
                    GL_UNSIGNED_BYTE, image->data());
        }
        glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        uploadInteriors(maps);
        // Preserve cross-grain detail at shallow viewing angles when supported.
        GLint extensions;
        glGetIntegerv(GL_NUM_EXTENSIONS, &extensions);
        for (int i = 0; i < extensions; ++i) {
            const GLubyte* extension = glGetStringi(GL_EXTENSIONS, static_cast<unsigned int>(i));
            if (matchesExtension(extension, "GL_EXT_texture_filter_anisotropic")
                || matchesExtension(extension, "GL_ARB_texture_filter_anisotropic")) {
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
    /// @details Only the cache entry can delete the texture.
    /// @param other Source texture that copying would duplicate.
    DetailTexture(const DetailTexture& other) = delete;

    /// @brief Prevent overwriting a live texture name.
    /// @details Cache entries remain in place until eviction.
    /// @param other Source texture that copying would duplicate.
    /// @return No result because assignment is deleted.
    DetailTexture& operator=(const DetailTexture& other) = delete;

    /// @brief Disable move construction.
    /// @details Only the original owner can delete the texture names.
    /// @param other Source object.
    DetailTexture(DetailTexture&& other) = delete;
    /// @brief Disable move assignment.
    /// @details Only the original owner can delete the texture names.
    /// @param other Source object.
    /// @return No result because assignment is deleted.
    DetailTexture& operator=(DetailTexture&& other) = delete;
};

/// @brief Own a GPU copy of a shared mesh.
/// @details Precomputes opaque ranges, solid bounds and translucent triangle centres once per upload.
class Geometry {
public:
    /// @brief Index a translucent triangle for sorting.
    /// @details The same object-space centre transforms independently for each draw instance.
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
        if ((a.unlit < 1) || (b.unlit < 1) || (c.unlit < 1)) {
            m_low  = glm::min(m_low, glm::min(a.position, glm::min(b.position, c.position)));
            m_high = glm::max(m_high, glm::max(a.position, glm::max(b.position, c.position)));
            // Bound contiguous batches separately so one nearby fitting
            // does not submit the entire building to every shadow face.
            if (m_solid.empty() || (m_solid.back().first + m_solid.back().count != i) || (m_solid.back().count >= 768))
                m_solid.push_back({ i, 0, a.position, a.position });
            Batch& batch = m_solid.back();
            batch.count += 3;
            batch.low  = glm::min(batch.low, glm::min(a.position, glm::min(b.position, c.position)));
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
            glVertexAttribIPointer(location, components, GL_UNSIGNED_INT, static_cast<int>(sizeof(T)), nullptr);
        else
            glVertexAttribPointer(location, components, GL_FLOAT, GL_FALSE, static_cast<int>(sizeof(T)), nullptr);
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
            glBindVertexBuffer(0, m_buffers[0], 0, static_cast<int>(sizeof(Vertex)));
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
        GLint begin   = 0;
        for (GLint i = 0; i + 2 < count; i += 3) {
            const Vertex& a = (*mesh)[static_cast<unsigned long>(i)];
            const Vertex& b = (*mesh)[static_cast<unsigned long>(i + 1)];
            const Vertex& c = (*mesh)[static_cast<unsigned long>(i + 2)];
            if ((orion::exactEqual(a.opacity, 1)) && (orion::exactEqual(b.opacity, 1))
                && (orion::exactEqual(c.opacity, 1))) {
                includeCaster(a, b, c, i);
                continue;
            }
            if (i > begin)
                m_opaque.emplace_back(begin, i - begin);
            begin = i + 3;
            if ((a.opacity > 0) || (b.opacity > 0) || (c.opacity > 0))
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
    void bind() const
    {
        glBindVertexArray(m_array);
    }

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
    bool casts() const
    {
        return !m_solid.empty();
    }

    /// @brief Test the solid bounds against one light's clip volume.
    /// @details Pull the six clip planes into mesh space so rotations, shear and nonuniform
    /// scale need no special cases. Reject only if the most positive corner is outside.
    /// @param lightModel Object-to-clip matrix also used by the depth shader.
    /// @param reach Maximum wind displacement per axis in local metres.
    /// @return True if the solid mesh can contribute depth to this view.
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
                glm::vec4 plane  = rows[3] + sign * rows[axis];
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
            if (!static_cast<bool>(projection) || visible(*projection, batch.low - reach, batch.high + reach))
                glDrawArrays(GL_TRIANGLES, batch.first, batch.count);
    }

    /// @brief Expose triangles requiring blending.
    /// @details Centres stay in object space until an instance supplies its transform.
    /// @return Read-only list owned by this geometry.
    const std::vector<Triangle>& translucent() const
    {
        return m_translucent;
    }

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
} // namespace orion::graphics
