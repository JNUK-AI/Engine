#pragma once
#include "Geometry.h"

namespace Courageous {
/// @brief Hear the running turbines from aboard the carrier.
/// @details Share a seamless recording and adjust the mix for depth and range.
/// @param eye Walker eye position in machinery-local metres.
/// @return Loop and playback settings for the machinery entity.
Engine::AmbientLayer engineSound(Point eye);

/// @brief Fit the boiler rooms, engines and forward auxiliary spaces.
/// @details Keep the forward port stair route free on all three levels. Group
/// six uptake branches over the four boiler banks and carry them to the crew deck.
/// @param g Registered machinery mesh under construction.
/// @param path Shared ship walking constraints.
void machinery(Geometry& g, Passage& path);
}
