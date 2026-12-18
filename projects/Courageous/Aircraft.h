#pragma once
#include <engine/Simulation.h>

namespace Courageous {
class Geometry;

constexpr glm::vec3 torpedoMount { 0, .735f, 0 }; ///< Practice store origin in aircraft metres.
constexpr float propellerRadius = 1.66f; ///< Blade tip radius in metres.
constexpr glm::vec3 propellerHub { 0, 2.05f, -2.8f }; ///< Shaft centre in aircraft metres.

/// @brief Fit the three open cockpits and their occupants.
/// @details Keep seats in the airframe when the crew are hidden below deck.
/// @param body Fixed aircraft fittings in local metres.
/// @param crew Separate assembly sharing the fuselage origin.
void cockpits(Geometry& body, Geometry& crew);

/// @brief Register the authored formation and reusable runtime parts.
/// @details Keep the original mesh key and UVs. Translate the outer panels to
/// their hinge origins only after generating the complete editor mesh.
/// @param registry Project mesh registry receiving immutable triangle lists.
void aircraft(Engine::Registry& registry);
}
