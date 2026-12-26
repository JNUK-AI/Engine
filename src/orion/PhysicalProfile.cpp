#include "ProfileFields.h"
#include "orion/Quantity.h"
#include <cmath>
#include <optional>
#include <orion/PhysicalProfile.h>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

namespace orion {
const ConstantTable& PhysicalProfile::constants()
{
    return physicalConstantsCatalogue();
}

/// @satisfies R325
PhysicalProfile physicalProfileDefaultGravity()
{
    static constexpr PhysicalProfile earth { .gravityY = Acceleration { -9.81 },
        .temperature                                   = Temperature { 288.15 },
        .pressure                                      = AbsolutePressure { 101325 },
        .humidity                                      = .5 };
    return earth;
}

/// @satisfies R328
PhysicalProfile physicalProfileLegacyLoad()
{
    return physicalProfileDefaultGravity();
}

/// @satisfies R324
PhysicalProfile physicalProfileSessionConstants(const std::optional<PhysicalProfile>& selected)
{
    if (!selected) {
        return physicalProfileLegacyLoad();
    }
    return *selected;
}

namespace {
constexpr unsigned pressureBit = 4U; ///< Mask for pressure.
constexpr unsigned humidityBit = 8U; ///< Mask for relative humidity.
constexpr unsigned fieldCount  = 4U; ///< Maximum batch size.
/// @brief Check the unit and lower bound of one field.
/// @details Reject non-finite magnitudes and negative values before conversion.
/// @param item Proposed measurement.
/// @param unit Expected unit symbol.
/// @return Validated magnitude.
double measurement(const EnvironmentSetting& item, std::string_view unit)
{
    if ((item.unit != unit) || !std::isfinite(item.value) || (item.value < 0)) {
        throw std::invalid_argument(
            "R326: expected finite non-negative " + std::string(item.name) + " in " + std::string(unit));
    }
    return item.value;
}

/// @brief Apply one field to a private candidate.
/// @details Only local environmental settings can change.
/// @param candidate Snapshot under construction.
/// @param item Proposed measurement.
/// @return Field bit for duplicate detection.
unsigned applySetting(PhysicalProfile& candidate, const EnvironmentSetting& item)
{
    if (item.name == "gravity") {
        candidate.gravityY = { -measurement(item, "m/s^2") };
        return 1U;
    }
    if (item.name == "temperature") {
        candidate.temperature = { measurement(item, "K") };
        return 2U;
    }
    if (item.name == "pressure") {
        candidate.pressure = { measurement(item, "Pa") };
        return pressureBit;
    }
    if (item.name == "humidity") {
        candidate.humidity = measurement(item, "1");
        if (candidate.humidity > 1) {
            throw std::invalid_argument("R326: relative humidity must be in [0, 1]");
        }
        return humidityBit;
    }
    throw std::invalid_argument(
        "R326: unknown field or fixed constant. Expected gravity, temperature, pressure or humidity");
}

}
/// @satisfies R326
PhysicalProfile physicalProfileProfileValidation(std::span<const EnvironmentSetting> settings)
{
    if (settings.size() > fieldCount) {
        throw std::invalid_argument("R326: at most four environmental fields");
    }
    PhysicalProfile candidate = physicalProfileDefaultGravity();
    unsigned seen             = 0;
    for (const EnvironmentSetting& item : settings) {
        const unsigned bit = applySetting(candidate, item);
        if (!freshProfileField(seen, bit)) {
            throw std::invalid_argument("R326: duplicate environmental field");
        }
        seen |= bit;
    }
    return candidate;
}
}
