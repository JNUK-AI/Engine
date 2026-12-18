#pragma once
#include "Geometry.h"

namespace Courageous {
/// @brief Fit the boiler rooms, engines and forward auxiliary spaces.
/// @details Keep the forward port stair route free on all three levels. Group
/// six uptake branches over the four boiler banks and carry them to the crew deck.
/// @param g Registered machinery mesh under construction.
/// @param path Shared ship walking constraints.
void machinery(Geometry& g, Passage& path);
}
