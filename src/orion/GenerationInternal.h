#pragma once
#include <orion/Generation.h>

namespace orion {
/// @brief Resolve observations, validate ancestry and build the canonical graph.
/// @details Throws invalid_argument on invalid evidence or graph input.
/// @param plan Unpublished candidate.
/// @param policy Independent expected context.
/// @param bindings Optional assembly identities after bounded collision resolution.
/// @return New run ready for encoding.
GenerationRun prepareGeneration(
    GenerationPlan plan, const GenerationPolicy& policy, const std::map<std::string, Id>& bindings = { });

/// @brief Encode validated generation evidence.
/// @details Assembly identities are recorded separately in the enclosing candidate.
/// @param run Unpublished run receiving canonical bytes and digest.
void encodeGeneration(GenerationRun& run);
}
