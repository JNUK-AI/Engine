#pragma once
#include "Geometry.h"

namespace Courageous {
/// @brief Build a Swordfish biplane in local coordinates.
/// @details The wheels rest at zero elevation so the same geometry can be placed on each deck.
/// @param g Mesh receiving the airframe and fittings.
inline void swordfish(Geometry& g)
{
    Colour fabric = rgb(0x677465);
    Colour slate = rgb(0x455663);
    Colour blue = rgb(0x1a3357);
    auto fuselage = [](int i, float z, float y, float width, float h) {
        float angle = glm::two_pi<float>() * i / 16;
        return Point(width * std::cos(angle), y + h * std::sin(angle), z);
    };
    for (int i = 0; i < 16; ++i) {
        Colour skin = i >= 9 && i <= 14 ? pale : fabric;
        auto a = [&](int j) { return fuselage(j, -1.95f, 2.02f, .69f, .73f); };
        auto b = [&](int j) { return fuselage(j, 1.1f, 1.75f, .65f, .68f); };
        auto c = [&](int j) { return fuselage(j, 3.9f, 1.37f, .48f, .56f); };
        auto d = [&](int j) { return fuselage(j, 7.94f, .75f, .08f, .24f); };
        g.quad(skin, a(i), a(i + 1), b(i + 1), b(i));
        g.quad(skin, b(i), b(i + 1), c(i + 1), c(i));
        g.quad(skin, c(i), c(i + 1), d(i + 1), d(i));
    }
    g.tube(slate, { 0, 2.05f, -2.61f }, { 0, 2.02f, -1.89f }, .76f, 24);
    g.tube(black, { 0, 2.05f, -2.64f }, { 0, 2.05f, -2.6f }, .61f, 24);
    g.tube(grey, { 0, 2.05f, -2.96f }, { 0, 2.05f, -2.54f }, .19f, 12, .26f);
    for (int i = 0; i < 3; ++i) {
        float a = i * glm::two_pi<float>() / 3 + .17f;
        Point hub(0, 2.05f, -2.8f), axis(std::sin(a), std::cos(a), 0);
        g.tube(black, hub, hub + axis * 1.53f, .14f, 6, .08f);
        g.tube(brass, hub + axis * 1.53f, hub + axis * 1.66f, .08f, 6, .06f);
    }
    for (float z : { .76f, 1.86f, 2.96f }) {
        float y = 2.62f - .17f * z;
        g.box(black, { 0, y - .13f, z }, { .82f, .26f, .98f });
        g.box(timber, { 0, y + .05f, z + .41f }, { .55f, .34f, .12f });
        g.box(steel, { 0, y + .14f, z - .4f }, { .75f, .36f, .045f });
    }
    g.box(slate, { 0, .99f, 7.06f }, { 4.76f, .095f, 1.21f });
    g.quad(fabric, { 0, .83f, 6.04f }, { 0, 2.54f, 7.13f }, { 0, 2.42f, 8.08f }, { 0, .67f, 8.08f });
    g.tube(black, { -.095f, .19f, 7.39f }, { .095f, .19f, 7.39f }, .19f, 14);
    g.tube(steel, { 0, .19f, 7.39f }, { 0, .74f, 7 }, .066f);
    for (float side : { -1.f, 1.f }) {
        float x = side * 1.29f;
        g.tube(black, { x - .16f, .44f, -1.08f }, { x + .16f, .44f, -1.08f }, .44f, 20);
        g.tube(steel, { x - .17f, .44f, -1.08f }, { x + .17f, .44f, -1.08f }, .23f, 16);
        for (float z : { -1.7f, .58f })
            g.tube(grey, { x, .44f, -1.08f }, { side * .43f, 1.65f, z }, .069f);
        for (float y : { 1.43f, 3.63f }) {
            float half = y > 2 ? 6.935f : 6.67f;
            float centre = y > 2 ? -.57f : 0;
            // Change camouflage on the skin without adding internal end
            // plates at each colour boundary.
            auto section = [&](int i) {
                float span = side * half * i / 15;
                float chord = i == 15 ? 1.56f : 1.96f;
                Point a(span, y - .08f, centre - chord / 2), b(span, y - .08f, centre + chord / 2);
                Point up(0, .16f, 0);
                return std::array { a, b, b + up, a + up };
            };
            std::array<Point, 4> start = section(0);
            for (int end : { 4, 8, 12, 14, 15 }) {
                std::array<Point, 4> next = section(end);
                Colour paint = end == 4 || end == 12 ? fabric : slate;
                for (int i = 0; i < 4; ++i) {
                    int j = (i + 1) % 4;
                    g.quad(paint, start[i], start[j], next[j], next[i]);
                }
                start = next;
            }
            g.quad(slate, start[0], start[1], start[2], start[3]);
            g.tube(grey, { 0, y, centre - 1 }, { side * half, y, centre - 1 }, .084f);
        }
        for (float offset : { -.64f, .64f }) {
            for (float support : { .94f, 3.35f, 5.78f }) {
                float post = side * support;
                g.tube(grey, { post, 1.48f, offset }, { post, 3.61f, offset - .57f }, .053f);
                if (support > 1) {
                    g.tube(dark, { post - 2.4f * side, 1.48f, offset }, { post, 3.61f, offset - .57f }, .013f, 4);
                    g.tube(dark, { post, 1.48f, offset }, { post - 2.4f * side, 3.61f, offset - .57f }, .013f, 4);
                }
            }
        }
        auto roundel = [&](Point base, Point face, float scale) {
            g.disc(blue, base, face, .65f * scale, 24, { { .41f * scale, white }, { .18f * scale, signal } });
        };
        roundel({ side * .43f, 1.37f, 3.9f }, { side * .53f, 1.37f, 3.9f }, .77f);
        roundel({ side * 5.1f, 3.7f, -.55f }, { side * 5.1f, 3.75f, -.55f }, 1);
    }
    // Keep the contact patches between the deck and its raised markings.
    for (Point centre : { Point(0, .007f, .1f), Point(0, .012f, 2.3f), Point(-1.29f, .017f, -1.08f), Point(1.29f, .017f, -1.08f) }) {
        for (int i = 0; i < 24; ++i) {
            auto edge = [&](int j) {
                float a = j * glm::two_pi<float>() / 24;
                Point size = centre.x != 0 ? Point(.48f, 0, .62f) : centre.z > 1 ? Point(1.1f, 0, 5.4f)
                                                                                 : Point(6.68f, 0, 1.56f);
                return centre + size * Point(std::cos(a), 0, std::sin(a));
            };
            g.triangle(centre.x == 0 ? rgb(0x3e474b) : dark, centre, edge(i), edge(i + 1));
        }
    }
}

/// @brief Place aircraft on deck and in both hangars.
/// @details Reuses one airframe and blocks the wing, nose, fuselage and tail footprints separately.
/// @param g Mesh receiving translated aircraft.
/// @param path Walking constraints receiving solid footprints.
inline void aircraft(Geometry& g, Passage& path)
{
    Geometry airframe;
    swordfish(airframe);
    for (Point p : { Point(5, flight, 20), Point(.32f, upper, 6), Point(.32f, upper, 43), Point(.32f, upper, 78), Point(.32f, lower, -46), Point(.32f, lower, -14), Point(.32f, lower, 41) }) {
        g.append(airframe, p);
        path.block(p.y, p.x, p.z, 13.87f, 2.12f);
        path.block(p.y, p.x, p.z - .96f, 3.1f, 4.08f);
        path.block(p.y, p.x, p.z + 3, 1.38f, 6);
        path.block(p.y, p.x, p.z + 7, 4.76f, 2.18f);
    }
}
}
