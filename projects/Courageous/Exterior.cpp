#include "Exterior.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace Courageous {
void hull(Geometry& g, const Portholes& ports)
{
    /// @brief Specify one transverse hull section.
    /// @details The rail and belt half-widths are mirrored about the centreline at the given longitudinal
    /// station.
    struct Station {
        float z, rail, belt;
    };
    constexpr Station stations[] = {
        { -length / 2, .04f, .025f }, { -109, 3.4f, 2.05f }, { -91, 7.9f, 5.8f }, { -66, 11.9f, 10.65f },
        { -48, 12.25f, 12.8f }, { -25, 12.35f, beam / 2 }, { 42, 12.35f, beam / 2 }, { 65, 12.2f, 12.8f },
        { 80, 11.9f, 11.f }, { 98, 10.8f, 7.7f }, { hangarAft, 10.2f, 7.f },
        { 110, 8.85f, 5.f }, { 116, 7.3f, 3.f }, { 118.5f, 6.1f, 1.4f }, { length / 2, 4.2f, .12f }
    };
    for (float side : { -1.f, 1.f }) {
        auto section = [&](Station s) {
            float x = side * s.belt;
            float shoulder = side * s.rail;
            return std::array<Point, 8> { { { shoulder, lower, s.z }, { shoulder, water + 2.3f, s.z }, { x * .975f, water + .55f, s.z }, { x, water, s.z },
                { x * .99f, water - 1.f, s.z }, { x * .89f, water - 5, s.z }, { x * .63f, water - 7.75f, s.z }, { 0, water - 8.46f, s.z } } };
        };
        std::array<Point, 8> a = section(stations[0]);
        for (size_t i = 1; i < std::size(stations); ++i) {
            std::array<Point, 8> b = section(stations[i]);
            if (a[0].z >= hangarAft) {
                // The exposed quarterdeck is a full deck below the hangar sill.
                if (a[0].z == hangarAft)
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
            if (b[0].z > ports.stations.front() && a[0].z < ports.stations.back()) {
                ports.plate(g, grey, a[1], b[1], lower);
                for (float z : ports.stations) {
                    if (z <= a[0].z || z >= b[0].z)
                        continue;
                    float t = (z - a[0].z) / (b[0].z - a[0].z);
                    float shell = std::abs(std::lerp(a[0].x, b[0].x, t));
                    ports.fit(g, side, z, 11.67f, shell + .045f);
                }
            } else
                g.quad({ grey, Finish::Plate }, a[0], b[0], b[1], a[1]);
            for (int j = 1; j < 7; ++j)
                g.quad(j < 2 ? grey : j < 4 ? black
                                            : rgb(0x8f3d34),
                    a[j], b[j], b[j + 1], a[j + 1]);
            if (a[0].z >= hangarFore && b[0].z <= hangarAft) {
                // The lower deck plating already closes the hull around the stair
                // openings. Only bridge the narrow gap at the outer shell here.
                Point inset(-side * .5f, -.01f, 0);
                g.quad(steel, a[0], b[0], b[0] + inset, a[0] + inset);
            } else if (a[0].z >= hangarAft)
                g.quad({ steel, Finish::Deck }, a[0], b[0], { 0, mess, b[0].z }, { 0, mess, a[0].z });
            else
                g.quad(steel, a[0], b[0], { 0, lower - .31f, b[0].z }, { 0, lower - .31f, a[0].z });
            a = b;
        }
        // Close the rounded counter down to the keel.
        for (int j = 0; j < 6; ++j)
            g.quad(j < 2 ? grey : j < 4 ? black
                                        : rgb(0x8f3d34),
                a[j], a[j + 1],
                { 0, a[j + 1].y, a[j].z }, { 0, a[j].y, a[j].z });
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
            g.tube(dark, { side * xPort, mess - 1.22f, stern }, { side * xPort, mess - 1.22f, stern + .025f }, .135f, 12);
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
            previous = next;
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
    constexpr int count = 8;
    constexpr float post = .1f;
    constexpr float seal = .025f;
    constexpr float height = 2.5f - .96f;
    Point across = glm::normalize(end - start);
    Point inward = glm::cross(across, Point(0, 1, 0));
    float pitch = glm::distance(start, end) / count;
    auto size = [&](float width, float h, float depth) {
        return glm::abs(across) * width + Point(0, h, 0) + glm::abs(inward) * depth;
    };
    if (across.z != 0)
        g.box(pale, start + Point(0, height / 2, 0), size(post, height, post));
    for (int i = 0; i < count; ++i) {
        Point base = start + across * (i * pitch);
        if (across.z != 0 || i + 1 < count)
            g.box(pale, base + across * pitch + Point(0, height / 2, 0), size(post, height, post));
        float opening = pitch - post;
        Point centre = base + across * (pitch / 2);
        for (float y : { seal / 2, height - seal / 2 })
            g.box(dark, centre + Point(0, y, 0), size(opening, seal, .065f));
        for (float side : { -1.f, 1.f })
            g.box(dark, centre + across * (side * (opening - seal) / 2) + Point(0, height / 2, 0), size(seal, height - 2 * seal, .065f));
        float offset = .035f + .045f * i;
        g.pane(base + across * (post / 2 + seal) + Point(0, seal, 0), across * (opening - 2 * seal), height - 2 * seal, offset);
        // Small brass catch on the inboard side of the lower rail.
        g.box(brass, centre + Point(0, .022f, 0) + inward * .05f, size(.125f, .044f, .035f));
    }
}

/// @brief Enclose the island below the bridge.
/// @details Cuts both skins of each side wall and fits a glazed sleeve through each aligned opening.
/// @param g Mesh receiving the island walls.
/// @param path Walking map receiving the projecting porthole rims.
/// @param bottom Lower elevation in metres.
/// @param top Upper elevation in metres.
static void islandWalls(Geometry& g, Passage& path, float bottom, float top)
{
    Portholes ports { 1.82f, .215f, { } };
    for (float z = -30; z <= 4; z += 2)
        ports.stations.push_back(z);
    for (float z : { -31.f, 5.f })
        g.quad({ grey, Finish::Plate }, { 9.5f, bottom, z }, { 14.5f, bottom, z }, { 14.5f, top, z }, { 9.5f, top, z });
    for (float x : { 9.5f, 14.5f })
        ports.plate(g, grey, { x, bottom, -31 }, { x, bottom, 5 }, top);
    for (float x : { 9.64f, 14.36f })
        ports.plate(g, pale, { x, bottom, -31 }, { x, bottom, 5 }, top);
    // Both walls are to starboard. Each sleeve spans only its own wall.
    for (float z : ports.stations) {
        // Include the bolt heads on the inboard rim.
        path.block(flight, 9.4f, z, .018f, 3 * ports.aperture);
        ports.fit(g, 1, z, 9.4f, 9.71f);
        ports.fit(g, 1, z, 14.29f, 14.59f);
    }

    // Frame the visible interior between openings, clear of the sightlines.
    for (float z = -29; z < 5; z += 2) {
        for (float x : { 9.7f, 14.3f })
            g.box(steel, { x, (bottom + top) / 2, z }, { .14f, top - bottom, .11f }, 0, Caps::None);
        g.box(steel, { 12, top - .09f, z }, { 4.72f, .18f, .14f }, 0, Caps::Bottom);
    }
    for (float z = -30; z < 5; z += 4) {
        g.box(steel, { 12, top - .05f, z }, { .92f, .1f, .32f }, 0, Caps::Bottom);
        g.box(white, { 12, top - .14f, z }, { .8f, .08f, .22f }, 1, Caps::Bottom);
    }
    g.tube(signal, { 14.18f, 2.4f, -30.98f }, { 14.18f, 2.4f, 4.98f }, .055f);
}

void island(Geometry& g, Passage& path)
{
    constexpr float bandWidth = 5.1f;
    path.block(flight, 12, -13, bandWidth, 36);
    // Stack the two colours so the fore and aft faces never share depth.
    constexpr float bandHeight = .5f;
    g.box(steel, { 12, bandHeight / 2, -13 }, { bandWidth, bandHeight, 36 });
    // The wheelhouse floor covers the forward part of the island. Stop
    // the structure at its underside and keep the aft roof at bridge level.
    constexpr float floorThickness = .32f;
    constexpr float underside = bridge - floorThickness;
    islandWalls(g, path, bandHeight, underside);
    g.box(grey, { 12, bridge - floorThickness / 2, -7.5f }, { 5, floorThickness, 25 });
    for (float z : { -9.f, 1.f }) {
        constexpr float frameWidth = 1.19f;
        constexpr float hardwareFace = 9.16f;
        constexpr float wallFace = 9.5f;
        // Cover the full frame out to the furthest projecting fitting.
        path.block(flight, (hardwareFace + wallFace) / 2, z, wallFace - hardwareFace, frameWidth);
        g.box(steel, { 9.41f, 1.13f, z }, { .16f, 2.26f, frameWidth });
        g.box(grey, { 9.33f, 1.12f, z }, { .11f, 2.1f, 1.02f });
        g.tube(dark, { 9.27f, 1.23f, z }, { hardwareFace, 1.23f, z }, .19f);
        for (float h : { .41f, 1.87f })
            g.box(pale, { 9.26f, h, z + .47f }, { .06f, .22f, .19f });
    }
    // Keep the two uprights outside the nameplate's brass border.
    for (float x : { 9.63f, 14.37f }) {
        constexpr float postRadius = .088f;
        path.block(flight, x, 5.07f, 2 * postRadius, 2 * postRadius);
        g.tube(steel, { x, .12f, 5.07f }, { x, 3.22f, 5.07f }, postRadius);
    }
    g.sign("COURAGEOUS", { 12, 2.24f, 5.025f }, .107f);
    g.sign("BRIDGE", { 9.47f, 2.55f, -12 }, .09f, { 0, 0, 1 });
    // The entrance at the head of the port stairs stays open.
    g.box({ steel, Finish::Plate }, { 10.925f, bridge - floorThickness / 2, -26 }, { 8.15f, floorThickness, 12 });
    for (float x : { 6.85f, 15.f })
        g.box(grey, { x, bridge + .48f, -26 }, { .16f, .96f, 12 });
    g.box(grey, { 10.925f, bridge + .48f, -32 }, { 8.15f, .96f, .15f });
    constexpr float sill = bridge + .96f;
    bridgeWindows(g, { 6.85f, sill, -20 }, { 6.85f, sill, -32 });
    bridgeWindows(g, { 6.85f, sill, -32 }, { 15, sill, -32 });
    bridgeWindows(g, { 15, sill, -32 }, { 15, sill, -20 });
    g.box(grey, { 12.075f, bridge + 1.3f, -20 }, { 5.85f, 2.6f, .15f });
    g.box({ pale, Finish::Plate }, { 10.925f, bridge + 2.65f, -26 }, { 8.6f, .3f, 12.7f });
    g.box(steel, { 10.925f, bridge + 2.85f, -26 }, { 8.7f, .14f, 12.8f });
    g.rail({ 6.75f, bridge + 2.94f, -32 }, { 15.1f, bridge + 2.94f, -32 });
    // Telegraph faces and central helm.
    for (float x : { 9.f, 13.f }) {
        path.block(bridge, x, -29, .9f, .9f);
        g.tube(steel, { x, bridge, -29 }, { x, bridge + 1.1f, -29 }, .22f, 12, .13f);
        g.tube(brass, { x, bridge + 1.1f, -29.16f }, { x, bridge + 1.1f, -28.84f }, .36f, 24);
        g.tube(white, { x, bridge + 1.1f, -28.83f }, { x, bridge + 1.1f, -28.81f }, .29f, 24);
        g.tube(black, { x, bridge + 1.1f, -28.79f }, { x + .16f, bridge + 1.28f, -28.79f }, .026f);
    }
    path.block(bridge, 11, -29, 1.2f, .85f);
    g.box(timber, { 11, bridge + .59f, -29 }, { .56f, 1.18f, .55f });
    g.tube(brass, { 11, bridge + 1.16f, -29 }, { 11, bridge + 1.16f, -28.55f }, .13f, 16);
    Point hub(11, bridge + 1.16f, -28.67f);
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
    path.block(bridge, 13, -23, 2.4f, 1.3f);
    g.box(timber, { 13, bridge + .52f, -23 }, { 2.4f, 1.04f, 1.3f });
    g.box(white, { 13, bridge + 1.05f, -23 }, { 1.9f, .03f, 1 });
    for (float x = 12.2f; x < 14; x += .22f)
        g.box(grey, { x, bridge + 1.071f, -23 }, { .009f, .004f, .97f });
    for (float z = -23.4f; z < -22.5f; z += .2f)
        g.box(grey, { 13, bridge + 1.071f, z }, { 1.85f, .004f, .009f });
    g.tube(brass, { 12.3f, bridge + 1.08f, -23.33f }, { 13.36f, bridge + 1.08f, -22.64f }, .023f);
    // The long casing and gallery carry a single broad uptake abaft the mast.
    g.box({ grey, Finish::Plate }, { 12, 5, -9.9f }, { 5, 3.6f, 19.8f });
    g.box(steel, { 12, 6.95f, -9.9f }, { 6.6f, .3f, 20.2f });
    g.box(grey, { 12, 7.55f, -13.8f }, { 5.8f, .9f, 15 });
    for (float side : { -1.f, 1.f }) {
        float x = 12 + side * 3.22f;
        g.rail({ x, 7.1f, -20 }, { x, 7.1f, 0 });
        for (float z = -19; z < 0; z += 1.5f)
            for (float y : { 4.1f, 5.95f })
                g.tube(dark, { 12 + side * 2.48f, y, z }, { 12 + side * 2.54f, y, z }, .21f, 12);
    }
    g.rail({ 8.78f, 7.1f, 0 }, { 15.22f, 7.1f, 0 });
    // Projecting lookout and compact upper control house.
    for (int i = 0; i < 16; ++i) {
        auto rim = [](int j, float y) {
            float angle = glm::pi<float>() * j / 16;
            return Point(12 + 2.3f * std::cos(angle), y, -32 - 2.3f * std::sin(angle));
        };
        Point a = rim(i, 6.24f), b = rim(i + 1, 6.24f);
        g.triangle(steel, { 12, 6.24f, -32 }, a, b);
        g.quad(grey, a, b, rim(i + 1, 5.88f), rim(i, 5.88f));
        g.triangle(steel, { 12, 5.88f, -32 }, rim(i + 1, 5.88f), rim(i, 5.88f));
        g.tube(pale, rim(i, 7.2f), rim(i + 1, 7.2f), .05f);
        g.tube(steel, rim(i, 6.22f), rim(i, 7.2f), .04f);
    }
    g.box(grey, { 12, 7, -26 }, { 5.6f, 1.8f, 10 });
    g.box(steel, { 12, 8, -26 }, { 6, .22f, 10.4f });
    g.box(grey, { 12, 9.7f, -28 }, { 4.2f, 3.2f, 4.6f });
    for (float x : { 11.35f, 12.65f })
        g.box(dark, { x, 10, -30.31f }, { .68f, 1, .06f });
    g.box(pale, { 12, 11.4f, -28 }, { 4.55f, .2f, 4.9f });
    g.tube(steel, { 12, 11.5f, -28 }, { 12, 31.5f, -28 }, .27f, 12, .065f);
    for (float side : { -1.f, 1.f }) {
        g.tube(grey, { 12 + side * 2.45f, 8, -22 }, { 12, 19, -28 }, .18f);
        g.tube(dark, { 12 + side * 2.4f, 8, -31 }, { 12, 25, -28 }, .025f, 4);
        for (float y : { 15.f, 19.f, 25.f, 29.f }) {
            float x = 12 + side * (33 - y) * .3f;
            g.tube(steel, { 12, y, -28 }, { x, y, -28 }, .07f);
            g.tube(dark, { x, y, -28 }, { 12, y + 2, -28 }, .024f, 4);
        }
    }
    g.tube(grey, { 12, 24.4f, -28 }, { 12, 25, -28 }, .9f, 16, 1.55f);
    for (int i = 0; i < 32; ++i) {
        float angle = glm::two_pi<float>() / 32;
        auto at = [&](int j, float y) {
            return Point(12 + 2.85f * std::cos(j * angle), y, -13.8f + 6.55f * std::sin(j * angle));
        };
        auto radial = [&](int j) {
            return Point(std::cos(j * angle) / 2.85f, 0, std::sin(j * angle) / 6.55f);
        };
        for (auto [bottom, top] : { std::pair(8.f, 14.f), std::pair(14.f, 14.85f) })
            g.curved({ top == 14 ? grey : black, Finish::Plate },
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

void atlantic(Geometry& g)
{
    constexpr float extent = 264;
    constexpr float horizon = 1450;
    // A deep blue floor below the keel keeps the editor grid and background
    // out of the transmitted colour while letting the submerged hull show.
    auto deep = [](float x, float z) {
        return Engine::Vertex { { x, water - 14, z }, { 0, 1, 0 }, rgb(0x052634), 1 };
    };
    g.patch({ deep(-horizon, -horizon), deep(-horizon, horizon), deep(horizon, horizon), deep(horizon, -horizon) });
    auto sea = [&](float x, float z) {
        float range = std::hypot(x, z);
        float haze = glm::smoothstep(380.f, horizon, range);
        float side = std::abs(x);
        float fromBow = z + length / 2;
        // The bow wave spreads beyond the beam and breaks up astern.
        float ridge = side - (2.f + .31f * fromBow + 1.1f * std::sin(.15f * z));
        float wash = glm::smoothstep(0.f, 9.f, fromBow) * std::exp(-.095f * ridge * ridge - .008f * std::max(0.f, fromBow));
        float trail = glm::smoothstep(100.f, 125.f, z) * (1 - glm::smoothstep(230.f, extent, z));
        float width = 6 + .13f * std::max(0.f, z - 110);
        float wake = trail * std::exp(-side * side / (width * width));
        float flecks = glm::fract(std::sin(x * 71.718f + z * 89.381f) * 3745.63f);
        float foam = (wash + wake) * (.55f + .4f * flecks);
        Colour tint = glm::mix(rgb(0x103e50), rgb(0xd9efed), foam);
        Point p(x, water + .36f * wash, z);
        float opacity = glm::mix(.76f + .2f * foam, .999f, glm::smoothstep(95.f, 260.f, range));
        return Engine::Vertex { p, { 0, 1, 0 }, glm::mix(tint, rgb(0xc5d1d3), haze),
            glm::mix(.08f, 1.f, haze), opacity, coordinates(Finish::Sea, p, { 0, 1, 0 }), unsigned(Finish::Sea) };
    };
    // Extend each boundary segment independently. Sharing the endpoints avoids
    // gaps between moving waves and the progressively coarser offshore rings.
    auto offshore = [&](glm::vec2 a, glm::vec2 b) {
        glm::vec2 left = glm::normalize(a), right = glm::normalize(b);
        glm::vec2 previousA = a, previousB = b;
        for (float fraction : { .008f, .019f, .035f, .056f, .084f, .12f, .17f, .24f, .33f, .44f, .57f, .71f, .86f, .94f, 1.f }) {
            glm::vec2 nextA = glm::mix(a, horizon * left, fraction);
            glm::vec2 nextB = glm::mix(b, horizon * right, fraction);
            g.patch({ sea(previousA.x, previousA.y), sea(previousB.x, previousB.y), sea(nextB.x, nextB.y), sea(nextA.x, nextA.y) });
            previousA = nextA;
            previousB = nextB;
        }
        // Wrap longitude without interpolating backwards at the seam.
        float u = std::atan2(left.y, left.x) / glm::two_pi<float>();
        float v = std::atan2(right.y, right.x) / glm::two_pi<float>();
        if (v < u)
            v += 1;
        auto sky = [](glm::vec2 dir, float longitude, float y, float r, Colour tint, float elevation) {
            return Engine::Vertex { { r * dir.x, y, r * dir.y }, { 0, 1, 0 }, tint, 1, 1, { longitude, elevation }, unsigned(Finish::Sky) };
        };
        auto band = [&](float y, float r, Colour tint, float elevation, float top, float upperRadius, Colour upperTint, float upperV) {
            g.patch({ sky(left, u, y, r, tint, elevation), sky(right, v, y, r, tint, elevation),
                sky(right, v, top, upperRadius, upperTint, upperV), sky(left, u, top, upperRadius, upperTint, upperV) });
        };
        band(water, horizon, rgb(0xd5dcdb), 0, 94, horizon, rgb(0xb2c7d4), .18f);
        band(94, horizon, rgb(0xb2c7d4), .18f, 460, 1350, rgb(0x749cbc), .55f);
        band(460, 1350, rgb(0x749cbc), .55f, 1150, 550, rgb(0x2e618a), 1);
        g.triangle(rgb(0x2e618a), { 550 * left.x, 1150, 550 * left.y }, { 550 * right.x, 1150, 550 * right.y }, { 0, 1150, 0 }, 1);
    };
    for (float x = -extent; x < extent;) {
        float nextX = x + (x < -48 || x >= 48 ? 9 : 3);
        offshore({ x, -extent }, { nextX, -extent });
        offshore({ nextX, extent }, { x, extent });
        for (float z = -extent; z < extent;) {
            float nextZ = z + (z < -128 || z >= 128 ? 4 : 2);
            if (x == -extent) {
                offshore({ extent, z }, { extent, nextZ });
                offshore({ -extent, nextZ }, { -extent, z });
            }
            // This grid-aligned opening stays inside the waterline belt, even at wave troughs.
            if (x < -12 || x >= 12 || z < -46 || z >= 44)
                g.patch({ sea(x, z), sea(nextX, z), sea(nextX, nextZ), sea(x, nextZ) });
            z = nextZ;
        }
        x = nextX;
    }
}
}
