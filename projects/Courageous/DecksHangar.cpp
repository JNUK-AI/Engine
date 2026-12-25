#include "Decks.h"
#include "Hangar.h"
#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace Courageous {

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
    constexpr Point corners[] = { { 1, 0, 0 }, { 1, 1, 0 }, { 0, 1, 0 }, { -1, 1, 0 }, { -1, 0, 0 }, { -1, -1, 0 },
        { 0, -1, 0 }, { 1, -1, 0 } };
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
    float y      = level + 2.78f;
    float edge   = side * 6.45f;
    float start  = hangarFore + .4f;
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
        if (orion::exactEqual(aircraft.y, level))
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
    if (orion::exactEqual(level, lower))
        g.box({ grey, Finish::Plate }, { 8.69f, level + 4.12f, -9 }, { 1.86f, 1.52f, 34 }, 0, Caps::Bottom);
    for (float z : uptakeStations) {
        if ((orion::exactEqual(level, upper)) && ((z < -16) || (z > -6)))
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
        if (orion::exactEqual(z, -16))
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
    if (!orion::exactEqual(level, upper))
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
    if ((arrangement() != Arrangement::Original) && (orion::exactEqual(level, lower))) {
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
        g.sign(orion::exactEqual(level, upper) ? "UPPER" : "LOWER", { x + side * .16f, level + 2.95f, door }, .07f,
            { 0, 0, -side });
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
        float pipe      = side * (6.84f + .7f * offset);
        float elevation = level + (std::abs(pipe) < 7 ? 4.115f : 3.92f);
        g.tube({ rgb(0xa3aaa8), Finish::Zinc }, { pipe, elevation, hangarFore }, { pipe, elevation, hangarAft }, .086f);
    }
    float stripeStart = hangarFore;
    auto stripe       = [&](float end) {
        g.raised({ pale, Finish::Stripe }, { side * 5.85f, level, (stripeStart + end) / 2 },
            { .085f, .018f, end - stripeStart });
    };
    if (orion::exactEqual(level, upper)) {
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

    if (((orion::exactEqual(level, upper)) && (side < 0) && (orion::exactEqual(z, 13)))
        || ((orion::exactEqual(level, lower)) && (side > 0) && (orion::exactEqual(z, -7))))
        g.ceilingLamp({ side * 3.45f, level + height - .38f, z }, .6f, .22f);
    if (!overWell(z - 2))
        pendant(g, { side * 3.45f, level + 4.4f, z - 2 });
    if (!belowOpening(
            (orion::exactEqual(level, upper)) && (side > 0) ? islandStair.route.start.x : side * 10, z, level))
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
        float z
            = (orion::exactEqual(level, upper)) && (side > 0) && belowOpening(islandStair.route.start.x, station, level)
            ? islandStair.route.start.z + 1
            : station;
        bool atStairs         = belowOpening(side * 10, z, level);
        float inner           = atStairs ? 10 + stairHalf : hangarHalf;
        constexpr float outer = 11.93f;
        g.box(steel, { side * (inner + outer) / 2, level + height - .12f, z }, { outer - inner, .24f, .22f }, 0,
            Caps::Bottom);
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
        auto rail
            = [&](float end) { g.box(steel, { x, level + 4.46f, (start + end) / 2 }, { .12f, .08f, end - start }); };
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
    if (orion::exactEqual(level, lower)) {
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
    if (orion::exactEqual(level, upper)) {
        for (float side : { -1.f, 1.f })
            bulkhead(g, path, { level, side * 8, hangarFore, 8, .2f, height });
        g.box(grey, { 0, level + 4.42f, hangarFore }, { 8, .92f, .3f });
    } else
        bulkhead(g, path, { level, 0, hangarFore, 24, .2f, height });
    g.sign(orion::exactEqual(level, upper) ? "UPPER HANGAR" : "LOWER HANGAR", { 0, level + 4.35f, hangarFore + .2f },
        .12f);
    g.sign("AFT", { orion::exactEqual(level, lower) ? 9.5f : 0.f, level + 2, hangarAft - .14f }, .17f, { -1, 0, 0 });
}

void hangar(Geometry& g, Passage& path, float level)
{
    float mid              = (hangarFore + hangarAft) / 2;
    float span             = hangarAft - hangarFore;
    constexpr float height = 4.88f;
    auto overWell          = [&](float z) {
        return std::ranges::any_of(
            liftStations, [&](float station) { return std::abs(z - station) < liftLength / 2 + .25f; });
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
    auto mark  = [&](Paint colour, float offset, float width, float height) {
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
template <typename FittingFn> static void uptakeFittings(float z, const FittingFn& fitting, Geometry& g)
{
    // The uptakes turn outboard beneath the lower hangar.
    for (float station : uptakeStations) {
        if ((station < -9) != (orion::exactEqual(z, -18)))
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
template <typename FittingFn> static void bathFittings(const FittingFn& fitting, Geometry& g, float side, float z)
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
    if (((orion::exactEqual(z, 0)) || (orion::exactEqual(z, -18))) && (side > 0)) {
        uptakeFittings(z, fitting, g);
        return "UPTAKES";
    }
    if ((orion::exactEqual(z, 0)) || ((orion::exactEqual(z, -36)) && (side > 0))) {
        bool smith = orion::exactEqual(z, 0);
        machineFittings(fitting, g, side, z, smith);
        return smith ? "SMITH" : "MOTORS";
    }
    if (orion::exactEqual(z, 18)) {
        bathFittings(fitting, g, side, z);
        return "BATHS";
    }
    if (orion::exactEqual(z, 54)) {
        storeRacks(path, side, z, g);
        return "STORE";
    }
    if ((orion::exactEqual(z, 36)) || (orion::exactEqual(z, 72))) {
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
        float h = orion::exactEqual(offset, 0) ? .82f : .43f;
        g.box(timber, { x, mess + h, row + offset }, { 3.6f, .08f, orion::exactEqual(offset, 0) ? .88f : .36f });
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
    float x    = side * 5.1f;
    bool bunks = side < 0;
    for (float end : { z - 7, z + 7 })
        bulkhead(g, path, { mess, x, end, 6.6f, .15f, 2.5f });
    bulkhead(g, path, { mess, side * 8.4f, z, .14f, 14, 2.5f });
    for (float offset : { -4.f, 4.f })
        bulkhead(g, path, { mess, side * 1.8f, z + offset, .14f, 6, 2.5f });
    g.box(teal, { side * 1.8f, mess + 2.28f, z }, { .18f, .44f, 2 });
    std::string_view legend = compartment(g, path, side, z);
    g.sign(
        legend.empty() ? (bunks ? "BERTH" : "MESS") : legend, { side * 1.68f, mess + 2.28f, z }, .049f, { 0, 0, side });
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
            float span    = atStairs ? 10 - stairHalf : 9;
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
