#include <algorithm>
#include <cmath>
#include <orion/Demand.h>
#include <stdexcept>

namespace orion {
namespace {
/// @brief Check a demand declaration.
/// @details Throws invalid_argument before returning a partial result.
/// @param valid Required condition.
/// @param reason Diagnostic.
void requireDemand(bool valid, const char* reason)
{
    if (!valid)
        throw std::invalid_argument(reason);
}

/// @brief Require canonical consumer and service names.
/// @details Empty strings are never service identities.
/// @param key Requested pair.
void checkKey(const ServiceKey& key)
{
    requireDemand(!key.consumer.empty() && !key.service.empty(), "Missing demand identity");
}

/// @brief Read a whole daily quantity from a direct numeric observation.
/// @details Reject ambiguous binary64 integers above the consecutive exact range.
/// @param value Source quantity.
/// @param units Recorded unit.
/// @return Nonnegative microlitres per day.
Microlitres dailyVolume(const FieldValue& value, const std::string& units)
{
    const double* amount = std::get_if<double>(&value);
    requireDemand((units == "uL/day") && static_cast<bool>(amount) && (*amount >= 0) && (*amount < 0x1p53)
            && (orion::exactEqual(std::trunc(*amount), *amount)),
        "Expected exact whole daily microlitres");
    return static_cast<Microlitres>(*amount);
}

/// @brief Check demand sources.
/// @details Require survey context and valid daily units on each observation.
/// @param census Input census.
/// @param plan Configuration and topology for this operation.
static void checkDemandSources(const DemandRegister& census, const GenerationPlan& plan)
{
    for (const auto& [dataset, context] : census.sources)
        requireDemand(plan.manifest.inputDigests.contains(dataset) && !context.datum.empty() && !context.scope.empty(),
            "Invalid source context");
    for (const SourceObservation& observation : plan.observations) {
        requireDemand(census.sources.contains(observation.dataset), "Missing observation context");
        if (observation.key.field.starts_with("demand/"))
            dailyVolume(observation.value, observation.units);
    }
}

/// @brief Verify source contexts and inferred choices.
/// @details The generation store already checks field ancestry and versioned rules.
/// @param census Original records and independent metadata.
void checkEvidence(const DemandRegister& census)
{
    const GenerationPlan& plan = census.evidence->plan;
    checkDemandSources(census, plan);
    for (const auto& [key, choices] : census.alternatives)
        requireDemand(plan.fields.contains(key) && !choices.contains(""), "Invalid inferred choices");
    for (const auto& [key, field] : plan.fields) {
        requireDemand((field.basis == EvidenceClass::Inferred) == census.alternatives.contains(key),
            "Missing or misplaced inferred choices");
        if ((key.field == "classification") && field.basis.has_value())
            requireDemand((field.units == "category") && std::holds_alternative<std::string>(field.value),
                "Invalid classification");
        if (key.field.starts_with("demand/"))
            requireDemand((key.field.size() > 7) && (!field.basis || (field.basis == EvidenceClass::Surveyed)),
                "Demand field requires a direct observation");
    }
}

/// @brief Validate demand profile.
/// @details Check revision format and ordered volume limits.
/// @param result Accumulated results for the current operation.
static void validateDemandProfile(const ServiceDemand& result)
{
    const DemandProfile& profile = *result.profile;
    size_t separator             = profile.revision.rfind('/');
    const DemandBand& amounts    = profile.volume;
    requireDemand((separator != std::string::npos) && (separator > 0) && (separator + 1 < profile.revision.size())
            && !profile.category.empty() && (profile.units == "uL/day"),
        "Invalid demand profile");
    requireDemand((amounts.low >= 0) && (amounts.low <= amounts.central) && (amounts.central <= amounts.high),
        "Invalid demand bounds");
}

/// @brief Select a measurement or eligible assumption.
/// @details A disputed measurement blocks fallback. Unknown classifications cannot qualify.
/// @param request Requested service and optional assumption.
/// @param run Validated evidence.
/// @return Independent observed, proposed and selected amounts.
ServiceDemand selectDemand(const DemandRequest& request, const GenerationRun& run)
{
    ServiceDemand result;
    result.profile = request.profile;
    if (result.profile) {
        validateDemandProfile(result);
    }
    const FieldKey meter { request.key.consumer, "demand/" + request.key.service };
    if (run.review.contains(meter))
        return result;
    const std::map<FieldKey, AttributeEvidence>& fields = run.plan.fields;
    decltype(fields.begin()) measured                   = fields.find(meter);
    if ((measured != fields.end()) && measured->second.basis.has_value()) {
        Microlitres volume = dailyVolume(measured->second.value, measured->second.units);
        result.measured    = volume;
        result.selected    = DemandBand { volume, volume, volume };
    } else if (result.profile) {
        decltype(fields.begin()) category = fields.find({ request.key.consumer, "classification" });
        if ((category != fields.end()) && category->second.basis.has_value()
            && (std::get<std::string>(category->second.value) == result.profile->category))
            result.selected = result.profile->volume;
    } else {
        // No measured reading or profile leaves selection empty.
    }
    return result;
}
}
DemandRegister demandCensus(DemandStudy study, const GenerationPolicy& policy)
{
    DemandRegister census;
    for (const DemandRequest& request : study.requests) {
        checkKey(request.key);
        requireDemand(census.entries.try_emplace(request.key).second, "Duplicate service request");
    }
    for (const auto& [key, field] : study.plan.fields)
        requireDemand(!key.field.starts_with("demand/") || !field.basis, "Preselected service measurement");
    GenerationStore store;
    store.publish(std::move(study.plan), policy);
    census.evidence     = store.current();
    census.sources      = std::move(study.sources);
    census.alternatives = std::move(study.alternatives);
    checkEvidence(census);
    for (const DemandRequest& request : study.requests) {
        ServiceDemand& entry = census.entries.at(request.key);
        entry                = selectDemand(request, *census.evidence);
        if (!entry.selected) {
            ++census.unknown;
            continue;
        }
        if (static_cast<bool>(entry.selected->central))
            ++census.positive;
        else
            ++census.zero;
        DemandBand& total = census.totals[request.key.service];
        for (Microlitres DemandBand::* member : { &DemandBand::low, &DemandBand::central, &DemandBand::high }) {
            Microlitres amount = (*entry.selected).*member;
            if (amount > std::numeric_limits<Microlitres>::max() - total.*member)
                throw std::overflow_error("Daily service demand overflow");
            total.*member += amount;
        }
    }
    return census;
}
std::map<ServiceKey, Microlitres> allocateDemand(Microlitres volume, const std::vector<WeightedService>& eligible)
{
    requireDemand(volume >= 0, "Negative shared budget");
    std::map<ServiceKey, Microlitres> shares;
    uint64_t sum = 0;
    for (const WeightedService& row : eligible) {
        checkKey(row.key);
        requireDemand((row.key.service == eligible.front().key.service) && shares.emplace(row.key, 0).second,
            "Mixed or duplicate service");
        requireDemand((row.weight >= 0) && (uint64_t(row.weight) <= std::numeric_limits<uint32_t>::max() - sum),
            "Invalid demand weight");
        sum += static_cast<unsigned long>(row.weight);
    }
    if (!static_cast<bool>(volume))
        return shares;
    requireDemand(sum > 0, "Unallocated positive volume");
    std::vector<std::pair<uint64_t, ServiceKey>> order;
    Microlitres left = volume;
    for (const auto& [key, weight] : eligible) {
        // Splitting before multiplication bounds the fractional product below 2^64.
        const uint64_t product   = (static_cast<unsigned long>(volume) % sum) * static_cast<unsigned long>(weight);
        const Microlitres amount = static_cast<long>(
            (static_cast<unsigned long>(volume) / sum) * static_cast<unsigned long>(weight) + product / sum);
        shares.at(key) = amount;
        left -= amount;
        order.emplace_back(sum - product % sum, key);
    }
    std::ranges::sort(order);
    for (Microlitres i = 0; i < left; ++i)
        ++shares.at(order.at(static_cast<unsigned long>(i)).second);
    return shares;
}
std::map<ServiceKey, LoadCycle> dailyPulses(
    const DemandRegister& census, DemandCase scenario, std::vector<std::int64_t> weights)
{
    constexpr size_t day = static_cast<unsigned long>(60 * 60 * 60 * 24);
    requireDemand(!weights.empty() && (day % weights.size() == 0), "Demand intervals must divide the day");
    size_t repeat = day / weights.size();
    LoadCycle shape(0, std::move(weights), repeat);
    Microlitres DemandBand::* member = nullptr;
    switch (scenario) {
    case DemandCase::Low:
        member = &DemandBand::low;
        break;
    case DemandCase::Central:
        member = &DemandBand::central;
        break;
    case DemandCase::High:
        member = &DemandBand::high;
        break;
    default:
        throw std::invalid_argument("Unknown demand scenario");
    }
    std::map<ServiceKey, LoadCycle> clocks;
    for (const auto& [key, entry] : census.entries)
        if (entry.selected)
            clocks.emplace(key, shape.forBudget((*entry.selected).*member));
    return clocks;
}
}
