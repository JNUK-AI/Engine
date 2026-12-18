#include "Aircraft.h"
#include "Geometry.h"
#include "Layout.h"
#include <array>
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace Courageous {
const Paint alloy { rgb(0xa7adb0), Finish::Alloy };
const Paint graphite { rgb(0x34383f), Finish::Alloy };
const Paint rubber { rgb(0x212127), Finish::Cloth };

constexpr float ribGap = .009f;
constexpr float lowerSpan = 6.67f;
constexpr float halfChord = .99f;

/// @brief Locate the ribs shared by the loft and walking outline.
/// @details The first station is skipped on surfaces without a folding joint.
/// @param span Half span in metres.
/// @param folding Whether to split at the wing root.
/// @return Ordered distances from the aircraft centreline in metres.
static std::array<float, 9> stations(float span, bool folding)
{
    return { folding ? wingRoot : 0.f, span * .34f, span * .65f, span - .59f, span - .32f, span - .15f, span - .06f, span - .015f, span };
}

/// @brief Scale the chord and thickness around a rounded tip.
/// @details The final station retains a small end face for the tip cap.
/// @param t Normalized travel through the tip from zero to one.
/// @return Remaining fraction of the elliptical profile.
static float tipScale(float t)
{
    return std::sqrt(1 - t * t);
}

bool WingPair::blocks(Point eye) const
{
    Point delta = eye - origin;
    if (std::abs(delta.y - eyes) > .05f)
        return false;
    float x = std::abs(delta.x) - wingRoot;
    float z = delta.z - hingeZ;
    float angle = glm::radians(degrees);
    float c = std::cos(angle), s = std::sin(angle);
    glm::vec2 local(wingRoot + c * x + s * z, hingeZ - s * x + c * z);

    // Only the lower wing is at walking height. Follow its cut-back root and rounded tip.
    static const std::vector<glm::vec2> outline = [] {
        std::vector<glm::vec2> points { { wingRoot + ribGap, -halfChord } };
        for (float station : stations(lowerSpan, true)) {
            if (station == wingRoot)
                continue;
            float t = glm::clamp((station - lowerSpan + .59f) / .6f, 0.f, 1.f);
            points.emplace_back(station, -halfChord * (.52f + .48f * tipScale(t)));
        }
        for (size_t i = points.size() - 1; i > 0; --i)
            points.emplace_back(points[i].x, -points[i].y);
        points.emplace_back(wingRoot + ribGap, hingeZ - .06f);
        return points;
    }();

    // A disc intersects a convex panel if its centre is inside or within reach of an edge.
    bool inside = true;
    glm::vec2 a = outline.back();
    for (glm::vec2 b : outline) {
        glm::vec2 edge = b - a, offset = local - a;
        inside &= edge.x * offset.y >= edge.y * offset.x;
        float along = glm::clamp(glm::dot(offset, edge) / glm::dot(edge, edge), 0.f, 1.f);
        glm::vec2 gap = offset - along * edge;
        if (glm::dot(gap, gap) <= radius * radius)
            return true;
        a = b;
    }
    return inside;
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

/// @brief Loft one half of a flying surface.
/// @details Cosine spacing resolves the leading edge. Reduce chord and thickness around the rounded tip.
/// @param g Airframe receiving the skin.
/// @param side Signed span direction, either -1 or 1.
/// @param centre Centre of the root chord in metres.
/// @param span Half span in metres.
/// @param outer Optional destination for the folding section beyond the hinge.
/// @param finish Marking layout or plain tail finish.
static void flyingSurface(Geometry& g, float side, Point centre, float span, Finish finish, Geometry* outer = nullptr)
{
    bool tail = finish == Finish::Paint;
    float chord = tail ? .72f : halfChord;
    auto vertex = [&](float x, int index, Finish skin) {
        float a = (index % 24) * glm::two_pi<float>() / 24;
        float c = std::cos(a), s = std::sin(a);
        float t = glm::clamp((x - span + .59f) / .6f, 0.f, 1.f);
        float scale = tipScale(t);
        float width = chord * (.52f + .48f * scale);
        float h = tail ? .065f : .113f;
        float camber = tail ? 0 : .033f;
        float height = h * s * (1 + .58f * c) + camber * s * s;
        // Fair both staggered trailing edges into the same vertical hinge line.
        if (outer && (x == wingRoot - ribGap || x == wingRoot + ribGap) && c < 0)
            width = hingeZ - .06f - centre.z;
        Point p = centre + Point(side * x, height * scale, -width * c);
        float slope = h * (c + .58f * (c * c - s * s)) + 2 * camber * s * c;
        Point n(0, width * s, -scale * slope);
        n.x = side * t / (.6f * scale) * (height * n.y - .48f * chord * c * n.z);
        return Engine::Vertex { p, glm::normalize(n), tail ? grey : Point(1), 0, 1, { x / 7, .5f - width * c / 2.2f }, unsigned(skin) };
    };
    if (outer)
        rootFittings(g, *outer, side, centre);
    float start = 0;
    for (float end : stations(span, outer != nullptr)) {
        if (end == 0)
            continue;
        Geometry& panel = outer && start >= wingRoot ? *outer : g;
        float inner = start == wingRoot ? start + ribGap : start;
        float outerEdge = end == wingRoot ? end - ribGap : end;
        for (int i = 0; i < 24; ++i) {
            Finish skin = finish;
            if (!tail && i >= 12 && finish == Finish::UpperWing)
                skin = Finish::WingUnderside;
            if (!tail && i < 12 && finish == Finish::LowerWing)
                skin = Finish::WingCamouflage;
            panel.patch({ vertex(inner, i, skin), vertex(inner, i + 1, skin), vertex(outerEdge, i + 1, skin), vertex(outerEdge, i, skin) });
            // Close both mating faces at their respective skin edges.
            if (outer && (end == wingRoot || start == wingRoot)) {
                float root = start == wingRoot ? inner : outerEdge;
                panel.triangle(steel, centre + Point(side * root, 0, 0), vertex(root, i, skin).position, vertex(root, i + 1, skin).position);
            }
            if (end == span)
                panel.triangle(tail ? grey : pale, centre + Point(side * span, 0, 0), vertex(end, i, skin).position, vertex(end, i + 1, skin).position);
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
        float angle = (i % 32) * glm::two_pi<float>() / 32;
        Point next = across * std::sin(angle) + up * std::cos(angle);
        glm::vec2 last = *profile.begin();
        for (glm::vec2 section : profile) {
            if (section == last)
                continue;
            auto point = [&](glm::vec2 v, Point radial) { return origin + axis * v.x + radial * v.y; };
            g.curved(paint, { point(last, previous), point(last, next), point(section, next), point(section, previous) }, previous, next);
            last = section;
        }
        previous = next;
    }
}

/// @brief Assemble the exposed radial engine and stopped propeller.
/// @details Leave the collector ring open around nine cylinders and paired pushrods.
/// @param g Airframe receiving the nose assembly.
static void radialEngine(Geometry& g)
{
    Point hub(0, 2.05f, -2.8f), axis(0, 0, 1);
    revolved(g, alloy, hub, axis, { { .23f, .76f }, { .32f, .785f }, { .73f, .77f }, { .85f, .72f } });
    revolved(g, { rgb(0x79584b), Finish::Alloy }, hub, axis, { { .36f, .642f }, { .18f, .645f }, { .14f, .68f }, { .15f, .73f }, { .23f, .76f } });
    g.tube(black, hub + axis * .59f, hub + axis * .88f, .74f, 32);
    g.tube(graphite, hub, hub + axis * .61f, .175f, 24, .26f);
    for (int i = 0; i < 9; ++i) {
        float a = glm::two_pi<float>() * i / 9;
        Point ray(std::sin(a), std::cos(a), 0), tangent = glm::cross(axis, ray);
        Point base = hub + axis * .42f;
        g.tube(graphite, base + ray * .19f, base + ray * .69f, .095f, 10, .145f);
        for (int j = 0; j < 6; ++j) {
            Point fin = base + ray * (.41f + .039f * j);
            g.tube(steel, fin, fin + ray * .012f, .144f, 10);
        }
        for (float side : { -1.f, 1.f })
            g.tube(alloy, hub + axis * .16f + ray * .17f + tangent * side * .039f, hub + axis * .27f + ray * .61f + tangent * side * .09f, .013f, 5);
    }
    for (int i = 0; i < 3; ++i) {
        float a = i * glm::two_pi<float>() / 3 + .17f;
        Point ray(std::sin(a), std::cos(a), 0), tangent = glm::cross(axis, ray);
        // Twist the section from a thick root to a fine, nearly feathered tip.
        auto blade = [&](float r, float width, int j) {
            float angle = (j % 10) * glm::two_pi<float>() / 10;
            float pitch = .76f - .34f * r;
            Point chord = tangent * std::cos(pitch) + axis * std::sin(pitch);
            Point normal = glm::cross(ray, chord);
            float depth = .035f - .016f * r;
            Point position = hub + ray * r + tangent * (.04f * r) + chord * (width * std::cos(angle)) + normal * (depth * std::sin(angle));
            Point outward = glm::normalize(chord * (depth * std::cos(angle)) + normal * (width * std::sin(angle)));
            Colour colour = r >= 1.52f ? rgb(0xf4bd36) : black;
            return Engine::Vertex { position, outward, colour, 0, 1, { r, j / 10.f }, unsigned(Finish::OutsidePaint) };
        };
        float r = .1f, w = .045f;
        for (glm::vec2 step : { glm::vec2(.48f, .115f), { 1, .122f }, { 1.52f, .076f }, { 1.65f, .043f }, { 1.66f, .01f } }) {
            for (int j = 0; j < 10; ++j) {
                Engine::Vertex first = blade(r, w, j), second = blade(r, w, j + 1);
                Engine::Vertex third = blade(step.x, step.y, j + 1), fourth = blade(step.x, step.y, j);
                third.tint = fourth.tint = first.tint;
                g.patch({ first, second, third, fourth });
                if (step.x == 1.66f)
                    g.triangle(first.tint, third.position, fourth.position, hub + ray * step.x + tangent * (.04f * step.x));
            }
            r = step.x;
            w = step.y;
        }
    }
    revolved(g, { rgb(0x243e67), Finish::Alloy }, hub, axis, { { -.236f, .007f }, { -.21f, .087f }, { -.13f, .152f }, { -.045f, .178f }, { .035f, .178f } });
}

/// @brief Loft the tapered hull around the open crew stations.
/// @details Leave the crown open between cockpit frames and line the exposed cut edges.
/// @param g Airframe receiving the shell and seats.
static void airframeSkin(Geometry& g)
{
    Paint slate { rgb(0x46545a), Finish::Alloy };
    // Station, centre height and half dimensions, in metres.
    constexpr glm::vec4 frames[] = { { -1.99f, 2.02f, .66f, .69f }, { -1.32f, 1.99f, .73f, .81f }, { -.35f, 1.91f, .75f, .86f }, { .26f, 1.85f, .72f, .83f }, { 1.12f, 1.75f, .68f, .8f }, { 1.32f, 1.72f, .67f, .78f }, { 3.22f, 1.46f, .564f, .67f }, { 4.6f, 1.25f, .435f, .57f }, { 6.8f, .92f, .22f, .4f }, { 7.94f, .75f, .045f, .24f } };
    auto section = [](glm::vec4 f, int i) {
        float a = glm::two_pi<float>() * (i % 32) / 32;
        float s = std::sin(a), c = std::cos(a);
        return Point(f.z * c * (1 + .36f * s * s), f.y + f.w * s * (1 + .24f * c * c), f.x);
    };
    for (int k = 0; k < 9; ++k) {
        glm::vec4 a = frames[k], b = frames[k + 1];
        bool open = k == 3 || k == 5;
        for (int i = 0; i < 32; ++i) {
            Point p = section(a, i), q = section(a, i + 1), r = section(b, i + 1), s = section(b, i);
            if (open && i >= 5 && i < 11) {
                g.triangle(dark, p, q, { 0, a.y, a.x });
                g.triangle(dark, r, s, { 0, b.y, b.x });
                continue;
            }
            auto radial = [&](int j) { return glm::cross(section(a, j + 1) - section(a, j + 31), Point(0, 0, 1)); };
            int border = k >= 6 ? 4 : 2;
            Paint skin = k < 2 ? alloy : Paint(Point(1), Finish::Airframe);
            if (i >= border && i < 16 - border)
                skin = slate;
            if (k == 8)
                g.triangle(grey, r, s, { 0, b.y, b.x });
            g.curved(skin, { p, q, r, s }, radial(i), radial(i + 1));
            if (open && (i == 4 || i == 11))
                g.tube({ rgb(0x50372c), Finish::Cloth }, i == 4 ? q : p, i == 4 ? r : s, .033f);
            if (k == 1 || k == 2 || k == 6 || k == 8)
                g.tube(steel, p, q, .008f, 4);
        }
    }
    for (float z : { .76f, 1.86f, 2.78f }) {
        float y = 2.47f - .155f * z;
        g.box(black, { 0, y - .29f, z }, { .86f, .15f, .85f });
        g.box({ rgb(0x554232), Finish::Cloth }, { 0, y - .08f, z + .29f }, { .49f, .47f, .093f });
        g.tube(dark, { 0, y + .14f, z + .29f }, { 0, y + .21f, z + .29f }, .14f, 12);
    }
    g.tube(graphite, { 0, 2.02f, 3.08f }, { 0, 2.68f, 3.87f }, .033f);
    auto glass = [](float x, float y, float z) {
        return Engine::Vertex { { x, y, z }, glm::normalize(Point(0, .16f, -.41f)), rgb(0xaad4de), 0, .32f };
    };
    g.patch({ glass(-.41f, 2.55f, .29f), glass(.41f, 2.55f, .29f), glass(.26f, 2.96f, .45f), glass(-.26f, 2.96f, .45f) });
    g.tube(black, { 0, 2.18f, 3.26f }, { 0, 2.41f, 3.55f }, .067f);
    for (float side : { -1.f, 1.f }) {
        g.tube(alloy, { side * .41f, 2.55f, .29f }, { side * .26f, 2.96f, .45f }, .022f);
        g.tube(alloy, { side * .26f, 2.96f, .45f }, { 0, 2.96f, .45f }, .022f);
        g.box(graphite, { side * .737f, 1.93f, -1.34f }, { .13f, .42f, .34f });
        for (int j = 0; j < 9; ++j)
            g.box(steel, { side * .808f, 1.75f + .045f * j, -1.34f }, { .03f, .014f, .34f });
    }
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

/// @brief Build the parked Swordfish in local metres.
/// @details Both main tyres and the tailwheel touch the deck. The practice torpedo hangs between the legs.
/// @param g Mesh receiving the airframe and fittings.
/// @param wings Port and starboard folding panels in aircraft coordinates.
static void swordfish(Geometry& g, std::array<Geometry, 2>& wings)
{
    airframeSkin(g);
    radialEngine(g);
    Point axis = glm::normalize(Point(0, -.115f, 1)), store(0, .735f, 0);
    revolved(g, { rgb(0xca1921), Finish::Alloy }, store, axis, { { -2.59f, .005f }, { -2.56f, .1f }, { -2.49f, .18f }, { -2.38f, .22f }, { -1.94f, .22f } });
    revolved(g, graphite, store, axis, { { -1.94f, .22f }, { 1.35f, .22f }, { 1.95f, .18f }, { 2.76f, .07f }, { 3.04f, .05f } });
    revolved(g, graphite, store, axis, { { 2.8f, .21f }, { 3.07f, .21f } });
    for (float z : { -.52f, .53f })
        g.tube(black, store + axis * (z - .022f), store + axis * (z + .022f), .231f, 24);
    g.box(steel, store + axis * 2.84f, { .41f, .022f, .37f });
    g.box(steel, store + axis * 2.84f, { .022f, .41f, .37f });
    g.box(graphite, { 0, 1.1f, 0 }, { .18f, .36f, 1.37f });
    g.tube(rubber, { -.075f, .17f, 7.39f }, { .075f, .17f, 7.39f }, .17f, 20);
    g.tube(steel, { 0, .17f, 7.39f }, { 0, .74f, 7 }, .052f);
    for (float side : { -1.f, 1.f }) {
        Point wheel(side * 1.29f, .44f, -1.08f), axle(side, 0, 0);
        revolved(g, rubber, wheel, axle, { { -.098f, .19f }, { -.126f, .32f }, { -.096f, .396f }, { -.051f, .436f }, { 0, .44f }, { .051f, .436f }, { .096f, .396f }, { .126f, .32f }, { .098f, .19f } });
        g.disc(alloy, wheel - axle * .1f, wheel + axle * .1f, .21f, 24, { { .18f, graphite.tint }, { .08f, steel }, { .04f, brass.tint } });
        for (float z : { -1.7f, .58f })
            g.tube(pale, wheel, { side * .43f, 1.65f, z }, .066f);
        g.tube(pale, wheel, { side * .87f, 1.40f, -.60f }, .079f);
        Geometry& wing = wings[side > 0];
        flyingSurface(g, side, { 0, 3.63f, -.57f }, 6.935f, Finish::UpperWing, &wing);
        flyingSurface(g, side, { 0, 1.43f, 0 }, lowerSpan, Finish::LowerWing, &wing);
        flyingSurface(g, side, { 0, .99f, 7.06f }, 2.38f, Finish::Paint);
        g.tube(steel, { side * .1f, .61f, 7.24f }, { side * 1.63f, .99f, 7.02f }, .029f);
        g.tube(dark, { side * .05f, 2.08f, 7.12f }, { side * 1.63f, .99f, 7.02f }, .009f, 4);
        centreSectionSupports(g, side);
        Point hinge = hinges[side > 0];
        for (float offset : { -.64f, .64f }) {
            constexpr float rootPost = wingRoot + .12f;
            Point previousBase { }, previousHead { };
            for (float support : { rootPost, 3.35f, 5.78f }) {
                Point strutBase(side * support, 1.44f, offset), head(side * support, 3.63f, offset - .57f);
                if (support == rootPost && offset > 0) {
                    strutBase = hinge + Point(0, 1.52f, 0);
                    head = hinge + Point(0, 3.54f, 0);
                }
                if (support == rootPost && offset < 0) {
                    // The forward post rakes ahead of the vertical hinge. Attach both
                    // wires inside the bay, clear of the skins and hinge barrels.
                    Point lowerEnd = glm::mix(strutBase, head, .18f / 2.19f);
                    Point upperEnd = glm::mix(strutBase, head, 2.02f / 2.19f);
                    wing.tube(dark, lowerEnd, hinge + Point(0, upperEnd.y, 0), .007f, 6);
                    wing.tube(dark, upperEnd, hinge + Point(0, lowerEnd.y, 0), .007f, 6);
                }
                wing.tube(pale, strutBase, head, .043f);
                if (support != rootPost) {
                    wing.tube(dark, previousBase, head, .007f, 4);
                    wing.tube(dark, strutBase, previousHead, .007f, 4);
                }
                previousBase = strutBase;
                previousHead = head;
            }
        }
    }
    // Rounded fin and inset rudder with a tricolour flash on both faces.
    Point last(0, .95f, 5.9f);
    for (Point p : { Point(0, 1.43f, 6.12f), { 0, 1.9f, 6.35f }, { 0, 2.23f, 6.62f }, { 0, 2.41f, 6.94f }, { 0, 2.46f, 7.26f }, { 0, 2.4f, 7.54f }, { 0, 2.24f, 7.77f }, { 0, 1.96f, 7.92f }, { 0, .84f, 8.08f }, { 0, .57f, 7.92f }, { 0, .51f, 7.46f }, { 0, .95f, 5.9f } }) {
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

void aircraft(Engine::Registry& registry)
{
    Geometry body, formation;
    std::array<Geometry, 2> wings;
    swordfish(body, wings);
    for (Point p : aircraftPositions) {
        formation.append(body, p);
        for (const Geometry& wing : wings)
            formation.append(wing, p);
    }
    formation.publishExterior(registry, "Swordfish");
    body.publishExterior(registry, "Swordfish body");
    for (int side : { 0, 1 }) {
        Geometry panel;
        panel.append(wings[side], -hinges[side]);
        panel.publishExterior(registry, side ? "Swordfish starboard" : "Swordfish port");
    }
}
}
