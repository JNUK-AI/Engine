#pragma once
#include "Portholes.h"

namespace Courageous {
/// @brief Lay deck plating around open wells.
/// @details Splits boards around stair and lift cutouts and emits side faces only on exposed edges.
/// @param g Mesh receiving the plating.
/// @param colour Base paint for the boards.
/// @param level Top surface elevation in metres.
/// @param area Deck footprint in ship coordinates.
void plating(Geometry& g, Colour colour, float level, Bounds area);

/// @brief Build companionways between decks.
/// @details Uses the walking layout for landings and aligns treads, rails and destination signs with each
/// route.
/// @param g Mesh receiving all stair assemblies.
/// @param path Walking map receiving the flight deck rails and landing walls.
void companionways(Geometry& g, Passage& path);

/// @brief Build the flight deck and landing markings.
/// @details Leaves the lift wells open for separately registered platforms and braces the overhang.
/// @param g Mesh receiving the flight deck.
/// @param path Walking map receiving the arrestor housings.
void landingArea(Geometry& g, Passage& path);

/// @brief Build a lift platform at the local origin.
/// @details The project positions instances of this mesh at the lift stations.
/// @param g Mesh receiving the platform and raised markings.
void lift(Geometry& g);

/// @brief Rectangular bulkhead placement and dimensions.
/// @details The horizontal centre and lower elevation are measured in ship metres.
struct WallSection {
    float y; ///< Deck elevation in metres.
    float x; ///< Centre X in metres.
    float z; ///< Centre Z in metres.
    float width; ///< Full transverse span in metres.
    float depth; ///< Full longitudinal span in metres.
    float height; ///< Wall height above deck in metres.
};
/// @brief Build a painted bulkhead and its collision footprint.
/// @details Adjacent paint bands share boundaries. Optional openings pierce both skins while the wall still
/// blocks walking.
/// @param g Mesh receiving the wall.
/// @param path Walking constraints for this deck.
/// @param wall Wall placement and size.
/// @param ports Optional row of openings borrowed during construction.
void bulkhead(Geometry& g, Passage& path, WallSection wall, const Portholes* ports = nullptr);

/// @brief Check clearance beneath a stairwell.
/// @details Allows extra longitudinal clearance near the landings when placing fittings.
/// @param x Transverse coordinate in metres.
/// @param z Longitudinal coordinate in metres.
/// @param level Elevation of the candidate deck in metres.
/// @return True if the location is under a stair opening on this level.
bool belowOpening(float x, float z, float level);

constexpr float uptakeStations[] = { -24, -20, -16, -12, -6, 6 };

/// @brief Fit out a hangar and its side galleries.
/// @details Builds walls and fittings against the shared stair layout and records obstructions as it goes.
/// @param g Mesh receiving the interior.
/// @param path Walking constraints for solid fittings.
/// @param level Upper or lower hangar elevation in metres.
void hangar(Geometry& g, Passage& path, float level);

/// @brief Build the mess and berth spaces.
/// @details Coordinates exterior openings with the crew passage and records the footprints of walls and
/// furniture.
/// @param g Mesh receiving accommodation fittings.
/// @param path Walking constraints for the mess deck.
/// @param ports Porthole layout shared with the hull.
void accommodation(Geometry& g, Passage& path, const Portholes& ports);
}
