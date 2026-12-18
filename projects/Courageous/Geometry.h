#pragma once
#include "Finishes.h"
#include "Lettering.h"
#include <array>
#include <glm/gtc/constants.hpp>
#include <initializer_list>
#include <string_view>

namespace Courageous {
/// @brief Represent a display RGB colour.
/// @details Components range from zero to one and multiply the surface colour at each vertex.
using Colour = glm::vec3;

/// @brief Unpack a paint colour.
/// @details Divides each byte by 255 without changing the display encoding.
/// @param value Packed hexadecimal RGB with red in bits 16 through 23.
/// @return Normalized red, green and blue channels.
constexpr Colour rgb(unsigned value)
{
    return Colour((value >> 16) & 255, (value >> 8) & 255, value & 255) / 255.f;
}

/// @brief Pair an authored tint with the material underneath it.
/// @details Ordinary colours use painted metal unless a fitting supplies its own finish.
struct Paint {
    Colour tint; ///< Display RGB before texturing.
    Finish finish; ///< Tile used for lit faces.

    /// @brief Choose the surface treatment for a face or assembly.
    /// @details Accepts plain colours for the common painted fittings.
    /// @param colour Display RGB tint.
    /// @param material Shared material tile.
    Paint(Colour colour, Finish material = Finish::Paint)
        : tint(colour)
        , finish(material)
    {
    }
};

inline const Paint enamel { rgb(0xeae5dc), Finish::Enamel };
constexpr Colour grey = rgb(0x94a1a5);
constexpr Colour pale = rgb(0xd2d6cd);
constexpr Colour steel = rgb(0x526470);
constexpr Colour dark = rgb(0x283845);
constexpr Colour black = rgb(0x151e27);
inline const Paint brass { rgb(0xe4ac53), Finish::Brass };
constexpr Colour signal = rgb(0xd54a35);
constexpr Colour white = rgb(0xfff5d6);
inline const Paint timber { rgb(0x9f6640), Finish::Timber };
constexpr Colour teal = rgb(0x386568);

/// @brief Choose the horizontal faces of a box.
/// @details Omit caps where adjacent parts already close the assembly to avoid coincident surfaces.
enum class Caps {
    Both, ///< Close both horizontal faces.
    Top, ///< Leave the underside open.
    Bottom, ///< Leave the upper surface open.
    None ///< Emit only vertical sides.
};

/// @brief Build a coloured triangle list in metres.
/// @details An assembly collects its fittings in one buffer before publishing an immutable registry mesh.
class Geometry {
public:
    /// @brief Transfer the assembly to the mesh registry.
    /// @details Moves the vertex buffer into shared storage and clears the builder for reuse. Registry
    /// validation can throw.
    /// @param registry Destination for the immutable mesh.
    /// @param key Unique project mesh name.
    void publish(Engine::Registry& registry, std::string key)
    {
        registry.addMesh(std::move(key), std::make_shared<const std::vector<Engine::Vertex>>(std::move(m_vertices)), Texture::library());
        m_vertices.clear();
    }

    /// @brief Apply weather-exposed finishes before publishing an exterior assembly.
    /// @details Keep original UV projections, geometry, fabric, glass and unlit markings.
    /// @param registry Destination mesh registry. Duplicate keys fail registration.
    /// @param key Stable assembly name.
    void publishExterior(Engine::Registry& registry, std::string key)
    {
        for (Engine::Vertex& vertex : m_vertices) {
            if (vertex.detail == unsigned(Finish::Paint))
                vertex.detail = unsigned(Finish::OutsidePaint);
            else if (vertex.detail == unsigned(Finish::Plate))
                vertex.detail = unsigned(Finish::OutsidePlate);
            else if (vertex.detail == unsigned(Finish::Deck))
                vertex.detail = unsigned(Finish::FlightBoards);
        }
        publish(registry, std::move(key));
    }

    /// @brief Add a translated copy of another assembly.
    /// @details Copies vertices without changing their normals, tint or opacity.
    /// @param source Separate builder containing the source geometry.
    /// @param offset Translation in metres applied to every position.
    void append(const Geometry& source, Point offset)
    {
        for (Engine::Vertex vertex : source.m_vertices) {
            vertex.position += offset;
            m_vertices.push_back(vertex);
        }
    }

    /// @brief Append a flat-shaded triangle.
    /// @details The winding of three noncollinear points determines the face normal.
    /// Preserve the solid colours of the lamp diffusers, signals and lettering.
    /// @param colour Vertex tint and finish.
    /// @param a First corner.
    /// @param b Second corner.
    /// @param c Third corner.
    /// @param unlit Fraction of lighting bypassed, from zero to one.
    void triangle(Paint colour, Point a, Point b, Point c, float unlit = 0)
    {
        Point n = glm::normalize(glm::cross(b - a, c - a));
        for (Point p : { a, b, c })
            m_vertices.push_back({ p, n, colour.tint, unlit, 1, coordinates(colour.finish, p, n), unlit > 0 ? 0u : unsigned(colour.finish) });
    }

    /// @brief Append a four-sided face.
    /// @details Splits the perimeter into two triangles along the first-to-third diagonal.
    /// @param colour Vertex tint.
    /// @param a First corner.
    /// @param b Next corner in winding order.
    /// @param c Corner opposite the first.
    /// @param d Final corner.
    /// @param unlit Fraction of lighting bypassed, from zero to one.
    void quad(Paint colour, Point a, Point b, Point c, Point d, float unlit = 0)
    {
        triangle(colour, a, b, c, unlit);
        triangle(colour, c, d, a, unlit);
    }

    /// @brief Append a quadrilateral with individual corner attributes.
    /// @details Both triangles share the first-to-third diagonal.
    /// @param vertices Corners in perimeter order.
    void patch(std::array<Engine::Vertex, 4> vertices)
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
    void curved(Paint paint, std::array<Point, 4> p, Point a, Point b)
    {
        auto normal = [](Point radial, Point span) {
            Point axis = glm::normalize(span);
            return glm::normalize(radial - axis * glm::dot(radial, axis));
        };
        Point start = normal(a, p[3] - p[0]), end = normal(b, p[2] - p[1]);
        auto corner = [&](Point position, Point n) {
            return Engine::Vertex { position, n, paint.tint, 0, 1, coordinates(paint.finish, position, start + end), unsigned(paint.finish) };
        };
        patch({ corner(p[0], start), corner(p[1], end), corner(p[2], end), corner(p[3], start) });
    }

    /// @brief Build a translucent pane with a diagonal highlight.
    /// @details Adjacent strips vary tint and opacity across one surface without overlapping decals.
    /// @param corner Starting lower corner.
    /// @param across Horizontal displacement to the far edge in metres.
    /// @param height Vertical span in metres.
    /// @param offset Start of the highlight as a fraction of pane width.
    void pane(Point corner, Point across, float height, float offset)
    {
        Point up(0, height, 0);
        Point normal = glm::normalize(glm::cross(across, up));
        auto edge = [&](float bottom, float top, float shine) {
            Colour highlight = rgb(0xeafaff);
            float opacity = .26f + shine * .18f;
            return std::array<Engine::Vertex, 2> { {
                { corner + across * bottom, normal, glm::mix(rgb(0x38677a), highlight, shine), shine, opacity },
                { corner + across * top + up, normal, glm::mix(rgb(0x6495aa), highlight, shine), shine, opacity + .08f },
            } };
        };
        std::array<Engine::Vertex, 2> left = edge(0, 0, 0);
        auto strip = [&](float bottom, float top, float shine) {
            std::array<Engine::Vertex, 2> right = edge(bottom, top, shine);
            m_vertices.insert(m_vertices.end(), { left[0], right[0], right[1], right[1], left[1], left[0] });
            left = right;
        };
        strip(offset, offset + .35f, 0);
        strip(offset + .04f, offset + .39f, .34f);
        strip(offset + .24f, offset + .59f, 0);
        strip(1, 1, 0);
    }

    /// @brief Add an axis-aligned box.
    /// @details Four side faces enclose the centre and optional caps close the top and bottom.
    /// @param colour Face tint.
    /// @param centre Midpoint of the volume.
    /// @param size Full dimensions along X, Y and Z in metres.
    /// @param unlit Fraction of lighting bypassed.
    /// @param caps Horizontal faces to emit.
    void box(Paint colour, Point centre, Point size, float unlit = 0, Caps caps = Caps::Both)
    {
        for (int i = 0; i < 3; ++i) {
            Point n(0), a(0), b(0);
            n[i] = size[i] * .5f;
            a[(i + 1) % 3] = size[(i + 1) % 3] * .5f;
            b[(i + 2) % 3] = size[(i + 2) % 3] * .5f;
            auto draw = [&](Point face) {
                quad(colour, face - a - b, face + a - b, face + a + b, face - a + b, unlit);
            };
            if (i != 1 || caps == Caps::Both || caps == Caps::Top)
                draw(centre + n);
            if (i != 1 || caps == Caps::Both || caps == Caps::Bottom)
                draw(centre - n);
        }
    }

    /// @brief Mount a downward-facing lamp on a beam or ceiling.
    /// @details A steel case encloses the top and sides above the diffuser. A working light
    /// sits at the mouth of the case, 10 cm below the mounting surface. The recessed backing
    /// blocks upward rays without putting the emitter on a shadow-casting face.
    /// @param mount Centre of the contact with the overhead structure in metres.
    /// @param width Transverse width of the fitting in metres.
    /// @param depth Fore-and-aft length of the fitting in metres.
    void ceilingLamp(Point mount, float width, float depth)
    {
        Point centre = mount - Point(0, .05f, 0);
        Point across(width / 2, 0, 0), along(0, 0, depth / 2);
        box(steel, centre, { width, .1f, depth }, 0, Caps::None);
        quad(steel, centre - across - along, centre + across - along, centre + across + along, centre - across + along);
        box(white, mount - Point(0, .13f, 0), { width, .06f, depth }, 1, Caps::Bottom);
    }

    /// @brief Place a raised marking or fitting.
    /// @details The supporting surface closes the underside of the box.
    /// @param colour Face tint.
    /// @param base Centre of the bottom face.
    /// @param size Full dimensions in metres.
    void raised(Paint colour, Point base, Point size)
    {
        box(colour, base + Point(0, size.y / 2, 0), size, 0, Caps::Top);
    }

    /// @brief Describe a concentric change in cap colour.
    /// @details Each pair gives the radius in metres and the tint inside that boundary. Supply radii from
    /// largest to smallest.
    using Inset = std::pair<float, Colour>;

    /// @brief Add a disc with patterned end faces.
    /// @details A constant-radius tube gives both end faces the same concentric markings.
    /// @param rim Outer band and edge colour.
    /// @param a First face centre.
    /// @param b Opposite face centre.
    /// @param outer Outer radius in metres.
    /// @param sides Number of perimeter segments.
    /// @param insets Inner boundaries ordered by decreasing radius.
    void disc(Paint rim, Point a, Point b, float outer, int sides, std::initializer_list<Inset> insets)
    {
        tube(rim, a, b, outer, sides, outer, insets);
    }

    /// @brief Build a capped tube between two points.
    /// @details Constructs a local basis perpendicular to the axis and joins successive radial segments.
    /// @param colour Tint of the sides and outer cap bands.
    /// @param a First end centre.
    /// @param b Distinct second end centre.
    /// @param radiusA First radius in metres.
    /// @param sides Number of perimeter segments.
    /// @param radiusB Second radius in metres, negative to reuse the first.
    /// @param insets Concentric colour changes in descending radius order.
    void tube(Paint colour, Point a, Point b, float radiusA, int sides = 8, float radiusB = -1, std::initializer_list<Inset> insets = { })
    {
        Point dir = glm::normalize(b - a);
        Point u = glm::normalize(glm::cross(dir, std::abs(dir.y) > .9f ? Point(1, 0, 0) : Point(0, 1, 0)));
        Point v = glm::cross(dir, u);
        Point last = u;
        if (radiusB < 0)
            radiusB = radiusA;
        for (int i = 1; i <= sides; ++i) {
            float theta = (i % sides) * glm::two_pi<float>() / sides;
            Point next = u * std::cos(theta) + v * std::sin(theta);
            curved(colour, { a + last * radiusA, a + next * radiusA, b + next * radiusB, b + last * radiusB }, last, next);
            auto cap = [&](Point centre, float outer) {
                Paint paint = colour;
                for (auto [inner, tint] : insets) {
                    quad(paint, centre + last * outer, centre + next * outer, centre + next * inner, centre + last * inner);
                    outer = inner;
                    paint = tint;
                }
                triangle(paint, centre, centre + last * outer, centre + next * outer);
            };
            cap(a, radiusA);
            cap(b, radiusB);
            last = next;
        }
    }

    /// @brief Build a two-bar guardrail.
    /// @details Post spacing is at most 2.5 metres along the supplied span.
    /// @param a First post foot.
    /// @param b Last post foot, distinct from the first.
    /// @param cap Top rail tint.
    void rail(Point a, Point b, Paint cap = pale)
    {
        int count = int(std::ceil(glm::distance(a, b) / 2.5f));
        for (int i = 0; i <= count; ++i) {
            Point post = glm::mix(a, b, float(i) / count);
            box(steel, post + Point(0, .51f, 0), { .06f, 1.02f, .06f });
        }
        for (float h : { .48f, 1.f })
            tube(h == 1 ? cap : steel, a + Point(0, h, 0), b + Point(0, h, 0), h == 1 ? .037f : .018f, 6);
    }

    /// @brief Paint a brass-edged sign.
    /// @details Fits proportional vector letters within the board and tiles their backgrounds to avoid
    /// overlapping faces.
    /// @param text Capital letters, spaces and direction symbols.
    /// @param centre Centre of the board.
    /// @param unit Board scale in metres per layout unit.
    /// @param right Horizontal unit vector along the baseline, defaulting to starboard.
    void sign(std::string_view text, Point centre, float unit, Point right = { 1, 0, 0 })
    {
        float half = (4 * text.size() + 1) * unit * .5f;
        float height = unit * 3.5f;
        auto point = [&](float x, float y) { return centre + right * x + Point(0, y, 0); };
        auto tile = [&](Paint col, float left, float bottom, float r, float top) {
            quad(col, point(left, bottom), point(r, bottom), point(r, top), point(left, top), .8f);
        };
        constexpr float rim = .02f;
        tile(brass, -half - rim, -height - rim, half + rim, -height);
        tile(brass, -half - rim, height, half + rim, height + rim);
        tile(brass, -half - rim, -height, -half, height);
        tile(brass, half, -height, half + rim, height);
        float cap = 2.5f * unit;
        tile(dark, -half, -height, half, -cap);
        tile(dark, -half, cap, half, height);

        constexpr float gap = 15;
        std::vector<Lettering::Glyph> letters;
        letters.reserve(text.size());
        float width = 0;
        for (char c : text) {
            letters.push_back(Lettering::capital(c));
            width += letters.back().width + gap;
        }
        float scale = 2 * (half - unit) / (width - gap);
        float x = unit - half;
        float start = -half;
        for (const Lettering::Glyph& letter : letters) {
            tile(dark, start, -cap, x, cap);
            letter.fill([&](glm::vec2 left, glm::vec2 end, float bottom, float top, bool ink) {
                float low = (bottom - 50) * cap / 50, high = (top - 50) * cap / 50;
                Point a = point(x + scale * left.x, low), b = point(x + scale * end.x, low);
                Point c = point(x + scale * end.y, high), d = point(x + scale * left.y, high);
                // At a curved extremum or pointed tip one edge can collapse.
                if (a != b)
                    triangle(ink ? white : dark, a, b, c, .8f);
                if (c != d)
                    triangle(ink ? white : dark, c, d, a, .8f);
            });
            start = x + scale * letter.width;
            x = start + scale * gap;
        }
        tile(dark, start, -cap, half, cap);
    }

private:
    std::vector<Engine::Vertex> m_vertices; ///< Triangle corners accumulated since the last publication.
};
}
