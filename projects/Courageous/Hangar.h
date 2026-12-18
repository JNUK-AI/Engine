#pragma once
#include "Geometry.h"

namespace Courageous {
/// @brief Suspend a flared enamel reflector between transverse webs.
/// @details The incandescent diffuser sits below the shade lip.
/// @param g Destination gallery mesh.
/// @param p Centre of the bulb in metres.
void pendant(Geometry& g, Point p);

/// @brief Mount a guarded lamp and local services by a watertight opening.
/// @details Fit a coaming, dogs, pressure dial, handwheel and flared speaking tube out of the walking lane.
/// @param g Destination gallery mesh.
/// @param level Floor elevation in metres.
/// @param side Sign of the transverse wall position.
/// @param door Longitudinal centre of the opening in metres.
void services(Geometry& g, float level, float side, float door);

/// @brief Mark aircraft stands and drainage points.
/// @details The irregular films lie just above the tread. A dark socket and flush crossbar represent each padeye.
/// @param g Destination gallery mesh.
/// @param level Floor elevation in metres.
void stands(Geometry& g, float level);

/// @brief Equip a gallery maintenance station.
/// @details Keep the through route clear beside the lathe, trolley and chain block.
/// @param g Destination gallery mesh.
/// @param path Walking obstacles for floor equipment.
/// @param level Deck elevation in metres.
/// @param z Lathe station in metres.
void workshop(Geometry& g, Passage& path, float level, float z);
}
