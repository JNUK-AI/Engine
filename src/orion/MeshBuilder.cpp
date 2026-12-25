#include <cmath>
#include <orion/MeshBuilder.h>

namespace orion {
Elevation::Elevation(glm::vec3 foot, glm::vec3 right)
    : m_foot(foot)
    , m_right(right)
    , m_out(glm::cross(right, glm::vec3(0, 1, 0)))
{
    if (!((std::abs(right.y) < 1e-5f) && (std::abs(glm::length(right) - 1) < 1e-5f)))
        throw std::invalid_argument("Invalid elevation direction");
}

glm::vec3 Elevation::point(float x, float y, float depth) const
{
    return m_foot + x * m_right + glm::vec3(0, y, 0) + depth * m_out;
}

void Elevation::panel(glm::vec3 tint, ElevationRect area, float front, float back)
{
    const auto [x, base, width, height] = area;
    if (!((width > 0) && (height > 0) && (front > back)))
        throw std::invalid_argument("Invalid elevation panel");
    const glm::vec3 a = point(x - width / 2, base, front), b = point(x + width / 2, base, front);
    const glm::vec3 rise(0, height, 0), offset               = (front - back) * m_out;
    quad(tint, a, b, b + rise, a + rise);
    for (const auto& [start, end] :
        { std::pair { a, b }, std::pair { b, b + rise }, std::pair { b + rise, a + rise }, std::pair { a + rise, a } })
        quad(tint, end, start, start - offset, end - offset);
    if (back > 0)
        quad(tint, b - offset, a - offset, a + rise - offset, b + rise - offset);
}

/// @brief Validate grid.
/// @details Require positive openings and bounded pane counts.
/// @param area Input area.
/// @param glazing Input glazing.
static void validateGrid(ElevationRect area, GlazingGrid glazing)
{
    const auto [x, base, width, height]    = area;
    const auto [columns, rows, depth, bar] = glazing;

    if (!((columns > 0) && (columns <= 64) && (rows > 0) && (rows <= 64) && (bar > 0) && (depth > .02f)
            && (width > (columns + 1) * bar) && (height > (rows + 1) * bar)))
        throw std::invalid_argument("Invalid glazing grid");
}

void Elevation::grid(glm::vec3 frame, glm::vec3 glass, ElevationRect area, GlazingGrid glazing)
{
    const auto [x, base, width, height]    = area;
    const auto [columns, rows, depth, bar] = glazing;
    validateGrid(area, glazing);
    const float pitch = (width - bar) / columns, step = (height - bar) / rows;
    const float left = x - width / 2;
    for (int i = 0; i <= columns; ++i) {
        const float edge = left + i * pitch;
        panel(frame, { edge + bar / 2, base, bar, height }, depth);
        if (i == columns)
            break;
        for (int j = 0; j <= rows; ++j) {
            const float y = base + j * step;
            panel(frame, { edge + (pitch + bar) / 2, y, pitch - bar, bar }, depth);
            if (j == rows)
                break;
            const float z = depth - .018f;
            quad(glass, point(edge + bar, y + bar, z), point(edge + pitch, y + bar, z),
                point(edge + pitch, y + step, z), point(edge + bar, y + step, z));
        }
    }
}

void Elevation::bow(glm::vec3 tint, ElevationRect area, float radius, float depth, BowLettering label)
{
    const auto [x, base, width, height] = area;
    const auto [text, ink]              = label;
    if (!((width > 0) && (height > 0) && (radius > 0)))
        throw std::invalid_argument("Invalid bow dimensions");
    const glm::vec3 rise(0, height, 0), centre = point(x, base, depth);
    glm::vec3 previous = point(x - width / 2, base, depth);
    for (int i = 1; i <= 16; ++i) {
        const float angle    = glm::pi<float>() * i / 16;
        const glm::vec3 next = point(x - width / 2 * std::cos(angle), base, depth + radius * std::sin(angle));
        quad(tint, previous, next, next + rise, previous + rise);
        triangle(tint, centre + rise, previous + rise, next + rise);
        previous = next;
    }
    if (text.empty())
        return;
    // Wrap the fitted baseline over the central arc. Keep the lettering
    // just outside the faceted skin even along the wider glyph chords.
    const size_t first = m_vertices.size();
    lettering(ink, glm::vec3(0), glm::vec3(1, 0, 0), text, width * .94f, std::min(.29f, height * .16f));
    for (size_t i = first; i < m_vertices.size(); ++i) {
        Vertex& vertex    = m_vertices[i];
        const float angle = 2 * vertex.position.x / width;

        vertex.normal = glm::normalize(m_right * (radius * std::sin(angle)) + m_out * (.5f * width * std::cos(angle)));
        vertex.position
            = point(x + width * .5f * std::sin(angle),
                  base + height - std::min(.46f, height * .25f) + vertex.position.y, depth + radius * std::cos(angle))
            + .018f * vertex.normal;
    }
}

void Elevation::cover(glm::vec3 tint, float x, float width, CoverProfile profile)
{
    const auto [rear, lip, run, thickness] = profile;
    if (!((width > 0) && (run > 0) && (thickness > 0)))
        throw std::invalid_argument("Invalid cover dimensions");
    const glm::vec3 a = point(x - width / 2, rear, 0), b = point(x - width / 2, lip, run);
    const glm::vec3 across = width * m_right, drop(0, thickness, 0);
    quad(tint, a, b, b + across, a + across);
    quad(tint, b - drop, a - drop, a + across - drop, b + across - drop);
    for (const auto& [start, end] : { std::pair { a, b }, std::pair { b, b + across },
             std::pair { b + across, a + across }, std::pair { a + across, a } })
        quad(tint, end, start, start - drop, end - drop);
}

Orion::Vertex MeshPaint::vertex(
    glm::vec3 position, glm::vec3 normal, [[maybe_unused]] glm::vec3 projection, float unlit) const
{
    return { position, normal, tint, unlit };
}

std::optional<float> clearBand(float bottom, float top, float height, std::span<const glm::vec2> occupied)
{
    if (!((height > 0) && std::isfinite(height) && std::isfinite(bottom) && std::isfinite(top)))
        return { };
    std::vector<glm::vec2> intervals(occupied.begin(), occupied.end());
    for (glm::vec2 interval : intervals) {
        if (!((interval.x <= interval.y) && std::isfinite(interval.x) && std::isfinite(interval.y)))
            return { };
    }
    std::ranges::sort(intervals, { }, &glm::vec2::x);
    for (glm::vec2 interval : intervals) {
        if (bottom + height <= interval.x)
            break;
        bottom = std::max(bottom, interval.y);
    }
    if (bottom + height > top)
        return { };
    return bottom;
}

/// @brief Position artwork inside one display pane.
/// @details The origin is on the sill and dimensions are in metres.
struct DisplayPane {
    glm::vec3 origin; ///< Centre at sill height.
    glm::vec3 right; ///< Unit reading axis.
    float width; ///< Pane width.
    float height; ///< Distance to transom.
    int index; ///< Zero-based index from the door.
};
namespace {
constexpr glm::vec3 ivory { .91f, .86f, .72f }; ///< Light trim and reflected highlights.
constexpr glm::vec3 gold { .94f, .65f, .19f }; ///< Warm display accents.
constexpr glm::vec3 steel { .54f, .64f, .69f }; ///< Metal frames and supports.

/// @brief Salon display.
/// @details Layer the salon artwork behind the window frame.
/// @tparam PanelFn Callable for panel.
/// @param panel Input panel.
/// @param mesh Mesh receiving the generated vertices.
/// @tparam PointFn Callable for point.
/// @param point Input point.
template <typename PanelFn, typename PointFn>
static void salonDisplay(const PanelFn& panel, MeshBuilder<>& mesh, const PointFn& point)
{
    const glm::vec3 leather(.64f, .12f, .11f);
    panel(gold, 0, .34f, .64f, .57f, 0);
    panel({ .42f, .63f, .7f }, 0, .36f, .59f, .53f, 1);
    mesh.quad(ivory, point(-.29f, .52f, 2), point(-.29f, .42f, 2), point(.21f, .89f, 2), point(.1f, .89f, 2));
    panel({ .26f, .15f, .1f }, 0, .35f, .95f, .06f, 3);
    panel(steel, 0, .07f, .46f, .035f, 4);
    panel(steel, 0, .105f, .08f, .16f, 4);
    panel(leather, 0, .22f, .67f, .095f, 5);
    panel(leather * .8f, 0, .315f, .52f, .23f, 5);
    panel(leather, 0, .53f, .28f, .075f, 6);
    for (float side : { -.32f, .32f })
        panel(steel, side, .31f, .075f, .11f, 6);
}

/// @brief Pharmacy display.
/// @details Layer the pharmacy artwork behind the window frame.
/// @param index Zero-based position.
/// @param scale Input scale.
/// @param height Height in metres.
/// @tparam PanelFn Callable for panel.
/// @param panel Input panel.
template <typename PanelFn>
static void pharmacyDisplay(int index, const float& scale, float height, const PanelFn& panel)
{
    const glm::vec3 green(.04f, .8f, .32f);
    if (index == 0) {
        const float arm = scale / height * .2f;
        panel(green, 0, .66f - arm * 1.5f, .2f, arm * 3, 1, .55f);
        for (float side : { -.2f, .2f })
            panel(green, side, .66f - arm * .5f, .2f, arm, 1, .55f);
    } else {
        panel(steel, 0, .41f, 1.f, .035f, 0);
        for (int i = -1; i <= 1; ++i) {
            const float x = i * .29f;
            const float h = static_cast<bool>(i) ? .19f : .28f;
            panel(
                static_cast<bool>(i) ? glm::vec3(.25f, .59f, .67f) : glm::vec3(.69f, .32f, .09f), x, .445f, .22f, h, 1);
            panel(ivory, x, .445f + h, .15f, .05f, 2);
            panel(ivory, x, .48f, .22f, .09f, 2);
        }
    }
    panel(ivory, 0, .05f, 1.f, .14f, 2);
    panel(green, 0, .16f, 1.f, .03f, 3);
    for (int i = -2; i <= 2; ++i) {
        const float x = .18f * i;
        panel(steel, x, .19f, .15f, static_cast<bool>(i % 2) ? .11f : .16f, 2);
        panel(ivory, x, .21f, .15f, .05f, 3);
    }
}

/// @brief Parcels display.
/// @details Layer the parcels artwork behind the window frame.
/// @tparam PanelFn Callable for panel.
/// @param panel Input panel.
/// @param mesh Mesh receiving the generated vertices.
/// @tparam PointFn Callable for point.
/// @param point Input point.
template <typename PanelFn, typename PointFn>
static void parcelsDisplay(const PanelFn& panel, MeshBuilder<>& mesh, const PointFn& point)
{
    panel(ivory, 0, .05f, 1.f, .08f, 0);
    auto gift = [&](float x, float y, float size, glm::vec3 wrap, int layer) {
        const float h = size * .65f;
        panel(wrap, x, y, size, h, layer);
        panel(gold, x, y + h * .6f, size, .03f, layer + 1);
        panel(ivory, x, y, .055f, h, layer + 2);
        for (float side : { -1.f, 1.f }) {
            const float end = x + side * size * .32f;
            mesh.triangle(gold, point(x, y + h, layer), point(end, y + h + .045f - side * .045f, layer),
                point(end, y + h + .045f + side * .045f, layer));
        }
    };
    gift(-.17f, .13f, .58f, { .91f, .24f, .33f }, 1);
    gift(.23f, .13f, .47f, { .09f, .58f, .56f }, 4);
    gift(-.17f, .507f, .32f, { .57f, .33f, .78f }, 4);
}

/// @brief Garments display.
/// @details Layer the garments artwork behind the window frame.
/// @tparam PanelFn Callable for panel.
/// @param panel Input panel.
/// @param index Zero-based position.
/// @tparam PointFn Callable for point.
/// @param point Input point.
/// @param mesh Mesh receiving the generated vertices.
template <typename PanelFn, typename PointFn>
static void garmentsDisplay(const PanelFn& panel, int index, const PointFn& point, MeshBuilder<>& mesh)
{
    panel(steel, 0, .86f, 1.f, .03f, 0);
    panel(gold, 0, .7f, .025f, .16f, 1);
    const glm::vec3 fabric = static_cast<bool>(index % 2) ? ivory : glm::vec3(.16f, .62f, .68f);
    panel(fabric, 0, .18f, .5f, .54f, 2);
    for (float side : { -1.f, 1.f }) {
        const float x            = .25f * side;
        const glm::vec3 shoulder = point(x, .72f, 2);
        const glm::vec3 seam     = point(x, .54f, 2);
        const glm::vec3 cuff     = point(.5f * side, .525f, 2);
        const glm::vec3 hem      = point(.41f * side, .45f, 2);
        if (side < 0)
            mesh.quad(fabric, shoulder, cuff, hem, seam);
        else
            mesh.quad(fabric, shoulder, seam, hem, cuff);
    }
    mesh.triangle(gold, point(-.12f, .72f, 3), point(0, .61f, 3), point(.12f, .72f, 3));
}

/// @brief Flowers display.
/// @details Layer the flowers artwork behind the window frame.
/// @tparam PanelFn Callable for panel.
/// @param panel Input panel.
/// @param mesh Mesh receiving the generated vertices.
/// @tparam PointFn Callable for point.
/// @param point Input point.
template <typename PanelFn, typename PointFn>
static void flowersDisplay(const PanelFn& panel, MeshBuilder<>& mesh, const PointFn& point)
{
    for (int i = -1; i <= 1; ++i) {
        const float x = i * .26f;
        const float y = static_cast<bool>(i) ? .52f : .74f;
        panel({ .17f, .56f, .22f }, x, .22f, .035f, y - .22f, 0);
        const glm::vec3 petals = static_cast<bool>(i) ? glm::vec3(.93f, .42f, .57f) : ivory;
        panel(petals, x, y - .11f, .12f, .22f, 1);
        panel(petals, x, y - .05f, .25f, .1f, 2);
        panel(gold, x, y - .035f, .08f, .07f, 3);
    }
    mesh.quad(glm::vec3(.68f, .27f, .14f), point(-.28f, .06f, 4), point(.28f, .06f, 4), point(.39f, .31f, 4),
        point(-.39f, .31f, 4));
    panel(ivory, 0, .29f, .82f, .04f, 5);
}

/// @brief Fit one trade display between adjacent window mullions.
/// @details Local artwork is centred horizontally and measured up from the sill.
/// Layer the silhouettes between the glass and the frame in street-facing order.
/// @param mesh Destination for the coloured triangles.
/// @param display Treatment selected by the caller.
/// @param pane Pane dimensions and placement.
static void tradeDisplay(MeshBuilder<>& mesh, StorefrontDisplay display, DisplayPane pane)
{
    const auto [origin, right, width, height, index] = pane;
    const glm::vec3 up(0, 1, 0);
    const glm::vec3 out = glm::cross(right, up);
    const float scale   = std::min(.86f * width, .82f * height);

    auto point = [&](float x, float y, int layer) {
        return origin + x * scale * right + y * height * up + (.089f + .004f * layer) * out;
    };
    auto panel = [&](glm::vec3 tint, float x, float y, float w, float h, int layer, float glow = 0.f) {
        mesh.quad(tint, point(x - w / 2, y, layer), point(x + w / 2, y, layer), point(x + w / 2, y + h, layer),
            point(x - w / 2, y + h, layer), glow);
    };
    if (display == StorefrontDisplay::salon) {
        salonDisplay(panel, mesh, point);
    } else if (display == StorefrontDisplay::pharmacy) {
        pharmacyDisplay(index, scale, height, panel);
    } else if (display == StorefrontDisplay::parcels) {
        parcelsDisplay(panel, mesh, point);
    } else if (display == StorefrontDisplay::garments) {
        garmentsDisplay(panel, index, point, mesh);
    } else if (display == StorefrontDisplay::flowers) {
        flowersDisplay(panel, mesh, point);
    } else {
        // Plain or unhandled display styles add no trade props.
    }
}
}

/// @brief Validate frontage.
/// @details Check the unit reading axis and storefront dimensions.
/// @param width Width in metres.
/// @param style Input style.
/// @param right Input right.
static void validateFrontage(float width, const StorefrontStyle& style, glm::vec3 right)
{
    if (!((width >= 3) && (width <= 30) && (style.sill >= .25f) && (style.sill <= 1.2f) && (style.pane >= .3f)
            && (style.pane <= 3) && (std::abs(right.y) < 1e-5f) && (std::abs(glm::length(right) - 1) < 1e-5f)))
        throw std::invalid_argument("Invalid storefront dimensions");
}

/// @brief Construct the two window bays of a shop.
/// @details Borrow the mesh and style until emitting both sides.
struct ShopWindows {
    MeshBuilder<>& mesh; ///< Destination triangles.
    const StorefrontStyle& style; ///< Project finishes.
    glm::vec3 right; ///< Unit reading axis.
    float half; ///< Half width in metres.
    glm::vec3 up; ///< Vertical axis.
    glm::vec3 frame; ///< Frame colour.
    glm::vec3 brass; ///< Metal tint.
    float span; ///< Width per bay.
    int panes; ///< Panes per bay.

    /// @brief Shelves.
    /// @details Stock three shelves with alternating groups of products.
    /// @param mid Input mid.
    /// @param left Input left.
    /// @param side Input side.
    /// @param opening Input opening.
    /// @tparam InsetFn Callable for inset.
    /// @param inset Input inset.
    template <typename InsetFn>
    void shelves(const float& mid, const float& left, float side, const float& opening, const InsetFn& inset) const
    {
        const int slots  = int(span / .22f);
        const float slot = span / slots;
        for (int row = 0; row < 3; ++row) {
            const float shelf = style.sill + opening * (.08f + .235f * row);
            inset({ .35f, .34f, .31f }, mid, shelf, span, .035f, .103f);
            for (int i = 0; i < slots; ++i) {
                const int group = (i / 3 + row * 5 + (side > 0 ? 2 : 0));
                constexpr glm::vec3 colours[]
                    = { { .36f, .48f, .52f }, { .53f, .36f, .29f }, { .21f, .33f, .38f }, { .56f, .51f, .39f } };
                const float size = (.10f + .025f * (group % 5)) * opening;
                const float x    = left + (i + .5f) * slot;
                inset(colours[group % 4], x, shelf + .035f, slot * .79f, size, .096f);
                inset({ .53f, .55f, .5f }, x, shelf + .035f + size * .54f, slot * .65f, .027f, .101f);
            }
        }
    }

    /// @brief Pendants.
    /// @details Centre a suspended lamp in each pane.
    /// @param left Input left.
    /// @param opening Input opening.
    /// @tparam InsetFn Callable for inset.
    /// @param inset Input inset.
    /// @tparam PointFn Callable for point.
    /// @param point Input point.
    template <typename InsetFn, typename PointFn>
    void pendants(const float& left, const float& opening, const InsetFn& inset, const PointFn& point) const
    {
        for (int i = 0; i < panes; ++i) {
            const float x      = left + (i + .5f) * span / panes;
            const float radius = std::min(.19f, span / panes * .32f);
            const float y      = 1.94f - .32f * opening;
            inset({ .05f, .04f, .03f }, x, y, .018f, 1.94f - y, .094f);
            mesh.quad(brass, point(x - radius, y, .1f), point(x + radius, y, .1f), point(x + .04f, y + .15f, .1f),
                point(x - .04f, y + .15f, .1f));
            inset({ 1.f, .79f, .43f }, x, y - .04f, radius * 1.8f, .04f, .103f, .75f);
        }
    }

    /// @brief Build.
    /// @details Emit glazing, inset artwork and mouldings from left to right.
    /// @tparam PointFn Callable for point.
    /// @param point Input point.
    /// @tparam GlassFn Callable for glass.
    /// @param glass Input glass.
    /// @tparam MouldingFn Callable for moulding.
    /// @param moulding Input moulding.
    template <typename PointFn, typename GlassFn, typename MouldingFn>
    void build(const PointFn& point, const GlassFn& glass, const MouldingFn& moulding)
    {
        for (float side : { -1.f, 1.f }) {
            const float mid  = side * (.62f + span * .5f);
            const float left = mid - span * .5f;
            glass(left, style.sill, span, 2.35f, .083f);
            // Keep the shallow display relief behind the projecting mullions.
            auto inset = [&](glm::vec3 tint, float x, float y, float w, float h, float z, float glow = 0.f) {
                const glm::vec3 a = point(x - w * .5f, y, z);
                mesh.quad(tint, a, a + w * right, a + w * right + h * up, a + h * up, glow);
            };
            const float opening = 1.94f - style.sill;
            if (style.display == StorefrontDisplay::shelves) {
                shelves(mid, left, side, opening, inset);
            } else if (style.display == StorefrontDisplay::bars) {
                for (int row = 1; row <= 2; ++row)
                    moulding(frame, mid, style.sill + row * opening / 3, span, .033f, .084f, .117f);
                inset(brass, mid, style.sill + .1f, span, .023f, .098f);
            } else if (style.display == StorefrontDisplay::pendants) {
                pendants(left, opening, inset, point);
            } else if (style.display != StorefrontDisplay::plain) {
                const float widthPerPane = span / panes;
                for (int i = 0; i < panes; ++i)
                    tradeDisplay(mesh, style.display,
                        { point(left + (i + .5f) * widthPerPane, style.sill, 0), right, widthPerPane, opening,
                            side < 0 ? panes - 1 - i : i });
            } else {
                // Plain storefronts leave the glazing clear.
            }
            moulding(frame, mid, (style.sill - .65f) * .5f, span, style.sill + .65f, .01f, .115f);
            moulding(frame * .75f, mid, style.sill, span, .07f, .085f, .17f);
            moulding(frame, mid, 1.97f, span, .065f, .085f, .153f);
            for (int i = 1; i < panes; ++i)
                moulding(
                    frame, left + i * span / panes, (2.35f + style.sill) * .5f, .048f, 2.35f - style.sill, .084f, .13f);
            for (float post : { .57f, half - .08f }) {
                moulding(frame, side * post, .85f, .13f, 3.f, .006f, .18f);
                moulding(frame * .8f, side * post, 2.265f, .155f, .13f, .18f, .206f);
                moulding(brass, side * post, 2.19f, .145f, .025f, .18f, .2f);
            }
        }
    }
};

/// @brief Striped awning.
/// @details Project alternating fabric stripes over the entrance.
/// @param style Input style.
/// @param mesh Mesh receiving the generated vertices.
/// @tparam PointFn Callable for point.
/// @param point Input point.
/// @param width Width in metres.
template <typename PointFn>
static void stripedAwning(const StorefrontStyle& style, MeshBuilder<>& mesh, const PointFn& point, float width)
{
    const glm::vec3 up(0, 1, 0), frame = style.frame;
    const float half = width * .5f;
    if (style.awning) {
        const int stripes = 2 * int(width / .62f) + 1;
        for (int i = 0; i < stripes; ++i) {
            const float left       = -half + i * width / stripes;
            const float end        = -half + (i + 1) * width / stripes;
            const glm::vec3 fabric = static_cast<bool>(i % 2) ? style.ink : frame;
            const glm::vec3 a      = point(left, 2.18f, .83f);
            const glm::vec3 b      = point(end, 2.18f, .83f);
            mesh.quad(fabric, a, b, point(end, 2.35f, .18f), point(left, 2.35f, .18f));
            mesh.quad(fabric, a - .09f * up, b - .09f * up, b, a);
        }
    }
}

Mesh storefront(ShopFrontage frontage, const StorefrontStyle& style, std::string_view name, bool signOnly)
{
    auto [foot, right, width] = frontage;
    validateFrontage(width, style, right);
    MeshBuilder<> mesh;
    const glm::vec3 up(0, 1, 0);
    const glm::vec3 out   = glm::cross(right, up);
    const glm::vec3 frame = style.frame;
    const glm::vec3 brass(.81f, .61f, .29f);
    const float half = width * .5f;
    auto point       = [&](float x, float y, float z) { return foot + x * right + y * up + z * out; };
    // Give the cornice, posts and rails real returns for oblique street views.
    auto moulding = [&](glm::vec3 colour, float x, float y, float w, float h, float back, float depth) {
        const glm::vec3 a      = point(x - w * .5f, y - h * .5f, depth);
        const glm::vec3 b      = a + w * right;
        const glm::vec3 c      = b + h * up;
        const glm::vec3 d      = a + h * up;
        const glm::vec3 offset = (depth - back) * out;
        mesh.quad(colour, a, b, c, d);
        for (const auto& [start, end] :
            { std::pair { a, b }, std::pair { b, c }, std::pair { c, d }, std::pair { d, a } })
            mesh.quad(colour, end, start, start - offset, end - offset);
    };
    const float face = signOnly ? .27f : .21f;
    moulding(frame, 0, 2.58f, width, .46f, .01f, face);
    moulding(frame * .78f, 0, 2.82f, width, .06f, .01f, face + .055f);
    moulding(style.ink, 0, 2.375f, width, .025f, face, face + .012f);
    mesh.lettering(style.ink, point(0, 2.6f, face + .014f), right, name, width - .32f, .265f);
    if (signOnly)
        return mesh.release();

    auto glass = [&](float left, float bottom, float span, float top, float depth) {
        const glm::vec3 dark(.055f, .095f, .12f), sky(.18f, .29f, .35f);
        mesh.patch(
            { Vertex { point(left, bottom, depth), out, dark }, Vertex { point(left + span, bottom, depth), out, dark },
                Vertex { point(left + span, top, depth), out, sky }, Vertex { point(left, top, depth), out, sky } });
    };
    // The door sits behind the two display windows.
    glass(-.53f, .06f, 1.06f, 2.35f, .028f);
    moulding(frame, 0, .105f, 1.06f, .21f, .03f, .067f);
    moulding(frame, 0, 2.06f, 1.06f, .085f, .03f, .074f);
    moulding(frame, 0, 1.03f, 1.06f, .065f, .03f, .074f);
    moulding(brass, .39f, 1.06f, .035f, .43f, .074f, .12f);
    const float span = half - .74f;
    const int panes  = int(std::ceil(span / style.pane));
    ShopWindows { mesh, style, right, half, up, frame, brass, span, panes }.build(point, glass, moulding);
    stripedAwning(style, mesh, point, width);
    return mesh.release();
}

/// @brief Validate rings.
/// @details Require finite, increasing sections with positive radii.
/// @param sections Input sections.
/// @param rings Input rings.
static void validateRings(const std::initializer_list<LoftSection>& sections, const LoftSection* rings)
{
    for (size_t i = 0; i < sections.size(); ++i) {
        const LoftSection& ring = rings[i];
        if (!((ring.width > 0) && (ring.depth > 0)) || (static_cast<bool>(i) && !(ring.y > rings[i - 1].y))
            || !std::isfinite(ring.width) || !std::isfinite(ring.depth) || !std::isfinite(ring.y)
            || !std::isfinite(ring.x) || !std::isfinite(ring.z))
            throw std::invalid_argument("Invalid loft section");
    }
}

/// @brief Sample ring.
/// @details Weight adjacent slopes equally while sampling normals.
/// @param rings Input rings.
/// @param i Current index.
/// @param sides Input sides.
/// @param sections Input sections.
/// @param current Updated current.
static void sampleRing(const LoftSection* rings, size_t i, int sides,
    const std::initializer_list<LoftSection>& sections, std::vector<Vertex>& current)
{
    const LoftSection& ring = rings[i];
    for (int j = 0; j < sides; ++j) {
        float angle = glm::two_pi<float>() * j / sides;
        float x     = std::sin(angle);
        float z     = std::cos(angle);
        auto point  = [&](const LoftSection& r) { return glm::vec3(r.x + r.width * x, r.y, r.z + r.depth * z); };
        glm::vec3 p = point(ring);
        // Weight adjacent slopes equally even when the profile samples are uneven.
        glm::vec3 vertical(0);
        if (static_cast<bool>(i))
            vertical += glm::normalize(p - point(rings[i - 1]));
        if (i + 1 < sections.size())
            vertical += glm::normalize(point(rings[i + 1]) - p);
        glm::vec3 tangent(ring.width * z, 0, -ring.depth * x);
        current[static_cast<unsigned long>(j)] = { p, glm::normalize(glm::cross(tangent, vertical)) };
    }
}

std::vector<Vertex> ellipticalLoft(std::initializer_list<LoftSection> sections, int sides)
{
    if ((sections.size() < 2) || (sides < 3))
        throw std::invalid_argument("Insufficient loft sections or samples");
    const LoftSection* rings = sections.begin();
    validateRings(sections, rings);
    std::vector<Vertex> result;
    result.reserve(6 * sections.size() * static_cast<unsigned long>(sides));
    std::vector<Vertex> prior(static_cast<unsigned long>(sides)), current(static_cast<unsigned long>(sides));
    for (size_t i = 0; i < sections.size(); ++i) {
        sampleRing(rings, i, sides, sections, current);
        const LoftSection& ring = rings[i];
        for (int j = 0; j < sides; ++j) {
            int k = (j + 1) % sides;
            if (static_cast<bool>(i))
                result.insert(result.end(),
                    { prior[static_cast<unsigned long>(j)], prior[static_cast<unsigned long>(k)],
                        current[static_cast<unsigned long>(k)], current[static_cast<unsigned long>(k)],
                        current[static_cast<unsigned long>(j)], prior[static_cast<unsigned long>(j)] });
            if (!static_cast<bool>(i) || (i + 1 == sections.size())) {
                glm::vec3 n(0, static_cast<bool>(i) ? 1 : -1, 0);
                result.push_back({ { ring.x, ring.y, ring.z }, n });
                result.push_back({ current[static_cast<unsigned long>(static_cast<bool>(i) ? k : j)].position, n });
                result.push_back({ current[static_cast<unsigned long>(static_cast<bool>(i) ? j : k)].position, n });
            }
        }
        current.swap(prior);
    }
    return result;
}
}
