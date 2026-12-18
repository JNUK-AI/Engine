#pragma once
#include "Geometry.h"

namespace Courageous {
/// @brief Suspend a flared enamel reflector between transverse webs.
/// @details The incandescent diffuser sits below the shade lip.
/// @param g Destination gallery mesh.
/// @param p Centre of the bulb in metres.
inline void pendant(Geometry& g, Point p)
{
    g.tube(dark, p + Point(0, .16f, 0), p + Point(0, .48f, 0), .024f, 5);
    g.tube(enamel, p + Point(0, .06f, 0), p + Point(0, .2f, 0), .23f, 10, .075f);
    g.box(rgb(0xffe4a5), p, { .15f, .12f, .15f }, 1);
}

/// @brief Mount a guarded lamp and local services by a watertight opening.
/// @details Fit a coaming, dogs, pressure dial, handwheel and flared speaking tube out of the walking lane.
/// @param g Destination gallery mesh.
/// @param level Floor elevation in metres.
/// @param side Sign of the transverse wall position.
/// @param door Longitudinal centre of the opening in metres.
inline void services(Geometry& g, float level, float side, float door)
{
    Point inward(-side, 0, 0);
    Point origin(side * 7.51f, level, door);
    g.raised(steel, origin, { .38f, .087f, 2.42f });
    for (float z : { -1.17f, 1.17f })
        for (float h : { .32f, 1.22f, 2.16f })
            g.box(dark, origin + Point(0, h, z), { .17f, .07f, .22f });
    Point lamp = origin + Point(0, 2.08f, 1.58f);
    g.box(dark, lamp, { .1f, .39f, .24f });
    g.box(rgb(0xffdda2), lamp + inward * .09f, { .1f, .29f, .18f }, 1);
    for (float y : { -.14f, 0.f, .14f })
        g.box(steel, lamp + inward * .12f + Point(0, y, 0), { .09f, .018f, .23f });
    for (float z : { -.07f, .07f })
        g.box(steel, lamp + inward * .16f + Point(0, 0, z), { .016f, .34f, .015f });
    Point riser = origin + inward * .065f + Point(0, 0, 1.62f);
    g.tube(brass, riser, riser + Point(0, 1.66f, 0), .034f);
    Point wheel = riser + Point(0, 1.05f, 0);
    g.tube(steel, wheel, wheel + inward * .21f, .055f);
    wheel += inward * .21f;
    for (int i = 0; i < 12; ++i) {
        auto rim = [&](int j) {
            float a = glm::two_pi<float>() * j / 12;
            return wheel + Point(0, .18f * std::sin(a), .18f * std::cos(a));
        };
        g.tube(brass, rim(i), rim(i + 1), .017f, 5);
        if (i % 3 == 0)
            g.tube(brass, wheel, rim(i), .012f, 4);
    }
    Point dial = riser + Point(0, 1.63f, 0);
    g.disc(brass, dial, dial + inward * .1f, .125f, 16, { { .105f, white } });
    g.tube(black, dial + inward * .105f, dial + inward * .105f + Point(0, .067f, .045f), .008f, 4);
    Point voice = riser + Point(0, 0, .4f);
    g.tube(brass, voice, voice + Point(0, 1.4f, 0), .025f);
    g.tube(brass, voice + Point(0, 1.4f, 0), voice + Point(0, 1.54f, 0) + inward * .2f, .025f, 10, .085f);
}

/// @brief Mark aircraft stands and drainage points.
/// @details The irregular films lie just above the tread. A dark socket and flush crossbar represent each padeye.
/// @param g Destination gallery mesh.
/// @param level Floor elevation in metres.
inline void stands(Geometry& g, float level)
{
    for (Point p : aircraftPositions) {
        if (p.y != level)
            continue;
        p += Point(0, .003f, -1.95f);
        for (int i = 0; i < 36; ++i) {
            auto edge = [&](int k) {
                float a = k * glm::two_pi<float>() / 36;
                return p + Point(.88f * std::cos(a), 0, 1.3f * std::sin(a)) * (1 + .2f * Texture::grain(k % 36, 13));
            };
            g.triangle({ rgb(0x292723), Finish::Oil }, p, edge(i + 1), edge(i));
        }
        for (float side : { -1.f, 1.f })
            g.raised({ pale, Finish::Stripe }, { side * 3.7f, level, p.z - 1.7f }, { 4.2f, .007f, .085f });
    }
    for (float x : { -5.4f, -2.f, 2.f, 5.4f })
        for (float z = -64; z < 101; z += 4) {
            Point p(x, level, z);
            g.disc(steel, p - Point(0, .012f, 0), p + Point(0, .004f, 0), .115f, 10, { { .088f, black } });
            g.raised(grey, p, { .18f, .012f, .025f });
        }
}

/// @brief Equip a gallery maintenance station.
/// @details Keep the through route clear beside the lathe, trolley and chain block.
/// @param g Destination gallery mesh.
/// @param path Walking obstacles for floor equipment.
/// @param level Deck elevation in metres.
/// @param z Lathe station in metres.
inline void workshop(Geometry& g, Passage& path, float level, float z)
{
    constexpr Colour machine = rgb(0x455d54);
    Point p(-8.34f, level, z);
    path.block(level, p.x, z, .96f, 2.7f);
    for (float end : { -1.f, 1.f })
        g.raised(machine, p + Point(0, 0, end), { .75f, .82f, .52f });
    g.raised(steel, p + Point(0, .82f, 0), { .82f, .16f, 2.65f });
    g.raised(machine, p + Point(0, .98f, -.94f), { .68f, .58f, .68f });
    g.raised(machine, p + Point(0, .98f, .9f), { .45f, .45f, .36f });
    g.tube(grey, p + Point(0, 1.3f, -.6f), p + Point(0, 1.3f, -.4f), .23f, 16);
    g.tube(brass, p + Point(0, 1.3f, -.4f), p + Point(0, 1.3f, .8f), .07f);
    g.raised(machine, p + Point(0, .98f, .2f), { .8f, .17f, .36f });
    g.box(machine, p + Point(0, 4.26f, 0), { .46f, .4f, .6f });
    for (float d : { -.11f, .11f })
        g.tube(dark, p + Point(d, 4.1f, 0), p + Point(0, 2.22f, 0), .016f);
    g.tube(brass, p + Point(0, 2.22f, 0), p + Point(-.12f, 2.12f, 0), .035f);
    p.z += 3;
    path.block(level, p.x, p.z, 1, 2);
    g.box(machine, p + Point(0, .34f, 0), { .76f, .14f, 1.96f });
    for (float end : { -.7f, .7f }) {
        for (float side : { -1.f, 1.f }) {
            Point hub = p + Point(side * .36f, .17f, end);
            g.disc(black, hub, hub + Point(.12f * side, 0, 0), .17f, 12, { { .11f, machine } });
            g.tube(machine, p + Point(0, .41f, end), p + Point(.38f * side, .65f, end), .056f);
        }
    }
}
}
