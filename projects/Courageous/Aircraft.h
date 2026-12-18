#pragma once
#include <engine/Simulation.h>

namespace Courageous {
/// @brief Register the authored formation and reusable runtime parts.
/// @details Keep the original mesh key and UVs. Translate the outer panels to
/// their hinge origins only after generating the complete editor mesh.
/// @param registry Project mesh registry receiving four immutable triangle lists.
void aircraft(Engine::Registry& registry);
}
