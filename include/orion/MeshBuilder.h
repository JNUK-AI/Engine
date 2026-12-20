#pragma once
#include <array>
#include <glm/gtc/constants.hpp>
#include <initializer_list>
#include <orion/World.h>
#include <span>
#include <stdexcept>
#include <utility>

namespace Orion {
/// @brief Concatenate triangle lists in one allocation, preserving vertex attributes.
/// @details The caller supplies a common coordinate frame and detail mapping.
/// Throws invalid_argument for missing meshes or incomplete triangles.
/// @param parts Surfaces in draw order. Surface material overrides are ignored.
/// @return Independent immutable triangle storage.
Mesh combineMeshes(std::span<const Surface> parts);

/// @brief Choose the horizontal faces of a box.
/// @details Omit caps where adjacent parts already close the assembly to avoid coincident surfaces.
enum class Caps {
    Both, ///< Close both horizontal faces.
    Top, ///< Leave the underside open.
    Bottom, ///< Leave the upper surface open.
    None ///< Emit only vertical sides.
};

/// @brief Supply plain vertex colours for procedural meshes.
/// @details No texture layers or project assets are required.
struct MeshPaint {
    glm::vec3 tint; ///< Display RGB multipliers.

    /// @brief Set a uniform tint.
    /// @details The registry checks each component on publication.
    /// @param colour Display RGB in the unit interval.
    MeshPaint(glm::vec3 colour);

    /// @brief Shade one primitive corner.
    /// @details The projection direction is shared across each curved strip.
    /// @param position Object-space position in metres.
    /// @param normal Unit shading normal.
    /// @param projection Face direction for texture mapping.
    /// @param unlit Fraction of lighting bypassed.
    /// @return Complete triangle vertex.
    Orion::Vertex vertex(glm::vec3 position, glm::vec3 normal, [[maybe_unused]] glm::vec3 projection, float unlit) const;
};

/// @brief Specify a horizontal elliptical section.
/// @details Radii and centre coordinates use object-space metres.
struct LoftSection {
    float y; ///< Elevation.
    float width; ///< X radius.
    float depth; ///< Z radius.
    float z = 0; ///< Centre Z.
    float x = 0; ///< Centre X.
};

/// @brief Join stacked elliptical sections into a closed surface.
/// @details Interpolate side normals across rings and keep the caps flat. Throws
/// invalid_argument for fewer than two sections, unordered heights, invalid
/// radii or fewer than three perimeter samples.
/// @param sections Bottom-to-top profile in metres.
/// @param sides Perimeter samples per ring.
/// @return Unpainted triangle corners with unit normals.
std::vector<Vertex> ellipticalLoft(std::initializer_list<LoftSection> sections, int sides);

/// @brief Assemble immutable meshes from coloured primitives in metres.
/// @details Extend with project fittings or compose independent builders using append.
/// @tparam Paint Material constructible from RGB with a vertex method matching MeshPaint.
template <typename Paint = MeshPaint>
class MeshBuilder {
public:
    /// @brief Transfer the accumulated triangles.
    /// @details Leaves the builder empty for a new assembly.
    /// @return Immutable shared vertex buffer ready for registry validation.
    Mesh release()
    {
        return std::make_shared<const std::vector<Vertex>>(std::exchange(m_vertices, { }));
    }

    /// @brief Add a translated copy of another assembly.
    /// @details Preserves vertex attributes. Throws invalid_argument for self-append.
    /// @param source Separate builder containing the source geometry.
    /// @param offset Translation in metres applied to every position.
    void append(const MeshBuilder& source, glm::vec3 offset)
    {
        if (this == &source)
            throw std::invalid_argument("Cannot append a builder to itself");
        for (Orion::Vertex vertex : source.m_vertices) {
            vertex.position += offset;
            m_vertices.push_back(vertex);
        }
    }

    /// @brief Build a unit spray crown around the origin.
    /// @details Taper each radial jet and place a separate droplet above it.
    /// @param foam Material for the jets.
    /// @param droplet Material for the airborne tips.
    void splash(Paint foam, Paint droplet)
    {
        for (int i = 0; i < 48; ++i) {
            float a = i * glm::two_pi<float>() / 48;
            glm::vec3 radial(std::cos(a), 0, std::sin(a));
            glm::vec3 jet = radial * (.7f + .25f * std::sin(17 * a));
            jet.y = .55f + .32f * std::sin(13 * a) + .12f * std::cos(5 * a);
            tube(foam, radial * .36f - glm::vec3(0, .1f, 0), jet, .14f, 6, .018f);
            tube(droplet, jet * 1.15f, jet * 1.24f, .026f, 5, .012f);
        }
    }

    /// @brief Append a flat-shaded triangle.
    /// @details The winding of three noncollinear points determines the face normal.
    /// @param colour Vertex tint and finish.
    /// @param a First corner.
    /// @param b Second corner.
    /// @param c Third corner.
    /// @param unlit Fraction of lighting bypassed, from zero to one.
    void triangle(Paint colour, glm::vec3 a, glm::vec3 b, glm::vec3 c, float unlit = 0)
    {
        glm::vec3 n = glm::normalize(glm::cross(b - a, c - a));
        for (glm::vec3 p : { a, b, c })
            m_vertices.push_back(colour.vertex(p, n, n, unlit));
    }

    /// @brief Append a four-sided face.
    /// @details Splits the perimeter into two triangles along the first-to-third diagonal.
    /// @param colour Vertex tint.
    /// @param a First corner.
    /// @param b Next corner in winding order.
    /// @param c Corner opposite the first.
    /// @param d Final corner.
    /// @param unlit Fraction of lighting bypassed, from zero to one.
    void quad(Paint colour, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, float unlit = 0)
    {
        triangle(colour, a, b, c, unlit);
        triangle(colour, c, d, a, unlit);
    }

    /// @brief Append a quadrilateral with individual corner attributes.
    /// @details Both triangles share the first-to-third diagonal.
    /// @param vertices Corners in perimeter order.
    void patch(std::array<Orion::Vertex, 4> vertices)
    {
        for (int i : { 0, 1, 2, 2, 3, 0 })
            m_vertices.push_back(vertices[i]);
    }

    /// @brief Interpolate normals along a curved strip.
    /// @details Remove the axial component of each radial direction to follow tapered
    /// sides. Use one projection for all four corners and keep the end caps sharp.
    /// @param paint Colour and finish of the strip.
    /// @param p Corners in perimeter order, wrapping from the first to the second.
    /// @param a Outward radial direction at the first and fourth corners.
    /// @param b Outward radial direction at the second and third corners.
    void curved(Paint paint, std::array<glm::vec3, 4> p, glm::vec3 a, glm::vec3 b)
    {
        auto normal = [](glm::vec3 radial, glm::vec3 span) {
            glm::vec3 axis = glm::normalize(span);
            return glm::normalize(radial - axis * glm::dot(radial, axis));
        };
        glm::vec3 start = normal(a, p[3] - p[0]), end = normal(b, p[2] - p[1]);
        auto corner = [&](glm::vec3 position, glm::vec3 n) {
            return paint.vertex(position, n, start + end, 0);
        };
        patch({ corner(p[0], start), corner(p[1], end), corner(p[2], end), corner(p[3], start) });
    }

    /// @brief Add a smooth solid of varying elliptical cross-section.
    /// @details Validate the entire profile before applying the builder's vertex paint.
    /// @param paint Surface material for sides and caps.
    /// @param sections Increasing elevations with positive radii in metres.
    /// @param sides Number of perimeter samples, at least three.
    void loft(Paint paint, std::initializer_list<LoftSection> sections, int sides = 24)
    {
        for (const Vertex& corner : ellipticalLoft(sections, sides))
            m_vertices.push_back(paint.vertex(corner.position, corner.normal, corner.normal, 0));
    }

    /// @brief Add an axis-aligned box.
    /// @details Four side faces enclose the centre and optional caps close the top and bottom.
    /// @param colour Face tint.
    /// @param centre Midpoint of the volume.
    /// @param size Full dimensions along X, Y and Z in metres.
    /// @param unlit Fraction of lighting bypassed.
    /// @param caps Horizontal faces to emit.
    void box(Paint colour, glm::vec3 centre, glm::vec3 size, float unlit = 0, Caps caps = Caps::Both)
    {
        for (int i = 0; i < 3; ++i) {
            glm::vec3 n(0), a(0), b(0);
            n[i] = size[i] * .5f;
            a[(i + 1) % 3] = size[(i + 1) % 3] * .5f;
            b[(i + 2) % 3] = size[(i + 2) % 3] * .5f;
            auto draw = [&](glm::vec3 face, glm::vec3 across) {
                quad(colour, face - across - b, face + across - b, face + across + b, face - across + b, unlit);
            };
            if (i != 1 || caps == Caps::Both || caps == Caps::Top)
                draw(centre + n, a);
            if (i != 1 || caps == Caps::Both || caps == Caps::Bottom)
                draw(centre - n, -a);
        }
    }

    /// @brief Place a raised marking or fitting.
    /// @details The supporting surface closes the underside of the box.
    /// @param colour Face tint.
    /// @param base Centre of the bottom face.
    /// @param size Full dimensions in metres.
    void raised(Paint colour, glm::vec3 base, glm::vec3 size)
    {
        box(colour, base + glm::vec3(0, size.y / 2, 0), size, 0, Caps::Top);
    }

    /// @brief Describe a concentric change in cap material.
    /// @details Each pair gives the radius in metres and the paint inside that boundary. Supply radii from
    /// largest to smallest.
    using Inset = std::pair<float, Paint>;

    /// @brief Add a disc with patterned end faces.
    /// @details A constant-radius tube gives both end faces the same concentric markings.
    /// @param rim Outer band and edge colour.
    /// @param a First face centre.
    /// @param b Opposite face centre.
    /// @param outer Outer radius in metres.
    /// @param sides Number of perimeter segments.
    /// @param insets Inner boundaries ordered by decreasing radius.
    void disc(Paint rim, glm::vec3 a, glm::vec3 b, float outer, int sides, std::initializer_list<Inset> insets)
    {
        tube(rim, a, b, outer, sides, outer, insets);
    }

    /// @brief Build a capped tube between two points.
    /// @details Constructs a local basis perpendicular to the axis and joins successive radial segments.
    /// Throws invalid_argument for coincident ends, fewer than three sides or invalid radii.
    /// @param colour Tint of the sides and outer cap bands.
    /// @param a First end centre.
    /// @param b Distinct second end centre.
    /// @param radiusA First radius in metres.
    /// @param sides Number of perimeter segments.
    /// @param radiusB Second radius in metres, negative to reuse the first.
    /// @param insets Concentric colour changes in descending radius order.
    void tube(Paint colour, glm::vec3 a, glm::vec3 b, float radiusA, int sides = 8, float radiusB = -1, std::initializer_list<Inset> insets = { })
    {
        if (a == b || sides < 3 || !(radiusA > 0) || !(radiusB < 0 || radiusB > 0))
            throw std::invalid_argument("Invalid tube dimensions");
        glm::vec3 dir = glm::normalize(b - a);
        glm::vec3 u = glm::normalize(glm::cross(dir, std::abs(dir.y) > .9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0)));
        glm::vec3 v = glm::cross(dir, u);
        glm::vec3 last = u;
        if (radiusB < 0)
            radiusB = radiusA;
        for (int i = 1; i <= sides; ++i) {
            float theta = (i % sides) * glm::two_pi<float>() / sides;
            glm::vec3 next = u * std::cos(theta) + v * std::sin(theta);
            curved(colour, { a + last * radiusA, a + next * radiusA, b + next * radiusB, b + last * radiusB }, last, next);
            // Use the known axis before tiny caps lose precision in world space.
            auto cap = [&](glm::vec3 centre, float outer, glm::vec3 first, glm::vec3 second, glm::vec3 normal) {
                Paint paint = colour;
                for (auto [inner, inset] : insets) {
                    auto corner = [&](glm::vec3 offset) { return paint.vertex(centre + offset, normal, normal, 0); };
                    patch({ corner(first * outer), corner(second * outer), corner(second * inner), corner(first * inner) });
                    outer = inner;
                    paint = inset;
                }
                for (glm::vec3 p : { centre, centre + first * outer, centre + second * outer })
                    m_vertices.push_back(paint.vertex(p, normal, normal, 0));
            };
            cap(a, radiusA, next, last, -dir);
            cap(b, radiusB, last, next, dir);
            last = next;
        }
    }

protected:
    std::vector<Vertex> m_vertices; ///< Accumulated corners available for project finishing passes.
};
}
