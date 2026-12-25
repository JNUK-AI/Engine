#pragma once
#include <orion/Hydraulics.h>

namespace orion {
/// @brief Validate a node head curve.
/// @details Rejects non-finite heads, non-positive areas and invalid ranges.
/// @param node Utility node owning the curve.
/// @param profile Head profile to validate.
void validateHead(const UtilityNode& node, const HeadProfile& profile);

/// @brief Convert a flow rate in litres per second to integer microlitres per tick.
/// @details Checks finiteness, sign and integer range before rounding.
/// @param rate Flow rate in litres per second.
/// @return Volume per simulation tick in microlitres.
Microlitres stepVolume(double rate);

/// @brief Validate a valve opening factor.
/// @details Accepts only finite values inside the closed unit interval.
/// @param opening Requested opening fraction.
void validateOpening(double opening);

/// @brief Check whether an optional power signal is active.
/// @details An absent signal means always powered.
/// @param signal Optional power device identifier.
/// @param commands Current dispatch commands.
/// @return Whether power is supplied.
bool supplied(std::optional<Id> signal, const HydraulicCommands& commands);

/// @brief Advance rising-main hysteresis state from current wet-well stock.
/// @details Updates pump running state according to stop and start thresholds.
/// @param lift Rising main state to update.
/// @param stock Current wet-well stock in microlitres.
void updateLift(RisingMain& lift, Microlitres stock);

/// @brief Validate a rising-main definition against its endpoints and pipe.
/// @details Enforces finite thresholds, non-negative gain and orientation.
/// @param network Validated utility topology.
/// @param link Link carrying the rising main.
/// @param pipe Pipe profile owning the rising main.
void validateLift(const UtilityNetwork& network, const UtilityLink& link, const PipeProfile& pipe);

/// @brief Determine the active blocking condition for one pipe profile.
/// @details Checks failure, closure, enable state, power and opening in order.
/// @param pipe Pipe profile to inspect.
/// @param commands Current dispatch commands.
/// @return Blocking reason or UtilityBlock::None.
UtilityBlock pipeBlock(const PipeProfile& pipe, const HydraulicCommands& commands);

/// @brief Compute signed gravity or pumped flow rate across a pipe.
/// @details Applies head difference, resistance, direction and optional pump gain.
/// @param pipe Pipe profile.
/// @param reversible Whether reverse flow is allowed.
/// @param from Upstream head in metres.
/// @param to Downstream head in metres.
/// @param rise Static elevation rise in metres.
/// @return Signed flow rate in litres per second.
double flowRate(const PipeProfile& pipe, bool reversible, double from, double to, double rise);

/// @brief Evaluate piezometric head for a node stock volume.
/// @details Linearly maps stock above invert using the profile area.
/// @param profile Validated head profile.
/// @param stock Current stock in microlitres.
/// @return Head in metres.
double head(const HeadProfile& profile, Microlitres stock);

/// @brief Validate a rated leakage or treatment rate.
/// @details Rejects negative, non-finite and overflowing rates.
/// @param rated Rate in litres per second.
void validateRating(double rated);

/// @brief Validate treatment and surface process definitions.
/// @details Checks recipe classes, ratings, shares and referenced stores.
/// @param network Validated utility topology.
/// @param devices Process catalogue to validate.
void validateProcesses(const UtilityNetwork& network, const WaterProcesses& devices);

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
} // namespace orion
