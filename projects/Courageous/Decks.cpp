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
        if (level == s.route.start.y && level > s.route.end.y)
            openings.push_back({ s.route.start.x - s.route.halfWidth, s.route.start.x + s.route.halfWidth, s.route.end.z, s.route.start.z });
    }
    if (level == gallery)
        openings.push_back(machineryWell);
    if (level == flight || (level == upper && area.left == -hangarHalf)) {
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
    Orion::Vertex top(Point p, Finish treatment)
    {
        Finish finish = bay ? treatment : level == flight || level == mess ? Finish::Deck
                                                                           : Finish::Plate;
        glm::vec2 uv = coordinates(finish, p, { 0, 1, 0 });
        float tone = .94f + .045f * Orion::Texture::grain(index, 31);
        if (level == flight) {
            // Break the repeat along neighbouring planks, including across well cutouts.
            uv.y = uv.y * (1 + .18f * Orion::Texture::grain(index, 37)) + Orion::Texture::grain(index, 53);
            float edge = glm::smoothstep(10.f, 14.f, std::abs(p.x));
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
    /// @param l Left edge in metres.
    /// @param r Right edge in metres.
    /// @param f Forward edge in metres.
    /// @param a Aft edge in metres.
    void panels(float l, float r, float f, float a)
    {
        auto panel = [&](float start, float end, Finish treatment) {
            g.patch({ top({ l, level, start }, treatment), top({ l, level, end }, treatment), top({ r, level, end }, treatment), top({ r, level, start }, treatment) });
        };
        float start = f;
        if (bay && level == lower && std::abs((l + r) / 2) < 6.7f) {
            for (float station : liftStations) {
                for (float edge : { station - 7.3152f, station + 7.3152f }) {
                    panel(start, edge - .45f, std::abs((l + r) / 2) < 1 ? Finish::Worn : Finish::Chequer);
                    panel(edge - .45f, edge + .45f, Finish::Worn);
                    start = edge + .45f;
                }
            }
        }
        panel(start, a, bay && std::abs((l + r) / 2) < 1 ? Finish::Worn : Finish::Chequer);
    }

    /// @brief Slab.
    /// @details Close exposed edges only at boundaries and openings.
    /// @param l Left edge in metres.
    /// @param r Right edge in metres.
    /// @param f Forward edge in metres.
    /// @param a Aft edge in metres.
    void slab(float l, float r, float f, float a)
    {
        if (r <= l || a <= f)
            return;
        // Only expose vertical faces at an opening or the outer edge. Internal
        // board faces otherwise bleed through the deck in a distant overview.
        Point down(0, -.30f, 0);
        Point lf(l, level, f), rf(r, level, f), la(l, level, a), ra(r, level, a);

        panels(l, r, f, a);
        g.quad(level == flight || level == upper ? enamel : Paint { steel, Finish::Plate }, lf + down, la + down, ra + down, rf + down);
        g.quad(steel, lf, rf, rf + down, lf + down);
        g.quad(steel, la, ra, ra + down, la + down);
        if (l == area.left || std::ranges::any_of(openings, [l](Bounds hole) { return l == hole.right; }))
            g.quad(steel, lf, la, la + down, lf + down);
        if (r == area.right || std::ranges::any_of(openings, [r](Bounds hole) { return r == hole.left; }))
            g.quad(steel, rf, ra, ra + down, rf + down);
    }

    /// @brief Build.
    /// @details Clip successive boards to the ordered openings.
    void build()
    {
        // Deck boards run fore and aft. Vary their tone without a coplanar overlay.
        for (float l = area.left; l < area.right;) {
            float r = std::min(l + (level == flight ? .24f : 2.f), area.right);
            ++index;
            float f = area.minZ;
            for (Bounds hole : openings) {
                if (hole.right <= l || hole.left >= r)
                    continue;
                slab(l, r, f, hole.minZ);
                slab(l, std::min(r, hole.left), hole.minZ, hole.maxZ);
                slab(std::max(l, hole.right), r, hole.minZ, hole.maxZ);
                f = hole.maxZ;
            }
            slab(l, r, f, area.maxZ);
            l = r;
        }
    }
};
void plating(Geometry& g, Colour colour, float level, Bounds area)
{
    std::vector<Bounds> openings = deckOpenings(level, area);
    unsigned index = 0;
    bool bay = (level == upper || level == lower) && area.left == -hangarHalf;

    DeckBoards { g, colour, level, area, openings, index, bay }.build();
}

/// @brief Stair treads.
/// @details Close each riser below its own tread.
/// @param g Destination geometry.
/// @param stair Input stair.
static void stairTreads(Geometry& g, const Stairs& stair)
{
    const auto& [route, name, origin] = stair;
    float x = route.start.x, z = route.start.z;
    float aft = route.start.y, fore = route.end.y;
    float low = std::min(aft, fore);

    int count = route.treadCount();
    for (int i = 0; i < count; ++i) {
        float h = route.height((i + .5f) / count);
        float depth = run / count;
        float station = z - (i + .5f) * depth;
        g.box(steel, { x, h - .11f, station }, { 2 * route.halfWidth, .22f, depth });
        g.raised(brass, { x, h, station + std::copysign(depth / 2 - .02f, fore - aft) }, { 2 * route.halfWidth, .008f, .04f });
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
        float x = route.start.x, z = route.start.z;
        float aft = route.start.y, fore = route.end.y;
        float high = std::max(aft, fore);
        float low = std::min(aft, fore);
        float back = high == aft ? z - run : z;
        float landing = high == aft ? z : z - run;
        float underside = high - (high == bridge ? .32f : .30f);
        stairTreads(g, stair);
        // The ship closes the far end with a cross rail or the bridge landing wall.
        if (high == flight)
            path.block(flight, x, back, 2 * route.halfWidth, 2 * handrailRadius);
        if (low == flight)
            path.block(flight, x, landing - .04f, 2 * route.halfWidth, .08f);
        for (float edge : { x - route.halfWidth, x + route.halfWidth }) {
            if (high != bridge)
                g.rail({ edge, high, z - run }, { edge, high, z }, brass);
            g.rail({ edge, aft, z }, { edge, fore, z - run }, brass);
        }
        if (high != bridge) {
            g.rail({ x - route.halfWidth, high, back }, { x + route.halfWidth, high, back }, brass);
            g.sign(name, { x, high + .73f, back + .06f }, high == flight ? .048f : .07f);
            // Below the crew deck the port rail is close against the tank lining.
            float edge = x + (high <= mess ? route.halfWidth : -route.halfWidth);
            g.sign(origin, { edge, low + .75f, back - .06f }, .034f, { -1, 0, 0 });
        } else
            g.sign(name, { x, high + 2.18f, z - run + .09f }, .05f);
        // The landing slab already closes the top of this end wall.
        g.box(grey, { x, (underside + low) / 2, landing + std::copysign(.04f, aft - fore) }, { 2 * route.halfWidth, underside - low, .08f });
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
    if (z < hangarFore || z > hangarAft) {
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
    constexpr float end = flightAft - .2f;
    constexpr float span = end - root;
    g.box(grey, { 0, -1.1f, end }, { 27.8f, .22f, .32f });
    g.box(steel, { 0, -.42f, end }, { 27.8f, .24f, .36f });
    for (int i = -12; i < 12; ++i) {
        float x = i * 1.15f;
        g.tube(grey, { x, -1.1f, end }, { x, -.42f, end }, .052f);
        g.tube(pale, { x, i % 2 ? -.42f : -1.1f, end }, { x + 1.15f, i % 2 ? -1.1f : -.42f, end }, .06f);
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
            if (offset == 0 && side < 0)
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
            if (side > 0 && z >= -31 && z <= 0)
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
            if (std::abs(z - liftStations[1]) < liftLength / 2 + .25f || std::abs(z - ringStation) < 7)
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
        float depth = section.maxZ - section.minZ;
        g.box({ rgb(0x525d60), Finish::Plate }, { 0, -.16f, centre }, { section.right - section.left, .32f, depth });
        for (float side : { -1.f, 1.f })
            g.raised(pale, { side * (section.right - stripe / 2), 0, centre }, { stripe, .029f, depth });
    }
    // The transverse lines follow only the exposed parts of each step.
    constexpr Bounds waist = liftSections[1];
    for (Bounds end : { liftSections[0], liftSections[2] }) {
        bool forward = end.minZ < waist.minZ;
        float inset = forward ? stripe / 2 : -stripe / 2;
        float tip = forward ? end.minZ : end.maxZ;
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
        g.box((y == upper || y == lower) && paint != dark ? enamel : Paint { paint, Finish::Plate }, { x, y + (bottom + top) / 2, z }, { width, top - bottom, depth }, 0, caps);
    };
    // Only perimeter walls can project beyond the floor or ceiling.
    Bounds area = y == mess ? decks[3].area : decks[1].area;
    bool outside = !area.contains(x - width / 2, z - depth / 2, 0) || !area.contains(x + width / 2, z + depth / 2, 0);
    band(dark, 0, .16f, outside ? Caps::Bottom : Caps::None);
    band(teal, .16f, 1.1f, Caps::None);
    if (ports) {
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
        return stair.route.end.y == level && std::abs(stair.route.start.x - x) < stair.route.halfWidth && z >= stair.route.end.z - .5f && z <= stair.route.start.z + .5f;
    });
}

/// @brief Build a flanged transverse beam with lightening holes.
/// @details Each metre of the central web joins a rectangular perimeter to an octagonal bore.
/// Solid ends retain the seats for the diagonal braces.
/// @param g Mesh receiving the steelwork.
/// @param y Height of the web centre in metres.
/// @param z Beam station in metres.
static void hangarBeam(Geometry& g, float y, float z)
{
    for (float side : { -1.f, 1.f }) {
        g.box(enamel, { 0, y + side * .17f, z }, { 15.24f, .04f, .28f });
        g.box(enamel, { side * 6.31f, y, z }, { 2.62f, .3f, .24f });
    }
    constexpr Point corners[] = { { 1, 0, 0 }, { 1, 1, 0 }, { 0, 1, 0 }, { -1, 1, 0 },
        { -1, 0, 0 }, { -1, -1, 0 }, { 0, -1, 0 }, { 1, -1, 0 } };
    // A single two-sided sheet keeps the repeated webs inexpensive in shadow views.
    for (int cell = -5; cell < 5; ++cell) {
        Point centre(cell + .5f, y, z);
        for (int i = 0; i < 8; ++i) {
            Point a = corners[i], b = corners[(i + 1) % 8];
            Point p = centre + glm::normalize(a) * .115f, q = centre + glm::normalize(b) * .115f;
            Point u = centre + a * Point(.5f, .15f, 0), v = centre + b * Point(.5f, .15f, 0);
            g.quad(enamel, p, q, v, u);
        }
    }
}

/// @brief Fit a raised service gallery inside the hangar.
/// @details Wall brackets carry the deck above the door heads. Interrupt the gallery at each aircraft
/// bay to keep posts and handrails outside the unfolded wings.
/// @param g Mesh receiving the fixed gallery.
/// @param level Hangar floor height in metres.
/// @param side Negative one for port, positive one for starboard.
static void serviceGallery(Geometry& g, float level, float side)
{
    float y = level + 2.78f;
    float edge = side * 6.45f;
    float start = hangarFore + .4f;
    auto section = [&](float end) {
        float mid = (start + end) / 2;
        g.box({ steel, Finish::Plate }, { side * 6.98f, y - .07f, mid }, { 1.1f, .14f, end - start });
        g.box(grey, { edge, y + .065f, mid }, { .08f, .13f, end - start });
        g.rail({ edge, y, start }, { edge, y, end }, grey);
        for (float z : { start, end })
            g.rail({ edge, y, z }, { side * 7.5f, y, z }, grey);
        for (float z = start + 1; z < end; z += 2.5f) {
            Point wall(side * 7.53f, y - .14f, z);
            g.triangle(steel, wall, { edge, wall.y, z }, wall - Point(0, .4f, 0));
        }
    };
    std::vector<std::pair<float, float>> gaps;
    for (Point aircraft : aircraftPositions)
        if (aircraft.y == level)
            gaps.emplace_back(aircraft.z - 2.5f, aircraft.z + 5.5f);
    for (float station : liftStations)
        gaps.emplace_back(station - 5.5f, station + 4.3f);
    for (float stand : hangarStands)
        gaps.emplace_back(stand - 2.5f, stand + 5.5f);
    std::ranges::sort(gaps);
    for (auto [fore, aft] : gaps) {
        section(fore);
        start = aft;
    }
    section(hangarAft - .6f);
}

/// @brief Route boiler exhaust past the starboard hangar wall.
/// @details Six lower casings feed a common overhead collector. Three risers under the
/// island leave the outer lobby and the transverse doorways open.
/// @param g Gallery mesh receiving the plated casings.
/// @param path Walking constraints for the narrow lobby.
/// @param level Hangar floor elevation in metres.
static void uptakes(Geometry& g, Passage& path, float level)
{
    if (level == lower)
        g.box({ grey, Finish::Plate }, { 8.69f, level + 4.12f, -9 }, { 1.86f, 1.52f, 34 }, 0, Caps::Bottom);
    for (float z : uptakeStations) {
        if (level == upper && (z < -16 || z > -6))
            continue;
        constexpr float x = 8.62f;
        path.block(level, x, z, 1.84f, 3.6f);
        g.box({ grey, Finish::Plate }, { x, level + 2.44f, z }, { 1.84f, 4.88f, 3.6f }, 0, Caps::None);
        for (float h : { .18f, 2.82f })
            g.box(steel, { x, level + h, z }, { 1.94f, .12f, 3.7f });
        // Bolted inspection cover on the lobby face.
        g.box(dark, { 9.56f, level + 1.46f, z }, { .06f, 1.58f, 1.32f });
        g.box(steel, { 9.6f, level + 1.46f, z }, { .05f, 1.48f, 1.22f });
        for (float dz : { -.54f, .54f })
            for (int i = 0; i < 5; ++i)
                g.box(grey, { 9.63f, level + .8f + i * .33f, z + dz }, { .04f, .07f, .07f });
        if (z == -16)
            g.sign("UPTAKE", { 9.63f, level + 1.55f, z }, .04f, { 0, 0, -1 });
    }
}

/// @brief Suspend a fire curtain and the upper hangar wing store.
/// @details The rolled screen spans the space between raised galleries. The store
/// hangs from the deckhead aft of the forward lift, clear of the aircraft.
/// @param g Hangar fittings mesh.
/// @param level Floor elevation in metres.
static void overheadStores(Geometry& g, float level)
{
    float y = level + 4.42f;
    g.tube({ dark, Finish::Cloth }, { -6.28f, y, 52 }, { 6.28f, y, 52 }, .29f, 16);
    g.box({ rgb(0x958367), Finish::Cloth }, { 0, y - .18f, 52.25f }, { 12.42f, .35f, .05f });
    g.box(steel, { 0, y - .35f, 52.25f }, { 12.54f, .09f, .1f });
    for (float side : { -1.f, 1.f }) {
        g.box(steel, { side * 6.28f, y - .04f, 52 }, { .15f, .78f, .74f });
        g.box(grey, { side * 6.28f, y + .39f, 52 }, { .12f, .14f, .18f });
    }
    if (level != upper)
        return;
    for (float x : { -2.22f, 0.f, 2.22f })
        g.box(steel, { x, -1.04f, -5 }, { .16f, .14f, 8 });
    g.box(steel, { 0, -.96f, -1.08f }, { 4.6f, .34f, .16f });
    for (float z : { -8.f, -5.f, -2.f }) {
        g.box(grey, { 0, -1.07f, z }, { 4.84f, .12f, .14f });
        for (float side : { -1.f, 1.f })
            g.box(grey, { side * 2.36f, -.685f, z }, { .12f, .77f, .14f });
    }
    for (float x : { -1.f, 1.f }) {
        g.box({ pale, Finish::Cloth }, { x, -.86f, -5 }, { 1.72f, .22f, 7.6f });
        for (float z : { -8.f, -5.f, -2.f })
            g.box(timber, { x, -1.04f, z }, { 1.96f, .14f, .16f });
        for (int i = -5; i <= 5; ++i)
            g.box(grey, { x, -.977f, -5 + i * .64f }, { 1.7f, .022f, .025f });
        g.tube({ pale, Finish::Cloth }, { x - .86f, -.86f, -8.8f }, { x - .86f, -.86f, -1.2f }, .11f, 12);
    }
    g.sign("WING STORE", { 0, -1.01f, -.98f }, .054f);
}

/// @brief Lower closure.
/// @details Add the after closure in the enclosed arrangements.
/// @param level Deck elevation in metres.
/// @param path Walking constraints for this deck.
/// @param g Destination geometry.
static void lowerClosure(float level, Passage& path, Geometry& g)
{
    if (arrangement() != Arrangement::Original && level == lower) {
        float z = hangarAft - .16f;
        path.block(level, 0, z, 14, .14f);
        for (float side : { -1.f, 1.f }) {
            g.box(enamel, { side * 3.5f, level + 2, z }, { 7, 4, .14f });
            for (int i = 0; i < 5; ++i)
                g.box(steel, { side * (.05f + i * 1.4f), level + 2, z }, { .075f, 4, .21f });
        }
    }
}

/// @brief Gallery doors.
/// @details Break longitudinal bulkheads at service doors.
/// @param g Destination geometry.
/// @param path Walking constraints for this deck.
/// @param level Deck elevation in metres.
/// @param x Horizontal coordinate.
/// @param side Side of the centreline.
static void galleryDoors(Geometry& g, Passage& path, float level, float x, float side)
{
    constexpr float height = 4.88f;

    // Breaks in the longitudinal bulkheads connect the hangars to both galleries.
    float start = hangarFore;
    for (float door : { -60.f, -40.f, -30.f, 0.f, 10.f, 20.f, 30.f, 54.f, 82.f, 98.f }) {
        bulkhead(g, path, { level, x, (start + door - 1.25f) / 2, .18f, door - 1.25f - start, height });
        services(g, level, side, door);
        constexpr float opening = 2.52f;
        g.box(steel, { x, level + (height + opening) / 2, door }, { .28f, height - opening, 2.5f });
        for (float z : { door - 1.23f, door + 1.23f })
            g.box(brass, { x, level + opening / 2, z }, { .28f, opening, .09f });
        g.sign(level == upper ? "UPPER" : "LOWER", { x + side * .16f, level + 2.95f, door }, .07f, { 0, 0, -side });
        start = door + 1.25f;
    }
    bulkhead(g, path, { level, x, (start + hangarAft) / 2, .18f, hangarAft - start, height });
}

/// @brief Gallery services.
/// @details Run pipework above aircraft and stop stripes at lift wells.
/// @param side Side of the centreline.
/// @param level Deck elevation in metres.
/// @param g Destination geometry.
static void galleryServices(float side, float level, Geometry& g)
{
    // Run the pipes above the aircraft and below the diagonal braces.
    for (float offset : { 0.f, .32f, .57f }) {
        float pipe = side * (6.84f + .7f * offset);
        float elevation = level + (std::abs(pipe) < 7 ? 4.115f : 3.92f);
        g.tube({ rgb(0xa3aaa8), Finish::Zinc }, { pipe, elevation, hangarFore }, { pipe, elevation, hangarAft }, .086f);
    }
    float stripeStart = hangarFore;
    auto stripe = [&](float end) {
        g.raised({ pale, Finish::Stripe }, { side * 5.85f, level, (stripeStart + end) / 2 }, { .085f, .018f, end - stripeStart });
    };
    if (level == upper) {
        for (float station : liftStations) {
            stripe(station + liftSections[1].minZ);
            stripeStart = station + liftSections[1].maxZ;
        }
    }
    stripe(hangarAft);
}

/// @brief Hangar lights.
/// @details Place lamps away from openings.
/// @param level Deck elevation in metres.
/// @param side Side of the centreline.
/// @param z Longitudinal coordinate.
/// @param g Destination geometry.
/// @tparam OverWellFn Callable for over well.
/// @param overWell Input over well.
template <typename OverWellFn>
static void hangarLights(float level, float side, float z, Geometry& g, const OverWellFn& overWell)
{
    constexpr float height = 4.88f;

    if ((level == upper && side < 0 && z == 13) || (level == lower && side > 0 && z == -7))
        g.ceilingLamp({ side * 3.45f, level + height - .38f, z }, .6f, .22f);
    if (!overWell(z - 2))
        pendant(g, { side * 3.45f, level + 4.4f, z - 2 });
    if (!belowOpening(level == upper && side > 0 ? islandStair.route.start.x : side * 10, z, level))
        g.ceilingLamp({ side * 10, level + height, z }, .42f, .26f);
}

/// @brief Hangar stations.
/// @details Fit each port and the associated frame.
/// @param ports Input ports.
/// @param g Destination geometry.
/// @param side Side of the centreline.
/// @param level Deck elevation in metres.
/// @tparam OverWellFn Callable for over well.
/// @param overWell Input over well.
template <typename OverWellFn>
static void hangarStations(const Portholes& ports, Geometry& g, float side, float level, const OverWellFn& overWell)
{
    for (float z : ports.stations) {
        g.box(steel, { side * 7.4f, level + 2.35f, z }, { .19f, 4.7f, .22f }, 0, Caps::None);
        float seat = overWell(z) ? 7.f : 5.65f;
        if (overWell(z))
            g.box(enamel, { side * seat, level + 4.69f, z }, { .34f, .36f, .24f });
        g.tube(steel, { side * 7.4f, level + 4.19f, z }, { side * seat, level + 4.7f, z }, .1f);
        hangarLights(level, side, z, g, overWell);
        ports.fit(g, side, z, 11.83f, 12.18f);
        if (arrangement() != Arrangement::Original)
            g.tube(steel, { side * 11.8f, level + 1.66f, z }, { side * 11.825f, level + 1.66f, z }, .245f, 16);
    }
}

/// @brief Gallery frames.
/// @details Move full frames clear of stair openings.
/// @param side Side of the centreline.
/// @param level Deck elevation in metres.
/// @param g Destination geometry.
/// @param height Height in metres.
static void galleryFrames(float side, float level, Geometry& g, const float& height)
{
    for (float station = -62.4f; station < hangarAft; station += 8) {
        float xOut = side * 11.81f;
        // Shift the complete frame aft of the narrow island stairwell.
        float z = level == upper && side > 0 && belowOpening(islandStair.route.start.x, station, level)
            ? islandStair.route.start.z + 1
            : station;
        bool atStairs = belowOpening(side * 10, z, level);
        float inner = atStairs ? 10 + stairHalf : hangarHalf;
        constexpr float outer = 11.93f;
        g.box(steel, { side * (inner + outer) / 2, level + height - .12f, z }, { outer - inner, .24f, .22f }, 0, Caps::Bottom);
        g.box(steel, { xOut, level + 2.41f, z }, { .24f, 4.82f, .20f }, 0, Caps::None);
        float head = atStairs ? inner + .2f : 11.f;
        g.tube(grey, { xOut, level + 3.32f, z }, { side * head, level + height - .12f, z }, .075f);
        g.box(grey, { xOut, level + 2.44f, z }, { .38f, .25f, .18f });
        g.tube(steel, { xOut, level + .45f, z + .22f }, { xOut, level + 1.44f, z + .22f }, .086f);
        g.tube(signal, { xOut, level + 1.44f, z + .22f }, { side * 11.64f, level + 1.44f, z + .22f }, .14f, 12);
    }
    for (float z : { -49.f, -21.f, 15.f, 43.f, 75.f }) {
        g.sign(side < 0 ? "BOW >" : "< BOW", { side * 11.87f, level + 1.64f, z - .78f }, .059f, { 0, 0, side });
        g.sign(side < 0 ? "< AFT" : "AFT >", { side * 11.87f, level + 1.64f, z + .78f }, .059f, { 0, 0, side });
    }
    g.tube(signal, { side * 11.7f, level + 2.42f, hangarFore }, { side * 11.7f, level + 2.42f, hangarAft }, .065f);
}

/// @brief Overhead rails.
/// @details Span the hangar without blocking the lift wells.
/// @tparam OverWellFn Callable for over well.
/// @param overWell Input over well.
/// @param g Destination geometry.
/// @param level Deck elevation in metres.
/// @param height Height in metres.
template <typename OverWellFn>
static void overheadRails(const OverWellFn& overWell, Geometry& g, float level, const float& height)
{
    for (float z = hangarFore + 3; z < hangarAft; z += 4)
        if (!overWell(z))
            hangarBeam(g, level + height - .19f, z);
    for (float x : { -4.6f, -1.6f, 1.6f, 4.6f }) {
        float start = hangarFore;
        auto rail = [&](float end) { g.box(steel, { x, level + 4.46f, (start + end) / 2 }, { .12f, .08f, end - start }); };
        for (float station : liftStations) {
            rail(station - liftLength / 2);
            start = station + liftLength / 2;
        }
        rail(hangarAft);
    }
}

/// @brief Hangar ends.
/// @details Match the fore and aft walls to the current deck.
/// @param level Deck elevation in metres.
/// @param g Destination geometry.
/// @param path Walking constraints for this deck.
/// @param height Height in metres.
static void hangarEnds(float level, Geometry& g, Passage& path, const float& height)
{
    if (level == lower) {
        // Leave the lower bay open to daylight. The walkable floor ends at the sill.
        for (float side : { -1.f, 1.f }) {
            bulkhead(g, path, { level, side * 9.5f, hangarAft, 5, .2f, height });
            g.box(grey, { side * 7.32f, level + 2.4f, hangarAft + .28f }, { .64f, 4.8f, .4f });
            for (int i = 0; i < 4; ++i)
                g.box(steel, { side * (7.12f + .14f * i), level + 2.2f, hangarAft + .5f }, { .07f, 4.4f, .08f });
        }
        g.box(grey, { 0, level + 4.62f, hangarAft }, { 14, .52f, .35f });
        g.box(steel, { 0, level + 4.35f, hangarAft + .19f }, { 14, .12f, .14f });
        g.rail({ -7, level, hangarAft - .04f }, { 7, level, hangarAft - .04f });
    } else
        bulkhead(g, path, { level, 0, hangarAft, 24, .2f, height });
    if (level == upper) {
        for (float side : { -1.f, 1.f })
            bulkhead(g, path, { level, side * 8, hangarFore, 8, .2f, height });
        g.box(grey, { 0, level + 4.42f, hangarFore }, { 8, .92f, .3f });
    } else
        bulkhead(g, path, { level, 0, hangarFore, 24, .2f, height });
    g.sign(level == upper ? "UPPER HANGAR" : "LOWER HANGAR", { 0, level + 4.35f, hangarFore + .2f }, .12f);
    g.sign("AFT", { level == lower ? 9.5f : 0.f, level + 2, hangarAft - .14f }, .17f, { -1, 0, 0 });
}

void hangar(Geometry& g, Passage& path, float level)
{
    float mid = (hangarFore + hangarAft) / 2;
    float span = hangarAft - hangarFore;
    constexpr float height = 4.88f;
    auto overWell = [&](float z) {
        return std::ranges::any_of(liftStations, [&](float station) { return std::abs(z - station) < liftLength / 2 + .25f; });
    };
    lowerClosure(level, path, g);
    uptakes(g, path, level);
    overheadStores(g, level);
    stands(g, level);
    for (float station : { -52.f, 12.f, 62.f })
        workshop(g, path, level, station);
    Portholes ports { level + 1.66f, .22f, { } };
    for (float z = hangarFore + 3; z < hangarAft; z += 4)
        ports.stations.push_back(z);
    for (float side : { -1.f, 1.f }) {
        float x = side * hangarHalf;
        plating(g, steel, level, { side < 0 ? -12 : x, side < 0 ? x : 12, hangarFore, hangarAft });
        bulkhead(g, path, { level, side * 12, mid, .18f, span, height }, &ports);
        galleryDoors(g, path, level, x, side);
        serviceGallery(g, level, side);
        galleryServices(side, level, g);
        hangarStations(ports, g, side, level, overWell);
        galleryFrames(side, level, g, height);
    }
    overheadRails(overWell, g, level, height);
    hangarEnds(level, g, path, height);
}

/// @brief Mark crate.
/// @details Add straps and a label to the aisle face.
/// @param g Destination geometry.
/// @param crate Input crate.
/// @param side Side of the centreline.
static void markCrate(Geometry& g, const Point& crate, float side)
{
    g.box(timber, crate, { .72f, .36f, .84f });
    // Paint the markings on the aisle face without buried box faces.
    Point face = crate - Point(side * .365f, 0, 0);
    auto mark = [&](Paint colour, float offset, float width, float height) {
        Point a = face + Point(0, -height / 2, offset - width / 2);
        Point up(0, height, 0), along(0, 0, width);
        g.quad(colour, a, a + up, a + up + along, a + along);
    };
    for (float strap : { -.29f, .29f })
        mark(dark, strap, .045f, .36f);
    mark(pale, 0, .24f, .12f);
}

/// @brief Uptake fittings.
/// @details Build the uptake fittings and matching collision geometry.
/// @param z Longitudinal coordinate.
/// @tparam FittingFn Callable for fitting.
/// @param fitting Callback that adds geometry and reserves walking clearance.
/// @param g Destination geometry.
template <typename FittingFn>
static void uptakeFittings(float z, const FittingFn& fitting, Geometry& g)
{
    // The uptakes turn outboard beneath the lower hangar.
    for (float station : uptakeStations) {
        if ((station < -9) != (z == -18))
            continue;
        float centre = std::clamp(station - z, -5.2f, 5.2f);
        fitting({ steel, Finish::Plate }, 5.1f, centre, 5.4f, 2.6f, 1.15f);
        g.tube(grey, { 5, mess + .9f, z + centre }, { 8.62f, lower, station }, .85f, 12);
        for (float x : { 3.f, 4.5f, 6.f, 7.5f })
            g.box(dark, { x, mess + .6f, z + centre }, { .1f, 1.18f, 2.66f });
    }
}

/// @brief Machine fittings.
/// @details Build the machine fittings and matching collision geometry.
/// @tparam FittingFn Callable for fitting.
/// @param fitting Callback that adds geometry and reserves walking clearance.
/// @param g Destination geometry.
/// @param side Side of the centreline.
/// @param z Longitudinal coordinate.
/// @param smith Input smith.
template <typename FittingFn>
static void machineFittings(const FittingFn& fitting, Geometry& g, float side, float z, bool smith)
{
    for (float row : { -4.f, 4.f }) {
        fitting(steel, 5.2f, row, 4.8f, 1.2f, .85f);
        g.box(timber, { side * 5.2f, mess + .91f, z + row }, { 4.94f, .12f, 1.32f });
        if (smith) {
            g.box(dark, { -4, mess + 1.08f, row }, { .4f, .22f, .3f });
            g.box(steel, { -4, mess + 1.27f, row }, { .72f, .16f, .34f });
            g.tube(steel, { -4.36f, mess + 1.26f, row }, { -4.74f, mess + 1.26f, row }, .14f, 10, .025f);
        } else {
            g.tube(teal, { 4, mess + 1.32f, z + row }, { 5.6f, mess + 1.32f, z + row }, .36f, 16);
            for (float x : { 4.1f, 5.5f })
                g.tube(steel, { x, mess + 1.32f, z + row }, { x + .08f, mess + 1.32f, z + row }, .4f, 16);
        }
    }
}

/// @brief Bath fittings.
/// @details Build the bath fittings and matching collision geometry.
/// @tparam FittingFn Callable for fitting.
/// @param fitting Callback that adds geometry and reserves walking clearance.
/// @param g Destination geometry.
/// @param side Side of the centreline.
/// @param z Longitudinal coordinate.
template <typename FittingFn>
static void bathFittings(const FittingFn& fitting, Geometry& g, float side, float z)
{
    for (float row : { -5.f, -2.f, 2.f, 5.f }) {
        fitting(steel, 6, row, 2, 1, .14f);
        for (float direction : { -1.f, 1.f }) {
            g.box(pale, { side * 6, mess + .36f, z + row + direction * .46f }, { 2, .44f, .08f });
            g.box(pale, { side * 6 + direction * .96f, mess + .36f, z + row }, { .08f, .44f, .84f });
        }
        g.tube(dark, { side * 6.75f, mess + .14f, z + row }, { side * 6.75f, mess + .15f, z + row }, .065f, 12);
        for (float offset : { -.22f, .22f }) {
            Point tap(side * 7.14f, mess + .86f, z + row + offset);
            g.tube(brass, tap - Point(0, .86f, 0), tap, .034f);
            g.tube(brass, tap, tap - Point(side * .34f, 0, 0), .034f);
        }
    }
}

/// @brief Store racks.
/// @details Build the store racks and matching collision geometry.
/// @param path Walking constraints for this deck.
/// @param side Side of the centreline.
/// @param z Longitudinal coordinate.
/// @param g Destination geometry.
static void storeRacks(Passage& path, float side, float z, Geometry& g)
{
    for (float x : { 4.f, 7.86f }) {
        for (float row : { -4.f, 4.f }) {
            path.block(mess, side * x, z + row, .86f, 5);
            for (float end : { row - 2.45f, row + 2.45f })
                g.box(steel, { side * x, mess + 1, z + end }, { .86f, 2, .08f });
            for (float h : { .14f, .64f, 1.14f, 1.64f }) {
                g.box(steel, { side * x, mess + h, z + row }, { .84f, .06f, 4.9f });
                for (int i = -2; i <= 2; ++i) {
                    Point crate(side * x, mess + h + .21f, z + row + i * .92f);
                    markCrate(g, crate, side);
                }
            }
        }
    }
}

/// @brief Cabin fittings.
/// @details Build the cabin fittings and matching collision geometry.
/// @param g Destination geometry.
/// @param path Walking constraints for this deck.
/// @param side Side of the centreline.
/// @param z Longitudinal coordinate.
/// @tparam FittingFn Callable for fitting.
/// @param fitting Callback that adds geometry and reserves walking clearance.
template <typename FittingFn>
static void cabinFittings(Geometry& g, Passage& path, float side, float z, const FittingFn& fitting)
{
    for (float offset : { -2.f, 2.f })
        bulkhead(g, path, { mess, side * 6.1f, z + offset, 4.5f, .12f, 2.5f });
    for (float row : { -4.5f, 0.f, 4.5f }) {
        fitting(timber, 7.65f, row, 1.08f, 2.28f, .42f);
        g.box({ grey, Finish::Cloth }, { side * 7.65f, mess + .54f, z + row }, { 1, .24f, 2.2f });
        g.box({ white, Finish::Cloth }, { side * 7.65f, mess + .73f, z + row - .8f }, { .86f, .14f, .42f });
        fitting(timber, 4.6f, row - 1.4f, 1.32f, .68f, .82f);
        for (float h : { .16f, .42f, .68f }) {
            g.box(timber, { side * 4.6f, mess + h, z + row - 1.04f }, { 1.22f, .22f, .055f });
            for (float x : { 4.24f, 4.96f })
                g.tube(brass, { side * x, mess + h, z + row - 1.02f }, { side * x, mess + h, z + row - .95f }, .035f);
        }
        fitting(timber, 5.9f, row - 1.4f, .92f, .74f, 1.94f);
        g.tube(brass, { side * 5.65f, mess + 1, z + row - 1.04f }, { side * 5.65f, mess + 1, z + row - .94f }, .046f);
    }
}

/// @brief Furnish the compartments identified in the longitudinal section.
/// @details Fit the existing room bays from the passage outwards. Keep the central
/// doorway and the transverse routes between compartments clear.
/// @param g Accommodation mesh.
/// @param path Collision footprints for partitions and furniture.
/// @param side Negative on port and positive on starboard.
/// @param z Bay centre in metres aft of midships.
/// @return Door legend, or an empty view for the standard berths and mess tables.
static std::string_view compartment(Geometry& g, Passage& path, float side, float z)
{
    auto fitting = [&](Paint paint, float x, float offset, float width, float depth, float height) {
        path.block(mess, side * x, z + offset, width, depth);
        g.box(paint, { side * x, mess + height / 2, z + offset }, { width, height, depth }, 0, Caps::Top);
    };
    if ((z == 0 || z == -18) && side > 0) {
        uptakeFittings(z, fitting, g);
        return "UPTAKES";
    }
    if (z == 0 || (z == -36 && side > 0)) {
        bool smith = z == 0;
        machineFittings(fitting, g, side, z, smith);
        return smith ? "SMITH" : "MOTORS";
    }
    if (z == 18) {
        bathFittings(fitting, g, side, z);
        return "BATHS";
    }
    if (z == 54) {
        storeRacks(path, side, z, g);
        return "STORE";
    }
    if (z == 36 || z == 72) {
        cabinFittings(g, path, side, z, fitting);
        return "CABINS";
    }
    return { };
}

/// @brief Berth row.
/// @details Fit two bunks and reserve their footprint.
/// @param path Walking constraints for this deck.
/// @param row Input row.
/// @param g Destination geometry.
static void berthRow(Passage& path, float row, Geometry& g)
{
    for (float bed : { -6.95f, -3.1f }) {
        path.block(mess, bed, row, 2.22f, .88f);
        for (float h : { .38f, 1.39f }) {
            g.box(timber, { bed, mess + h, row }, { 2.2f, .1f, .85f });
            g.box({ grey, Finish::Cloth }, { bed, mess + h + .12f, row }, { 2.12f, .15f, .8f });
            g.box({ white, Finish::Cloth }, { bed - .76f, mess + h + .24f, row }, { .43f, .13f, .68f });
        }
        for (float post : { bed - 1, bed + 1 })
            g.box(steel, { post, mess + .74f, row }, { .07f, 1.48f, .84f });
    }
}

/// @brief Mess row.
/// @details Add a table and benches with a shared footprint.
/// @param path Walking constraints for this deck.
/// @param x Horizontal coordinate.
/// @param row Input row.
/// @param g Destination geometry.
static void messRow(Passage& path, float x, float row, Geometry& g)
{
    path.block(mess, x, row, 3.6f, 1.95f);
    for (float offset : { -.8f, 0.f, .8f }) {
        float h = offset == 0 ? .82f : .43f;
        g.box(timber, { x, mess + h, row + offset }, { 3.6f, .08f, offset == 0 ? .88f : .36f });
        for (float post : { x - 1.5f, x + 1.5f })
            g.box(steel, { post, mess + h / 2, row + offset }, { .1f, h, .3f });
    }
}

/// @brief Crew room.
/// @details Leave the entrance clear and furnish each row.
/// @param side Side of the centreline.
/// @param z Longitudinal coordinate.
/// @param g Destination geometry.
/// @param path Walking constraints for this deck.
static void crewRoom(float side, float z, Geometry& g, Passage& path)
{
    // Paired rooms with an open entrance from the central passage.
    float x = side * 5.1f;
    bool bunks = side < 0;
    for (float end : { z - 7, z + 7 })
        bulkhead(g, path, { mess, x, end, 6.6f, .15f, 2.5f });
    bulkhead(g, path, { mess, side * 8.4f, z, .14f, 14, 2.5f });
    for (float offset : { -4.f, 4.f })
        bulkhead(g, path, { mess, side * 1.8f, z + offset, .14f, 6, 2.5f });
    g.box(teal, { side * 1.8f, mess + 2.28f, z }, { .18f, .44f, 2 });
    std::string_view legend = compartment(g, path, side, z);
    g.sign(legend.empty() ? (bunks ? "BERTH" : "MESS") : legend, { side * 1.68f, mess + 2.28f, z }, .049f, { 0, 0, side });
    for (float row : { z - 4.5f, z - 1.5f, z + 1.5f, z + 4.5f }) {
        g.ceilingLamp({ x, mess + 2.5f, row }, 1, .24f);
        if (!legend.empty())
            continue;
        if (bunks) {
            berthRow(path, row, g);
        } else {
            messRow(path, x, row, g);
        }
    }
}

void accommodation(Geometry& g, Passage& path, const Portholes& ports)
{
    plating(g, rgb(0x655445), mess, decks[3].area);
    g.ceilingLamp({ 0, mess + 2.5f, 0 }, .8f, .28f);
    for (float z : { -65.f, 78.f })
        bulkhead(g, path, { mess, 0, z, 23.6f, .18f, 2.5f });
    for (float side : { -1.f, 1.f }) {
        bulkhead(g, path, { mess, side * 11.8f, 6.5f, .16f, 143, 2.5f }, &ports);
        // Centre each doorway between beams so the lamps and supports
        // stay clear of the berth and mess signs.
        for (float z = -63; z < 78; z += 6) {
            bool atStairs = belowOpening(side * 10, z, mess);
            float span = atStairs ? 10 - stairHalf : 9;
            g.box(steel, { side * span / 2, mess + 2.39f, z }, { span, .2f, .14f });
            g.box(white, { side * 1.2f, mess + 2.22f, z }, { .3f, .15f, .9f }, 1);
            if (!atStairs)
                g.box(white, { side * 10, mess + 2.32f, z }, { .25f, .13f, .62f }, 1);
        }
        for (float z = -54; z < 75; z += 18) {
            crewRoom(side, z, g, path);
        }
    }
}
}
