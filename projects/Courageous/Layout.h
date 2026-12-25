#pragma once
#include <orion/Character.h>
#include <orion/Navigation.h>
#include <vector>

namespace Courageous {
/// @brief Choose the initial arrangement at process startup.
/// @details The original walkthrough retains both open ends. The three
/// hangar studies start below decks and close the gallery deadlights.
enum class Arrangement { Original, Closed, Bow, Lifts };

/// @brief Resolve the common geometry, lighting and walking configuration.
/// @details Read once so the immutable material library and collision data agree.
/// @return Original walkthrough for an absent or unfamiliar option.
Arrangement arrangement();

/// @brief Represent a position or displacement aboard ship.
/// @details Coordinates use metres with positive X to starboard, negative Z toward the bow and Y zero at
/// flight deck level.
using Point = glm::vec3;

constexpr float foot           = .3048f;
constexpr float length         = 786.75f * foot;
constexpr float beam           = 90.5f * foot;
constexpr float flightWidth    = 92 * foot;
constexpr float flightFore     = -68;
constexpr float noseLength     = 7.5f;
constexpr float flightAft      = flightFore + 576 * foot;
constexpr float hangarHalf     = 25 * foot;
constexpr float hangarFore     = -66;
constexpr float hangarAft      = hangarFore + 550 * foot;
constexpr float liftLength     = 48 * foot;
constexpr float liftStations[] = { -18, 84.8f };
constexpr float bridge         = 3.2f;
constexpr float flight         = 0;
constexpr float upper          = -5.18f;
constexpr float lower          = -10.36f;
constexpr float mess           = -13.16f;
constexpr float mainDeck       = -16;
constexpr float gallery        = -19;
constexpr float machineryFloor = -22.1f;
constexpr float water          = -17;
constexpr float seaTile        = 256; ///< Width and length of the repeating swell field in metres.
constexpr float eyes           = 1.65f;
constexpr float radius         = .3f;
constexpr Orion::WalkerShape walkerShape { eyes, radius, .09f, 2.35f };
constexpr float handrailRadius = .037f;
constexpr float stairHalf      = 1.15f;
constexpr float run            = 6;

constexpr float wingRoot       = 1.08f;
constexpr float hingeZ         = .62f;
constexpr Point hinges[]       = { { -wingRoot, 0, hingeZ }, { wingRoot, 0, hingeZ } };
constexpr float hangarStands[] = { -38, 68.25f };

// Keep stations in bow-to-stern order on each level so gallery runs can
// stop short of the unfolded wings of each parked aircraft.
constexpr Point aircraftPositions[] = { { 5, flight, 20 }, { 0, upper, 6 }, { 0, upper, 43 }, { 0, upper, 56.5f },
    { 0, lower, -54 }, { 0, lower, 24 }, { 0, lower, 41 } };

/// @brief Connect two deck landings with a straight stair.
/// @details The aft station and common run determine the stairwell used by both mesh generation and walking.
struct Stairs {
    Orion::StairFlight route; ///< Shared incline for treads and walking.
    const char* destination; ///< Static text for the stair sign.
    const char* origin; ///< Return sign at the lower landing, empty at the bridge.
};

/// @brief Landing elevations for a companionway.
/// @details Both levels use ship coordinates in metres.
struct LandingLevels {
    float aft; ///< Aft landing height.
    float fore; ///< Forward landing height.
};
/// @brief Static companionway signs.
/// @details Both strings must outlive the stair flight.
struct StairSigns {
    const char* name; ///< Destination.
    const char* back; ///< Return.
};
/// @brief Lay out a companionway toward the bow.
/// @details The ship uses a common horizontal run.
/// @param x Centre X in metres.
/// @param aft Aft landing Z in metres.
/// @param levels Elevations of the two landings.
/// @param signs Destination and return labels.
/// @param halfWidth Centreline to rail in metres.
/// @return Signed stair flight with both landing labels.
constexpr Stairs companionway(float x, float aft, LandingLevels levels, StairSigns signs, float halfWidth = stairHalf)
{
    Orion::StairFlight route { { x, levels.aft, aft }, { x, levels.fore, aft - run }, halfWidth };
    if ((orion::exactEqual(levels.aft, flight)) || (orion::exactEqual(levels.fore, flight)))
        route.railRadius = handrailRadius;
    return { route, signs.name, signs.back };
}

// Fit between the island wall above and the upper gallery frames below.
constexpr Stairs islandStair = companionway(10.85f, -7, { flight, upper }, { "HANGARS", "FLIGHT" }, .75f);
constexpr Stairs bridgeStair = companionway(12.5f, -16, { flight, bridge }, { "BRIDGE", "" }, .75f);
constexpr Stairs stairs[]    = { islandStair, companionway(-10, 18, { upper, lower }, { "LOWER", "UPPER" }),
    companionway(-10, 8, { lower, mess }, { "MESS", "LOWER" }),
    companionway(-10, -42, { upper, lower }, { "LOWER", "UPPER" }),
    companionway(-10, -52, { lower, mess }, { "MESS", "LOWER" }),
    companionway(-9.7f, -12, { mess, mainDeck }, { "MAIN", "MESS" }),
    companionway(-9.7f, -22, { mainDeck, gallery }, { "DYNAMOS", "MAIN" }),
    companionway(-9.7f, -32, { gallery, machineryFloor }, { "PLANT", "DYNAMOS" }), bridgeStair };

/// @brief Describe ship rectangles using Orion footprints.
/// @details Minimum Z faces forward and maximum Z faces aft.
using Bounds = Orion::Footprint;
using Orion::Platform;

// Local metres from the bounding-box centre. On the 1935 plan both lifts
// have a short narrow bow extension and a longer, wider stern extension.
constexpr Bounds liftSections[]
    = { { -2.6f, 2.6f, -liftLength / 2, -5.3f }, { -6.7f, 6.7f, -5.3f, 3.8f }, { -4.1f, 4.1f, 3.8f, liftLength / 2 } };

constexpr float doorStation = hangarFore + .24f;

constexpr Orion::SlidingDoor bowDoor { { 0, upper, doorStation }, 4, 3.96f, .12f, 12 };
// Both strokes share the flush upper sill. Only the lower deck has fixed markings.
constexpr Orion::Lift aircraftLifts[] = { { { 0, flight, liftStations[0] }, upper, liftSections },
    { { 0, flight, liftStations[1] }, upper, liftSections } };

constexpr Orion::Lift lowerLifts[] = { { { 0, upper, liftStations[0] }, lower, liftSections, .024f },
    { { 0, upper, liftStations[1] }, lower, liftSections, .024f } };

/// @brief Measure the flying-off deck at a station.
/// @details The broad launch area narrows more rapidly beyond the forward mounts.
/// @param z Longitudinal coordinate in metres.
/// @return Distance in metres from centreline to the deck edge.
float forecastleHalf(float z);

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
    { bridge, { 9.5f, 14.5f, -31, bridgeStair.route.end.z } },
};

/// @brief Locate both lower panels in the ship's walking frame.
/// @details Both panels rotate by the same angle in opposite directions.
struct WingPair {
    Point origin; ///< Aircraft position in ship metres.
    float degrees; ///< Fold angle from spread to 90 degrees aft.

    /// @brief Test the sailor against the current lower wing outline.
    /// @details Mirror to starboard and undo the panel rotation before testing the walker disc.
    /// @param eye Walker eye position in ship metres.
    /// @return Whether the sailor touches either panel on this deck.
    bool blocks(Point eye) const;
};

constexpr float entranceZ = -25;
constexpr float leafWidth = 1.3f;

constexpr int liftTicks           = 300; ///< Five seconds between adjacent decks.
constexpr Orion::Lift routes[][2] = { { aircraftLifts[0], lowerLifts[0] }, { aircraftLifts[1], lowerLifts[1] } };

/// @brief Constrain a walking camera to the ship.
/// @details The project records solid footprints alongside visible fittings as it builds the ship.
struct Passage : Orion::CollisionMap {
    Orion::LiftRoute hoists[2] { { routes[0], liftTicks, size_t(arrangement() == Arrangement::Lifts) },
        { routes[1], liftTicks,
            size_t(arrangement() == Arrangement::Lifts) } }; ///< Forward and aft platforms and their current travel.
    Orion::HingedDoor door { { }, { leafWidth, .15f, 0, 90 }, 2.7f, 3.f, 40 }; ///< Island entrance.
    bool entranceActive = false; ///< True while the authored door is visible.
    std::vector<WingPair> wings; ///< Current aircraft poses shared by walking and camera probes.

    /// @brief Attempt a short step with deck and stair clearance.
    /// @details Matches the current floor height before entering an incline and blocks lateral exits from
    /// stairwells. Intended for displacements up to 7 cm per tick.
    /// @param from Starting eye position in metres.
    /// @param dx Transverse displacement in metres.
    /// @param dz Longitudinal displacement in metres.
    /// @return Adjusted eye position, or the original position if blocked.
    /// @param openings Current door and lift travel fractions.
    Point tryMove(Point from, float dx, float dz, Point openings) const;

    /// @brief Apply a fixed tick of first-person movement.
    /// @details Limits pitch to 85 degrees either side of level and resolves axes separately to slide along
    /// bulkheads.
    /// @param entity Runtime camera whose pose is updated.
    /// @param parameters Unused settings required by the behaviour interface.
    /// @param tick Movement, look and speed inputs for this update.
    void operator()(
        Orion::Entity& entity, [[maybe_unused]] const Orion::Parameters& parameters, const Orion::Step& tick) const;

private:
    /// @brief Obstructed.
    /// @details Check moving doors and hoists before resolving deck support.
    /// @param from Input from.
    /// @param proposed Input proposed.
    /// @param openings Input openings.
    /// @return Whether the proposed move is blocked.
    bool obstructed(const Point& from, const Point& proposed, const Point& openings) const;

    /// @brief Lower lift height.
    /// @details Use the lowered platform height for the shaft footprint.
    /// @param deck Input deck.
    /// @param x Horizontal coordinate.
    /// @param z Longitudinal coordinate.
    /// @param proposed Input proposed.
    /// @return Supported eye position in metres.
    Point lowerLiftHeight(const Platform& deck, float x, float z, const Point& proposed) const;
};
}
