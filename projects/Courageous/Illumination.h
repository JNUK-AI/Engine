#pragma once
#include "Layout.h"
#include <array>

namespace Courageous {
/// @brief Bake the light arriving on the six faces of a hangar or workshop.
/// @details Approximate each station as four infinitely long diffuse strips. The
/// crossed-string form factors conserve energy between adjacent and opposite walls.
/// Three exchanges transport lamp and aperture illumination into the overhead and
/// under aircraft. Small fittings are left to the renderer's contact shadows.
/// @param level Deck elevation in metres.
/// @param bounds Floor rectangle, split at the stowed curtain.
/// @param workshop Use the single gallery lamp row and omit end portals.
/// @return Linear HDR box lightmaps in ship coordinates.
inline Engine::Interior lighting(float level, Bounds bounds, bool workshop = false)
{
    constexpr int n = 256;
    constexpr float height = 4.88f;
    Engine::Interior room;
    room.low = { bounds.left, level - .002f, bounds.fore };
    room.high = { bounds.right, level + height + .002f, bounds.aft };
    room.resolution = n;
    // Keep the ventilated upper hangar clear across the lift-to-aircraft sightline.
    room.extinction = level == upper && !workshop ? .0015f : .007f;

    float width = bounds.right - bounds.left;
    float diagonal = std::hypot(width, height);
    float oppositeWall = (diagonal - width) / height, oppositeDeck = (diagonal - height) / width;
    constexpr Point tungsten(1, .61f, .32f), daylight(.73f, .87f, 1);
    bool bow = level == upper;
    bool open = !bow && arrangement() == Arrangement::Original;
    // Linearity lets us solve for all three independent sky sources in one
    // extra pass, storing one scalar per source instead of three RGB cubes.
    bool transfer = false;
    auto direct = [&](float x, float y, float z, int face) {
        float distance = bow ? z - hangarFore : hangarAft - z;
        if (transfer) {
            Point gain(0);
            gain.x = 3.8f / (1 + distance * distance * .12f + x * x * .045f);
            if (face == 4 && distance < .01f && std::abs(x) < 4 && y < 4)
                gain.x = 8;
            for (int index = 0; index < 2; ++index) {
                float along = z - liftStations[index];
                float edge = std::max(0.f, std::abs(along) - 4);
                // This is diffuse skylight. Direct sunlight is shadowed and
                // blended separately as geometry crosses the open shaft.
                gain[index + 1] = .36f / (1 + .24f * edge * edge + .04f * x * x);
                for (Bounds section : liftSections)
                    if (face == 3 && section.contains(x, along, 0))
                        gain[index + 1] = .85f;
            }
            return gain;
        }
        float aperture = 7.f;
        if (open && !workshop && face == (bow ? 4 : 5) && distance < .01f && std::abs(x) < aperture && y < 4)
            return daylight * 8.f;
        float dz = std::remainder(z - (workshop ? 1 : 3), 4.f);
        float dx = std::abs(x) - (workshop ? 10.f : 3.45f);
        float dy = 4.4f - y;
        float square = dx * dx + dz * dz + dy * dy;
        float pool = (workshop ? 1.8f : 3.8f) / (1.8f + square);
        if (face == 3)
            pool *= .035f;
        if (face == 3)
            pool += .7f * std::exp(-5.f * (dx * dx + dz * dz));
        if (face < 2)
            pool += .16f / (.66f + dz * dz + (y - 2.2f) * (y - 2.2f));
        // Aircraft move in Play. Only live shadows should follow their footprints.
        float sky = !open || workshop ? 0.f : 3.8f / (1 + distance * distance * .12f + x * x * .045f);
        return tungsten * pool + daylight * sky;
    };
    auto bake = [&](std::vector<Point>& output) {
        output.reserve(6 * n * n);
        std::array<std::array<Point, 4>, n> bounced { };
        for (int j = 0; j < n; ++j) {
            float z = std::lerp(bounds.fore, bounds.aft, (j + .5f) / n);
            std::array<Point, 4> energy { };
            for (int k = 0; k < 8; ++k) {
                float f = (k + .5f) / 8;
                float x = std::lerp(bounds.left, bounds.right, f);
                energy[0] += direct(bounds.left, height * f, z, 0) / 8.f;
                energy[1] += direct(bounds.right, height * f, z, 1) / 8.f;
                energy[2] += direct(x, 0, z, 2) / 8.f;
                energy[3] += direct(x, height, z, 3) / 8.f;
            }
            for (int pass = 0; pass < 3; ++pass) {
                for (int i = 0; i < 4; ++i)
                    energy[i] *= i == 2 ? Point(.035f) : transfer ? Point(.77f)
                                                                  : Point(.81f, .78f, .72f);
                std::array<Point, 4> next;
                for (int i = 0; i < 4; ++i) {
                    float parallel = i < 2 ? oppositeWall : oppositeDeck;
                    next[i] = parallel * energy[i ^ 1] + .5f * (1 - parallel) * (energy[i ^ 2] + energy[i ^ 3]);
                    bounced[j][i] += next[i];
                }
                energy = next;
            }
        }
        for (int face = 0; face < 6; ++face) {
            for (int j = 0; j < n; ++j) {
                for (int i = 0; i < n; ++i) {
                    float u = (i + .5f) / n, v = (j + .5f) / n;
                    float x = std::lerp(bounds.left, bounds.right, face < 2 ? float(face) : u);
                    float y = height * (face == 2 ? 0.f : face == 3 ? 1.f
                                                                    : v);
                    int station = face < 2 ? i : face < 4 ? j
                        : face == 4                       ? 0
                                                          : n - 1;
                    float z = std::lerp(bounds.fore, bounds.aft, face >= 4 ? float(face - 4) : (station + .5f) / n);
                    output.push_back(direct(x, y, z, face) + bounced[station][face < 4 ? face : 0]);
                }
            }
        }
    };
    bake(room.faces);
    if (bow && !workshop) {
        transfer = true;
        bake(room.daylight);
        // Use the same XZ texel centres as the +Y lightmap. Reach full interior
        // shading four metres below the opening, clear of the bottom landing.
        room.ceilingBlend.resize(n * n);
        for (int j = 0; j < n; ++j) {
            float z = std::lerp(bounds.fore, bounds.aft, (j + .5f) / n);
            for (int i = 0; i < n; ++i) {
                float x = std::lerp(bounds.left, bounds.right, (i + .5f) / n);
                for (float station : liftStations)
                    if (inWell(x, z - station, 0))
                        room.ceilingBlend[j * n + i] = 4 / height;
            }
        }
    }
    return room;
}
}
