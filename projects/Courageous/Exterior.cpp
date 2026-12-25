#include "Exterior.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace Courageous {

/// @brief Quarterdeck.
/// @details Lower both ends of the exposed deck and add the rail.
/// @param a First end of the section.
/// @param g Destination geometry.
/// @param b Second end of the section.
/// @param side Side of the centreline.
static void quarterdeck(std::array<Point, 8>& a, Geometry& g, std::array<Point, 8>& b, float side)
{
    if (a[0].z >= hangarAft) {
        // The exposed quarterdeck is a full deck below the hangar sill.
        if (orion::exactEqual(a[0].z, hangarAft))
            g.quad(grey, a[0], { 0, lower, hangarAft }, { 0, mess, hangarAft }, { a[0].x, mess, hangarAft });
        a[0].y = mess;
        b[0].y = mess;
        Point inset(-side * .12f, 0, -.12f);
        g.rail(a[0] + inset, b[0] + inset);
        for (float z = a[0].z + 1; z < b[0].z; z += 2) {
            Point port = glm::mix(a[0], b[0], (z - a[0].z) / (b[0].z - a[0].z));
            port.y -= .77f;
            g.tube(dark, port - Point(side * .15f, 0, 0), port + Point(side * .15f, 0, 0), .135f, 12);
        }
    }
}

/// @brief Shell ports.
/// @details Cut and line the apertures intersecting the shell section.
/// @param b Second end of the section.
/// @param ports Input ports.
/// @param a First end of the section.
/// @param g Destination geometry.
/// @param side Side of the centreline.
static void shellPorts(
    const std::array<Point, 8>& b, const Portholes& ports, const std::array<Point, 8>& a, Geometry& g, float side)
{
    if ((b[0].z > ports.stations.front()) && (a[0].z < ports.stations.back())) {
        ports.plate(g, grey, a[1], b[1], lower);
        for (float z : ports.stations) {
            if ((z <= a[0].z) || (z >= b[0].z))
                continue;
            float t     = (z - a[0].z) / (b[0].z - a[0].z);
            float shell = std::abs(std::lerp(a[0].x, b[0].x, t));
            ports.fit(g, side, z, 11.67f, shell + .045f);
        }
    } else
        g.quad({ grey, Finish::Plate }, a[0], b[0], b[1], a[1]);
}

/// @brief Compute one transverse hull section from its station table entry.
/// @details Mirrors rail and belt half-widths about the centreline.
/// @param z Longitudinal station coordinate in metres.
/// @param rail Upper rail half-width in metres.
/// @param belt Waterline belt half-width in metres.
/// @param side Port or starboard sign (+1 or -1).
/// @return Eight-point hull cross-section from rail down to keel.
static std::array<Point, 8> hullSection(float z, float rail, float belt, float side)
{
    float x        = side * belt;
    float shoulder = side * rail;
    return std::array<Point, 8> { { { shoulder, lower, z }, { shoulder, water + 2.3f, z },
        { x * .975f, water + .55f, z }, { x, water, z }, { x * .99f, water - 1.f, z }, { x * .89f, water - 5, z },
        { x * .63f, water - 7.75f, z }, { 0, water - 8.46f, z } } };
}

void hull(Geometry& g, const Portholes& ports)
{
    /// @brief Specify one transverse hull section.
    /// @details The rail and belt half-widths are mirrored about the centreline at the given longitudinal
    /// station.
    struct Station {
        float z;
        float rail;
        float belt;
    };
    constexpr Station stations[] = { { -length / 2, .04f, .025f }, { -109, 3.4f, 2.05f }, { -91, 7.9f, 5.8f },
        { -66, 11.9f, 10.65f }, { -48, 12.25f, 12.8f }, { -25, 12.35f, beam / 2 }, { 42, 12.35f, beam / 2 },
        { 65, 12.2f, 12.8f }, { 80, 11.9f, 11.f }, { 98, 10.8f, 7.7f }, { hangarAft, 10.2f, 7.f }, { 110, 8.85f, 5.f },
        { 116, 7.3f, 3.f }, { 118.5f, 6.1f, 1.4f }, { length / 2, 4.2f, .12f } };
    for (float side : { -1.f, 1.f }) {
        std::array<Point, 8> a = hullSection(stations[0].z, stations[0].rail, stations[0].belt, side);
        for (size_t i = 1; i < std::size(stations); ++i) {
            std::array<Point, 8> b = hullSection(stations[i].z, stations[i].rail, stations[i].belt, side);
            quarterdeck(a, g, b, side);
            shellPorts(b, ports, a, g, side);
            for (int j = 1; j < 7; ++j)
                g.quad(j < 2    ? grey
                        : j < 4 ? black
                                : rgb(0x8f3d34),
                    a[static_cast<unsigned long>(j)], b[static_cast<unsigned long>(j)],
                    b[static_cast<unsigned long>(j + 1)], a[static_cast<unsigned long>(j + 1)]);
            if ((a[0].z >= hangarFore) && (b[0].z <= hangarAft)) {
                // The lower deck plating already closes the hull around the stair
                // openings. Only bridge the narrow gap at the outer shell here.
                Point inset(-side * .5f, -.01f, 0);
                g.quad(steel, a[0], b[0], b[0] + inset, a[0] + inset);
            } else if (a[0].z >= hangarAft) {
                g.quad({ steel, Finish::Deck }, a[0], b[0], { 0, mess, b[0].z }, { 0, mess, a[0].z });
            } else {
                g.quad(steel, a[0], b[0], { 0, lower - .31f, b[0].z }, { 0, lower - .31f, a[0].z });
            }
            a = b;
        }
        // Close the rounded counter down to the keel.
        for (int j = 0; j < 6; ++j)
            g.quad(j < 2    ? grey
                    : j < 4 ? black
                            : rgb(0x8f3d34),
                a[static_cast<unsigned long>(j)], a[static_cast<unsigned long>(j + 1)],
                { 0, a[static_cast<unsigned long>(j + 1)].y, a[static_cast<unsigned long>(j)].z },
                { 0, a[static_cast<unsigned long>(j)].y, a[static_cast<unsigned long>(j)].z });
        g.triangle(rgb(0x8f3d34), a[6], a[7], { 0, a[6].y, a[6].z });
    }
}

/// @brief Add a deck gun on a pedestal.
/// @details Angles the barrel forward and outboard from the mounting.
/// @param g Mesh receiving the gun.
/// @param base Centre of the mounting foot.
/// @param side Negative one for port, positive one for starboard.
static void mounting(Geometry& g, Point base, float side)
{
    g.tube(dark, base, base + Point(0, .28f, 0), 1.2f, 16);
    g.tube(grey, base + Point(0, .28f, 0), base + Point(0, 1.2f, 0), .84f, 16, .59f);
    g.box(steel, base + Point(0, 1.4f, 0), { 1.68f, .94f, 1.32f });
    g.tube(dark, base + Point(0, 1.52f, 0), base + Point(side * 3.48f, 2.32f, -2.24f), .16f, 12, .085f);
}

/// @brief Fit the stern below the open hangar.
/// @details Bracket the gallery overhang, run access ladders up to the sill and place mooring
/// fittings and the ensign staff on the lower quarterdeck.
/// @param g Mesh receiving the exterior fittings.
static void quarterdeck(Geometry& g)
{
    constexpr float stern = length / 2;
    g.rail({ -4.08f, mess, stern - .12f }, { 4.08f, mess, stern - .12f });
    g.sign("COURAGEOUS", { 0, mess - .68f, stern + .025f }, .085f);
    g.tube(steel, { 0, mess, stern - .6f }, { 0, mess + 5.2f, stern - .6f }, .095f, 10, .04f);
    for (float side : { -1.f, 1.f }) {
        g.tube(grey, { 0, mess + 2.2f, stern - .6f }, { side * .9f, mess, stern - 1.5f }, .04f);
        for (float z : { 103.f, 110.f, 114.f }) {
            float x = side * (7.8f - (z - 103) * .18f);
            g.raised(steel, { x, mess, z }, { 1.05f, .16f, 1.7f });
            for (float offset : { -.43f, .43f }) {
                Point base(x, mess + .16f, z + offset);
                g.tube(dark, base, base + Point(0, .58f, 0), .21f, 12);
                g.tube(black, base + Point(0, .58f, 0), base + Point(0, .68f, 0), .28f, 12);
            }
        }
        // Quarterdeck fairleads and the paired outboard platforms visible from astern.
        Point platform(side * 7.05f, mess, 106);
        g.tube(grey, platform - Point(0, 1.6f, 0), platform, 1.1f, 20, 2.1f);
        g.tube(steel, platform, platform + Point(0, .16f, 0), 2.12f, 20);
        mounting(g, platform + Point(0, .16f, 0), side);
        for (float x : { 2.5f, 4.2f }) {
            Point base(side * x, mess, 117.2f);
            g.raised(steel, base, { 1.2f, .2f, .65f });
            for (float offset : { -.38f, .38f })
                g.tube(black, base + Point(offset, .2f, 0), base + Point(offset, .55f, 0), .15f, 10);
        }
        for (float z : { 94.f, 97.5f, 101.f })
            g.tube(grey, { side * 10.1f, mess - .25f, z }, { side * 11.9f, lower - .15f, z }, .17f, 8);
        float x = side * 6.2f;
        for (float offset : { -.44f, .44f })
            g.tube(grey, { x + offset, mess, hangarAft + 1.6f }, { x + offset, lower, hangarAft }, .09f);
        for (int i = 1; i < 10; ++i) {
            float t = i / 10.f;
            g.box(steel, { x, std::lerp(mess, lower, t), hangarAft + 1.6f * (1 - t) }, { .9f, .07f, .23f });
        }
        for (float xPort : { 1.45f, 2.3f, 3.15f })
            g.tube(
                dark, { side * xPort, mess - 1.22f, stern }, { side * xPort, mess - 1.22f, stern + .025f }, .135f, 12);
    }
}

void fittings(Geometry& g)
{
    quarterdeck(g);
    for (float side : { -1.f, 1.f }) {
        float x = side * 14.5f;
        for (float z : { -58.f, -50.f, -42.f, 70.f, 78.f, 86.f }) {
            g.tube(steel, { x, upper - 2.8f, z }, { x, upper, z }, .68f, 16, 2.7f);
            g.tube(grey, { x, upper - .25f, z }, { x, upper + .12f, z }, 2.82f, 16);
            g.tube(steel, { side * 12, lower, z }, { x, upper - .5f, z }, .42f);
            mounting(g, { x, upper + .12f, z }, side);
        }
        for (float z : { -23.f, -10.f, 7.f, 23.f, 39.f, 55.f }) {
            for (float end : { z - 3, z + 3 }) {
                g.tube(grey, { side * 12, upper - 1, end }, { x, -1.5f, end }, .16f);
                g.tube(steel, { x, -1.5f, end }, { x, upper - .8f, end }, .036f);
            }
            for (float edge : { -1.f, 1.f }) {
                Point a(x + edge * 1.32f, upper, z - 3.15f);
                Point b(x + edge * 1.18f, upper, z + 4.6f);
                Point bow(x, upper + .24f, z - 5.28f);
                Point keel(x, upper - 1.22f, z - 3.15f);
                g.quad(grey, a, b, { x, upper - 1.22f, z + 4.6f }, keel);
                g.triangle(pale, bow, a, keel);
                g.tube(timber, a, b, .08f);
                g.tube(timber, a, bow, .08f);
            }
            g.box(grey, { x, upper - .58f, z + 4.6f }, { 2.32f, 1.16f, .1f });
            for (int i = -3; i < 5; ++i)
                g.box(timber, { x, upper - .24f, z + i }, { 2, .09f, .33f });
        }
    }
}

void forecastle(Geometry& g, Passage& path)
{
    constexpr float tip = -length / 2;
    for (float side : { -1.f, 1.f }) {
        Point previous(side * forecastleHalf(tip), upper, tip);
        Point footPoint(side * .04f, lower, tip);
        for (auto [z, width] : { std::pair(-109.f, 3.4f), std::pair(-91.f, 7.9f), std::pair(hangarFore, 11.9f) }) {
            Point next(side * forecastleHalf(z), upper, z);
            Point base(side * width, lower, z);
            g.quad({ steel, Finish::Plate }, { 0, upper, previous.z }, previous, next, { 0, upper, z });
            g.quad(grey, previous, next, base, footPoint);
            g.rail(previous, next);
            previous  = next;
            footPoint = base;
        }
        path.block(upper, side * 9, -72, .4f, .4f);
        for (float z : { -77.f, -86.f }) {
            float x = side * (forecastleHalf(z) - 1.5f);
            path.block(upper, x, z, 2.3f, 2.4f);
            mounting(g, { x, upper, z }, side);
        }
    }
    g.quad(grey, { -.2f, upper, tip }, { .2f, upper, tip }, { .04f, lower, tip }, { -.04f, lower, tip });
    g.raised(white, { 0, upper, -103 }, { .24f, .02f, 33 });
}

/// @brief Glaze a row of bridge windows.
/// @details Eight recessed panes span the sill. Side rows provide the corner posts.
/// @param g Mesh receiving frames and glass.
/// @param start First end of the window run.
/// @param end Other end, ordered so the cross product of the span and up points inward.
static void bridgeWindows(Geometry& g, Point start, Point end)
{
    constexpr int count    = 8;
    constexpr float post   = .1f;
    constexpr float seal   = .025f;
    constexpr float height = 2.5f - .96f;
    Point across           = glm::normalize(end - start);
    Point inward           = glm::cross(across, Point(0, 1, 0));
    float pitch            = glm::distance(start, end) / count;
    auto size              = [&](float width, float h, float depth) {
        return glm::abs(across) * width + Point(0, h, 0) + glm::abs(inward) * depth;
    };
    if (!orion::exactEqual(across.z, 0))
        g.box(pale, start + Point(0, height / 2, 0), size(post, height, post));
    for (int i = 0; i < count; ++i) {
        Point base = start + across * (i * pitch);
        if ((!orion::exactEqual(across.z, 0)) || (i + 1 < count))
            g.box(pale, base + across * pitch + Point(0, height / 2, 0), size(post, height, post));
        float opening = pitch - post;
        Point centre  = base + across * (pitch / 2);
        for (float y : { seal / 2, height - seal / 2 })
            g.box(dark, centre + Point(0, y, 0), size(opening, seal, .065f));
        for (float side : { -1.f, 1.f })
            g.box(dark, centre + across * (side * (opening - seal) / 2) + Point(0, height / 2, 0),
                size(seal, height - 2 * seal, .065f));
        float offset = .035f + .045f * i;
        g.pane(base + across * (post / 2 + seal) + Point(0, seal, 0), across * (opening - 2 * seal), height - 2 * seal,
            offset);
        // Small brass catch on the inboard side of the lower rail.
        g.box(brass, centre + Point(0, .022f, 0) + inward * .05f, size(.125f, .044f, .035f));
    }
}

/// @brief Trace a rounded end from port to starboard.
/// @details Two quarter circles meet a one-metre flat across the centreline.
/// @param i Sample index from zero to 25 inclusive.
/// @param station Station where the straight sides end in metres.
/// @param bend Signed corner radius in metres, positive aft.
/// @return Point on the perimeter at flight deck height.
static Point shoulder(int i, float station, float bend)
{
    float side  = i <= 12 ? -1.f : 1.f;
    float angle = glm::half_pi<float>() * std::min(i, 25 - i) / 12;
    return { 12 + side * (.5f + std::abs(bend) * std::cos(angle)), 0, station + bend * std::sin(angle) };
}

/// @brief Round the island walls and close the ends of the overhead gallery.
/// @details Follow the same arc with the collision wall, paint band and roof.
/// @param g Island assembly.
/// @param path Walking constraints at flight deck height.
/// @param aft True for the end below the funnel.
static void islandEnd(Geometry& g, Passage& path, bool aft)
{
    float station = aft ? -2 : -29;
    Point centre(12, 0, station);
    Point band(0, .5f, 0), ceiling(0, bridge - .32f, 0), roof(0, bridge, 0);
    for (int i = 0; i < 25; ++i) {
        Point a = shoulder(i, station, aft ? 2 : -2);
        Point b = shoulder(i + 1, station, aft ? 2 : -2);
        g.quad(steel, a, b, b + band, a + band);
        g.quad({ grey, Finish::Plate }, a + band, b + band, b + ceiling, a + ceiling);
        path.block(flight, (a.x + b.x) / 2, (a.z + b.z) / 2, std::abs(b.x - a.x) + .05f, std::abs(b.z - a.z) + .05f);
        if ((a.x > flightWidth / 2) || (b.x > flightWidth / 2)) {
            // Extend the planking only where the wall overhangs the deck edge.
            Point edge(flightWidth / 2, 0, station);
            Point cut = a;
            if (a.x < edge.x)
                cut = glm::mix(a, b, (edge.x - a.x) / (b.x - a.x));
            g.triangle(steel, edge, cut, b);
            Point down(0, -.3f, 0);
            g.quad(steel, cut, b, b + down, cut + down);
            g.triangle(steel, edge + down, cut + down, b + down);
        }
        if (!aft) {
            // Match the full wall arc below the faceted bridge glazing.
            g.triangle(pale, centre + ceiling, a + ceiling, b + ceiling);
            g.triangle(grey, centre + roof, a + roof, b + roof);
            g.quad(grey, a + ceiling, b + ceiling, b + roof, a + roof);
            continue;
        }
        g.triangle(pale, centre + ceiling, a + ceiling, b + ceiling);
        g.quad(grey, a + ceiling, b + ceiling, b + roof, a + roof);
        Point head(0, 6.8f, 0);
        g.quad({ grey, Finish::Plate }, a + roof, b + roof, b + head, a + head);
        Point c = shoulder(i, -2.8f, 2.8f), d = shoulder(i + 1, -2.8f, 2.8f);
        Point lip(0, 7.1f, 0), hub(12, 0, -2.8f);
        g.quad(steel, c + head, d + head, d + lip, c + lip);
        g.triangle(steel, hub + lip, c + lip, d + lip);
        g.triangle(steel, hub + head, c + head, d + head);
        g.tube(pale, c + Point(0, 8, 0), d + Point(0, 8, 0), .04f);
        if (i % 3 == 0)
            g.tube(steel, c + lip, c + Point(0, 8, 0), .035f);
    }
}

/// @brief Trace the rounded steel opening in the YZ plane.
/// @details Four ten-segment quadrants join straight sides. The low sill clears a walking step.
/// @param index Perimeter sample, wrapping at 44.
/// @param inset Offset towards the centre in metres.
/// @return Point relative to the centre station at deck height.
static Point doorRim(int index, float inset = 0)
{
    int quadrant = index % 44 / 11;
    float angle  = glm::half_pi<float>() * (quadrant + (index % 11) / 10.f);
    float bend   = .48f - inset;
    return { 0, 1.12f + (quadrant < 2 ? .60f : -.60f) + bend * std::sin(angle),
        ((quadrant == 0) || (quadrant == 3) ? .17f : -.17f) + bend * std::cos(angle) };
}

/// @brief Line the rounded aperture through both skins of the island.
/// @details Fill the wall above and below each arc without covering the entrance.
/// @param g Island mesh receiving the coaming and gasket.
static void doorFrame(Geometry& g)
{
    Point origin(9.5f, 0, entranceZ), depth(.14f, 0, 0);
    for (int i = 0; i < 44; ++i) {
        Point a = origin + doorRim(i), b = origin + doorRim(i + 1);
        g.quad(steel, a, b, b + depth, a + depth);
        for (Point p : { Point(-.025f, 0, 0), depth }) {
            g.tube(steel, a + p, b + p, .04f, 10);
            if (i % 22 == 21)
                continue;
            float y = i < 22 ? bridge - .32f : 0;
            Point offset(p.x > 0 ? .14f : 0, 0, 0);
            g.quad({ p.x > 0 ? pale : grey, Finish::Plate }, a + offset, b + offset, { b.x + offset.x, y, b.z },
                { a.x + offset.x, y, a.z });
        }
    }
}

void islandDoor(Geometry& g)
{
    Point origin(0, 0, leafWidth / 2);
    Point centre = origin + Point(0, 1.12f, 0);
    Point depth(.035f, 0, 0);
    for (int i = 0; i < 44; ++i) {
        Point a = origin + doorRim(i), b = origin + doorRim(i + 1);
        g.quad(dark, a - depth, b - depth, b + depth, a + depth);
        for (float side : { -1.f, 1.f }) {
            Point offset = side * depth;
            g.triangle(grey, centre + offset, a + offset, b + offset);
            g.tube(steel, origin + offset + doorRim(i, .085f), origin + offset + doorRim(i + 1, .085f), .022f, 8);
        }
    }
    for (float h : { .61f, 1.62f }) {
        g.tube(steel, { 0, h - .12f, 0 }, { 0, h + .12f, 0 }, .057f);
        g.box(steel, { -.045f, h, .16f }, { .04f, .08f, .32f });
        g.box(steel, { -.045f, h, 1.18f }, { .046f, .09f, .19f });
    }
    g.tube(brass, centre - 4.f * depth, centre + 4.f * depth, .058f);
    for (float side : { -1.f, 1.f }) {
        Point hub = centre + side * 3.5f * depth;
        auto rim  = [&](int i) {
            float angle = glm::two_pi<float>() * i / 24;
            return hub + .23f * Point(0, std::sin(angle), std::cos(angle));
        };
        for (int i = 0; i < 24; ++i) {
            g.tube(signal, rim(i), rim(i + 1), .021f, 8);
            if (i % 4 == 0)
                g.tube(steel, hub, rim(i), .014f, 8);
        }
    }
}

/// @brief Fit the straight island sides and the single inboard entrance.
/// @details Split both wall skins and the collision band at the same jambs.
/// @param g Island mesh.
/// @param path Walking constraints for walls, ports and doorway.
static void islandWalls(Geometry& g, Passage& path)
{
    constexpr float ceiling = bridge - .32f;
    Portholes ports { 1.82f, .215f, { } };
    for (float z = -28; z <= -6; z += 2)
        ports.stations.push_back(z);
    for (float side : { -1.f, 1.f }) {
        float x   = 12 + side * 2.5f;
        auto wall = [&](float fore, float aft) {
            float mid = (fore + aft) / 2;
            g.box(steel, { x - side * .07f, .25f, mid }, { .14f, .5f, aft - fore });
            path.block(flight, x - side * .12f, mid, .24f, aft - fore);
            ports.plate(g, grey, { x, .5f, fore }, { x, .5f, aft }, ceiling);
            float inner = x - side * .14f;
            ports.plate(g, pale, { inner, .5f, fore }, { inner, .5f, aft }, ceiling);
        };
        if (side > 0)
            wall(-29, -2);
        else {
            wall(-29, entranceZ - leafWidth / 2);
            wall(entranceZ + leafWidth / 2, -2);
            doorFrame(g);
        }
    }
    for (float z : ports.stations) {
        path.block(flight, 9.4f, z, .018f, 3 * ports.aperture);
        ports.fit(g, 1, z, 9.4f, 9.71f);
        ports.fit(g, 1, z, 14.29f, 14.59f);
    }
    for (float z = -27; z <= -3; z += 2) {
        for (float x : { 9.7f, 14.3f }) {
            if ((!orion::exactEqual(z, entranceZ)) || (x > 12))
                g.box(steel, { x, (ceiling + .5f) / 2, z }, { .14f, ceiling - .5f, .11f }, 0, Caps::None);
        }
        if ((z > bridgeStair.route.end.z) && (z < bridgeStair.route.start.z))
            continue;
        g.box(steel, { 12, ceiling - .09f, z }, { 4.72f, .18f, .14f }, 0, Caps::Bottom);
        g.box(white, { 12, ceiling - .22f, z }, { .8f, .08f, .22f }, 1, Caps::Bottom);
    }
    g.tube(signal, { 14.18f, 2.4f, -29 }, { 14.18f, 2.4f, -2 }, .055f);
    g.sign("COURAGEOUS", { 9.47f, 2.55f, -7 }, .107f, { 0, 0, 1 });
    islandEnd(g, path, true);
    islandEnd(g, path, false);
}

constexpr float bridgeAft = bridgeStair.route.end.z;

/// @brief Bridge shell.
/// @details Join the bridge enclosure around the stair opening.
/// @param g Destination geometry.
static void bridgeShell(Geometry& g)
{
    constexpr float edge = flightWidth / 2;
    g.box(steel, { (edge + 14.5f) / 2, -.15f, -15.5f }, { 14.5f - edge, .3f, 27 });
    constexpr float floorThickness = .32f;
    constexpr float left           = bridgeStair.route.start.x - bridgeStair.route.halfWidth;
    constexpr float right          = bridgeStair.route.start.x + bridgeStair.route.halfWidth;
    // Leave a full-height opening over the entire bridge flight.

    constexpr float sill = bridge + .96f;
    g.box(grey, { 12, bridge - floorThickness / 2, -9 }, { 5, floorThickness, 14 });
    for (auto [a, b] : { std::pair(9.5f, left), std::pair(right, 14.5f) }) {
        g.box(grey, { (a + b) / 2, bridge - floorThickness / 2, bridgeAft + run / 2 }, { b - a, floorThickness, run });
        g.box(grey, { (a + b) / 2, bridge + 1.3f, bridgeAft }, { b - a, 2.6f, .15f });
    }
    g.box(grey, { 12.5f, bridge + 2.35f, bridgeAft }, { right - left, .5f, .15f });
    // Carry the island's rounded stem through the floor, glazing and roof.
    g.box({ grey, Finish::Plate }, { 12, bridge - floorThickness / 2, -25.5f }, { 5, floorThickness, 7 });
    for (float x : { 9.5f, 14.5f })
        g.box(grey, { x, bridge + .48f, -25.5f }, { .12f, .96f, 7 });
    bridgeWindows(g, { 9.5f, sill, bridgeAft }, { 9.5f, sill, -29 });
    bridgeWindows(g, { 14.5f, sill, -29 }, { 14.5f, sill, bridgeAft });
    g.box(steel, { 12, bridge + 2.7f, -25.5f }, { 5, .4f, 7 });
    for (int i = 0; i < 25;) {
        int next = i == 12 ? 13 : i + 3;
        Point a = shoulder(i, -29, -2), b = shoulder(next, -29, -2);
        Point floor(0, bridge, 0), belt(0, sill, 0);
        Point ceiling(0, bridge + 2.5f, 0), roof(0, bridge + 2.9f, 0);
        Point centre(12, 0, -29);
        g.quad(grey, a + floor, b + floor, b + belt, a + belt);
        g.tube(pale, a + belt, a + ceiling, .055f);
        g.pane(a + belt, b - a, 1.54f, .2f);
        g.triangle(pale, centre + ceiling, a + ceiling, b + ceiling);
        g.triangle(steel, centre + roof, a + roof, b + roof);
        g.quad(steel, a + ceiling, b + ceiling, b + roof, a + roof);
        g.tube(steel, a + roof, a + roof + Point(0, .9f, 0), .035f);
        g.tube(pale, a + roof + Point(0, .9f, 0), b + roof + Point(0, .9f, 0), .04f);
        i = next;
    }
    g.tube(steel, { 14.5f, bridge + 2.9f, -29 }, { 14.5f, bridge + 3.8f, -29 }, .035f);
}

/// @brief Bridge fittings.
/// @details Place the helm, telegraphs and navigation table.
/// @param path Walking constraints for this deck.
/// @param g Destination geometry.
static void bridgeFittings(Passage& path, Geometry& g)
{
    // Telegraph faces and central helm.
    for (float x : { 10.55f, 13.45f }) {
        path.block(bridge, x, -29, .9f, .9f);
        g.tube(steel, { x, bridge, -29 }, { x, bridge + 1.1f, -29 }, .22f, 12, .13f);
        g.tube(brass, { x, bridge + 1.1f, -29.16f }, { x, bridge + 1.1f, -28.84f }, .36f, 24);
        g.tube(white, { x, bridge + 1.1f, -28.83f }, { x, bridge + 1.1f, -28.81f }, .29f, 24);
        g.tube(black, { x, bridge + 1.1f, -28.79f }, { x + .16f, bridge + 1.28f, -28.79f }, .026f);
    }
    path.block(bridge, 12, -29, 1.2f, .85f);
    g.box(timber, { 12, bridge + .59f, -29 }, { .56f, 1.18f, .55f });
    g.tube(brass, { 12, bridge + 1.16f, -29 }, { 12, bridge + 1.16f, -28.55f }, .13f, 16);
    Point hub(12, bridge + 1.16f, -28.67f);
    auto spoke = [](int i) {
        float phase = glm::two_pi<float>() * i / 24;
        return Point(std::cos(phase), std::sin(phase), 0);
    };
    for (int i = 0; i < 24; ++i) {
        g.tube(timber, hub + .48f * spoke(i), hub + .48f * spoke(i + 1), .045f);
        if (i % 3 == 0)
            g.tube(brass, hub, hub + .61f * spoke(i), .033f);
    }
    g.ceilingLamp({ 12, bridge + 2.5f, -24 }, 1.3f, .4f);
    path.block(bridge, 13, -25, 2.4f, 1.3f);
    g.box(timber, { 13, bridge + .52f, -25 }, { 2.4f, 1.04f, 1.3f }, 0, Caps::Top);
    g.box(white, { 13, bridge + 1.05f, -25 }, { 1.9f, .03f, 1 });
    for (float x = 12.2f; x < 14; x += .22f)
        g.box(grey, { x, bridge + 1.071f, -25 }, { .009f, .004f, .97f });
    for (float z = -25.4f; z < -24.5f; z += .2f)
        g.box(grey, { 13, bridge + 1.071f, z }, { 1.85f, .004f, .009f });
    g.tube(brass, { 12.3f, bridge + 1.08f, -25.33f }, { 13.36f, bridge + 1.08f, -24.64f }, .023f);
}

/// @brief Island mast.
/// @details Construct the uptake casing and mast supports.
/// @param g Destination geometry.
static void islandMast(Geometry& g)
{
    // The long casing and gallery carry a single broad uptake abaft the mast.
    g.box(steel, { 12, 6.95f, -12.4f }, { 6.6f, .3f, 19.2f });
    g.box(grey, { 12, 7.55f, -13.8f }, { 5.8f, .9f, 15 });
    for (float side : { -1.f, 1.f }) {
        float x = 12 + side * 3.3f;
        g.box({ grey, Finish::Plate }, { 12 + side * 2.43f, 5, -12 }, { .14f, 3.6f, 20 });
        g.rail({ x, 7.1f, bridgeAft }, { x, 7.1f, -2.8f });
        for (float z = -19; z < -2; z += 1.5f)
            for (float y : { 4.1f, 5.95f })
                g.tube(dark, { 12 + side * 2.48f, y, z }, { 12 + side * 2.54f, y, z }, .21f, 12);
    }
    g.box(grey, { 12, 6.3f, bridgeAft }, { 5, 1, .13f });
    g.box(grey, { 12, 7, -25.5f }, { 4.6f, 1.8f, 7 });
    g.box(steel, { 12, 8, -25.5f }, { 5, .22f, 7.4f });
    g.box(grey, { 12, 9.7f, -27.2f }, { 4.2f, 3.2f, 3.6f });
    for (float x : { 11.35f, 12.65f })
        g.box(dark, { x, 10, -29.01f }, { .68f, 1, .06f });
    g.box(pale, { 12, 11.4f, -27.2f }, { 4.55f, .2f, 3.9f });
    g.tube(steel, { 12, 11.5f, -28 }, { 12, 31.5f, -28 }, .27f, 12, .065f);
    for (float side : { -1.f, 1.f }) {
        g.tube(grey, { 12 + side * 2.45f, 8, -22 }, { 12, 19, -28 }, .18f);
        g.tube(dark, { 12 + side * 2.4f, 8, -29 }, { 12, 25, -28 }, .025f, 4);
        for (float y : { 15.f, 19.f, 25.f, 29.f }) {
            float x = 12 + side * (33 - y) * .3f;
            g.tube(steel, { 12, y, -28 }, { x, y, -28 }, .07f);
            g.tube(dark, { x, y, -28 }, { 12, y + 2, -28 }, .024f, 4);
        }
    }
    g.tube(grey, { 12, 24.4f, -28 }, { 12, 25, -28 }, .9f, 16, 1.55f);
}

void island(Geometry& g, Passage& path)
{
    islandWalls(g, path);
    bridgeShell(g);
    bridgeFittings(path, g);
    islandMast(g);
    for (int i = 0; i < 32; ++i) {
        float angle = glm::two_pi<float>() / 32;
        auto at     = [&](int j, float y) {
            return Point(12 + 2.85f * std::cos(j * angle), y, -13.8f + 6.55f * std::sin(j * angle));
        };
        auto radial = [&](int j) { return Point(std::cos(j * angle) / 2.85f, 0, std::sin(j * angle) / 6.55f); };
        for (auto [bottom, top] : { std::pair(8.f, 14.f), std::pair(14.f, 14.85f) })
            g.curved({ orion::exactEqual(top, 14) ? grey : black, Finish::Plate },
                { at(i, bottom), at(i + 1, bottom), at(i + 1, top), at(i, top) }, radial(i), radial(i + 1));
        for (float y : { 8.45f, 12.f, 14.85f })
            g.tube(steel, at(i, y), at(i + 1, y), .065f, 5);
        if (i % 2 == 0)
            g.tube(steel, at(i, 8), at(i, 12), .055f);
        g.triangle(black, at(i, 14.85f), at(i + 1, 14.85f), { 12, 14, -13.8f });
    }
    for (int i = -2; i <= 2; ++i)
        g.tube(steel, { 9.15f, 14.85f, -13.8f + i * 2 }, { 14.85f, 14.85f, -13.8f + i * 2 }, .07f);
}

/// @brief Offshore.
/// @details Connect the detailed sea grid to the distant horizon.
/// @param g Destination geometry.
/// @tparam SeaFn Callable for sea.
/// @param sea Input sea.
/// @param a First end of the section.
/// @param b Second end of the section.
template <typename SeaFn> static void offshore(Geometry& g, const SeaFn& sea, glm::vec2 a, glm::vec2 b)
{
    // Extend each boundary segment independently. Sharing the endpoints avoids
    // gaps between moving waves and the progressively coarser offshore rings.
    constexpr float horizon = 1450;
    glm::vec2 left          = glm::normalize(a);
    glm::vec2 right         = glm::normalize(b);
    glm::vec2 previousA     = a;
    glm::vec2 previousB     = b;
    for (float fraction :
        { .008f, .019f, .035f, .056f, .084f, .12f, .17f, .24f, .33f, .44f, .57f, .71f, .86f, .94f, 1.f }) {
        glm::vec2 nextA = glm::mix(a, horizon * left, fraction);
        glm::vec2 nextB = glm::mix(b, horizon * right, fraction);
        g.patch({ sea(previousA.x, previousA.y), sea(previousB.x, previousB.y), sea(nextB.x, nextB.y),
            sea(nextA.x, nextA.y) });
        previousA = nextA;
        previousB = nextB;
    }
    // Wrap longitude without interpolating backwards at the seam.
    float u = std::atan2(left.y, left.x) / glm::two_pi<float>();
    float v = std::atan2(right.y, right.x) / glm::two_pi<float>();
    if (v < u)
        v += 1;
    auto sky = [](glm::vec2 dir, float longitude, float y, float r, Colour tint, float elevation) {
        return Orion::Vertex { { r * dir.x, y, r * dir.y }, { 0, 1, 0 }, tint, 1, 1, { longitude, elevation },
            unsigned(Finish::Sky) };
    };
    auto band = [&](float y, float r, Colour tint, float elevation, float top, float upperRadius, Colour upperTint,
                    float upperV) {
        g.patch({ sky(left, u, y, r, tint, elevation), sky(right, v, y, r, tint, elevation),
            sky(right, v, top, upperRadius, upperTint, upperV), sky(left, u, top, upperRadius, upperTint, upperV) });
    };
    band(water, horizon, rgb(0xd5dcdb), 0, 94, horizon, rgb(0xb2c7d4), .18f);
    band(94, horizon, rgb(0xb2c7d4), .18f, 460, 1350, rgb(0x749cbc), .55f);
    band(460, 1350, rgb(0x749cbc), .55f, 1150, 550, rgb(0x2e618a), 1);
    g.triangle(
        rgb(0x2e618a), { 550 * left.x, 1150, 550 * left.y }, { 550 * right.x, 1150, 550 * right.y }, { 0, 1150, 0 }, 1);
}

void atlantic(Geometry& g)
{
    constexpr float extent  = 264;
    constexpr float horizon = 1450;
    // A deep blue floor below the keel keeps the editor grid and background
    // out of the transmitted colour while letting the submerged hull show.
    auto deep = [](float x, float z) { return Orion::Vertex { { x, water - 14, z }, { 0, 1, 0 }, rgb(0x052634), 1 }; };
    g.patch({ deep(-horizon, -horizon), deep(-horizon, horizon), deep(horizon, horizon), deep(horizon, -horizon) });
    auto sea = [&](float x, float z) {
        float range   = std::hypot(x, z);
        float haze    = glm::smoothstep(380.f, horizon, range);
        float side    = std::abs(x);
        float fromBow = z + length / 2;
        // The bow wave spreads beyond the beam and breaks up astern.
        float ridge = side - (2.f + .31f * fromBow + 1.1f * std::sin(.15f * z));
        float wash
            = glm::smoothstep(0.f, 9.f, fromBow) * std::exp(-.095f * ridge * ridge - .008f * std::max(0.f, fromBow));
        float trail  = glm::smoothstep(100.f, 125.f, z) * (1 - glm::smoothstep(230.f, extent, z));
        float width  = 6 + .13f * std::max(0.f, z - 110);
        float wake   = trail * std::exp(-side * side / (width * width));
        float flecks = glm::fract(std::sin(x * 71.718f + z * 89.381f) * 3745.63f);
        float foam   = (wash + wake) * (.55f + .4f * flecks);
        Colour tint  = glm::mix(rgb(0x103e50), rgb(0xd9efed), foam);
        Point p(x, water + .36f * wash, z);
        float opacity = glm::mix(.76f + .2f * foam, .999f, glm::smoothstep(95.f, 260.f, range));
        return Orion::Vertex { p, { 0, 1, 0 }, glm::mix(tint, rgb(0xc5d1d3), haze), glm::mix(.08f, 1.f, haze), opacity,
            coordinates(Finish::Sea, p, { 0, 1, 0 }), unsigned(Finish::Sea) };
    };

    for (float x = -extent; x < extent;) {
        float nextX = x + ((x < -48) || (x >= 48) ? 9 : 3);
        offshore(g, sea, { x, -extent }, { nextX, -extent });
        offshore(g, sea, { nextX, extent }, { x, extent });
        for (float z = -extent; z < extent;) {
            float nextZ = z + ((z < -128) || (z >= 128) ? 4 : 2);
            if (orion::exactEqual(x, -extent)) {
                offshore(g, sea, { extent, z }, { extent, nextZ });
                offshore(g, sea, { -extent, nextZ }, { -extent, z });
            }
            // This grid-aligned opening stays inside the waterline belt, even at wave troughs.
            if ((x < -12) || (x >= 12) || (z < -46) || (z >= 44))
                g.patch({ sea(x, z), sea(nextX, z), sea(nextX, nextZ), sea(x, nextZ) });
            z = nextZ;
        }
        x = nextX;
    }
}
}
