#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <orion/PhysicalProfile.h>
#include <span>
#include <stdexcept>
#include <string_view>

/// @file
/// @brief Check physical profile bounds against arbitrary binary readings.

namespace fuzz {
namespace {
/// @brief Check the accepted state against independent limits.
/// @details A valid profile cannot contain a non-finite magnitude.
/// @param profile Validated candidate.
/// @return True when every reading is in range.
bool valid(const orion::PhysicalProfile& profile)
{
    return std::isfinite(profile.temperature.kelvin) && (profile.temperature.kelvin >= 0)
        && std::isfinite(profile.pressure.value) && (profile.pressure.value >= 0)
        && std::isfinite(profile.gravityY.value) && (profile.gravityY.value <= 0) && (profile.humidity >= 0)
        && (profile.humidity <= 1);
}
}
}

/// @brief Try profile batches with arbitrary fields, units, counts and readings.
/// @details Recheck Earth defaults after every rejection.
/// @param data Bytes supplied by the fuzzer.
/// @param size Number of bytes in the input.
/// @return Zero for an accepted or safely rejected batch.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    constexpr std::size_t prefix   = 3;
    constexpr std::size_t capacity = 5;
    if (size < prefix) {
        return 0;
    }
    std::array<orion::EnvironmentSetting, capacity> fields { { { .name = "gravity", .value = 0, .unit = "m/s^2" },
        { .name = "temperature", .value = 0, .unit = "K" }, { .name = "pressure", .value = 0, .unit = "Pa" },
        { .name = "humidity", .value = 0, .unit = "1" }, { .name = "G", .value = 0, .unit = "1" } } };
    const std::span<const std::uint8_t> bytes(data, size);
    const std::size_t count = bytes.front() % (capacity + 1);
    std::array<orion::EnvironmentSetting, capacity> batch { };
    for (std::size_t i = 0; i < count; ++i) {
        batch.at(i)      = fields.at(bytes.subspan((1 + i) % size).front() % fields.size());
        batch.at(i).unit = fields.at(bytes.subspan((2 + i) % size).front() % fields.size()).unit;
        std::memcpy(&batch.at(i).value, bytes.subspan(prefix).data(), std::min(sizeof(double), size - prefix));
    }
    try {
        const orion::PhysicalProfile profile = orion::physicalProfileProfileValidation(std::span(batch).first(count));
        if ((count == capacity) || !fuzz::valid(profile)) {
            std::abort();
        }
    } catch (const std::invalid_argument& error) {
        if ((std::string_view(error.what()).empty()) || !fuzz::valid(orion::physicalProfileProfileValidation({ }))) {
            std::abort();
        }
    }
    return 0;
}
