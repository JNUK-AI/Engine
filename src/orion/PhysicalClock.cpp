#include <cmath>
#include <cstdint>
#include <limits>
#include <orion/PhysicalProfile.h>
#include <stdexcept>

namespace orion {
/// @satisfies R327
PhysicalClock PhysicalClock::physicalClockSubtick(double position) const
{
    if (!std::isfinite(fraction) || !std::isfinite(position) || (fraction < 0) || (fraction >= 1)
        || (position < fraction) || (position > 1)) {
        throw std::invalid_argument("R327: expected a monotonic tick fraction from 0 to 1");
    }
    if (position < 1) {
        return { .tick = tick, .fraction = position };
    }
    if (tick == std::numeric_limits<std::uint64_t>::max()) {
        throw std::overflow_error("R327: tick index exhausted");
    }
    return { .tick = tick + 1, .fraction = 0 };
}
}
