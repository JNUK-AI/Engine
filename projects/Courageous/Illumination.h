#pragma once
#include "Layout.h"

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
Engine::Interior lighting(float level, Bounds bounds, bool workshop = false);
}
