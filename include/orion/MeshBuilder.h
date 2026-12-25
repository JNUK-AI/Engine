#pragma once
#include <array>
#include <glm/gtc/constants.hpp>
#include <initializer_list>
#include <optional>
#include <orion/Lettering.h>
#include <orion/World.h>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace orion {
/// @brief Sloped cover section.
/// @details Dimensions are measured in local elevation coordinates.
struct CoverProfile {
    float rear      = { }; ///< Height against the wall in metres.
    float lip       = { }; ///< Height at the street edge in metres.
    float run       = { }; ///< Horizontal projection in metres.
    float thickness = { }; ///< Vertical thickness in metres.
};

/// @brief Optional curved lettering.
/// @details Dimensions are measured in local elevation coordinates.
struct BowLettering {
    std::string_view text = { }; ///< Optional capitals along the upper arc.
    glm::vec3 ink         = glm::vec3(0); ///< Linear text colour.
};

/// @brief Pane counts and frame dimensions.
/// @details Dimensions are measured in local elevation coordinates.
struct GlazingGrid {
    int columns = { }; ///< Number of panes across.
    int rows    = { }; ///< Number of panes vertically.
    float depth = .12f; ///< Frame depth in metres.
    float bar   = .05f; ///< Width of glazing bars in metres.
};

/// @brief Horizontal centre, bottom edge and dimensions.
/// @details Dimensions are measured in local elevation coordinates.
struct ElevationRect {
    float x      = { }; ///< Horizontal midpoint in metres.
    float base   = { }; ///< Lower edge in metres.
    float width  = { }; ///< Horizontal span in metres.
    float height = { }; ///< Vertical span in metres.
};

/// @brief Location, orientation and span of the shop.
/// @details Values are supplied together for one mesh builder operation.
struct ShopFrontage {
    glm::vec3 foot { }; ///< Threshold midpoint in world metres.
    glm::vec3 right { }; ///< Horizontal reading unit vector viewed from the street.
    float width { }; ///< Full width in metres from 3 to 30.
};

/// @brief Concatenate triangle lists in one allocation, preserving vertex attributes.
/// @details The caller supplies a common coordinate frame and detail mapping.
/// Throws invalid_argument for missing meshes or incomplete triangles.
/// @param parts Surfaces in draw order. Surface material overrides are ignored.
/// @return Independent immutable triangle storage.
Mesh combineMeshes(std::span<const Surface> parts);

/// @brief Find the lowest clear band between occupied vertical intervals.
/// @details Return no solution for invalid dimensions or insufficient space.
/// @param bottom Minimum allowed base elevation in metres.
/// @param top Maximum allowed top elevation in metres.
/// @param height Required height in metres.
/// @param occupied Unordered pairs of lower and upper elevations in metres.
/// @return Optional lowest valid base elevation.
std::optional<float> clearBand(float bottom, float top, float height, std::span<const glm::vec2> occupied);

/// @brief Choose the display behind the outer window bars.
/// @details These optional details are visual and add no obstacles.
enum class StorefrontDisplay {
    plain, ///< Unobstructed panes.
    shelves, ///< Tiered merchandise.
    bars, ///< Divided lights and brass trim.
    pendants, ///< Suspended lamps.
    salon, ///< Framed mirrors and styling chairs.
    pharmacy, ///< Green crosses over dispensary counters.
    parcels, ///< Ribbon-wrapped gifts on plinths.
    garments, ///< Shirts hanging from a rail.
    flowers, ///< Potted blooms.
};

/// @brief Describe a painted shopfront in metres and linear RGB.
/// @details Projects choose the colours, display proportions and fabric treatment.
struct StorefrontStyle {
    glm::vec3 frame; ///< Painted woodwork and fascia.
    glm::vec3 ink; ///< Contrasting name and fine trim.
    float sill; ///< Height of the display base in metres.
    float pane; ///< Maximum display pane width in metres.
    bool awning; ///< Add a striped projecting canopy.
    StorefrontDisplay display { StorefrontDisplay::plain }; ///< Window treatment.
};

/// @brief Build a named ground-floor frontage against a vertical wall.
/// @details Fits a centred glazed entrance and paired window displays. Requires
/// 2.85 metres of headroom and extends a skirt 0.65 metres below the threshold.
/// Throws invalid_argument for invalid dimensions or reading axis.
/// @param frontage Location, orientation and span of the shop.
/// @param style Project-supplied finishes and proportions.
/// @param name Single line of supported lettering.
/// @param signOnly Omit the door and displays to retain existing joinery.
/// @return Immutable sign or storefront mesh facing right cross up.
Mesh storefront(ShopFrontage frontage, const StorefrontStyle& style, std::string_view name, bool signOnly = false);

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
    explicit MeshPaint(glm::vec3 colour)
        : tint(colour)
    {
    }

    /// @brief Shade one primitive corner.
    /// @details The projection direction is shared across each curved strip.
    /// @param position Object-space position in metres.
    /// @param normal Unit shading normal.
    /// @param projection Face direction for texture mapping.
    /// @param unlit Fraction of lighting bypassed.
    /// @return Complete triangle vertex.
    Orion::Vertex vertex(
        glm::vec3 position, glm::vec3 normal, [[maybe_unused]] glm::vec3 projection, float unlit) const;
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
template <typename Paint = MeshPaint> class MeshBuilder {
public:
    /// @brief Input accepted by the drawing primitives.
    /// @details Plain builders accept RGB directly. Custom builders retain the supplied paint type.
    using PaintInput = std::conditional_t<std::is_same_v<Paint, MeshPaint>, glm::vec3,
        Paint>; ///< RGB or the project's own material type.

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
    void splash(PaintInput foam, PaintInput droplet)
    {
        for (int i = 0; i < 48; ++i) {
            float a = i * glm::two_pi<float>() / 48;
            glm::vec3 radial(std::cos(a), 0, std::sin(a));
            glm::vec3 jet = radial * (.7f + .25f * std::sin(17 * a));
            jet.y         = .55f + .32f * std::sin(13 * a) + .12f * std::cos(5 * a);
            tube(foam, radial * .36f - glm::vec3(0, .1f, 0), jet, .14f, 6, .018f);
            tube(droplet, jet * 1.15f, jet * 1.24f, .026f, 5, .012f);
        }
    }

    /// @brief Fit an upright line of capitals to a sign face.
    /// @details Use the panel normal to shade even tiny curves far from the origin.
    /// Throws invalid_argument for a nonhorizontal or nonunit axis or invalid dimensions.
    /// @param ink Letter material.
    /// @param centre Text centre in metres on the visible side of the panel.
    /// @param right Horizontal unit direction of reading.
    /// @param text Single line of ASCII lettering.
    /// @param width Available width in metres.
    /// @param height Maximum capital height in metres.
    void lettering(PaintInput ink, glm::vec3 centre, glm::vec3 right, std::string_view text, float width, float height)
    {
        if (!((std::abs(right.y) < 1e-5f) && (std::abs(glm::length(right) - 1) < 1e-5f)))
            throw std::invalid_argument("Invalid lettering axis");
        const glm::vec3 up(0, 1, 0), normal = glm::normalize(glm::cross(right, up));
        auto point = [&](glm::vec2 local) { return centre + right * local.x + up * local.y; };
        for (const std::array<glm::vec2, 3>& triangle : Lettering::fitLine(text, width, height)) {
            const glm::vec3 a = point(triangle[0]), b = point(triangle[1]), c = point(triangle[2]);
            if (glm::dot(glm::cross(b - a, c - a), normal) > 1e-8f) {
                for (glm::vec3 corner : { a, b, c })
                    m_vertices.push_back(material(ink).vertex(corner, normal, normal, 0));
            }
        }
    }

    /// @brief Append a flat-shaded triangle.
    /// @details The winding of three noncollinear points determines the face normal.
    /// @param colour Vertex tint and finish.
    /// @param a First corner.
    /// @param b Second corner.
    /// @param c Third corner.
    /// @param unlit Fraction of lighting bypassed, from zero to one.
    void triangle(PaintInput colour, glm::vec3 a, glm::vec3 b, glm::vec3 c, float unlit = 0)
    {
        glm::vec3 n = glm::normalize(glm::cross(b - a, c - a));
        for (glm::vec3 p : { a, b, c })
            m_vertices.push_back(material(colour).vertex(p, n, n, unlit));
    }

    /// @brief Append a four-sided face.
    /// @details Splits the perimeter into two triangles along the first-to-third diagonal.
    /// @param colour Vertex tint.
    /// @param a First corner.
    /// @param b Next corner in winding order.
    /// @param c Corner opposite the first.
    /// @param d Final corner.
    /// @param unlit Fraction of lighting bypassed, from zero to one.
    void quad(PaintInput colour, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, float unlit = 0)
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
            m_vertices.push_back(vertices[static_cast<unsigned long>(i)]);
    }

    /// @brief Interpolate normals along a curved strip.
    /// @details Remove the axial component of each radial direction to follow tapered
    /// sides. Use one projection for all four corners and keep the end caps sharp.
    /// @param paint Colour and finish of the strip.
    /// @param p Corners in perimeter order, wrapping from the first to the second.
    /// @param a Outward radial direction at the first and fourth corners.
    /// @param b Outward radial direction at the second and third corners.
    void curved(PaintInput paint, std::array<glm::vec3, 4> p, glm::vec3 a, glm::vec3 b)
    {
        auto normal = [](glm::vec3 radial, glm::vec3 span) {
            glm::vec3 axis = glm::normalize(span);
            return glm::normalize(radial - axis * glm::dot(radial, axis));
        };
        glm::vec3 start = normal(a, p[3] - p[0]), end = normal(b, p[2] - p[1]);
        auto corner
            = [&](glm::vec3 position, glm::vec3 n) { return material(paint).vertex(position, n, start + end, 0); };
        patch({ corner(p[0], start), corner(p[1], end), corner(p[2], end), corner(p[3], start) });
    }

    /// @brief Add a smooth solid of varying elliptical cross-section.
    /// @details Validate the entire profile before applying the builder's vertex paint.
    /// @param paint Surface material for sides and caps.
    /// @param sections Increasing elevations with positive radii in metres.
    /// @param sides Number of perimeter samples, at least three.
    void loft(PaintInput paint, std::initializer_list<LoftSection> sections, int sides = 24)
    {
        for (const Vertex& corner : ellipticalLoft(sections, sides))
            m_vertices.push_back(material(paint).vertex(corner.position, corner.normal, corner.normal, 0));
    }

    /// @brief Add an axis-aligned box.
    /// @details Four side faces enclose the centre and optional caps close the top and bottom.
    /// @param colour Face tint.
    /// @param centre Midpoint of the volume.
    /// @param size Full dimensions along X, Y and Z in metres.
    /// @param unlit Fraction of lighting bypassed.
    /// @param caps Horizontal faces to emit.
    void box(PaintInput colour, glm::vec3 centre, glm::vec3 size, float unlit = 0, Caps caps = Caps::Both)
    {
        for (int i = 0; i < 3; ++i) {
            glm::vec3 n(0), a(0), b(0);
            n[i]           = size[i] * .5f;
            a[(i + 1) % 3] = size[(i + 1) % 3] * .5f;
            b[(i + 2) % 3] = size[(i + 2) % 3] * .5f;
            auto draw      = [&](glm::vec3 face, glm::vec3 across) {
                quad(colour, face - across - b, face + across - b, face + across + b, face - across + b, unlit);
            };
            if ((i != 1) || (caps == Caps::Both) || (caps == Caps::Top))
                draw(centre + n, a);
            if ((i != 1) || (caps == Caps::Both) || (caps == Caps::Bottom))
                draw(centre - n, -a);
        }
    }

    /// @brief Place a raised marking or fitting.
    /// @details The supporting surface closes the underside of the box.
    /// @param colour Face tint.
    /// @param base Centre of the bottom face.
    /// @param size Full dimensions in metres.
    void raised(PaintInput colour, glm::vec3 base, glm::vec3 size)
    {
        box(colour, base + glm::vec3(0, size.y / 2, 0), size, 0, Caps::Top);
    }

    /// @brief Describe a concentric change in cap material.
    /// @details Each pair gives the radius in metres and the paint inside that boundary. Supply radii from
    /// largest to smallest.
    using Inset = std::pair<float, PaintInput>;

    /// @brief Add a disc with patterned end faces.
    /// @details A constant-radius tube gives both end faces the same concentric markings.
    /// @param rim Outer band and edge colour.
    /// @param a First face centre.
    /// @param b Opposite face centre.
    /// @param outer Outer radius in metres.
    /// @param sides Number of perimeter segments.
    /// @param insets Inner boundaries ordered by decreasing radius.
    void disc(PaintInput rim, glm::vec3 a, glm::vec3 b, float outer, int sides, std::initializer_list<Inset> insets)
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
    void tube(PaintInput colour, glm::vec3 a, glm::vec3 b, float radiusA, int sides = 8, float radiusB = -1,
        std::initializer_list<Inset> insets = { })
    {
        if ((a == b) || (sides < 3) || !(radiusA > 0) || !((radiusB < 0) || (radiusB > 0)))
            throw std::invalid_argument("Invalid tube dimensions");
        glm::vec3 dir  = glm::normalize(b - a);
        glm::vec3 ref  = std::abs(dir.y) > .9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
        glm::vec3 u    = glm::normalize(glm::cross(dir, ref));
        glm::vec3 v    = glm::cross(dir, u);
        glm::vec3 last = u;
        if (radiusB < 0)
            radiusB = radiusA;
        for (int i = 1; i <= sides; ++i) {
            float theta    = (i % sides) * glm::two_pi<float>() / sides;
            glm::vec3 next = u * std::cos(theta) + v * std::sin(theta);
            curved(
                colour, { a + last * radiusA, a + next * radiusA, b + next * radiusB, b + last * radiusB }, last, next);
            // Use the known axis before tiny caps lose precision in world space.
            auto cap = [&](glm::vec3 centre, float outer, glm::vec3 first, glm::vec3 second, glm::vec3 normal) {
                PaintInput paint = colour;
                for (auto [inner, inset] : insets) {
                    auto corner
                        = [&](glm::vec3 offset) { return material(paint).vertex(centre + offset, normal, normal, 0); };
                    patch({ corner(first * outer), corner(second * outer), corner(second * inner),
                        corner(first * inner) });
                    outer = inner;
                    paint = inset;
                }
                for (glm::vec3 p : { centre, centre + first * outer, centre + second * outer })
                    m_vertices.push_back(material(paint).vertex(p, normal, normal, 0));
            };
            cap(a, radiusA, next, last, -dir);
            cap(b, radiusB, last, next, dir);
            last = next;
        }
    }

private:
    /// @brief Select the vertex shading policy for a primitive.
    /// @details Wrap plain RGB values and borrow project-specific paints without copying.
    /// @param colour Colour or material supplied to the builder.
    /// @return Plain paint by value or a reference valid while colour lives.
    static std::conditional_t<std::is_same_v<Paint, MeshPaint>, MeshPaint, const Paint&> material(
        const PaintInput& colour)
    {
        if constexpr (std::is_same_v<Paint, MeshPaint>)
            return MeshPaint(colour);
        else
            return (colour);
    }

protected:
    std::vector<Vertex> m_vertices; ///< Accumulated corners available for project finishing passes.
};

/// @brief Compose an architectural elevation in local street-facing metres.
/// @details Local X increases to the viewer's right, Y rises from the threshold
/// and depth projects towards the street. The caller supplies wall clearance.
class Elevation : public MeshBuilder<> {
public:
    /// @brief Establish the wall frame.
    /// @details Throws invalid_argument for a non-horizontal or non-unit axis.
    /// @param foot Local origin in world metres.
    /// @param right Horizontal reading unit vector.
    Elevation(glm::vec3 foot, glm::vec3 right);

    /// @brief Project a local station into world space.
    /// @details Depth is positive towards the viewer.
    /// @param x Horizontal station in metres.
    /// @param y Height in metres.
    /// @param depth Projection in metres.
    /// @return World position in metres.
    glm::vec3 point(float x, float y, float depth) const;

    /// @brief Build a rectangular projecting panel with side returns.
    /// @details Rejects non-positive dimensions before appending geometry.
    /// @param tint Linear RGB.
    /// @param area Horizontal centre, bottom edge and dimensions.
    /// @param front Front depth in metres.
    /// @param back Rear depth in metres.
    void panel(glm::vec3 tint, ElevationRect area, float front, float back = 0);

    /// @brief Divide a framed light into rectangular panes.
    /// @details Rejects empty grids, over 64 divisions or bars wider than the pitch.
    /// @param frame Frame tint.
    /// @param glass Pane tint.
    /// @param area Horizontal centre, bottom edge and dimensions.
    /// @param glazing Pane counts and frame dimensions.
    void grid(glm::vec3 frame, glm::vec3 glass, ElevationRect area, GlazingGrid glazing);

    /// @brief Form a cylindrical bow with a capped top.
    /// @details Uses a half ellipse with sixteen facets. Requires positive spans.
    /// @param tint Linear RGB.
    /// @param area Horizontal centre, bottom edge and dimensions.
    /// @param radius Outward radius in metres.
    /// @param depth Depth of the back edge in metres.
    /// @param label Optional curved lettering.
    void bow(glm::vec3 tint, ElevationRect area, float radius, float depth, BowLettering label = { });

    /// @brief Build a pitched slab from a rear edge to a projecting lip.
    /// @details Requires positive width, run and thickness.
    /// @param tint Linear RGB.
    /// @param x Centre station in metres.
    /// @param width Width in metres.
    /// @param profile Sloped cover section.
    void cover(glm::vec3 tint, float x, float width, CoverProfile profile);

private:
    glm::vec3 m_foot; ///< World-space origin.
    glm::vec3 m_right; ///< Unit reading direction.
    glm::vec3 m_out; ///< Street-facing normal.
};
}
