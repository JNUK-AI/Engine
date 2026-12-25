#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <orion/Supply.h>
#include <stdexcept>

namespace orion {
namespace {
/// @brief Check a finite nonnegative measure.
/// @details Zero is permitted for a limit or design flow.
/// @param value Project measure in its declared units.
/// @return Whether the measure is representable and nonnegative.
bool nonnegative(double value)
{
    return std::isfinite(value) && (value >= 0);
}

/// @brief Compare the two cycle totals without materialising either sum.
/// @details Consume each refill slot once, ignoring timing only for the net balance test.
/// @param demand Validated withdrawals.
/// @param refill Validated available volumes.
/// @return Whether supply covers all demand in aggregate.
bool sustainable(const std::vector<Microlitres>& demand, const std::vector<Microlitres>& refill)
{
    decltype(refill.begin()) next = refill.begin();
    Microlitres remaining         = 0;
    for (Microlitres request : demand) {
        while (request > remaining) {
            request -= remaining;
            if (next == refill.end())
                return false;
            remaining = *next++;
        }
        remaining -= request;
    }
    return true;
}

/// @brief Check one option even when prohibited.
/// @details Reject invalid diameter, resistance or flow rating with invalid_argument.
/// @param option Whole-pipe design declaration.
void validateOption(const PipeOption& option)
{
    if (!nonnegative(option.diameter) || !static_cast<bool>(option.diameter) || !nonnegative(option.resistance)
        || !static_cast<bool>(option.resistance) || !nonnegative(option.rated))
        throw std::invalid_argument("Invalid pipe option");
}

/// @brief Evaluate velocity and linear loss at design flow.
/// @details Convert litres to cubic metres. Reject unrepresentable results with overflow_error.
/// @param limits Design flow and upper bounds.
/// @param option Validated option.
/// @param basis Evidence for the internal diameter.
/// @return The evaluated option, including inadequate candidates.
BoreDesign evaluate(BoreLimits limits, const PipeOption& option, EvidenceClass basis)
{
    double area     = std::numbers::pi * option.diameter * option.diameter / 4;
    double velocity = (limits.flow / 1000) / area;
    double loss     = limits.flow * option.resistance;
    if (!std::isfinite(area) || (area <= 0) || !std::isfinite(velocity) || !std::isfinite(loss)
        || ((limits.flow > 0) && (!static_cast<bool>(velocity) || !static_cast<bool>(loss))))
        throw std::overflow_error("Unrepresentable bore calculation");
    bool adequate = option.permitted && (limits.flow <= option.rated) && (velocity <= limits.maximumVelocity)
        && (loss <= limits.maximumLoss);
    return { option, basis, adequate, velocity, loss };
}
}

StorageDesign sizeStorage(
    const std::vector<Microlitres>& demand, const std::vector<Microlitres>& refill, Microlitres reserve)
{
    if (demand.empty() || (demand.size() != refill.size()) || (reserve < 0))
        throw std::invalid_argument("Invalid storage interval");
    Microlitres deficit = 0;
    Microlitres peak    = 0;
    auto traverse       = [&] {
        for (size_t i = 0; i < demand.size(); ++i) {
            if ((demand[i] < 0) || (refill[i] < 0))
                throw std::invalid_argument("Negative storage volume");
            Microlitres net = demand[i] - refill[i];
            if (net > std::numeric_limits<Microlitres>::max() - reserve - deficit)
                throw std::overflow_error("Storage capacity exceeds volume range");
            deficit = std::max<Microlitres>(0, deficit + net);
            peak    = std::max(peak, deficit);
        }
        return peak + reserve;
    };
    StorageDesign result { traverse(), { } };
    // With nonpositive net draw, a worst deficit spans at most one period.
    // Continue from the first closing deficit to include all wrapping intervals.
    if (sustainable(demand, refill))
        result.repeated = traverse();
    return result;
}

BoreDesign sizeBore(BoreLimits limits, const std::vector<PipeOption>& catalogue, std::optional<PipeOption> observed)
{
    if (!nonnegative(limits.flow) || !nonnegative(limits.maximumLoss) || !nonnegative(limits.maximumVelocity))
        throw std::invalid_argument("Invalid design limits");
    std::map<double, PipeOption> options;
    for (const PipeOption& option : catalogue) {
        validateOption(option);
        if (!options.emplace(option.diameter, option).second)
            throw std::invalid_argument("Duplicate pipe diameter");
    }
    if (observed) {
        validateOption(*observed);
        return evaluate(limits, *observed, EvidenceClass::Surveyed);
    }
    for (const auto& [diameter, option] : options) {
        if (!option.permitted)
            continue;
        BoreDesign result = evaluate(limits, option, EvidenceClass::Derived);
        if (result.adequate)
            return result;
    }
    return { };
}

/// @brief Check boost proposal.
/// @details Reject invalid pressure bounds and invalid candidate geometry.
/// @param branches Input branches.
/// @param minimum Input minimum.
/// @param maximum Input maximum.
/// @param candidate Input candidate.
static void checkBoostProposal(
    const std::vector<DistrictReading>& branches, double minimum, double maximum, const UtilityLink& candidate)
{
    if (branches.empty() || !nonnegative(minimum) || !nonnegative(maximum) || (minimum > maximum)
        || (candidate.from == candidate.to))
        throw std::invalid_argument("Invalid booster proposal");
    for (const glm::dvec3& bend : candidate.bends) {
        if (!std::isfinite(bend.x) || !std::isfinite(bend.y) || !std::isfinite(bend.z))
            throw std::invalid_argument("Invalid booster geometry");
    }
}

/// @brief Check branch pressure.
/// @details Validate downstream bounds before computing deficits.
/// @param branch Input branch.
static void checkBranchPressure(const DistrictReading& branch)
{
    if (!nonnegative(branch.minimum) || !nonnegative(branch.maximum) || (branch.minimum > branch.maximum)
        || (branch.residual.has_value() && !std::isfinite(*branch.residual)))
        throw std::invalid_argument("Invalid downstream pressure");
}

/// @brief Required boost.
/// @details Avoid underestimating a pressure deficit by one rounding unit.
/// @param branch Input branch.
/// @return Minimum pressure gain for the branch.
static double requiredBoost(const DistrictReading& branch)
{
    double deficit = branch.minimum - *branch.residual;
    // Subtraction can round down. Advance by one representable gain
    // before checking the resulting head against every branch.
    if ((deficit > 0) && (*branch.residual + deficit < branch.minimum))
        deficit = std::nextafter(deficit, std::numeric_limits<double>::infinity());
    return deficit;
}

/// @brief Within pressure limits.
/// @details Check each resulting pressure against the allowed range.
/// @param branches Input branches.
/// @param gain Input gain.
/// @return Whether all downstream readings stay in band.
static bool withinPressureLimits(const std::vector<DistrictReading>& branches, double gain)
{
    for (const DistrictReading& branch : branches) {
        double pressure = *branch.residual + gain;
        if ((pressure < branch.minimum) || (pressure > branch.maximum))
            return false;
    }
    return true;
}

BoostDesign selectBoost(
    const UtilityLink& candidate, const std::vector<DistrictReading>& branches, double minimum, double maximum)
{
    checkBoostProposal(branches, minimum, maximum, candidate);
    bool reachable  = true;
    double required = 0;
    for (const DistrictReading& branch : branches) {
        checkBranchPressure(branch);
        if (!branch.source || !branch.residual || (branch.band == PressureBand::Isolated)
            || (branch.band == PressureBand::UnknownElevation)) {
            reachable = false;
            continue;
        }
        required = std::max(required, requiredBoost(branch));
    }
    double gain = required > 0 ? std::max(minimum, required) : 0;
    if (!reachable || (gain > maximum))
        return { };
    if (!withinPressureLimits(branches, gain))
        return { };
    if (!static_cast<bool>(gain))
        return { true };
    UtilityLink directed = candidate;
    directed.reversible  = false;
    return { true, std::move(directed), gain, EvidenceClass::Inferred };
}
}
