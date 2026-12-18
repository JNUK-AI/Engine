#pragma once
#include <algorithm>
#include <cmath>
#include <engine/Simulation.h>

namespace Courageous {
using Point = glm::vec3;

// Ship coordinates in metres. Starboard is +X, the bow is -Z and the flight deck is Y=0.
constexpr float foot = .3048f;
constexpr float length = 786.75f * foot;
constexpr float beam = 90.5f * foot;
constexpr float flightWidth = 92 * foot;
constexpr float flightFore = -68;
constexpr float flightAft = flightFore + 576 * foot;
constexpr float hangarHalf = 25 * foot;
constexpr float hangarFore = -66;
constexpr float hangarAft = hangarFore + 550 * foot;
constexpr float liftWidth = 46 * foot;
constexpr float liftLength = 48 * foot;
constexpr float liftStations[] = { -26, 68 };
constexpr float bridge = 3.2f;
constexpr float flight = 0;
constexpr float upper = -5.18f;
constexpr float lower = -10.36f;
constexpr float mess = -13.16f;
constexpr float water = -17;
constexpr float eyes = 1.65f;
constexpr float radius = .3f;
constexpr float stairHalf = 1.15f;
constexpr float run = 6;

struct Stairs {
    float x, aft, aftLevel, foreLevel;
    const char* destination;
};
constexpr Stairs stairs[] = {
    { -10, 28, flight, upper, "HANGARS" },
    { -10, 18, upper, lower, "LOWER" },
    { -10, 8, lower, mess, "MESS" },
    { -10, -32, flight, upper, "HANGARS" },
    { -10, -42, upper, lower, "LOWER" },
    { -10, -52, lower, mess, "MESS" },
    { 8, -14, flight, bridge, "BRIDGE" }
};

struct Bounds {
    float left, right, fore, aft;
    bool contains(float x, float z, float margin) const
    {
        return x >= left + margin && x <= right - margin && z >= fore + margin && z <= aft - margin;
    }
};

struct Platform {
    float level;
    Bounds area;
};

// The former flying-off deck narrows from the hangar mouth towards the stem.
inline float forecastleHalf(float z)
{
    return 11.6f + .135f * (z - hangarFore);
}

constexpr Platform decks[] = {
    { flight, { -flightWidth / 2, flightWidth / 2, flightFore, flightAft } },
    { upper, { -12, 12, hangarFore, hangarAft } },
    { lower, { -12, 12, hangarFore, hangarAft } },
    { mess, { -11.8f, 11.8f, -65, 78 } },
    { bridge, { 6.85f, 15, -32, -20 } },
};

// The ship is static. Add solid footprints alongside their visible fittings at build time.
struct Passage {
    std::vector<Platform> solids;
    void block(float level, float x, float z, float width, float depth)
    {
        solids.push_back({ level, { x - width / 2, x + width / 2, z - depth / 2, z + depth / 2 } });
    }

    // At most 7 cm per tick. Match a landing to the current height before accepting
    // an incline. Each well has one entrance at each end and no lateral exits.
    Point tryMove(Point from, float dx, float dz) const
    {
        float x = from.x + dx, z = from.z + dz;
        float y = from.y - eyes;
        constexpr float step = .09f;
        for (auto stair : stairs) {
            float across = std::abs(x - stair.x);
            float along = stair.aft - z;
            if (across > stairHalf + radius || along < 0 || along > run)
                continue;
            if (y < std::min(stair.foreLevel, stair.aftLevel) - step || y > std::max(stair.foreLevel, stair.aftLevel) + step)
                continue;
            auto level = std::lerp(stair.aftLevel, stair.foreLevel, along / run);
            if (across > stairHalf - radius || std::abs(y - level) > step)
                return from;
            return { x, level + eyes, z };
        }
        for (auto deck : decks) {
            if (std::abs(y - deck.level) > step)
                continue;
            bool inside = deck.area.contains(x, z, radius);
            if (deck.level == upper && z < hangarFore + radius)
                inside = z >= -110 + radius && std::abs(x) < forecastleHalf(z) - radius;
            if (deck.level == bridge && z > -20 - radius)
                inside = std::abs(x - 8) <= stairHalf - radius && z <= -20;
            if (!inside)
                return from;
            for (auto& obstacle : solids) {
                if (obstacle.level == deck.level && obstacle.area.contains(x, z, -radius))
                    return from;
            }
            return { x, deck.level + eyes, z };
        }
        return from;
    }

    void operator()(Engine::Entity& entity, const Engine::Parameters&, const Engine::Step& tick) const
    {
        auto& pose = entity.transform;
        pose.rotation.x = std::clamp(pose.rotation.x + tick.controls.look.y, -85.f, 85.f);
        pose.rotation.y = std::remainder(pose.rotation.y - tick.controls.look.x, 360.f);
        auto yaw = glm::radians(pose.rotation.y);
        auto stride = float(tick.seconds) * (tick.controls.fast ? 4.f : 1.5f);
        float dx = stride * (tick.input.x * std::cos(yaw) + tick.input.z * std::sin(yaw));
        float dz = stride * (tick.input.z * std::cos(yaw) - tick.input.x * std::sin(yaw));
        // Resolve axes independently so the walker slides along bulkheads.
        pose.position = tryMove(tryMove(pose.position, dx, 0), 0, dz);
    }
};
}
