#pragma once
#include <orion/Generation.h>

namespace Orion {
/// @brief Resolve observations, validate ancestry and build the canonical graph.
/// @details Throws invalid_argument on invalid evidence or graph input.
/// @param plan Unpublished candidate.
/// @param policy Independent expected context.
/// @return New run ready for encoding.
GenerationRun prepareGeneration(GenerationPlan plan, const GenerationPolicy& policy);
}
