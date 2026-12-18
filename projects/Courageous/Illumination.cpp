#include "Illumination.h"
#include <algorithm>
#include <cmath>
#include <engine/Materials.h>

namespace Courageous {
Engine::Interior lighting(float level, Bounds bounds, bool workshop)
{
    constexpr int n = 256;
    constexpr float height = 4.88f;
    Engine::Interior room;
    room.low = { bounds.left, level - .002f, bounds.minZ };
    room.high = { bounds.right, level + height + .002f, bounds.maxZ };
    room.resolution = n;
    // Keep the ventilated upper hangar clear across the lift-to-aircraft sightline.
    room.extinction = level == upper && !workshop ? .0015f : .007f;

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
            // The overhanging flight deck shades the flying-off deck seen through
            // the bow doors. Its reflection and diffuse spill share that exposure.
            gain.x = .12f / (1 + distance * distance * .12f + x * x * .045f);
            if (face == 4 && distance < .01f && std::abs(x) < 4 && y < 4)
                gain.x = .26f;
            for (int index = 0; index < 2; ++index) {
                float along = z - liftStations[index];
                float edge = std::max(0.f, std::abs(along) - 4);
                // This is diffuse skylight. Direct sunlight is shadowed and
                // blended separately as geometry crosses the open shaft.
                gain[index + 1] = .36f / (1 + .24f * edge * edge + .04f * x * x);
                if (face == 3 && aircraftLifts[index].contains({ x, 0, z }))
                    gain[index + 1] = .85f;
            }
            return gain;
        }
        // The wide stern admits more skylight than the bow doors, but the
        // overhang still shades the floor. Include room for the baked bounce.
        constexpr float aperture = 7.f;
        if (open && !workshop && face == 5 && distance < .01f && std::abs(x) < aperture && y < 4)
            return daylight * .36f;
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
        float sky = !open || workshop ? 0.f : .18f / (1 + distance * distance * .12f + x * x * .045f);
        return tungsten * pool + daylight * sky;
    };
    Engine::LightBake bake { bounds, height, n, Point(.81f, .78f, .72f), Point(.035f), 3 };
    room.faces = bake.bake(direct);
    if (bow && !workshop) {
        transfer = true;
        bake.walls = Point(.77f);
        room.daylight = bake.bake(direct);
        // Use the same XZ texel centres as the +Y lightmap. Reach full interior
        // shading four metres below the opening, clear of the bottom landing.
        room.ceilingBlend.resize(n * n);
        for (int j = 0; j < n; ++j) {
            float z = std::lerp(bounds.minZ, bounds.maxZ, (j + .5f) / n);
            for (int i = 0; i < n; ++i) {
                float x = std::lerp(bounds.left, bounds.right, (i + .5f) / n);
                for (const Engine::Lift& lift : aircraftLifts)
                    if (lift.contains({ x, 0, z }))
                        room.ceilingBlend[j * n + i] = 4 / height;
            }
        }
    }
    return room;
}
}
