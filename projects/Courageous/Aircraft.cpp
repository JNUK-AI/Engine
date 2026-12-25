#include "Aircraft.h"
#include "Geometry.h"
#include "Layout.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace Courageous {
const Paint alloy { rgb(0xa7adb0), Finish::Alloy };
const Paint graphite { rgb(0x34383f), Finish::Alloy };
const Paint rubber { rgb(0x212127), Finish::Cloth };

constexpr float ribGap     = .009f;
constexpr float lowerSpan  = 6.67f;
constexpr float upperSpan  = 6.935f;
constexpr float upperSweep = .059f;

/// @brief Locate the ribs shared by the loft and walking outline.
/// @details Resolve the centre cutout, straight bays and the two different tip radii.
/// @param span Half span in metres.
/// @param folding Whether to split at the wing root.
/// @return Ordered distances from the aircraft centreline in metres.
static std::vector<float> stations(float span, bool folding)
{
    if (!folding)
        return { span * .34f, span * .65f, span - .59f, span - .32f, span - .15f, span - .06f, span - .015f, span };
    return { .55f, .86f, .97f, wingRoot, 1.44f, 1.75f, 2.36f, 3.35f, 4.5f, span - 1.65f, span - 1.32f, span - 1.f,
        span - .73f, span - .5f, span - .32f, span - .19f, span - .11f, span - .06f, span - .028f, span - .009f, span };
}

/// @brief Describe one airfoil section.
/// @details Chord limits and rise are relative to the root centre in metres.
struct Section {
    float front; ///< Leading edge.
    float back; ///< Trailing edge.
    float rise; ///< Height gained through dihedral.
    float scale; ///< Remaining fraction of airfoil thickness.
};

/// @brief Sample the Mk I silhouette from the three-view drawing.
/// @details The upper leading edge sweeps aft beyond the hinge. Most tip curvature
/// is on the trailing edge. Leave a narrow end face to close the loft.
/// @param x Distance from centreline in metres.
/// @param span Half span in metres.
/// @param finish Base finish identifying the upper wing, lower wing or tail.
/// @return Local chord, elevation and thickness.
static Section sectionAt(float x, float span, Finish finish)
{
    auto arc = [&](float extent) {
        float t = glm::clamp((x - span + extent) / (extent + .001f), 0.f, 1.f);
        return std::sqrt(1 - t * t);
    };
    if (finish == Finish::Paint) {
        float t     = glm::clamp((x - span + .59f) / .6f, 0.f, 1.f);
        float scale = std::sqrt(1 - t * t);
        float width = .72f * (.52f + .48f * scale);
        return { -width, width, 0, scale };
    }
    bool top       = finish == Finish::UpperWing;
    float distance = std::max(0.f, x - wingRoot - ribGap);
    float sweep    = top ? upperSweep * distance : 0;
    float width    = top ? 1.19f : .99f;
    float front    = -width + sweep + .53f * (1 - arc(.11f));
    float back     = width + sweep - (2 * width - .53f) * (1 - arc(1.65f));
    if (top && (x < 1.44f))
        back = .32f + .81f * glm::smoothstep(.55f, wingRoot - ribGap, x)
            + .06f * glm::smoothstep(wingRoot + ribGap, 1.44f, x) + sweep;
    if (!top)
        back -= .43f * (1 - glm::smoothstep(ribGap, .67f, std::abs(x - wingRoot)));
    return { front, back, distance * (top ? .042f : .018f), arc(1.65f) };
}

bool WingPair::blocks(Point eye) const
{
    Point delta = eye - origin;
    if (std::abs(delta.y - eyes) > .05f)
        return false;
    float x     = std::abs(delta.x) - wingRoot;
    float z     = delta.z - hingeZ;
    float angle = glm::radians(degrees);
    float c     = std::cos(angle);
    float s     = std::sin(angle);
    glm::vec2 local(wingRoot + c * x + s * z, hingeZ - s * x + c * z);

    // Only the lower wing is at walking height. Follow its cut-back root and rounded tip.
    static const std::vector<glm::vec2> outline = [] {
        std::vector<glm::vec2> points;
        for (float station : stations(lowerSpan, true)) {
            if (station < wingRoot)
                continue;
            float across = orion::exactEqual(station, wingRoot) ? station + ribGap : station;
            points.emplace_back(across, sectionAt(across, lowerSpan, Finish::LowerWing).front);
        }
        for (size_t i = points.size(); i > 0; --i) {
            float across = points[i - 1].x;
            points.emplace_back(across, sectionAt(across, lowerSpan, Finish::LowerWing).back);
        }
        return points;
    }();

    return Orion::intersectsConvexOutline(outline, local, radius);
}

/// @brief Fit one split root rib and its rear hinge.
/// @details The fixed fork carries the pin. The middle knuckle and its leaf turn with the panel.
/// @param body Fixed centre section.
/// @param wing Folding panel in aircraft coordinates.
/// @param side Signed span direction.
/// @param centre Centre of the wing chord in metres.
static void rootFittings(Geometry& body, Geometry& wing, float side, Point centre)
{
    Point pin(side * wingRoot, centre.y, hingeZ);
    Point up(0, 1, 0), out(side, 0, 0);
    body.tube(brass, pin - up * .09f, pin + up * .09f, .031f, 12);
    for (float sign : { -1.f, 1.f }) {
        Point cheek = pin + up * (.054f * sign);
        body.tube(graphite, cheek - up * .021f, cheek + up * .021f, .05f, 16);
        body.tube(steel, cheek, pin - out * .15f - Point(0, 0, .23f), .021f);
    }
    wing.tube(alloy, pin - up * .032f, pin + up * .032f, .05f, 16);
    wing.tube(graphite, pin, pin + out * .15f - Point(0, 0, .23f), .031f);
}

/// @brief Define one half of a wing or tailplane.
/// @details The outboard geometry is borrowed for the duration of construction.
struct WingPanel {
    Point centre; ///< Centre of root chord in metres.
    float span; ///< Half span in metres.
    Finish finish; ///< Marking layout.
    Geometry* outer = nullptr; ///< Optional folding section.
};
/// @brief Endpoints of a rib interval.
/// @details Measured in metres from the wing root.
struct RibLimits {
    float inner; ///< Start.
    float outerEdge; ///< End.
};
/// @brief Wing vertex.
/// @details Sample camber and spanwise slope at a rib station.
/// @param surface Input surface.
/// @param side Side of the centreline.
/// @param x Horizontal coordinate.
/// @param index Zero-based position.
/// @param skin Input skin.
/// @return Surface position, normal and marking coordinates.
static Orion::Vertex wingVertex(WingPanel surface, float side, float x, int index, Finish skin)
{
    const auto [centre, span, finish, outer] = surface;
    bool tail                                = finish == Finish::Paint;
    float a                                  = (index % 24) * glm::two_pi<float>() / 24;
    float c                                  = std::cos(a);
    float s                                  = std::sin(a);
    Section rib                              = sectionAt(x, span, finish);
    float width                              = (rib.back - rib.front) * .5f;
    float h                                  = tail ? .065f : .113f;
    float camber                             = tail ? 0 : .033f;
    float height                             = h * s * (1 + .58f * c) + camber * s * s;

    auto chord  = [&](Section section) { return glm::mix(section.front, section.back, .5f - .5f * c); };
    Point p     = centre + Point(side * x, rib.rise + height * rib.scale, chord(rib));
    float slope = h * (c + .58f * (c * c - s * s)) + 2 * camber * s * c;
    Point n(0, width * s, -rib.scale * slope);
    // Make the normal perpendicular to the span tangent including sweep and rise.
    Section left = sectionAt(x - .0005f, span, finish), right = sectionAt(x + .0005f, span, finish);
    n.x = -side
        * ((right.rise - left.rise + height * (right.scale - left.scale)) * n.y + (chord(right) - chord(left)) * n.z)
        / .001f;
    float uv = chord(rib) - (finish == Finish::UpperWing ? upperSweep * std::max(0.f, x - wingRoot - ribGap) : 0);
    return Orion::Vertex { p, glm::normalize(n), tail ? grey : Point(1), 0, 1, { x / 7, .5f + uv / 2.5f },
        unsigned(skin) };
}

/// @brief Rib limits.
/// @details Leave a gap on each side of a folding joint.
/// @param start Input start.
/// @param end Input end.
/// @return Inboard and outboard rib stations in metres.
static RibLimits ribLimits(float start, float end)
{
    float inner     = orion::exactEqual(start, wingRoot) ? start + ribGap : start;
    float outerEdge = orion::exactEqual(end, wingRoot) ? end - ribGap : end;
    return { inner, outerEdge };
}

/// @brief Wing finish.
/// @details Choose the correct paint for the upper or lower side.
/// @param finish Input finish.
/// @param tail Input tail.
/// @param i Current index.
/// @return Finish for the visible side of the wing.
static Finish wingFinish(const Finish& finish, bool tail, int i)
{
    Finish skin = finish;
    if (!tail && (i >= 12) && (finish == Finish::UpperWing))
        skin = Finish::WingUnderside;
    if (!tail && (i < 12) && (finish == Finish::LowerWing))
        skin = Finish::WingCamouflage;
    return skin;
}

/// @brief Loft one half of a flying surface.
/// @details Cosine spacing resolves the leading edge. Reduce chord and thickness around the rounded tip.
/// @param g Airframe receiving the skin.
/// @param side Signed span direction, either -1 or 1.
/// @param surface Placement, finish and folding geometry.
static void flyingSurface(Geometry& g, float side, WingPanel surface)
{
    const auto [centre, span, finish, outer] = surface;
    bool tail                                = finish == Finish::Paint;

    if (static_cast<bool>(outer))
        rootFittings(g, *outer, side, centre);
    float start = 0;
    for (float end : stations(span, outer != nullptr)) {
        Geometry& panel               = static_cast<bool>(outer) && (start >= wingRoot) ? *outer : g;
        const auto [inner, outerEdge] = ribLimits(start, end);
        for (int i = 0; i < 24; ++i) {
            Finish skin = wingFinish(finish, tail, i);
            panel.patch({ wingVertex(surface, side, inner, i, skin), wingVertex(surface, side, inner, i + 1, skin),
                wingVertex(surface, side, outerEdge, i + 1, skin), wingVertex(surface, side, outerEdge, i, skin) });
            // Close both mating faces at their respective skin edges.
            if (static_cast<bool>(outer)
                && ((orion::exactEqual(end, wingRoot)) || (orion::exactEqual(start, wingRoot)))) {
                float root = orion::exactEqual(start, wingRoot) ? inner : outerEdge;
                panel.triangle(steel, centre + Point(side * root, 0, 0),
                    wingVertex(surface, side, root, i, skin).position,
                    wingVertex(surface, side, root, i + 1, skin).position);
            }
            if (orion::exactEqual(end, span))
                panel.triangle(tail ? grey : pale,
                    (wingVertex(surface, side, span, 0, skin).position
                        + wingVertex(surface, side, span, 12, skin).position)
                        * .5f,
                    wingVertex(surface, side, end, i, skin).position,
                    wingVertex(surface, side, end, i + 1, skin).position);
        }
        start = end;
    }
}

/// @brief Turn an open shell about an axle.
/// @details Join consecutive axial offsets and radii without internal end plates.
/// @param g Destination geometry.
/// @param paint Skin finish.
/// @param origin Axle centre in metres.
/// @param axis Unit axle direction.
/// @param profile Axial offset and radius pairs in metres.
static void revolved(Geometry& g, Paint paint, Point origin, Point axis, std::initializer_list<glm::vec2> profile)
{
    Point across = glm::normalize(glm::cross(axis, Point(0, 1, 0)));
    Point up = glm::cross(across, axis), previous = up;
    for (int i = 1; i <= 32; ++i) {
        float angle    = (i % 32) * glm::two_pi<float>() / 32;
        Point next     = across * std::sin(angle) + up * std::cos(angle);
        glm::vec2 last = *profile.begin();
        for (glm::vec2 section : profile) {
            if (section == last)
                continue;
            auto point = [&](glm::vec2 v, Point radial) { return origin + axis * v.x + radial * v.y; };
            g.curved(paint,
                { point(last, previous), point(last, next), point(section, next), point(section, previous) }, previous,
                next);
            last = section;
        }
        previous = next;
    }
}

/// @brief Assemble the fixed radial engine and shaft.
/// @details Leave the collector ring open around nine cylinders and paired pushrods.
/// @param g Airframe receiving the nose assembly.
static void radialEngine(Geometry& g)
{
    Point hub = propellerHub, axis(0, 0, 1);
    revolved(g, alloy, hub, axis, { { .23f, .76f }, { .32f, .785f }, { .73f, .77f }, { .85f, .72f } });
    revolved(g, { rgb(0x79584b), Finish::Alloy }, hub, axis,
        { { .36f, .642f }, { .18f, .645f }, { .14f, .68f }, { .15f, .73f }, { .23f, .76f } });
    g.tube(black, hub + axis * .59f, hub + axis * .88f, .74f, 32);
    g.tube(graphite, hub, hub + axis * .61f, .175f, 24, .26f);
    for (int i = 0; i < 9; ++i) {
        float a = glm::two_pi<float>() * i / 9;
        Point ray(std::sin(a), std::cos(a), 0);
        Point tangent = glm::cross(axis, ray);
        Point base    = hub + axis * .42f;
        g.tube(graphite, base + ray * .19f, base + ray * .69f, .095f, 10, .145f);
        for (int j = 0; j < 6; ++j) {
            Point fin = base + ray * (.41f + .039f * j);
            g.tube(steel, fin, fin + ray * .012f, .144f, 10);
        }
        for (float side : { -1.f, 1.f })
            g.tube(alloy, hub + axis * .16f + ray * .17f + tangent * side * .039f,
                hub + axis * .27f + ray * .61f + tangent * side * .09f, .013f, 5);
    }
}

/// @brief Blurred blade.
/// @details Integrate the exposed arc over a rotating blade.
/// @param a First operand.
/// @param sweep Input sweep.
/// @param axis Direction of the reference axis.
/// @param g Destination geometry.
static void blurredBlade(float a, float sweep, const Point& axis, Geometry& g)
{
    auto sample = [&](int step, float r, Colour tint) {
        float t        = step / 12.f;
        float angle    = a + sweep * (t - .5f) - .04f;
        float coverage = glm::smoothstep(0.f, .24f, std::min(t, 1 - t));
        float opacity  = coverage * std::min(.97f, .28f / (sweep * r));
        return Orion::Vertex { { r * std::sin(angle), r * std::cos(angle), 0 }, -axis, tint, 0, opacity };
    };
    for (int j = 0; j < 12; ++j) {
        float inner = .15f;
        for (float outer : { .36f, .88f, 1.52f, propellerRadius }) {
            Colour tint = inner >= 1.52f ? rgb(0xf4bd36) : black;
            g.patch({ sample(j, inner, tint), sample(j, outer, tint), sample(j + 1, outer, tint),
                sample(j + 1, inner, tint) });
            inner = outer;
        }
    }
}

/// @brief Build a rotating three-blade assembly about its local Z axis.
/// @details At speed, feather the edges of three swept sectors to approximate
/// shutter exposure without drawing repeated opaque blades at aliased angles.
/// @param g Propeller geometry including its spinner.
/// @param sweep Angular exposure in radians, zero for the solid parked blades.
static void propeller(Geometry& g, float sweep)
{
    Point hub(0), axis(0, 0, 1);
    revolved(g, { rgb(0x243e67), Finish::Alloy }, hub, axis,
        { { -.236f, .007f }, { -.21f, .087f }, { -.13f, .152f }, { -.045f, .178f }, { .035f, .178f } });
    for (int i = 0; i < 3; ++i) {
        float a = i * glm::two_pi<float>() / 3 + .17f;
        if (sweep > 0) {
            blurredBlade(a, sweep, axis, g);
            continue;
        }
        Point ray(std::sin(a), std::cos(a), 0), tangent = glm::cross(axis, ray);
        // Twist the section from a thick root to a fine, nearly feathered tip.
        auto blade = [&](float r, float width, int j) {
            float angle    = (j % 10) * glm::two_pi<float>() / 10;
            float pitch    = .76f - .34f * r;
            Point chord    = tangent * std::cos(pitch) + axis * std::sin(pitch);
            Point normal   = glm::cross(ray, chord);
            float depth    = .035f - .016f * r;
            Point position = hub + ray * r + tangent * (.04f * r) + chord * (width * std::cos(angle))
                + normal * (depth * std::sin(angle));
            Point outward = glm::normalize(chord * (depth * std::cos(angle)) + normal * (width * std::sin(angle)));
            Colour colour = r >= 1.52f ? rgb(0xf4bd36) : black;
            return Orion::Vertex { position, outward, colour, 0, 1, { r, j / 10.f }, unsigned(Finish::OutsidePaint) };
        };
        float r = .1f;
        float w = .045f;
        for (glm::vec2 step :
            { glm::vec2(.48f, .115f), { 1, .122f }, { 1.52f, .076f }, { 1.65f, .043f }, { propellerRadius, .01f } }) {
            for (int j = 0; j < 10; ++j) {
                Orion::Vertex first  = blade(r, w, j);
                Orion::Vertex second = blade(r, w, j + 1);
                Orion::Vertex third  = blade(step.x, step.y, j + 1);
                Orion::Vertex fourth = blade(step.x, step.y, j);
                third.tint           = first.tint;
                fourth.tint          = first.tint;
                g.patch({ first, second, third, fourth });
                if (orion::exactEqual(step.x, 1.66f))
                    g.triangle(
                        first.tint, third.position, fourth.position, hub + ray * step.x + tangent * (.04f * step.x));
            }
            r = step.x;
            w = step.y;
        }
    }
}

/// @brief Model the rear cockpit's Vickers K silhouette.
/// @details The static display follows the photograph's shallow barrel angle,
/// pan magazine, raised sights, bracket and paired grips.
/// @param g Airframe receiving the fittings in aircraft metres.
static void rearGun(Geometry& g)
{
    const Paint blued { rgb(0x232730), Finish::Alloy };
    Point pivot(0, 2.39f, 3.39f);
    Point aft = glm::normalize(Point(0, .115f, 1));
    Point up(0, aft.z, -aft.y);
    auto at = [&](float along, float height) { return pivot + aft * along + up * height; };
    g.tube(steel, { 0, 2.03f, 3.39f }, at(0, -.063f), .034f, 16);
    g.tube(graphite, at(0, -.18f), at(0, -.088f), .046f, 16);
    g.disc(steel, { -.08f, 2.325f, 3.39f }, { .08f, 2.325f, 3.39f }, .04f, 16,
        { { .023f, graphite.tint }, { .014f, alloy.tint } });
    g.box(blued, { 0, 2.364f, 3.31f }, { .108f, .093f, .36f });
    for (float side : { -1.f, 1.f }) {
        g.box(graphite, { side * .056f, 2.372f, 3.31f }, { .012f, .043f, .255f });
        g.tube(steel, { side * .06f, 2.32f, 3.39f }, { side * .06f, 2.36f, 3.5f }, .017f);
        g.tube(blued, { side * .053f, 2.273f, 3.106f }, { side * .053f, 2.38f, 3.136f }, .019f);
    }
    g.tube(blued, at(.065f, 0), at(.707f, 0), .016f, 16);
    g.tube(graphite, at(.075f, -.045f), at(.422f, -.045f), .015f, 12);
    g.tube(blued, at(.41f, -.074f), at(.41f, .017f), .02f);
    g.disc(blued, at(.675f, 0), at(.746f, 0), .023f, 16, { { .012f, black } });

    // Rolled pan edges and a short carrying loop above the lid.
    g.tube(graphite, at(0, .034f), at(0, .09f), .143f, 40);
    for (float h : { .036f, .091f })
        g.disc(blued, at(0, h - .005f), at(0, h + .005f), .148f, 40,
            { { .136f, steel }, { .124f, graphite.tint }, { .045f, blued.tint } });
    Point last = at(-.034f, .096f);
    for (int i = 1; i <= 10; ++i) {
        float angle = glm::pi<float>() * i / 10;
        Point next  = at(-.034f * std::cos(angle), .096f + .034f * std::sin(angle));
        g.tube(blued, last, next, .006f);
        last = next;
    }
    g.tube(blued, at(.605f, 0), at(.605f, .129f), .005f);
    g.tube(blued, at(.18f, 0), at(.18f, .107f), .007f);
    Point sight = at(.18f, .129f);
    last        = sight + up * .024f;
    for (int i = 1; i <= 16; ++i) {
        float angle = glm::two_pi<float>() * i / 16;
        Point next  = sight + .024f * (up * std::cos(angle) + Point(std::sin(angle), 0, 0));
        g.tube(blued, last, next, .003f, 6);
        last = next;
    }
}

/// @brief Cockpit station.
/// @details Identify open cockpit stations.
/// @param k Input k.
/// @return Whether the fuselage section has a cockpit opening.
static bool cockpitStation(int k)
{
    bool open = (k == 3) || (k == 5);
    return open;
}

/// @brief Airframe paint.
/// @details Select the upper skin according to the station border.
/// @param k Input k.
/// @param i Current index.
/// @param slate Input slate.
/// @return Paint for the current station and angular segment.
static Paint airframePaint(int k, int i, const Paint& slate)
{
    int border = k >= 6 ? 4 : 2;
    Paint skin = k < 2 ? alloy : Paint(Point(1), Finish::Airframe);
    if ((i >= border) && (i < 16 - border))
        skin = slate;
    return skin;
}

/// @brief Frame rib.
/// @details Add raised bands at reinforced airframe stations.
/// @param k Input k.
/// @param g Destination geometry.
/// @param p Position in local coordinates.
/// @param q Input q.
static void frameRib(int k, Geometry& g, const Point& p, const Point& q)
{
    if ((k == 1) || (k == 2) || (k == 6) || (k == 8))
        g.tube(steel, p, q, .008f, 4);
}

/// @brief Cockpit glazing.
/// @details Add the windscreen, framing and adjacent fittings.
/// @param g Destination geometry.
static void cockpitGlazing(Geometry& g)
{
    rearGun(g);
    auto glass = [](float x, float y, float z) {
        return Orion::Vertex { { x, y, z }, glm::normalize(Point(0, .16f, -.41f)), rgb(0xaad4de), 0, .32f };
    };
    g.patch(
        { glass(-.41f, 2.55f, .29f), glass(.41f, 2.55f, .29f), glass(.26f, 2.96f, .45f), glass(-.26f, 2.96f, .45f) });
    for (float side : { -1.f, 1.f }) {
        g.tube(alloy, { side * .41f, 2.55f, .29f }, { side * .26f, 2.96f, .45f }, .022f);
        g.tube(alloy, { side * .26f, 2.96f, .45f }, { 0, 2.96f, .45f }, .022f);
        g.box(graphite, { side * .737f, 1.93f, -1.34f }, { .13f, .42f, .34f });
        for (int j = 0; j < 9; ++j)
            g.box(steel, { side * .808f, 1.75f + .045f * j, -1.34f }, { .03f, .014f, .34f });
    }
}

/// @brief Loft the tapered hull around the open crew stations.
/// @details Leave the crown open between cockpit frames and line the exposed cut edges.
/// @param g Airframe receiving the shell and seats.
static void airframeSkin(Geometry& g)
{
    Paint slate { rgb(0x46545a), Finish::Alloy };
    // Station, centre height and half dimensions, in metres.
    constexpr glm::vec4 frames[] = { { -1.99f, 2.02f, .66f, .69f }, { -1.32f, 1.99f, .73f, .81f },
        { -.35f, 1.91f, .75f, .86f }, { .26f, 1.85f, .72f, .83f }, { 1.12f, 1.75f, .68f, .8f },
        { 1.32f, 1.72f, .67f, .78f }, { 3.22f, 1.46f, .564f, .67f }, { 4.6f, 1.25f, .435f, .57f },
        { 6.8f, .92f, .22f, .4f }, { 7.94f, .75f, .045f, .24f } };
    auto section                 = [](glm::vec4 f, int i) {
        float a = glm::two_pi<float>() * (i % 32) / 32;
        float s = std::sin(a), c = std::cos(a);
        return Point(f.z * c * (1 + .36f * s * s), f.y + f.w * s * (1 + .24f * c * c), f.x);
    };
    for (int k = 0; k < 9; ++k) {
        glm::vec4 a = frames[k];
        glm::vec4 b = frames[k + 1];
        bool open   = cockpitStation(k);
        for (int i = 0; i < 32; ++i) {
            Point p = section(a, i), q = section(a, i + 1), r = section(b, i + 1), s = section(b, i);
            if (open && (i >= 5) && (i < 11)) {
                g.triangle(dark, p, q, { 0, a.y, a.x });
                g.triangle(dark, r, s, { 0, b.y, b.x });
                continue;
            }
            auto radial = [&](int j) { return glm::cross(section(a, j + 1) - section(a, j + 31), Point(0, 0, 1)); };
            Paint skin  = airframePaint(k, i, slate);
            if (k == 8)
                g.triangle(grey, r, s, { 0, b.y, b.x });
            g.curved(skin, { p, q, r, s }, radial(i), radial(i + 1));
            if (open && ((i == 4) || (i == 11)))
                g.tube({ rgb(0x50372c), Finish::Cloth }, i == 4 ? q : p, i == 4 ? r : s, .033f);
            frameRib(k, g, p, q);
        }
    }
    cockpitGlazing(g);
}

/// @brief Brace a fixed wing centre section to the fuselage.
/// @details Seat the lower V on a common shoulder fitting. Triangulate the cabane
/// above the cockpit and sleeve each strut where it meets its attachment.
/// @param body Stationary aircraft geometry.
/// @param side Signed span direction.
static void centreSectionSupports(Geometry& body, float side)
{
    auto strut = [&](Point a, Point b, Paint finish, float width) {
        Point direction = glm::normalize(b - a);
        body.tube(finish, a, b, width, 12);
        for (Point end : { a, b }) {
            Point inward = end == a ? direction : -direction;
            body.tube(graphite, end, end + inward * .105f, width * 1.15f, 12);
        }
    };
    Point shoulder(side * .71f, 2.18f, -.48f);
    body.disc(steel, shoulder, shoulder + Point(side * .066f, 0, 0), .097f, 16, { { .038f, alloy.tint } });
    strut(shoulder, { side * .94f, 1.54f, -.80f }, pale, .051f);
    strut(shoulder, { side * 1.02f, 1.48f, .42f }, pale, .046f);

    Point forwardHead(side * .94f, 3.61f, -1.21f);
    Point aftFoot(side * .56f, 2.47f, .09f);
    strut({ side * .56f, 2.47f, -1.08f }, forwardHead, steel, .038f);
    strut(aftFoot, forwardHead, steel, .032f);
    strut(aftFoot, { side * .94f, 3.61f, .07f }, steel, .038f);
}

/// @brief Build a detachable practice store and the water-entry spray.
/// @details The crown opens out as it collapses. Each jet has a separate droplet.
/// @param g Empty mesh returned with the torpedo centred at its mount.
/// @param registry Destination for the splash mesh.
static void practiceStore(Geometry& g, Orion::Registry& registry)
{
    Geometry spray;
    spray.splash(rgb(0xd1ebed), rgb(0xf5ffff));
    spray.publishExterior(registry, "Practice splash");
    Point axis = glm::normalize(Point(0, -.115f, 1)), store(0);
    revolved(g, { rgb(0xca1921), Finish::Alloy }, store, axis,
        { { -2.59f, .005f }, { -2.56f, .1f }, { -2.49f, .18f }, { -2.38f, .22f }, { -1.94f, .22f } });
    revolved(g, graphite, store, axis,
        { { -1.94f, .22f }, { 1.35f, .22f }, { 1.95f, .18f }, { 2.76f, .07f }, { 3.04f, .05f } });
    revolved(g, graphite, store, axis, { { 2.8f, .21f }, { 3.07f, .21f } });
    for (float z : { -.52f, .53f })
        g.tube(black, store + axis * (z - .022f), store + axis * (z + .022f), .231f, 24);
    g.box(steel, store + axis * 2.84f, { .41f, .022f, .37f });
    g.box(steel, store + axis * 2.84f, { .022f, .41f, .37f });
}

/// @brief Wing bracing.
/// @details Connect successive struts and preserve folding clearance.
/// @param side Side of the centreline.
/// @param wing Destination for folding wing geometry.
static void wingBracing(float side, Geometry& wing)
{
    Point hinge = hinges[side > 0];
    for (float offset : { -.64f, .64f }) {
        constexpr float rootPost = wingRoot + .12f;
        Point previousBase { }, previousHead { };
        for (float support : { rootPost, 3.35f, 5.78f }) {
            float bay = orion::exactEqual(support, rootPost) ? 0 : support - wingRoot - ribGap;
            Point strutBase(side * support, 1.44f + sectionAt(support, lowerSpan, Finish::LowerWing).rise, offset);
            Point head(side * support, 3.63f + sectionAt(support, upperSpan, Finish::UpperWing).rise,
                offset - .57f + upperSweep * bay);
            if ((orion::exactEqual(support, rootPost)) && (offset > 0)) {
                strutBase = hinge + Point(0, 1.52f, 0);
                head      = hinge + Point(0, 3.54f, 0);
            }
            if ((orion::exactEqual(support, rootPost)) && (offset < 0)) {
                // The forward post rakes ahead of the vertical hinge. Attach both
                // wires inside the bay, clear of the skins and hinge barrels.
                Point lowerEnd = glm::mix(strutBase, head, .18f / 2.19f);
                Point upperEnd = glm::mix(strutBase, head, 2.02f / 2.19f);
                wing.tube(dark, lowerEnd, hinge + Point(0, upperEnd.y, 0), .007f, 6);
                wing.tube(dark, upperEnd, hinge + Point(0, lowerEnd.y, 0), .007f, 6);
            }
            wing.tube(pale, strutBase, head, .043f);
            if (!orion::exactEqual(support, rootPost)) {
                wing.tube(dark, previousBase, head, .007f, 4);
                wing.tube(dark, strutBase, previousHead, .007f, 4);
            }
            previousBase = strutBase;
            previousHead = head;
        }
    }
}

/// @brief Build the parked Swordfish in local metres.
/// @details Both main tyres and the tailwheel touch the deck. The rack stays between the legs.
/// @param g Mesh receiving the airframe and fittings.
/// @param wings Port and starboard folding panels in aircraft coordinates.
static void swordfish(Geometry& g, std::array<Geometry, 2>& wings)
{
    airframeSkin(g);
    radialEngine(g);
    g.box(graphite, { 0, 1.1f, 0 }, { .18f, .36f, 1.37f });
    g.tube(rubber, { -.075f, .17f, 7.39f }, { .075f, .17f, 7.39f }, .17f, 20);
    g.tube(steel, { 0, .17f, 7.39f }, { 0, .74f, 7 }, .052f);
    for (float side : { -1.f, 1.f }) {
        Point wheel(side * 1.29f, .44f, -1.08f), axle(side, 0, 0);
        revolved(g, rubber, wheel, axle,
            { { -.098f, .19f }, { -.126f, .32f }, { -.096f, .396f }, { -.051f, .436f }, { 0, .44f }, { .051f, .436f },
                { .096f, .396f }, { .126f, .32f }, { .098f, .19f } });
        g.disc(alloy, wheel - axle * .1f, wheel + axle * .1f, .21f, 24,
            { { .18f, graphite.tint }, { .08f, steel }, { .04f, brass.tint } });
        for (float z : { -1.7f, .58f })
            g.tube(pale, wheel, { side * .43f, 1.65f, z }, .066f);
        g.tube(pale, wheel, { side * .87f, 1.40f, -.60f }, .079f);
        Geometry& wing = wings[side > 0];
        flyingSurface(g, side, { { 0, 3.63f, -.57f }, upperSpan, Finish::UpperWing, &wing });
        flyingSurface(g, side, { { 0, 1.43f, 0 }, lowerSpan, Finish::LowerWing, &wing });
        flyingSurface(g, side, { { 0, .99f, 7.06f }, 2.38f, Finish::Paint });
        g.tube(steel, { side * .1f, .61f, 7.24f }, { side * 1.63f, .99f, 7.02f }, .029f);
        g.tube(dark, { side * .05f, 2.08f, 7.12f }, { side * 1.63f, .99f, 7.02f }, .009f, 4);
        centreSectionSupports(g, side);
        wingBracing(side, wing);
    }
    // Rounded fin and inset rudder with a tricolour flash on both faces.
    Point last(0, .95f, 5.9f);
    for (Point p : { Point(0, 1.43f, 6.12f), { 0, 1.9f, 6.35f }, { 0, 2.23f, 6.62f }, { 0, 2.41f, 6.94f },
             { 0, 2.46f, 7.26f }, { 0, 2.4f, 7.54f }, { 0, 2.24f, 7.77f }, { 0, 1.96f, 7.92f }, { 0, .84f, 8.08f },
             { 0, .57f, 7.92f }, { 0, .51f, 7.46f }, { 0, .95f, 5.9f } }) {
        for (float side : { -1.f, 1.f })
            g.triangle(grey, { side * .072f, 1.29f, 7.24f }, last, p);
        last = p;
    }
    for (float side : { -1.f, 1.f }) {
        float z = 6.85f;
        for (Colour colour : { signal, white, rgb(0x1a3357) }) {
            float x = side * .076f;
            g.quad(colour, { x, 1.12f, z }, { x, 1.74f, z }, { x, 1.74f, z + .19f }, { x, 1.12f, z + .19f });
            z += .19f;
        }
    }
}

void aircraft(Orion::Registry& registry)
{
    Geometry body;
    Geometry formation;
    Geometry crew;
    Geometry rotor;
    Geometry store;
    practiceStore(store, registry);
    propeller(rotor, 0);
    std::array<Geometry, 2> wings;
    swordfish(body, wings);
    cockpits(body, crew);
    for (Point p : aircraftPositions) {
        formation.append(body, p);
        formation.append(store, p + torpedoMount);
        formation.append(rotor, p + propellerHub);
        if (orion::exactEqual(p.y, flight))
            formation.append(crew, p);
        for (const Geometry& wing : wings)
            formation.append(wing, p);
    }
    formation.publishExterior(registry, "Swordfish");
    body.publishExterior(registry, "Swordfish body");
    store.publishExterior(registry, "Swordfish torpedo");
    crew.publishExterior(registry, "Swordfish crew");
    rotor.publishExterior(registry, "Swordfish propeller");
    propeller(rotor, .78f);
    rotor.publishExterior(registry, "Swordfish idle");
    propeller(rotor, 1.91f);
    rotor.publishExterior(registry, "Swordfish run-up");
    for (int side : { 0, 1 }) {
        Geometry panel;
        panel.append(wings[static_cast<unsigned long>(side)], -hinges[side]);
        panel.publishExterior(registry, static_cast<bool>(side) ? "Swordfish starboard" : "Swordfish port");
    }
}
}
