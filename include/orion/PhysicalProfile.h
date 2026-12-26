#pragma once
#include <cstdint>
#include <optional>
#include <orion/Quantity.h>
#include <span>
#include <string_view>

namespace orion {
/// @brief One universal constant.
/// @details Text refers to static storage. Exact status applies to the definition before binary conversion.
struct PhysicalConstant final {
    std::string_view symbol; ///< Catalogue key.
    double value; ///< Magnitude in the stated unit.
    std::string_view unit; ///< Coherent SI unit.
    std::string_view source; ///< Pinned edition.
    double uncertainty; ///< Standard uncertainty in the same unit, zero for an exact definition.
};

/// @brief Seven definitions and the gravitational constant.
/// @details The table has process lifetime.
using ConstantTable = std::array<PhysicalConstant, 8>;

/// @brief Access the fixed catalogue.
/// @details All sessions share the same immutable table.
/// @return Process lifetime reference.
const ConstantTable& physicalConstantsCatalogue();

/// @brief Specify one environmental quantity.
/// @details The caller owns all strings until selection returns.
struct EnvironmentSetting final {
    std::string_view name; ///< Field name.
    double value; ///< Proposed local reading.
    std::string_view unit; ///< Required SI unit symbol.
};

/// @brief Local physical conditions at the start of Play.
/// @details Each simulation owns its snapshot. The registry supplies the next selection.
struct PhysicalProfile final {
    Acceleration gravityY; ///< Signed vertical acceleration in metres per second squared.
    Temperature temperature; ///< Ambient temperature in kelvins.
    AbsolutePressure pressure; ///< Absolute pressure in pascals.
    double humidity; ///< Relative humidity from zero to one.

    /// @brief Read the universal constants for this profile.
    /// @details The environment cannot replace the catalogue.
    /// @return Shared immutable definitions.
    static const ConstantTable& constants();
};

/// @brief Construct the reference Earth environment.
/// @details Gravity acts along negative Y.
/// @return Sea level starting conditions.
PhysicalProfile physicalProfileDefaultGravity();

/// @brief Validate an entire selection before publication.
/// @details Reject unknown fields, duplicate entries, incorrect units and invalid readings with invalid_argument.
/// @param settings Local overrides of the Earth defaults.
/// @return Complete candidate snapshot.
PhysicalProfile physicalProfileProfileValidation(std::span<const EnvironmentSetting> settings);

/// @brief Resolve a missing selection.
/// @details The loader leaves the authored world unchanged.
/// @return Reference conditions for a legacy project.
PhysicalProfile physicalProfileLegacyLoad();

/// @brief Freeze a selection at session creation.
/// @details Copy only validated registry data.
/// @param selected Current registry selection.
/// @return Independent session value.
PhysicalProfile physicalProfileSessionConstants(const std::optional<PhysicalProfile>& selected);

/// @brief Locate an event relative to a fixed tick.
/// @details Keep fractional times separate from the integral index even beyond double precision.
struct PhysicalClock final {
    std::uint64_t tick = 0; ///< Completed ticks at 60 Hz.
    double fraction    = 0; ///< Elapsed share of this tick in the half-open unit interval.

    /// @brief Schedule an event within the current tick.
    /// @details Reject backwards or invalid fractions with invalid_argument. Reject rollover overflow with
    /// overflow_error.
    /// @param position Fraction from the start. One names the next boundary.
    /// @return Normalised instant with the fractional position intact.
    PhysicalClock physicalClockSubtick(double position) const;
};
}
