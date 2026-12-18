#pragma once
#include <algorithm>
#include <cmath>
#include <engine/Simulation.h>

namespace Courageous {
/// @brief Represent a position or displacement aboard ship.
/// @details Coordinates use metres with positive X to starboard, negative Z toward the bow and Y zero at
/// flight deck level.
using Point = glm::vec3;

constexpr float foot = .3048f;
constexpr float length = 786.75f * foot;
constexpr float beam = 90.5f * foot;
constexpr float flightWidth = 92 * foot;
constexpr float flightFore = -68;
constexpr float noseLength = 7.5f;
constexpr float flightAft = flightFore + 576 * foot;
constexpr float hangarHalf = 25 * foot;
constexpr float hangarFore = -66;
constexpr float hangarAft = hangarFore + 550 * foot;
constexpr float liftLength = 48 * foot;
constexpr float liftStations[] = { -18, 84.8f };
constexpr float bridge = 3.2f;
constexpr float flight = 0;
constexpr float upper = -5.18f;
constexpr float lower = -10.36f;
constexpr float mess = -13.16f;
constexpr float mainDeck = -16;
constexpr float gallery = -19;
constexpr float machineryFloor = -22.1f;
constexpr float water = -17;
constexpr float eyes = 1.65f;
constexpr float radius = .3f;
constexpr float stairHalf = 1.15f;
constexpr float run = 6;

// Keep stations in bow-to-stern order on each level so gallery runs can
// stop short of the unfolded wings of each parked aircraft.
constexpr Point aircraftPositions[] = {
    { 5, flight, 20 }, { .32f, upper, 6 }, { .32f, upper, 43 }, { .32f, upper, 78 },
    { .32f, lower, -46 }, { .32f, lower, -14 }, { .32f, lower, 41 }
};

/// @brief Connect two deck landings with a straight stair.
/// @details The aft station and common run determine the stairwell used by both mesh generation and walking.
struct Stairs {
    float x; ///< Centre X in metres.
    float aft; ///< Aft landing Z in metres.
    float aftLevel; ///< Aft elevation in metres.
    float foreLevel; ///< Forward elevation in metres.
    const char* destination; ///< Static text for the stair sign.
    const char* origin; ///< Return sign at the lower landing, empty at the bridge.
};
constexpr Stairs stairs[] = {
    { -10, 28, flight, upper, "HANGARS", "FLIGHT" },
    { -10, 18, upper, lower, "LOWER", "UPPER" },
    { -10, 8, lower, mess, "MESS", "LOWER" },
    { -10, -32, flight, upper, "HANGARS", "FLIGHT" },
    { -10, -42, upper, lower, "LOWER", "UPPER" },
    { -10, -52, lower, mess, "MESS", "LOWER" },
    { -9.7f, -12, mess, mainDeck, "MAIN", "MESS" },
    { -9.7f, -22, mainDeck, gallery, "DYNAMOS", "MAIN" },
    { -9.7f, -32, gallery, machineryFloor, "PLANT", "DYNAMOS" },
    { 8, -14, flight, bridge, "BRIDGE", "" }
};

/// @brief Bound a rectangular footprint in ship coordinates.
/// @details X increases from port to starboard and Z increases from fore to aft.
struct Bounds {
    float left; ///< Port X limit.
    float right; ///< Starboard X limit.
    float fore; ///< Forward Z limit.
    float aft; ///< Aft Z limit.

    /// @brief Test a position against the footprint.
    /// @details Edges are inclusive. Positive margins shrink the area and negative margins expand it.
    /// @param x Transverse position in metres.
    /// @param z Longitudinal position in metres.
    /// @param margin Clearance from each edge in metres.
    /// @return True if the point lies within the adjusted rectangle.
    bool contains(float x, float z, float margin) const
    {
        return x >= left + margin && x <= right - margin && z >= fore + margin && z <= aft - margin;
    }
};

// Local metres from the bounding-box centre. On the 1935 plan both lifts
// have a short narrow bow extension and a longer, wider stern extension.
constexpr Bounds liftSections[] = {
    { -2.6f, 2.6f, -liftLength / 2, -5.3f },
    { -6.7f, 6.7f, -5.3f, 3.8f },
    { -4.1f, 4.1f, 3.8f, liftLength / 2 }
};

/// @brief Locate a horizontal footprint at a deck height.
/// @details The same representation describes walkable areas and obstacles.
struct Platform {
    float level; ///< Height relative to the flight deck in metres.
    Bounds area; ///< Horizontal extent at this height.
};

/// @brief Measure the flying-off deck at a station.
/// @details The broad launch area narrows more rapidly beyond the forward mounts.
/// @param z Longitudinal coordinate in metres.
/// @return Distance in metres from centreline to the deck edge.
inline float forecastleHalf(float z)
{
    return z < -91 ? .2f + 10.f * (z + length / 2) / (length / 2 - 91) : 11.6f + .056f * (z - hangarFore);
}

// Leave room for the double bottom and the side tanks inside the turn of the bilge.
constexpr Bounds machineryArea { -11.04f, 11.04f, -44, 42 };
constexpr Bounds machineryWell { -7, 7, -26, 39 };
constexpr Platform decks[] = {
    { flight, { -flightWidth / 2, flightWidth / 2, flightFore, flightAft } },
    { upper, { -12, 12, hangarFore, hangarAft } },
    { lower, { -12, 12, hangarFore, hangarAft } },
    { mess, { -11.8f, 11.8f, -65, 78 } },
    { mainDeck, machineryArea },
    { gallery, machineryArea },
    { machineryFloor, machineryArea },
    { bridge, { 6.85f, 15, -32, -20 } },
};

/// @brief Constrain a walking camera to the ship.
/// @details The project records solid footprints alongside visible fittings as it builds the ship.
struct Passage {
    std::vector<Platform> solids; ///< Blocked footprints grouped by their deck elevation.

    /// @brief Register an obstacle on a deck.
    /// @details The collision check expands this footprint by the walker’s radius.
    /// @param level Deck elevation in metres.
    /// @param x Centre X in metres.
    /// @param z Centre Z in metres.
    /// @param width Full extent along X in metres.
    /// @param depth Full extent along Z in metres.
    void block(float level, float x, float z, float width, float depth)
    {
        solids.push_back({ level, { x - width / 2, x + width / 2, z - depth / 2, z + depth / 2 } });
    }

    /// @brief Attempt a short step with deck and stair clearance.
    /// @details Matches the current floor height before entering an incline and blocks lateral exits from
    /// stairwells. Intended for displacements up to 7 cm per tick.
    /// @param from Starting eye position in metres.
    /// @param dx Transverse displacement in metres.
    /// @param dz Longitudinal displacement in metres.
    /// @return Adjusted eye position, or the original position if blocked.
    Point tryMove(Point from, float dx, float dz) const
    {
        float x = from.x + dx, z = from.z + dz;
        float y = from.y - eyes;
        constexpr float step = .09f;
        for (Stairs stair : stairs) {
            float across = std::abs(x - stair.x);
            float along = stair.aft - z;
            if (across > stairHalf + radius || along < 0 || along > run)
                continue;
            if (y < std::min(stair.foreLevel, stair.aftLevel) - step || y > std::max(stair.foreLevel, stair.aftLevel) + step)
                continue;
            float level = std::lerp(stair.aftLevel, stair.foreLevel, along / run);
            if (across > stairHalf - radius || std::abs(y - level) > step)
                return from;
            return { x, level + eyes, z };
        }
        for (Platform deck : decks) {
            if (std::abs(y - deck.level) > step)
                continue;
            bool inside = deck.area.contains(x, z, radius);
            if (deck.level == flight && z < flightFore + radius) {
                float across = x / (flightWidth / 2 - radius);
                float along = std::min(0.f, z - flightFore) / (noseLength - radius);
                inside = across * across + along * along <= 1;
            }
            if (deck.level == upper && z < hangarFore + radius)
                inside = z >= -length / 2 + radius && std::abs(x) < forecastleHalf(z) - radius;
            if (deck.level == bridge && z > -20 - radius)
                inside = std::abs(x - 8) <= stairHalf - radius && z <= -20;
            if (!inside)
                return from;
            for (const Platform& obstacle : solids) {
                if (obstacle.level == deck.level && obstacle.area.contains(x, z, -radius))
                    return from;
            }
            return { x, deck.level + eyes, z };
        }
        return from;
    }

    /// @brief Apply a fixed tick of first-person movement.
    /// @details Limits pitch to 85 degrees either side of level and resolves axes separately to slide along
    /// bulkheads.
    /// @param entity Runtime camera whose pose is updated.
    /// @param parameters Unused settings required by the behaviour interface.
    /// @param tick Movement, look and speed inputs for this update.
    void operator()(Engine::Entity& entity, [[maybe_unused]] const Engine::Parameters& parameters, const Engine::Step& tick) const
    {
        Engine::Transform& pose = entity.transform;
        pose.rotation.x = std::clamp(pose.rotation.x + tick.controls.look.y, -85.f, 85.f);
        pose.rotation.y = std::remainder(pose.rotation.y - tick.controls.look.x, 360.f);
        float yaw = glm::radians(pose.rotation.y);
        float stride = float(tick.seconds) * (tick.controls.fast ? 4.f : 1.5f);
        float dx = stride * (tick.input.x * std::cos(yaw) + tick.input.z * std::sin(yaw));
        float dz = stride * (tick.input.z * std::cos(yaw) - tick.input.x * std::sin(yaw));
        // Resolve axes independently so the walker slides along bulkheads.
        pose.position = tryMove(tryMove(pose.position, dx, 0), 0, dz);
    }
};
}
