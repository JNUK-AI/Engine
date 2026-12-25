#include "Decks.h"
#include "Hangar.h"
#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace Courageous {

/// @brief Deck openings.
/// @details Collect stair, machinery and lift cutouts in forward order.
/// @param level Deck elevation in metres.
/// @param area Input area.
/// @return Cutouts ordered by their forward edge.
static std::vector<Bounds> deckOpenings(float level, const Bounds& area)
{
    std::vector<Bounds> openings;
    for (Stairs s : stairs) {
        if ((orion::exactEqual(level, s.route.start.y)) && (level > s.route.end.y))
            openings.push_back({ s.route.start.x - s.route.halfWidth, s.route.start.x + s.route.halfWidth,
                s.route.end.z, s.route.start.z });
    }
    if (orion::exactEqual(level, gallery))
        openings.push_back(machineryWell);
    if ((orion::exactEqual(level, flight))
        || ((orion::exactEqual(level, upper)) && (orion::exactEqual(area.left, -hangarHalf)))) {
        for (float z : liftStations) {
            for (Bounds section : liftSections)
                openings.push_back({ section.left, section.right, z + section.minZ, z + section.maxZ });
        }
    }
    std::ranges::sort(openings, { }, &Bounds::minZ);
    return openings;
}

/// @brief Emit deck boards clipped to one platform.
/// @details The destination and opening list remain valid throughout plating.
struct DeckBoards {
    Geometry& g; ///< Mesh destination.
    Colour colour; ///< Base tint.
    float level; ///< Deck elevation.
    Bounds area; ///< Platform extent.
    const std::vector<Bounds>& openings; ///< Sorted cutouts.
    unsigned index; ///< Board number.
    bool bay; ///< Hangar floor treatment.

    /// @brief Top.
    /// @details Shade the upper face with deck wear.
    /// @param p Position in local coordinates.
    /// @param treatment Input treatment.
    /// @return Shaded deck vertex with texture coordinates.
    Orion::Vertex top(Point p, Finish treatment) const
    {
        Finish finish = bay                                                          ? treatment
            : (orion::exactEqual(level, flight)) || (orion::exactEqual(level, mess)) ? Finish::Deck
                                                                                     : Finish::Plate;
        glm::vec2 uv  = coordinates(finish, p, { 0, 1, 0 });
        float tone    = .94f + .045f * Orion::Texture::grain(index, 31);
        if (orion::exactEqual(level, flight)) {
            // Break the repeat along neighbouring planks, including across well cutouts.
            uv.y         = uv.y * (1 + .18f * Orion::Texture::grain(index, 37)) + Orion::Texture::grain(index, 53);
            float edge   = glm::smoothstep(10.f, 14.f, std::abs(p.x));
            float tracks = 1 - glm::smoothstep(.1f, .95f, std::abs(std::abs(p.x) - 1.3f));
            tone -= .17f * edge + .13f * tracks;
        } else {
            // Accumulated grime along the feet of the bulkheads.
            float distance = std::min(p.x - area.left, area.right - p.x);
            tone *= .74f + .26f * glm::smoothstep(0.f, 1.5f, distance);
        }
        return Orion::Vertex { p, { 0, 1, 0 }, colour * tone, 0, 1, uv, unsigned(finish) };
    }

    /// @brief Panels.
    /// @details Mark high wear at the lift edges.
    /// @param left Left edge in metres.
    /// @param r Right edge in metres.
    /// @param f Forward edge in metres.
    /// @param a Aft edge in metres.
    void panels(float left, float r, float f, float a)
    {
        auto panel = [&](float start, float end, Finish treatment) {
            g.patch({ top({ left, level, start }, treatment), top({ left, level, end }, treatment),
                top({ r, level, end }, treatment), top({ r, level, start }, treatment) });
        };
        float start = f;
        if (bay && (orion::exactEqual(level, lower)) && (std::abs((left + r) / 2) < 6.7f)) {
            for (float station : liftStations) {
                for (float edge : { station - 7.3152f, station + 7.3152f }) {
                    panel(start, edge - 0.45f, std::abs((left + r) / 2) < 1 ? Finish::Worn : Finish::Chequer);
                    panel(edge - 0.45f, edge + 0.45f, Finish::Worn);
                    start = edge + 0.45f;
                }
            }
        }
        panel(start, a, bay && (std::abs((left + r) / 2) < 1) ? Finish::Worn : Finish::Chequer);
    }

    /// @brief Slab.
    /// @details Close exposed edges only at boundaries and openings.
    /// @param left Left edge in metres.
    /// @param r Right edge in metres.
    /// @param f Forward edge in metres.
    /// @param a Aft edge in metres.
    void slab(float left, float r, float f, float a)
    {
        if ((r <= left) || (a <= f))
            return;
        // Only expose vertical faces at an opening or the outer edge. Internal
        // board faces otherwise bleed through the deck in a distant overview.
        Point down(0, -0.30f, 0);
        Point lf(left, level, f);
        Point rf(r, level, f);
        Point la(left, level, a);
        Point ra(r, level, a);

        panels(left, r, f, a);
        g.quad((orion::exactEqual(level, flight)) || (orion::exactEqual(level, upper)) ? enamel
                                                                                       : Paint { steel, Finish::Plate },
            lf + down, la + down, ra + down, rf + down);
        g.quad(steel, lf, rf, rf + down, lf + down);
        g.quad(steel, la, ra, ra + down, la + down);
        if ((orion::exactEqual(left, area.left))
            || (std::ranges::any_of(openings, [left](Bounds hole) { return orion::exactEqual(left, hole.right); })))
            g.quad(steel, lf, la, la + down, lf + down);
        if ((orion::exactEqual(r, area.right))
            || (std::ranges::any_of(openings, [r](Bounds hole) { return orion::exactEqual(r, hole.left); })))
            g.quad(steel, rf, ra, ra + down, rf + down);
    }

    /// @brief Build.
    /// @details Clip successive boards to the ordered openings.
    void build()
    {
        // Deck boards run fore and aft. Vary their tone without a coplanar overlay.
        for (float left = area.left; left < area.right;) {
            float r = std::min(left + (orion::exactEqual(level, flight) ? 0.24f : 2.0f), area.right);
            ++index;
            float f = area.minZ;
            for (Bounds hole : openings) {
                if ((hole.right <= left) || (hole.left >= r))
                    continue;
                slab(left, r, f, hole.minZ);
                slab(left, std::min(r, hole.left), hole.minZ, hole.maxZ);
                slab(std::max(left, hole.right), r, hole.minZ, hole.maxZ);
                f = hole.maxZ;
            }
            slab(left, r, f, area.maxZ);
            left = r;
        }
    }
};
void plating(Geometry& g, Colour colour, float level, Bounds area)
{
    std::vector<Bounds> openings = deckOpenings(level, area);
    unsigned index               = 0;
    bool bay                     = ((orion::exactEqual(level, upper)) || (orion::exactEqual(level, lower)))
        && (orion::exactEqual(area.left, -hangarHalf));

    DeckBoards { g, colour, level, area, openings, index, bay }.build();
}

/// @brief Stair treads.
/// @details Close each riser below its own tread.
/// @param g Destination geometry.
/// @param stair Input stair.
static void stairTreads(Geometry& g, const Stairs& stair)
{
    const auto& [route, name, origin] = stair;
    float x                           = route.start.x;
    float z                           = route.start.z;
    float aft                         = route.start.y;
    float fore                        = route.end.y;
    float low                         = std::min(aft, fore);

    int count = route.treadCount();
    for (int i = 0; i < count; ++i) {
        float h       = route.height((i + .5f) / count);
        float depth   = run / count;
        float station = z - (i + .5f) * depth;
        g.box(steel, { x, h - .11f, station }, { 2 * route.halfWidth, .22f, depth });
        g.raised(brass, { x, h, station + std::copysign(depth / 2 - .02f, fore - aft) },
            { 2 * route.halfWidth, .008f, .04f });
        // Fit each side panel below its tread. A single sloping triangle
        // cuts across the exposed steel ends of the steps.
        float top = h - .22f;
        if (top > low) {
            float a = z - i * depth, b = z - (i + 1) * depth;
            for (float edge : { x - route.halfWidth, x + route.halfWidth })
                g.quad(grey, { edge, low, a }, { edge, low, b }, { edge, top, b }, { edge, top, a });
        }
    }
}

void companionways(Geometry& g, Passage& path)
{
    for (Stairs stair : stairs) {
        const auto& [route, name, origin] = stair;
        float x                           = route.start.x;
        float z                           = route.start.z;
        float aft                         = route.start.y;
        float fore                        = route.end.y;
        float high                        = std::max(aft, fore);
        float low                         = std::min(aft, fore);
        float back                        = orion::exactEqual(high, aft) ? z - run : z;
        float landing                     = orion::exactEqual(high, aft) ? z : z - run;
        float underside                   = high - (orion::exactEqual(high, bridge) ? .32f : .30f);
        stairTreads(g, stair);
        // The ship closes the far end with a cross rail or the bridge landing wall.
        if (orion::exactEqual(high, flight))
            path.block(flight, x, back, 2 * route.halfWidth, 2 * handrailRadius);
        if (orion::exactEqual(low, flight))
            path.block(flight, x, landing - .04f, 2 * route.halfWidth, .08f);
        for (float edge : { x - route.halfWidth, x + route.halfWidth }) {
            if (!orion::exactEqual(high, bridge))
                g.rail({ edge, high, z - run }, { edge, high, z }, brass);
            g.rail({ edge, aft, z }, { edge, fore, z - run }, brass);
        }
        if (!orion::exactEqual(high, bridge)) {
            g.rail({ x - route.halfWidth, high, back }, { x + route.halfWidth, high, back }, brass);
            g.sign(name, { x, high + .73f, back + .06f }, orion::exactEqual(high, flight) ? .048f : .07f);
            // Below the crew deck the port rail is close against the tank lining.
            float edge = x + (high <= mess ? route.halfWidth : -route.halfWidth);
            g.sign(origin, { edge, low + .75f, back - .06f }, .034f, { -1, 0, 0 });
        } else
            g.sign(name, { x, high + 2.18f, z - run + .09f }, .05f);
        // The landing slab already closes the top of this end wall.
        g.box(grey, { x, (underside + low) / 2, landing + std::copysign(.04f, aft - fore) },
            { 2 * route.halfWidth, underside - low, .08f });
    }
}

/// @brief Support the flight deck overhang.
/// @details Seats the brace in plates on the deck underside and hangar wall, turning the foot onto an end
/// bulkhead beyond the side plating.
/// @param g Mesh receiving brace and mounting plates.
/// @param side Negative one for port, positive one for starboard.
/// @param z Deck attachment station in metres.
static void deckBrace(Geometry& g, float side, float z)
{
    Point head(side * (flightWidth / 2 - .24f), -.41f, z);
    g.box(steel, head, { .42f, .24f, .4f }, 0, Caps::Bottom);

    // Beyond the side plating, turn the foot onto the end bulkhead.
    // Seat both tube caps inside their plates, clear of the gallery windows.
    Point base(side * 12.17f, -2.2f, z);
    Point plate(.18f, .50f, .42f);
    if ((z < hangarFore) || (z > hangarAft)) {
        base.x = side * 11.6f;
        base.z = z < hangarFore ? hangarFore - .18f : hangarAft + .18f;
        std::swap(plate.x, plate.z);
    }
    g.box(steel, base, plate);
    g.tube(grey, base, head, .075f, 12);
}

/// @brief Carry the flight deck beyond the aft hangar wall.
/// @details Two braced frames project from the jambs to the transverse lattice girder.
/// All attachment points are in ship coordinates, in metres.
/// @param g Mesh receiving the cantilever and aft edge fittings.
static void sternTruss(Geometry& g)
{
    constexpr float root = hangarAft + .24f;
    constexpr float end  = flightAft - .2f;
    constexpr float span = end - root;
    g.box(grey, { 0, -1.1f, end }, { 27.8f, .22f, .32f });
    g.box(steel, { 0, -.42f, end }, { 27.8f, .24f, .36f });
    for (int i = -12; i < 12; ++i) {
        float x = i * 1.15f;
        g.tube(grey, { x, -1.1f, end }, { x, -.42f, end }, .052f);
        g.tube(pale, { x, static_cast<bool>(i % 2) ? -.42f : -1.1f, end },
            { x + 1.15f, static_cast<bool>(i % 2) ? -1.1f : -.42f, end }, .06f);
        if (i % 2 == 0)
            g.box(steel, { x, -.46f, root + span / 2 }, { .15f, .32f, span });
    }
    g.box(grey, { 0, -.85f, root }, { 24, .52f, .42f });
    for (float side : { -1.f, 1.f }) {
        float x = side * 7.65f;
        Point footPoint(x, -5.28f, root);
        g.box(grey, { x, -3, root }, { .56f, 5.4f, .56f });
        g.box(steel, { x, -5.32f, root }, { 1, .46f, .9f });
        g.box(grey, { x, -.78f, root + span / 2 }, { .45f, .86f, span });
        g.tube(grey, footPoint, { x, -1, end }, .24f, 8);
        g.tube(grey, footPoint, { side * 11.75f, -1, end }, .2f, 8);
        // The stern elevation shows a shallow peaked girder with short knees.
        constexpr float face = hangarAft + .78f;
        Point knee(x, -3.33f, face);
        g.tube(grey, { 0, -1.8f, face }, knee, .21f, 8);
        g.tube(pale, { 0, -1.61f, face }, knee + Point(0, .19f, 0), .065f, 6);
        g.tube(grey, footPoint, knee, .18f, 8);
        g.tube(grey, knee, { x, -.85f, root }, .16f, 8);
        for (float offset : { 0.f, 3.f, 6.f }) {
            if ((orion::exactEqual(offset, 0)) && (side < 0))
                continue;
            g.tube(steel, { side * offset, -1.8f - offset * .2f, face }, { side * offset, -.85f, root }, .065f);
        }
        g.tube(grey, footPoint, { side * 12, -.86f, root }, .19f, 8);
        g.tube(grey, { x, -2.55f, root }, { side * 3.2f, -1.08f, end }, .15f, 8);
        g.box(grey, { side * 9, -.76f, root + span / 2 }, { .22f, .92f, span });
        for (int i = 1; i < 4; ++i) {
            float t = i / 4.f;
            float z = root + t * span;
            g.tube(steel, { x, -5.28f + 4.28f * t, z }, { x, -.8f, z }, .095f);
        }
    }
}

/// @brief Bow crescent.
/// @details Wrap the projecting bow in a pale perimeter.
/// @param g Destination geometry.
/// @param deck Input deck.
static void bowCrescent(Geometry& g, const Colour& deck)
{
    // A pale crescent wraps the darker centre of the projecting bow.
    Point centre(0, 0, flightFore);
    Point down(0, -.3f, 0);
    auto nose = [&](int i, float scale) {
        float angle = glm::pi<float>() * i / 48;
        return centre + scale * Point(flightWidth / 2 * std::cos(angle), 0, -noseLength * std::sin(angle));
    };
    for (int i = 0; i < 48; ++i) {
        Point a = nose(i, 1), b = nose(i + 1, 1);
        Point c = nose(i, .65f), d = nose(i + 1, .65f);
        g.triangle({ deck, Finish::Deck }, centre, c, d);
        g.quad(pale, c, a, b, d);
        g.quad(steel, a, a + down, b + down, b);
        g.triangle(steel, centre + down, b + down, a + down);
    }
}

/// @brief Landing ring.
/// @details Paint the landing circle on the deck.
/// @param ringStation Input ring station.
/// @param g Destination geometry.
static void landingRing(const float& ringStation, Geometry& g)
{
    auto ring = [ringStation](int i, float r) {
        float angle = glm::two_pi<float>() * i / 80;
        return Point(r * std::cos(angle), .046f, ringStation - r * std::sin(angle));
    };
    for (int i = 0; i < 80; ++i)
        g.quad(white, ring(i, 6.25f), ring(i, 6.85f), ring(i + 1, 6.85f), ring(i + 1, 6.25f));
}

void landingArea(Geometry& g, Passage& path)
{
    constexpr Colour deck = rgb(0x626566);
    plating(g, deck, flight, decks[0].area);
    sternTruss(g);
    bowCrescent(g, deck);
    constexpr float ringStation = 67;
    landingRing(ringStation, g);
    for (float side : { -1.f, 1.f }) {
        float x = side * flightWidth * .5f;
        g.box(steel, { x - side * .075f, -.23f, (flightAft + flightFore) / 2 }, { .15f, .5f, flightAft - flightFore });
        g.raised(white, { side * 7.25f, 0, 37.5f }, { .58f, .04f, 135 });
        g.tube(grey, { side * 9, upper, -72 }, { side * 9, -.28f, -72 }, .19f);
        for (float z = flightFore + 1; z < flightAft; z += 4) {
            deckBrace(g, side, z);
            if ((side > 0) && (z >= -31) && (z <= 0))
                continue; // The island encloses this stretch of the deck edge.
            g.box(dark, { x * .98f, .025f, z }, { .25f, .06f, .65f });
            g.box(brass, { x * .98f, .061f, z }, { .18f, .018f, .38f }, .7f);
        }
        // Paired catapult tracks forward and transverse arrestor wires aft.
        float track = side * 6.15f;
        g.raised(steel, { track, 0, -53.5f }, { 2.8f, .028f, 36 });
        g.raised(black, { track, .028f, -53.5f }, { .48f, .04f, 36 });
        for (float offset : { -.15f, .15f })
            g.raised(grey, { track + offset, .068f, -53.5f }, { .08f, .055f, 36 });
        for (float z = 36; z < 97; z += 5) {
            if ((std::abs(z - liftStations[1]) < liftLength / 2 + .25f) || (std::abs(z - ringStation) < 7))
                continue;
            Point housing(side * 12.1f, .11f, z);
            constexpr Point size(.65f, .24f, .5f);
            path.block(flight, housing.x, z, size.x, size.z);
            g.box(steel, housing, size);
            g.tube(black, { 0, .05f, z }, { side * 12.1f, .14f, z }, .035f);
        }
    }
    float start = -75;
    for (float z : liftStations) {
        float end = z - liftLength / 2;
        g.raised(white, { 0, 0, (start + end) / 2 }, { .25f, .036f, end - start });
        start = z + liftLength / 2;
    }
    g.raised(white, { 0, 0, (start + 105) / 2 }, { .25f, .036f, 105 - start });
}

void lift(Geometry& g)
{
    constexpr float stripe = .16f;
    for (Bounds section : liftSections) {
        float centre = (section.minZ + section.maxZ) / 2;
        float depth  = section.maxZ - section.minZ;
        g.box({ rgb(0x525d60), Finish::Plate }, { 0, -.16f, centre }, { section.right - section.left, .32f, depth });
        for (float side : { -1.f, 1.f })
            g.raised(pale, { side * (section.right - stripe / 2), 0, centre }, { stripe, .029f, depth });
    }
    // The transverse lines follow only the exposed parts of each step.
    constexpr Bounds waist = liftSections[1];
    for (Bounds end : { liftSections[0], liftSections[2] }) {
        bool forward   = end.minZ < waist.minZ;
        float inset    = forward ? stripe / 2 : -stripe / 2;
        float tip      = forward ? end.minZ : end.maxZ;
        float shoulder = forward ? waist.minZ : waist.maxZ;
        g.raised(pale, { 0, 0, tip + inset }, { 2 * (end.right - stripe), .029f, stripe });
        for (float side : { -1.f, 1.f }) {
            float x = (end.right + waist.right) / 2 - stripe;
            g.raised(pale, { side * x, 0, shoulder + inset }, { waist.right - end.right, .029f, stripe });
        }
    }
    g.raised(white, { 0, 0, 0 }, { .25f, .036f, liftLength });
}

void bulkhead(Geometry& g, Passage& path, WallSection wall, const Portholes* ports)
{
    const auto [y, x, z, width, depth, height] = wall;
    path.block(y, x, z, width, depth);
    // Each band owns its part of the wall, including the door reveals.
    auto band = [&](Colour paint, float bottom, float top, Caps caps) {
        g.box(((orion::exactEqual(y, upper)) || (orion::exactEqual(y, lower))) && (paint != dark)
                ? enamel
                : Paint { paint, Finish::Plate },
            { x, y + (bottom + top) / 2, z }, { width, top - bottom, depth }, 0, caps);
    };
    // Only perimeter walls can project beyond the floor or ceiling.
    Bounds area  = orion::exactEqual(y, mess) ? decks[3].area : decks[1].area;
    bool outside = !area.contains(x - width / 2, z - depth / 2, 0) || !area.contains(x + width / 2, z + depth / 2, 0);
    band(dark, 0, .16f, outside ? Caps::Bottom : Caps::None);
    band(teal, .16f, 1.1f, Caps::None);
    if (static_cast<bool>(ports)) {
        // Retain the full collision footprint and cut both skins of the wall.
        Point fore(x - width / 2, y + 1.1f, z - depth / 2);
        Point aft(x - width / 2, y + 1.1f, z + depth / 2);
        Point across(width, 0, 0), up(0, height - 1.1f, 0);
        ports->plate(g, pale, fore, aft, y + height);
        ports->plate(g, pale, fore + across, aft + across, y + height);
        for (Point end : { fore, aft })
            g.quad(pale, end, end + across, end + across + up, end + up);
        g.quad(pale, fore + up, aft + up, aft + across + up, fore + across + up);
        return;
    }
    band(pale, 1.1f, height, outside ? Caps::Top : Caps::None);
}

bool belowOpening(float x, float z, float level)
{
    return std::ranges::any_of(stairs, [&](Stairs stair) {
        return (orion::exactEqual(stair.route.end.y, level))
            && (std::abs(stair.route.start.x - x) < stair.route.halfWidth) && (z >= stair.route.end.z - .5f)
            && (z <= stair.route.start.z + .5f);
    });
}
}
