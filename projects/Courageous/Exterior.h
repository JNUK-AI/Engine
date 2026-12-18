#pragma once
#include "Portholes.h"

namespace Courageous {
/// @brief Loft the hull through transverse stations.
/// @details Joins the topsides, waterline bulges and submerged plating with openings aligned to the crew
/// spaces.
/// @param g Mesh receiving the shell.
/// @param ports Crew porthole row shared with accommodation.
void hull(Geometry& g, const Portholes& ports);

/// @brief Build the outboard fittings.
/// @details Places gun platforms, davits and boats below the flight deck edge.
/// @param g Mesh receiving the exterior details.
void fittings(Geometry& g);

/// @brief Build the forward flying-off deck.
/// @details Follows the tapered walking boundary from the hangar mouth toward the stem.
/// @param g Mesh receiving plating and fittings.
/// @param path Walking constraints for deck equipment.
void forecastle(Geometry& g, Passage& path);

/// @brief Build the island and wheelhouse.
/// @details Combines the glazed bridge, instrument fittings, mast and funnel while keeping the stair entrance
/// open.
/// @param g Mesh receiving the superstructure.
/// @param path Walking constraints for the island and bridge.
void island(Geometry& g, Passage& path);

/// @brief Construct the island door in hinge-local coordinates.
/// @details The closed leaf extends aft along positive Z and swings into the island.
/// @param g Mesh receiving the steel plate, wheel and hinges.
void islandDoor(Geometry& g);

/// @brief Surround the ship with sea and sky.
/// @details A deterministic wave grid meets the distant water below a graded horizon.
/// @param g Mesh receiving the environment.
void atlantic(Geometry& g);
}
