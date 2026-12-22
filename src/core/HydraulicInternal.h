#pragma once
#include <orion/Hydraulics.h>

namespace Orion {
/// @brief Obtain the active rating under the hydraulic dispatcher rules.
/// @details Uses the same valve, pump, power and integer quantisation rules as dispatch.
/// @param pipe Validated supply pipe.
/// @param commands Current signals.
/// @return Available microlitres per tick.
Microlitres activePipeRating(const PipeProfile& pipe, const HydraulicCommands& commands);

/// @brief Test conversion availability.
/// @details Includes the external power signal and positive rate.
/// @param stage Validated conversion.
/// @param commands Current signals.
/// @return Whether directed passage is available.
bool activeStage(const TreatmentStage& stage, const HydraulicCommands& commands);
}
