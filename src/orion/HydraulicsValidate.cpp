#include "HydraulicInternal.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <orion/Operation.h>
#include <set>
#include <stdexcept>
#include <tuple>
#include <utility>
#include <vector>

namespace orion {
void validateHead(const UtilityNode& node, const HeadProfile& profile)
{
    if (!std::isfinite(profile.base) || !std::isfinite(profile.minimum) || (profile.minimum < 0)
        || (profile.area.has_value() && (!std::isfinite(*profile.area) || (*profile.area <= 0))))
        throw std::invalid_argument("Invalid head profile at node " + std::to_string(node.id));
    double full = profile.base + (profile.area ? node.capacity / 1e9 / *profile.area : 0);
    if (!std::isfinite(full) || !std::isfinite(full - node.position.y)
        || !std::isfinite(profile.base - node.position.y))
        throw std::invalid_argument("Unrepresentable head at node " + std::to_string(node.id));
}

Microlitres stepVolume(double rate)
{
    constexpr long double ticksPerSecond = 1.0 / Step::seconds;
    long double volume                   = static_cast<long double>(rate) * 1000000 / ticksPerSecond;
    // Recover integral grants whose rate rounded down in the double input.
    // A genuinely lower representable rate must still truncate.
    long double nearest = std::round(volume);
    if (orion::exactEqual(static_cast<double>(nearest * ticksPerSecond / 1000000), rate))
        volume = nearest;
    if (std::abs(volume) >= 0x1p63L)
        throw std::overflow_error("Hydraulic flow exceeds the step volume range");
    return static_cast<Microlitres>(volume);
}

void validateOpening(double opening)
{
    if (!std::isfinite(opening) || (opening < 0) || (opening > 1))
        throw std::invalid_argument("Invalid valve opening");
}

bool supplied(std::optional<Id> signal, const HydraulicCommands& commands)
{
    return !signal || (commands.power.contains(*signal) && commands.power.at(*signal));
}

void updateLift(RisingMain& lift, Microlitres stock)
{
    if (stock >= lift.start) {
        lift.running = true;
    } else if (stock <= lift.stop) {
        lift.running = false;
    } else {
        // Hysteresis band preserves the previous pump state.
    }
}

/// @brief Valid lift duty.
/// @details Check compatible wastewater classes, operating levels and design flow.
/// @param well Input well.
/// @param lift Lift index.
/// @param pipe Input pipe.
/// @return Whether the fluid, wet well and design flow are compatible.
static bool validLiftDuty(const UtilityNode& well, const RisingMain& lift, const PipeProfile& pipe)
{
    return !((well.fluidClass() != lift.classes.foul && well.fluidClass() != lift.classes.combined) || (lift.stop < 0)
        || (lift.stop >= lift.start) || (lift.start > well.capacity) || !std::isfinite(lift.designFlow)
        || (lift.designFlow <= 0) || (lift.designFlow > pipe.rated));
}

void validateLift(const UtilityNetwork& network, const UtilityLink& link, const PipeProfile& pipe)
{
    const RisingMain& lift = *pipe.rising;
    lift.classes.validate();
    const UtilityNode& well = network.node(link.from);
    double rise             = std::max(0.0, network.rise(link.id));
    if (!validLiftDuty(well, lift, pipe) || !std::isfinite(lift.maximumGain) || !pipe.gain || !pipe.power
        || link.reversible || (*pipe.gain <= 0) || (*pipe.gain > lift.maximumGain)
        || (*pipe.gain < rise + pipe.resistance * lift.designFlow))
        throw std::invalid_argument("Invalid rising main " + std::to_string(link.id));
}

UtilityBlock pipeBlock(const PipeProfile& pipe, const HydraulicCommands& commands)
{
    if (pipe.condition.failed)
        return UtilityBlock::Failed;
    if (!static_cast<bool>(pipe.opening))
        return UtilityBlock::Closed;
    if (!supplied(pipe.power, commands))
        return UtilityBlock::Power;
    if (pipe.gain.has_value()
        && (!pipe.pump.enabled || !pipe.pump.available || (pipe.rising.has_value() && !pipe.rising->running)))
        return UtilityBlock::Disabled;
    return pipe.opening * pipe.rated > 0 ? UtilityBlock::None : UtilityBlock::Capacity;
}

double flowRate(const PipeProfile& pipe, bool reversible, double from, double to, double rise)
{
    double limit           = pipe.rated * pipe.opening;
    long double difference = static_cast<long double>(from) - to + pipe.gain.value_or(0);
    if (pipe.rising)
        difference
            = *pipe.gain - std::max({ 0.0L, static_cast<long double>(rise), static_cast<long double>(to) - from });
    return static_cast<double>(std::clamp<long double>(difference / pipe.resistance, reversible ? -limit : 0, limit));
}

double head(const HeadProfile& profile, Microlitres stock)
{
    return profile.base + (profile.area ? stock / 1e9 / *profile.area : 0);
}
void validateRating(double rated)
{
    if (!std::isfinite(rated) || (rated < 0))
        throw std::invalid_argument("Invalid utility rate");
    stepVolume(rated);
}

void validateProcesses(const UtilityNetwork& network, const WaterProcesses& devices)
{
    auto requireClass = [&](Id id, const std::string& fluid) {
        if (network.node(id).fluidClass() != fluid)
            throw std::invalid_argument("Incompatible device class at node " + std::to_string(id));
    };
    for (const auto& [id, stage] : devices.stages) {
        if (stage.from == stage.to)
            throw std::invalid_argument("Treatment requires separate ports");
        requireClass(stage.from, stage.feed);
        requireClass(stage.to, stage.product);
        validateRating(stage.rated);
    }
    for (const auto& [id, device] : devices.returns)
        requireClass(device.from, device.fluid);
    for (const auto& [id, inlet] : devices.inlets) {
        if (!std::isfinite(inlet.site.x) || !std::isfinite(inlet.site.y))
            throw std::invalid_argument("Invalid surface inlet position");
        requireClass(inlet.to, inlet.fluid);
        validateRating(inlet.rated);
    }
    for (const auto& [id, outlet] : devices.outlets) {
        requireClass(outlet.node, outlet.fluid);
        validateRating(outlet.rated);
    }
}
}
